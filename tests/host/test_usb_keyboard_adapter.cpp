#include "app/usb_keyboard.hpp"
#include <calc/keyboard_output.hpp>
#include <tusb.h>
#include <array>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <vector>

unsigned usb_critical_depth{};

namespace {
bool callback{}, mounted{}, suspended{}, ready{true}, accept{true}, sof{};
std::vector<std::uint16_t> media_sent;
bool remote_allowed{};
unsigned wake_requests{};
std::uint32_t now_us{};
std::vector<CalcKeyboardReport> sent;
std::vector<calc::hid::PointerReport> mouse_sent;
std::uint8_t last_instance{};
void check(bool ok, const char* message) {
    if (!ok) { std::cerr << message << '\n'; std::exit(1); }
}
template<class F> void usb(F operation) {
    check(!callback, "callbacks must not be nested in this transport fixture");
    callback=true; operation(); callback=false;
}
void frame() { usb([] { tud_sof_cb(1); }); }
void complete() { usb([] { tud_hid_report_complete_cb(last_instance,nullptr,last_instance?5:8); }); }
bool all_up(const CalcKeyboardReport& r) {
    const CalcKeyboardReport zero{}; return std::memcmp(&r,&zero,sizeof(r))==0;
}
void release_barrier() {
    const auto before=sent.size(); frame();
    check(sent.size()==before+1 && all_up(sent.back()),"release barrier must send all-up");
    complete();const auto mouse_before=mouse_sent.size();frame();
    check(mouse_sent.size()==mouse_before+1 && mouse_sent.back().buttons==0 && mouse_sent.back().x==0,"release barrier must release mouse too");
    complete(); frame(); check(sent.size()==before+1,"no stale presses after release");
}
}
bool tud_hid_n_ready(std::uint8_t instance) { check(callback && instance<2,"foreground called USB stack");return ready && mounted && !suspended; }
bool tud_hid_n_report(std::uint8_t instance,std::uint8_t id,const void* bytes,std::uint16_t size) {
    check(callback && ((instance==0 && id==0 && size==8) || (instance==1 && ((id==1 && size==5) || (id==2 && size==2)))),"bad report submission/context");
    if (!accept) return false;
    last_instance=instance;
    if(id==2){std::uint16_t usage;std::memcpy(&usage,bytes,2);media_sent.push_back(usage);return true;}
    if(instance){calc::hid::PointerReport r{};std::memcpy(&r,bytes,sizeof(r));mouse_sent.push_back(r);return true;}
    CalcKeyboardReport r{};std::memcpy(&r,bytes,sizeof(r));sent.push_back(r);return true;
}
bool tud_mounted() { check(callback,"mounted queried outside callback");return mounted; }
bool tud_suspended() { check(callback,"suspend queried outside callback");return suspended; }
std::uint32_t time_us_32() { return now_us; }
bool tud_remote_wakeup() {
    check(usb_critical_depth==1,"remote wake must mask local USB/scheduler interrupts");
    check(mounted && suspended && remote_allowed,"wake without host permission");
    ++wake_requests;return true;
}
void tud_sof_cb_enable(bool value) { check(callback,"SOF configured outside callback");sof=value; }

