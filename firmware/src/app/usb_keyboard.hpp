#pragma once
#include <calc/api.h>
namespace calc::app {
void usb_keyboard_initialize();
const CalcKeyboardOutputApi* usb_keyboard_api();
void usb_keyboard_reclaim();
void usb_keyboard_suspend();
}
