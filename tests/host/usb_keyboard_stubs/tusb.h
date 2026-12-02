#pragma once
#include <cstdint>

// Only the transport boundary is faked. The resident USB adapter and report
// owner are compiled unchanged. Descriptor bytes are tested by real enumeration.
#define TUD_HID_REPORT_DESC_KEYBOARD() 0
#define TUD_HID_REPORT_DESC_MOUSE(...) 1
#define TUD_HID_REPORT_DESC_CONSUMER(...) 2
enum hid_report_type_t { HID_REPORT_TYPE_INVALID, HID_REPORT_TYPE_INPUT,
                         HID_REPORT_TYPE_OUTPUT, HID_REPORT_TYPE_FEATURE };
bool tud_hid_n_ready(std::uint8_t instance);
bool tud_hid_n_report(std::uint8_t instance,std::uint8_t id, const void* report, std::uint16_t size);
bool tud_mounted();
bool tud_suspended();
bool tud_remote_wakeup();
void tud_sof_cb_enable(bool enabled);
extern "C" {
void tud_mount_cb();
void tud_umount_cb();
void tud_suspend_cb(bool);
void tud_resume_cb();
void tud_sof_cb(std::uint32_t);
void tud_hid_report_complete_cb(std::uint8_t, const std::uint8_t*, std::uint16_t);
void tud_hid_report_failed_cb(std::uint8_t, hid_report_type_t, const std::uint8_t*, std::uint16_t);
std::uint16_t tud_hid_get_report_cb(std::uint8_t, std::uint8_t, hid_report_type_t, std::uint8_t*, std::uint16_t);
void tud_hid_set_report_cb(std::uint8_t, std::uint8_t, hid_report_type_t, const std::uint8_t*, std::uint16_t);
}
