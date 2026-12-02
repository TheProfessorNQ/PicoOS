#include "app_ui_harness.hpp"
#include <calc/keyboard_output.hpp>
#include <fstream>
static void preview(const Frame& frame,const char* path){
    std::ofstream out(path,std::ios::binary);out<<"P6\n320 320\n255\n";
    for(auto pixel:frame.pixels){
        const char rgb[]{static_cast<char>(pixel>>16),static_cast<char>(pixel>>8),static_cast<char>(pixel)};
        out.write(rgb,3);
    }
    require(out.good(),"keyboard preview write");
}
int main(int argc,char** argv){
    struct Service {
        bool armed{};unsigned opens{},closes{},waiting{};bool denied{};std::vector<CalcKeyboardReport> reports;
        std::vector<calc::hid::PointerReport> mouse;
        std::vector<std::uint32_t> media;
        CalcKeyboardOutputApi api{sizeof(api),this,
            [](void* c,CalcKeyboardOutputStatus* out)->CalcResult{auto& s=*static_cast<Service*>(c);*out={sizeof(*out),1,s.armed,0};return CALC_OK;},
            [](void* c,CalcKeyboardOutputHandle* h)->CalcResult{auto& s=*static_cast<Service*>(c);++s.opens;*h=0;
                if(s.denied)return CALC_ERROR_PERMISSION_DENIED;
                if(s.waiting){--s.waiting;return CALC_ERROR_WOULD_BLOCK;}
                s.armed=true;*h=1;return CALC_OK;},
            [](void* c,CalcKeyboardOutputHandle,const CalcKeyboardReport* r)->CalcResult{static_cast<Service*>(c)->reports.push_back(*r);return CALC_OK;},
            [](void* c,CalcKeyboardOutputHandle)->CalcResult{auto& s=*static_cast<Service*>(c);s.armed=false;++s.closes;return CALC_OK;},
            [](void* c,CalcKeyboardOutputHandle,std::uint32_t buttons,std::int32_t x,std::int32_t y,std::int32_t wheel)->CalcResult{
                static_cast<Service*>(c)->mouse.push_back({static_cast<std::uint8_t>(buttons),static_cast<std::int8_t>(x),static_cast<std::int8_t>(y),static_cast<std::int8_t>(wheel),0});return CALC_OK;},
            [](void* c,std::uint32_t,std::uint32_t usage)->CalcResult{static_cast<Service*>(c)->media.push_back(usage);return CALC_OK;}};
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
    mouse.events={key(CALC_KEY_CONFIRM),left_up,toggle,text(']'),toggle_up,right,{},{},{},{},left_click,{},left_up,alt,{},alt_up,right_up,{},toggle,toggle_up,down,up,{}};
    mouse.run();
    bool moved=false,left=false,right_button=false;
    for(const auto& p:pointer.mouse){moved|=p.x>0;left|=p.buttons==1;right_button|=p.buttons==2;}
    require(moved && left && right_button && pointer.closes==1,"mouse movement/clicks and F10 release");
    require(pointer.reports.size()==4 && pointer.reports[0].keys[0]==0 && pointer.reports[1].keys[0]==0 && pointer.reports[2].keys[0]==4 && pointer.reports[3].keys[0]==0,"mode shortcut does not leak keystrokes; typing resumes");
    only_page_entries_clear(mouse,{0});
    if(argc>=2)preview(mouse.frames[10],argv[1]);
    struct Bluetooth {
        unsigned selected{},closes{};bool active{};std::vector<CalcKeyboardReport> reports;
        std::vector<calc::hid::PointerReport> mouse;
        std::vector<std::uint32_t> media;
        CalcBluetoothHidApi api{sizeof(api),this,
            [](void*,std::uint32_t index,CalcBluetoothPeer* out)->CalcResult{
                if(index>1)return CALC_ERROR_NOT_FOUND;
                *out={};out->token=index?22:11;std::copy_n(index?"Work PC":"Home PC",8,out->name);return CALC_OK;},
            [](void* p,std::uint32_t peer,std::uint32_t* out)->CalcResult{
                auto& s=*static_cast<Bluetooth*>(p);s.selected=peer;s.active=true;*out=42;return CALC_OK;},
            [](void* p,std::uint32_t,CalcBluetoothHidStatus* out)->CalcResult{
                if(!static_cast<Bluetooth*>(p)->active)return CALC_ERROR_INVALID_STATE;
                *out={sizeof(*out),CALC_BT_HID_CONNECTED,7,0};return CALC_OK;},
            [](void* p,std::uint32_t,const CalcKeyboardReport* report)->CalcResult{
                static_cast<Bluetooth*>(p)->reports.push_back(*report);return CALC_OK;},
            [](void* p,std::uint32_t,std::uint32_t buttons,std::int32_t x,std::int32_t y,std::int32_t wheel)->CalcResult{
                static_cast<Bluetooth*>(p)->mouse.push_back({static_cast<std::uint8_t>(buttons),static_cast<std::int8_t>(x),static_cast<std::int8_t>(y),static_cast<std::int8_t>(wheel),0});return CALC_OK;},
            [](void* c,std::uint32_t,std::uint32_t usage)->CalcResult{static_cast<Bluetooth*>(c)->media.push_back(usage);return CALC_OK;},
            [](void*,std::uint32_t,const CalcGamepadReport*)->CalcResult{return CALC_ERROR_UNSUPPORTED;},
            [](void* p,std::uint32_t)->CalcResult{auto& s=*static_cast<Bluetooth*>(p);s.active=false;++s.closes;return CALC_OK;},
            [](void*,std::uint32_t peer,std::uint64_t* out)->CalcResult{*out=peer;return CALC_OK;}};
    } bluetooth;
    Harness ble;ble.configure_api=[&](CalcApi& api){api.bluetooth_hid=&bluetooth.api;api.capabilities|=CALC_CAPABILITY_BLUETOOTH_HID;};
    ble.events={key(CALC_KEY_DOWN),key(CALC_KEY_RIGHT),key(CALC_KEY_CONFIRM),left_up,down,up,{},key(CALC_KEY_BREAK),{}};
    ble.run();
    require(bluetooth.selected==22 && bluetooth.closes==1 && !bluetooth.active,"Bluetooth uses explicitly selected alias and releases on pause");
    require(bluetooth.reports.size()==2 && bluetooth.reports[0].keys[0]==4 && !bluetooth.reports[1].keys[0],"Bluetooth keyboard preserves press/release");
    only_page_entries_clear(ble,{0});
    Harness restored_bt;
    restored_bt.configure_api=ble.configure_api;restored_bt.files=ble.files;
    restored_bt.events={{},{}};
    restored_bt.run();
    require(restored_bt.files.contains("connection.pset") && restored_bt.opened=="connection.pset" &&
        shows(restored_bt.frames.front(),14,166,"Home PC",0x5cdbdc) && bluetooth.closes==1,
        "reopening remembers Bluetooth and leaves output paused");
    Bluetooth bt_mouse;Harness bluetooth_mouse;
    bluetooth_mouse.configure_api=[&](CalcApi& api){api.bluetooth_hid=&bt_mouse.api;api.capabilities|=CALC_CAPABILITY_BLUETOOTH_HID;};
    auto mouse_start=key(CALC_KEY_FUNCTION_2),mouse_start_up=mouse_start;mouse_start_up.type=CALC_INPUT_EVENT_KEY_UP;
    bluetooth_mouse.events={key(CALC_KEY_DOWN),mouse_start,mouse_start,mouse_start_up,right,{},{},right_up,alt,{},alt_up,{}};
    bluetooth_mouse.run();
    bool bt_moved=false,bt_right=false;
    for(const auto& p:bt_mouse.mouse){bt_moved|=p.x>0;bt_right|=p.buttons==2;}
    require(bt_moved && bt_right && bt_mouse.closes==1 && bt_mouse.reports.empty(),"F2 starts mouse directly without sending F2");
    auto media_toggle=toggle, media_up=toggle_up;
    media_toggle.codepoint=media_up.codepoint='[';
    auto f1=key(CALC_KEY_MENU), f1_up=f1;f1_up.type=CALC_INPUT_EVENT_KEY_UP;
    Harness tv;tv.configure_api=ble.configure_api;tv.files=ble.files;
    tv.events={key(CALC_KEY_CONFIRM),left_up,media_toggle,text('['),media_up,f1,f1,f1_up,down,up,right,right_up,{}};
    tv.run();
    require(bluetooth.media==std::vector<std::uint32_t>{0xcd,0},"TV receives one play/pause press and release");
    require(bluetooth.reports[bluetooth.reports.size()-4].keys[0]==4 &&
            bluetooth.reports[bluetooth.reports.size()-2].keys[0]==79,"typing and arrows retained in media mode");
    Harness reconnect;reconnect.configure_api=tv.configure_api;reconnect.files=tv.files;
    reconnect.events={key(CALC_KEY_CONFIRM),left_up,f1,f1_up,{}};reconnect.run();
    require(bluetooth.media.size()==4,"media mode restored on same bond");
    Harness other;other.configure_api=tv.configure_api;other.files=tv.files;
    other.events={key(CALC_KEY_RIGHT),key(CALC_KEY_CONFIRM),left_up,f1,f1_up,{}};other.run();
    require(bluetooth.media.size()==4 && bluetooth.reports[bluetooth.reports.size()-2].keys[0]==58,
            "another Bluetooth host defaults to keyboard");
    Harness wired;wired.configure_api=h.configure_api;
    wired.events={key(CALC_KEY_CONFIRM),left_up,media_toggle,media_up,key(CALC_KEY_HOME)};
    auto home_up=key(CALC_KEY_HOME);home_up.type=CALC_INPUT_EVENT_KEY_UP;
    wired.events.push_back(home_up);wired.run();
    require(service.media==std::vector<std::uint32_t>{0x223,0},"USB Home press and release");
    struct PairFixture {
        unsigned saved{},selected{},opens{};
        bool multiple{},disabled{};
        CalcBleClientApi api{sizeof(api),this,
            [](void* p,uint32_t start)->CalcResult{return start && static_cast<PairFixture*>(p)->disabled?CALC_ERROR_PERMISSION_DENIED:CALC_OK;},
            [](void* p,uint32_t saved,uint32_t i,CalcBluetoothPeer* peer)->CalcResult{
                if(static_cast<PairFixture*>(p)->disabled)return CALC_ERROR_PERMISSION_DENIED;
                if(saved && !static_cast<PairFixture*>(p)->saved)return CALC_ERROR_NOT_FOUND;
                if(i>(static_cast<PairFixture*>(p)->multiple?2U:1U))return CALC_ERROR_NOT_FOUND;
                *peer={};peer->token=100+i;const std::string_view name=i==2?"PicoKey-11223344":i?"PicoKey-00AABBCC":"Unrelated";
                std::copy(name.begin(),name.end(),peer->name);
                return CALC_OK;
            },
            [](void* p,uint32_t,uint32_t,uint32_t*)->CalcResult{++static_cast<PairFixture*>(p)->opens;return CALC_ERROR_IO;},
            [](void*,uint32_t,uint32_t*)->CalcResult{return CALC_ERROR_IO;},
            [](void*,uint32_t,const CalcBleClientRequest*)->CalcResult{return CALC_ERROR_IO;},
            [](void*,uint32_t,CalcBleClientEvent*)->CalcResult{return CALC_ERROR_IO;},
            [](void*,uint32_t)->CalcResult{return CALC_OK;},
            [](void* p,uint32_t token)->CalcResult{auto& f=*static_cast<PairFixture*>(p);f.selected=token;f.saved=1;return CALC_OK;},
            [](void* p,uint32_t* state)->CalcResult{
                *state=static_cast<PairFixture*>(p)->saved?CALC_BLE_PAIR_SAVED:CALC_BLE_PAIR_WAIT;return CALC_OK;
            },
            CALC_BLE_RECEIVER_BUTTON_PAIRING};
    } receiver;
    Harness pairing_ui;
    CalcCoreApi pairing_clock{};
    pairing_ui.configure_api=[&](CalcApi& api){
        api.ble_client=&receiver.api;api.capabilities|=CALC_CAPABILITY_BLE_CLIENT;
        pairing_clock=*api.core;
        pairing_clock.monotonic_microseconds=[](void* p)->uint64_t{return static_cast<Harness*>(p)->next*250000U;};
        api.core=&pairing_clock;
    };
    pairing_ui.events={key(CALC_KEY_DOWN),key(CALC_KEY_DOWN),
        key(CALC_KEY_MENU),{},{},{},{},{},{}};
    pairing_ui.run();
    require(receiver.selected==101 && receiver.saved && !receiver.opens,
        "F1 automatically pairs the sole receiver and leaves output paused");
    Harness restored_receiver;restored_receiver.configure_api=pairing_ui.configure_api;
    restored_receiver.files=pairing_ui.files;restored_receiver.events={{},{}};
    restored_receiver.run();
    if(argc>=3)preview(restored_receiver.frames.front(),argv[2]);
    require(shows(restored_receiver.frames.front(),14,166,"PicoKey-00AABBCC",0x5cdbdc) && !receiver.opens,
        "saved receiver transport restores without opening a link");
    Harness cancelled_route;cancelled_route.files=pairing_ui.files;
    cancelled_route.events={key(CALC_KEY_BACK)};
    cancelled_route.run();
    require(cancelled_route.files==pairing_ui.files,"cancelling the route menu preserves the saved choice");
    Harness switch_to_usb;switch_to_usb.files=pairing_ui.files;
    switch_to_usb.events={key(CALC_KEY_UP),key(CALC_KEY_UP),{}};
    switch_to_usb.run();
    Harness restored_usb;restored_usb.files=switch_to_usb.files;restored_usb.events={{}};
    restored_usb.run();
    require(restored_usb.files!=pairing_ui.files &&
        shows(restored_usb.frames.front(),14,244,"Keyboard service unavailable.",0xc9d4e4),
        "choosing cable replaces a previously saved wireless route");
    Harness corrupt;corrupt.files["connection.pset"]="invalid";corrupt.events={{}};
    corrupt.run();
    require(shows(corrupt.frames.front(),14,244,"Keyboard service unavailable.",0xc9d4e4) &&
        corrupt.files.at("connection.pset")=="invalid","invalid preference uses USB and is not rewritten on launch");
    receiver.saved=receiver.selected=0;receiver.multiple=true;
    Harness multiple;multiple.configure_api=pairing_ui.configure_api;multiple.events=pairing_ui.events;
    multiple.events.insert(multiple.events.end(),{key(CALC_KEY_DOWN),key(CALC_KEY_CONFIRM),{}});
    multiple.run();
    require(receiver.selected==102 && receiver.saved,"multiple receivers wait for an explicit choice");
    receiver.saved=receiver.selected=0;receiver.disabled=true;
    Harness disabled;disabled.configure_api=pairing_ui.configure_api;disabled.events=pairing_ui.events;
    disabled.events.insert(disabled.events.begin()+2,{CalcInputEvent{}});
    bool explained=false;
    disabled.observe_drawn_text=[&](std::string_view s){
        if(s.find("BLUETOOTH OFF")==s.npos)return;
        explained=true;
    };
    disabled.run();
    const auto status_top=223U*320U, status_bottom=238U*320U;
    require(explained && !receiver.selected && std::equal(disabled.frames[3].pixels.begin()+status_top,
        disabled.frames[3].pixels.begin()+status_bottom,disabled.frames.back().pixels.begin()+status_top),
        "disabled Bluetooth explained upon route selection and after F1");
    std::cout<<"Keyboard USB/Bluetooth GUI selection, pause/F10, duplicate filtering and partial redraw passed\n";
}