int main() {
    check(!calc::app::usb_keyboard_api(),"uninitialized service must be absent");
    calc::app::usb_keyboard_reclaim();
    calc::app::usb_keyboard_initialize();calc::app::usb_keyboard_initialize();
    const auto* api=calc::app::usb_keyboard_api();check(api!=nullptr,"initialized service missing");
    auto state=[&] { CalcKeyboardOutputStatus s{};s.struct_size=sizeof(s);
        check(api->status(nullptr,&s)==CALC_OK,"status failed");return s; };
    CalcKeyboardOutputHandle handle{};const CalcKeyboardReport down{2,0,{4,0,0,0,0,0}};
    check(api->open(nullptr,&handle)==CALC_ERROR_INVALID_STATE,"no host must refuse arm");
    check(api->open(nullptr,nullptr)==CALC_ERROR_INVALID_ARGUMENT,"null open output");
    CalcKeyboardOutputStatus short_status{};
    check(api->status(nullptr,&short_status)==CALC_ERROR_INVALID_ARGUMENT,"short status accepted");
    mounted=true;usb([]{tud_mount_cb();});check(sof && state().connected,"mount must enable service/SOF");
    check(api->open(nullptr,&handle)==CALC_ERROR_WOULD_BLOCK,"arm before initial all-up");
    ready=false;frame();check(sent.empty(),"endpoint busy must not consume release");
    ready=true;accept=false;frame();check(sent.empty(),"rejected submission must remain pending");
    accept=true;release_barrier();
    check(api->open(nullptr,&handle)==CALC_OK,"arm after barrier");
    check(api->send(nullptr,handle,nullptr)==CALC_ERROR_INVALID_ARGUMENT,"null report accepted");
    check(api->send(nullptr,handle,&down)==CALC_OK,"queue press");
    auto before=sent.size();accept=false;frame();check(sent.size()==before,"failed submit discarded/reported press");
    accept=true;frame();check(sent.size()==before+1 && sent.back().keys[0]==4,"retry lost press");
    frame();check(sent.size()==before+1,"duplicate submission while in flight");
    std::array<std::uint8_t,8> bytes{};
    usb([&] {
        check(tud_hid_get_report_cb(0,0,HID_REPORT_TYPE_INPUT,bytes.data(),7)==0,"short GET_REPORT");
        check(tud_hid_get_report_cb(0,0,HID_REPORT_TYPE_INPUT,bytes.data(),8)==8 && bytes[2]==4,"GET_REPORT current state");
        const std::uint8_t leds=255;tud_hid_set_report_cb(0,0,HID_REPORT_TYPE_OUTPUT,&leds,1);
        check(tud_hid_get_report_cb(0,0,HID_REPORT_TYPE_OUTPUT,bytes.data(),1)==1 && bytes[0]==31,"host LED report");
    });
    check(state().host_leds==31,"host LEDs missing from app status");
    check(api->send(nullptr,handle,&down)==CALC_OK,"queue second press");
    calc::app::usb_keyboard_reclaim();check(!state().armed,"exit did not disarm");
    frame();check(sent.size()==before+1,"exit interfered with in-flight transfer");
    complete();release_barrier();
    check(api->send(nullptr,handle,&down)==CALC_ERROR_INVALID_STATE,"old owner still usable");
    check(api->open(nullptr,&handle)==CALC_OK,"rearm after exit release");
    check(api->send(nullptr,handle,&down)==CALC_OK,"foreground pause press");frame();
    check(api->send(nullptr,handle,&down)==CALC_OK,"queued foreground pause press");
    calc::app::usb_keyboard_suspend();
    check(state().armed && state().connected,"foreground pause retains owner and connection");
    before=sent.size();frame();check(sent.size()==before,"pause waits for in-flight report");
    complete();release_barrier();
    check(sent.back().keys[0]==0,"foreground pause releases held keys");
    before=sent.size();frame();check(sent.size()==before,"sleep does not replay queued presses");
    check(api->send(nullptr,handle,&down)==CALC_OK,"same handle works on resume");
    frame();complete();calc::app::usb_keyboard_suspend();release_barrier();
    // Host idle is not unplugging: keep owner, ordered first key and release.
    suspended=true;remote_allowed=true;usb([]{tud_suspend_cb(true);});
    check(state().armed && state().connected,"USB suspend must retain owner/connection");
    check(api->send(nullptr,handle,&down)==CALC_OK,"first suspended press retained");
    CalcKeyboardReport up{};
    check(api->send(nullptr,handle,&up)==CALC_OK,"quick suspended release retained");
    now_us=4999;state();check(wake_requests==0,"wake before minimum idle time");
    now_us=5000;state();check(wake_requests==1,"status must service pending wake without SOF");
    state();check(wake_requests==1,"one signal per suspended interval");
    before=sent.size();frame();check(sent.size()==before,"no reports while suspended");
    suspended=false;usb([]{tud_resume_cb();});
    frame();check(sent.size()==before+1 && sent.back().keys[0]==4,"first key lost after wake");complete();
    frame();check(sent.size()==before+2 && all_up(sent.back()),"release ordering lost after wake");complete();
    check(state().armed && state().connected,"resume disarmed output");
    // Hosts may refuse remote wake. Do not mislabel them unplugged or signal.
    suspended=true;remote_allowed=false;usb([]{tud_suspend_cb(false);});now_us+=6000;
    check(api->send(nullptr,handle,&down)==CALC_ERROR_PERMISSION_DENIED,"manual wake must be explicit");
    check(state().armed && state().connected && wake_requests==1,"permission denial changed connection");
    suspended=false;usb([]{tud_resume_cb();});
    check(api->close(nullptr,handle)==CALC_OK,"close after manual resume");release_barrier();
    // Opening an idle attached keyboard wakes before the release/open barrier.
    suspended=true;remote_allowed=true;usb([]{tud_suspend_cb(true);});
    check(api->open(nullptr,&handle)==CALC_ERROR_WOULD_BLOCK && !handle,"enable waits for host wake");
    now_us+=5000;state();check(wake_requests==2,"explicit enable requests host wake");
    suspended=false;usb([]{tud_resume_cb();});
    check(!state().armed,"resume must not arm a previously paused keyboard");
    check(api->open(nullptr,&handle)==CALC_OK,"arm for transfer failure");
    check(api->send(nullptr,handle,&down)==CALC_OK,"failure press");frame();
    usb([]{tud_hid_report_failed_cb(0,HID_REPORT_TYPE_INPUT,nullptr,8);});
    check(!state().armed,"failed transfer must revoke");release_barrier();
    // Mainboard power can keep Pico alive through cable removal; a new USB
    // configuration must revoke even if no unmount callback was delivered.
    check(api->open(nullptr,&handle)==CALC_OK,"arm before silent bus reset");
    check(api->send(nullptr,handle,&down)==CALC_OK,"queue before silent bus reset");
    usb([]{tud_mount_cb();});
    check(!state().armed,"new configuration must revoke previous owner");release_barrier();
    for(unsigned cycle=0;cycle<100;++cycle) {
        check(api->open(nullptr,&handle)==CALC_OK,"reconnect arm");
        check(api->send(nullptr,handle,&down)==CALC_OK,"queued before disconnect");
        mounted=false;usb([]{tud_umount_cb();});before=sent.size();frame();
        check(sent.size()==before && !state().armed,"detached report escaped");
        mounted=true;usb([]{tud_mount_cb();});release_barrier();
        check(!state().armed && state().host_leds==0,"reconnect retained owner/LED state");
    }
    check(api->open(nullptr,&handle)==CALC_OK,"final open");
    check(api->pointer(nullptr,handle,2,7,-3,0)==CALC_OK,"mouse queue");
    frame();check(mouse_sent.back().buttons==2 && mouse_sent.back().x==7 && mouse_sent.back().y==-3,"mouse wire payload");
    usb([&]{
        check(tud_hid_get_report_cb(1,1,HID_REPORT_TYPE_INPUT,bytes.data(),5)==5 && bytes[0]==2 && bytes[1]==0 && bytes[2]==0,"GET_REPORT must not replay relative motion");
    });complete();
    const auto mouse_before=mouse_sent.size();
    suspended=true;remote_allowed=true;usb([]{tud_suspend_cb(true);});
    check(api->pointer(nullptr,handle,1,3,0,0)==CALC_OK,"suspended mouse press retained");
    check(api->pointer(nullptr,handle,0,0,0,0)==CALC_OK,"suspended mouse release retained");
    now_us+=5000;state();check(wake_requests==3,"mouse requests host wake");
    suspended=false;usb([]{tud_resume_cb();});
    frame();complete();frame();complete();
    check(mouse_sent.size()==mouse_before+2 && mouse_sent[mouse_before].buttons==1 &&
          mouse_sent[mouse_before].x==3 && mouse_sent.back().buttons==0,"mouse click order survives USB wake");
    check(api->consumer(nullptr,handle,0x224)==CALC_OK,"Back queues");
    frame();complete();check(media_sent.back()==0x224,"Consumer usage on report 2");
    check(api->close(nullptr,handle)==CALC_OK,"explicit close");release_barrier();
    check(media_sent.size()==2 && media_sent.back()==0,"held media released on exit");complete();
    std::cout<<"Resident USB callbacks: backpressure, GET/SET_REPORT, exit, suspend, failure and 100 reconnects passed\n";
}
