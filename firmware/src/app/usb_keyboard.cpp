#include "app/usb_keyboard.hpp"
#include <calc/keyboard_output.hpp>
#include <cstring>
#include <pico/critical_section.h>
#include <pico/time.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#include <tusb.h>
#pragma GCC diagnostic pop

namespace {
critical_section_t lock;
bool initialized{};
bool host_suspended{}, wake_allowed{}, wake_pending{}, wake_sent{};
std::uint32_t suspended_at{};
calc::hid::KeyboardOutput keyboard;
struct Guard { Guard(){critical_section_enter_blocking(&lock);} ~Guard(){critical_section_exit(&lock);} };
// Foreground and SDK USB task/IRQs are on core 0. Guard masks local interrupts
// (including scheduling) while this bounded SDK operation checks flags and sets
// the RP2350 resume bit. It does not pump TinyUSB, queue transfers or block.
// SOF stops during USB suspend, so wake must not depend on the SOF callback.
void request_wake(bool request=false){
    wake_pending|=request;
    if(host_suspended && wake_allowed && wake_pending && !wake_sent &&
       static_cast<std::uint32_t>(time_us_32()-suspended_at)>=5'000U)
        wake_sent=tud_remote_wakeup();
}
CalcResult status(void*,CalcKeyboardOutputStatus* out){
    if(!out || out->struct_size<sizeof(*out))return CALC_ERROR_INVALID_ARGUMENT;
    Guard guard;request_wake();*out=keyboard.status();return CALC_OK;
}
CalcResult open(void*,CalcKeyboardOutputHandle* h){
    if(!h)return CALC_ERROR_INVALID_ARGUMENT;
    Guard guard;
    if(host_suspended){
        *h=0;
        if(!wake_allowed)return CALC_ERROR_PERMISSION_DENIED;
        request_wake(true);return CALC_ERROR_WOULD_BLOCK;
    }
    return keyboard.open(*h);
}
CalcResult send(void*,CalcKeyboardOutputHandle h,const CalcKeyboardReport* r){
    if(!r)return CALC_ERROR_INVALID_ARGUMENT;
    Guard guard;
    if(host_suspended && !wake_allowed)return CALC_ERROR_PERMISSION_DENIED;
    const auto result=keyboard.send(h,*r);
    if(result==CALC_OK && host_suspended)request_wake(true);
    return result;
}
CalcResult close(void*,CalcKeyboardOutputHandle h){Guard guard;wake_pending=false;return keyboard.close(h);}
CalcResult pointer(void*,CalcKeyboardOutputHandle h,std::uint32_t buttons,std::int32_t x,std::int32_t y,std::int32_t wheel){
    Guard guard;
    if(host_suspended && !wake_allowed)return CALC_ERROR_PERMISSION_DENIED;
    const auto result=keyboard.pointer(h,buttons,x,y,wheel);
    if(result==CALC_OK && host_suspended)request_wake(true);
    return result;
}
CalcResult consumer(void*,CalcKeyboardOutputHandle h,std::uint32_t usage){
    Guard guard;
    if(host_suspended && !wake_allowed)return CALC_ERROR_PERMISSION_DENIED;
    const auto result=keyboard.consumer(h,usage);
    if(result==CALC_OK && host_suspended)request_wake(true);
    return result;
}
const CalcKeyboardOutputApi api{sizeof(api),nullptr,status,open,send,close,pointer,consumer};
const std::uint8_t descriptor[]{TUD_HID_REPORT_DESC_KEYBOARD()};
const std::uint8_t pointer_descriptor[]{TUD_HID_REPORT_DESC_MOUSE(HID_REPORT_ID(1)), TUD_HID_REPORT_DESC_CONSUMER(HID_REPORT_ID(2))};
void connection(bool up){if(initialized){Guard guard;
    // SET_CONFIGURATION after a bus reset can arrive without an unmount callback.
    // Every new enumeration revokes the old owner and queued input.
    keyboard.connection(false);keyboard.connection(up);
    host_suspended=wake_allowed=wake_pending=wake_sent=false;
}}
}
namespace calc::app {
void usb_keyboard_initialize(){if(!initialized){critical_section_init(&lock);initialized=true;}}
const CalcKeyboardOutputApi* usb_keyboard_api(){return initialized?&api:nullptr;}
void usb_keyboard_reclaim(){if(initialized){Guard guard;wake_pending=false;keyboard.reclaim();}}
void usb_keyboard_suspend(){if(initialized){Guard guard;wake_pending=false;keyboard.suspend();}}
}
// Report transfers occur only in TinyUSB task/callback context. The foreground
// copies into a protected queue and may request the bounded remote-wake signal.
extern "C" {
const std::uint8_t* tud_hid_descriptor_report_cb(std::uint8_t instance){return instance==0?descriptor:instance==1?pointer_descriptor:nullptr;}
std::uint16_t tud_hid_get_report_cb(std::uint8_t instance,std::uint8_t id,hid_report_type_t type,std::uint8_t* data,std::uint16_t size){
    if(!initialized || !data)return 0;
    Guard guard;
    if(instance==1){
        if(id==2 && type==HID_REPORT_TYPE_INPUT && size>=2){const auto usage=keyboard.current_consumer();data[0]=static_cast<uint8_t>(usage);data[1]=static_cast<uint8_t>(usage>>8);return 2;}
        if(id!=1 || type!=HID_REPORT_TYPE_INPUT || size<sizeof(calc::hid::PointerReport))return 0;
        const auto report=keyboard.current_pointer();std::memcpy(data,&report,sizeof(report));return sizeof(report);
    }
    if(instance!=0)return 0;
    if(type==HID_REPORT_TYPE_INPUT && size>=sizeof(CalcKeyboardReport)){
        const auto report=keyboard.current();std::memcpy(data,&report,sizeof(report));return sizeof(report);
    }
    if(type==HID_REPORT_TYPE_OUTPUT && size){data[0]=static_cast<std::uint8_t>(keyboard.status().host_leds);return 1;}
    return 0;
}
void tud_hid_set_report_cb(std::uint8_t instance,std::uint8_t,hid_report_type_t type,const std::uint8_t* data,std::uint16_t size){
    if(initialized && instance==0 && type==HID_REPORT_TYPE_OUTPUT && size){Guard guard;keyboard.leds(data[0]);}
}
void tud_mount_cb(){connection(true);tud_sof_cb_enable(true);}
void tud_umount_cb(){connection(false);}
void tud_suspend_cb(bool remote_wakeup){if(initialized){Guard guard;
    host_suspended=true;wake_allowed=remote_wakeup;wake_pending=wake_sent=false;
    suspended_at=time_us_32();
}}
void tud_resume_cb(){if(initialized){Guard guard;
    host_suspended=wake_allowed=wake_pending=wake_sent=false;
}}
void tud_sof_cb(std::uint32_t){
    if(!initialized)return;
    Guard guard;calc::hid::OutputReport report{};
    if(!keyboard.front(report) || !tud_hid_n_ready(report.interface))return;
    const void* data=report.report_id==2?static_cast<const void*>(&report.consumer):report.interface?static_cast<const void*>(&report.pointer):static_cast<const void*>(&report.keyboard);
    const auto size=report.report_id==2?sizeof(report.consumer):report.interface?sizeof(report.pointer):sizeof(report.keyboard);
    if(tud_hid_n_report(report.interface,report.report_id,data,static_cast<std::uint16_t>(size)))keyboard.submitted();
}
void tud_hid_report_complete_cb(std::uint8_t instance,const std::uint8_t*,std::uint16_t){
    if(initialized){Guard guard;keyboard.completed(instance);}
}
void tud_hid_report_failed_cb(std::uint8_t,hid_report_type_t,const std::uint8_t*,std::uint16_t){
    // Drop/revoke rather than replaying an uncertain key press. A healthy link
    // may subsequently send all-up, but the user must explicitly enable again.
    const bool mounted=tud_mounted(), suspended=tud_suspended();
    const bool allowed=wake_allowed;
    connection(mounted);
    if(mounted && suspended)tud_suspend_cb(allowed);
}
}
