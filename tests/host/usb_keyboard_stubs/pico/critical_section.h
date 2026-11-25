#pragma once
#include <cassert>
extern unsigned usb_critical_depth;
struct critical_section_t {};
inline void critical_section_init(critical_section_t*) {}
inline void critical_section_enter_blocking(critical_section_t*) { assert(!usb_critical_depth);++usb_critical_depth; }
inline void critical_section_exit(critical_section_t*) { assert(usb_critical_depth);--usb_critical_depth; }
