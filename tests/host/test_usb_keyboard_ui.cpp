#include "app_ui_harness.hpp"
#include <calc/keyboard_output.hpp>
#include <fstream>
int main(int argc,char** argv){
    struct Service {
        bool armed{};unsigned opens{},closes{},waiting{};bool denied{};std::vector<CalcKeyboardReport> reports;
        std::vector<calc::hid::PointerReport> mouse;
        CalcKeyboardOutputApi api{sizeof(api),this,
            [](void* c,CalcKeyboardOutputStatus* out)->CalcResult{auto& s=*static_cast<Service*>(c);*out={sizeof(*out),1,s.armed,0};return CALC_OK;},
            [](void* c,CalcKeyboardOutputHandle* h)->CalcResult{auto& s=*static_cast<Service*>(c);++s.opens;*h=0;
                if(s.denied)return CALC_ERROR_PERMISSION_DENIED;
                if(s.waiting){--s.waiting;return CALC_ERROR_WOULD_BLOCK;}
                s.armed=true;*h=1;return CALC_OK;},
            [](void* c,CalcKeyboardOutputHandle,const CalcKeyboardReport* r)->CalcResult{static_cast<Service*>(c)->reports.push_back(*r);return CALC_OK;},
            [](void* c,CalcKeyboardOutputHandle)->CalcResult{auto& s=*static_cast<Service*>(c);s.armed=false;++s.closes;return CALC_OK;},
            [](void* c,CalcKeyboardOutputHandle,std::uint32_t buttons,std::int32_t x,std::int32_t y,std::int32_t wheel)->CalcResult{
                static_cast<Service*>(c)->mouse.push_back({static_cast<std::uint8_t>(buttons),static_cast<std::int8_t>(x),static_cast<std::int8_t>(y),static_cast<std::int8_t>(wheel),0});return CALC_OK;}};
    } service;
    Harness h;h.configure_api=[&](CalcApi& api){api.keyboard_output=&service.api;api.capabilities|=CALC_CAPABILITY_KEYBOARD_OUTPUT;};
    const CalcInputEvent down{sizeof(CalcInputEvent),CALC_INPUT_EVENT_KEY_DOWN,0,0,'a',0};
    auto up=down;up.type=CALC_INPUT_EVENT_KEY_UP;
    h.events={key(CALC_KEY_CONFIRM),down,text('a'),down,up,{},key(CALC_KEY_BREAK),text('b'),{}, {}};
    h.run();require(service.opens==1 && service.closes==1 && !service.armed,"explicit enable and Break pause");
    require(service.reports.size()==2 && service.reports[0].keys[0]==4 && !service.reports[1].keys[0],"one press/release despite TEXT and repeat duplicates");
    only_page_entries_clear(h,{0});require(h.frames.back().rectangles.empty(),"idle status polls do not repaint");
    Harness absent;absent.events={{},{}};absent.run();
    Service exited;Harness exit;
    exit.configure_api=[&](CalcApi& api){api.keyboard_output=&exited.api;api.capabilities|=CALC_CAPABILITY_KEYBOARD_OUTPUT;};
    exit.events={key(CALC_KEY_CONFIRM),down,{}};exit.run();require(exited.closes==1 && !exited.armed,"resident F10 reclaims held keys");
    Service sleepy;sleepy.waiting=3;Harness wake;
    wake.configure_api=[&](CalcApi& api){api.keyboard_output=&sleepy.api;api.capabilities|=CALC_CAPABILITY_KEYBOARD_OUTPUT;};
    wake.events={key(CALC_KEY_CONFIRM),{},{},{},down,up,{}};wake.run();
    require(sleepy.opens==4 && sleepy.closes==1 && sleepy.reports.size()==2,
            "one Enable must finish asynchronous wake and send press/release");
    only_page_entries_clear(wake,{0});
    Service forbidden;forbidden.denied=true;Harness manual;
    manual.configure_api=[&](CalcApi& api){api.keyboard_output=&forbidden.api;api.capabilities|=CALC_CAPABILITY_KEYBOARD_OUTPUT;};
    manual.events={key(CALC_KEY_CONFIRM),{},{}};manual.run();
    require(forbidden.opens==1 && forbidden.reports.empty() && !forbidden.armed,
            "host denial must stop automatic enable retries");
    Service cancelled;cancelled.waiting=20;Harness cancel;
    cancel.configure_api=[&](CalcApi& api){api.keyboard_output=&cancelled.api;api.capabilities|=CALC_CAPABILITY_KEYBOARD_OUTPUT;};
    cancel.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_BACK)};cancel.run();
    require(!cancelled.armed && cancelled.reports.empty(),"Escape cancels pending enable");
    Service stalled;stalled.waiting=100;Harness timeout;CalcCoreApi fast_clock{};
    timeout.configure_api=[&](CalcApi& api){
        api.keyboard_output=&stalled.api;api.capabilities|=CALC_CAPABILITY_KEYBOARD_OUTPUT;
        fast_clock=*api.core;
        fast_clock.monotonic_microseconds=[](void* p)->std::uint64_t{return static_cast<Harness*>(p)->next*2'000'000U;};
        api.core=&fast_clock;
    };
    timeout.events={key(CALC_KEY_CONFIRM),{},{},{},{},{}};timeout.run();
    require(stalled.opens==4 && !stalled.armed,"automatic enable must stop at its deadline");
    Service pointer;Harness mouse;
    mouse.configure_api=[&](CalcApi& api){api.keyboard_output=&pointer.api;api.capabilities|=CALC_CAPABILITY_KEYBOARD_OUTPUT;};
    auto toggle=down;toggle.codepoint=']';toggle.modifiers=CALC_INPUT_MODIFIER_CONTROL;
    auto toggle_up=toggle;toggle_up.type=CALC_INPUT_EVENT_KEY_UP;
    auto right=key(CALC_KEY_RIGHT), right_up=right;right_up.type=CALC_INPUT_EVENT_KEY_UP;
    auto left_click=key(CALC_KEY_CONFIRM), left_up=left_click;left_up.type=CALC_INPUT_EVENT_KEY_UP;
    auto alt=key(CALC_KEY_ALT), alt_up=alt;alt_up.type=CALC_INPUT_EVENT_KEY_UP;
    mouse.events={key(CALC_KEY_CONFIRM),toggle,text(']'),toggle_up,right,{},{},{},{},left_click,{},left_up,alt,{},alt_up,right_up,{},toggle,toggle_up,down,up,{}};
    mouse.run();
    bool moved=false,left=false,right_button=false;
    for(const auto& p:pointer.mouse){moved|=p.x>0;left|=p.buttons==1;right_button|=p.buttons==2;}
    require(moved && left && right_button && pointer.closes==1,"mouse movement/clicks and F10 release");
    require(pointer.reports.size()==4 && pointer.reports[0].keys[0]==0 && pointer.reports[1].keys[0]==0 && pointer.reports[2].keys[0]==4 && pointer.reports[3].keys[0]==0,"mode shortcut does not leak keystrokes; typing resumes");
    only_page_entries_clear(mouse,{0});
    if(argc==2){
        std::ofstream out(argv[1],std::ios::binary);out<<"P6\n320 320\n255\n";
        for(auto pixel:mouse.frames[10].pixels){const char rgb[]{static_cast<char>(pixel>>16),static_cast<char>(pixel>>8),static_cast<char>(pixel)};out.write(rgb,3);}
        require(out.good(),"mouse preview write");
    }
    struct Bluetooth {
        unsigned selected{},closes{};bool active{};std::vector<CalcKeyboardReport> reports;
        std::vector<calc::hid::PointerReport> mouse;
        CalcBluetoothHidApi api{sizeof(api),this,
            [](void*,std::uint32_t index,CalcBluetoothPeer* out)->CalcResult{
                if(index>1)return CALC_ERROR_NOT_FOUND;
                *out={};out->token=index?22:11;std::copy_n(index?"Work PC":"Home PC",8,out->name);return CALC_OK;},
            [](void* p,std::uint32_t peer,std::uint32_t* out)->CalcResult{
                auto& s=*static_cast<Bluetooth*>(p);s.selected=peer;s.active=true;*out=42;return CALC_OK;},
            [](void* p,std::uint32_t,CalcBluetoothHidStatus* out)->CalcResult{
                if(!static_cast<Bluetooth*>(p)->active)return CALC_ERROR_INVALID_STATE;
                *out={sizeof(*out),CALC_BT_HID_CONNECTED,3,0};return CALC_OK;},
            [](void* p,std::uint32_t,const CalcKeyboardReport* report)->CalcResult{
                static_cast<Bluetooth*>(p)->reports.push_back(*report);return CALC_OK;},
            [](void* p,std::uint32_t,std::uint32_t buttons,std::int32_t x,std::int32_t y,std::int32_t wheel)->CalcResult{
                static_cast<Bluetooth*>(p)->mouse.push_back({static_cast<std::uint8_t>(buttons),static_cast<std::int8_t>(x),static_cast<std::int8_t>(y),static_cast<std::int8_t>(wheel),0});return CALC_OK;},
            [](void*,std::uint32_t,std::uint32_t)->CalcResult{return CALC_ERROR_UNSUPPORTED;},
            [](void*,std::uint32_t,const CalcGamepadReport*)->CalcResult{return CALC_ERROR_UNSUPPORTED;},
            [](void* p,std::uint32_t)->CalcResult{auto& s=*static_cast<Bluetooth*>(p);s.active=false;++s.closes;return CALC_OK;}};
    } bluetooth;
    Harness ble;ble.configure_api=[&](CalcApi& api){api.bluetooth_hid=&bluetooth.api;api.capabilities|=CALC_CAPABILITY_BLUETOOTH_HID;};
    // Enable remains disabled without USB, so focus begins on the route selector.
    ble.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_DOWN),key(CALC_KEY_CONFIRM),
        key(CALC_KEY_TAB),key(CALC_KEY_CONFIRM),key(CALC_KEY_DOWN),key(CALC_KEY_CONFIRM),
        key(CALC_KEY_TAB),key(CALC_KEY_CONFIRM),down,up,{},key(CALC_KEY_BREAK),{}};
    ble.run();
    require(bluetooth.selected==22 && bluetooth.closes==1 && !bluetooth.active,"Bluetooth uses explicitly selected alias and releases on pause");
    require(bluetooth.reports.size()==2 && bluetooth.reports[0].keys[0]==4 && !bluetooth.reports[1].keys[0],"Bluetooth keyboard preserves press/release");
    only_page_entries_clear(ble,{0});
    Bluetooth bt_mouse;Harness bluetooth_mouse;
    bluetooth_mouse.configure_api=[&](CalcApi& api){api.bluetooth_hid=&bt_mouse.api;api.capabilities|=CALC_CAPABILITY_BLUETOOTH_HID;};
    bluetooth_mouse.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_DOWN),key(CALC_KEY_CONFIRM),
        key(CALC_KEY_TAB),key(CALC_KEY_TAB),key(CALC_KEY_CONFIRM),toggle,toggle_up,right,{},{},right_up,alt,{},alt_up,{}};
    bluetooth_mouse.run();
    bool bt_moved=false,bt_right=false;
    for(const auto& p:bt_mouse.mouse){bt_moved|=p.x>0;bt_right|=p.buttons==2;}
    require(bt_moved && bt_right && bt_mouse.closes==1,"mouse mode uses the selected Bluetooth session and releases on exit");
    std::cout<<"Keyboard USB/Bluetooth GUI selection, pause/F10, duplicate filtering and partial redraw passed\n";
}
