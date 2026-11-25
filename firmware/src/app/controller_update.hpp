#pragma once
#include "hal/display.hpp"
namespace calc::hal { class Storage; }
namespace calc::app {
// Boot-only, before any filesystem clients, keyboard/radio worker or app.
// early_hold runs before USB/RTOS initialization; never sends flash commands.
void controller_update_early_hold();
void controller_update_boot(hal::Display& display, hal::Storage& storage);
}
