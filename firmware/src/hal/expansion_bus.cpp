#include "hal/expansion_bus.hpp"
#include "hal/picocalc_board.hpp"
#include <hardware/gpio.h>
#include <pico/critical_section.h>

namespace calc::hal {
namespace {
struct ResidentBus {
    critical_section_t section{};
    expansion::Coordinator coordinator;
    ResidentBus() : coordinator({this, enter, leave}) { critical_section_init(&section); }
    static void enter(void* context) {
        critical_section_enter_blocking(&static_cast<ResidentBus*>(context)->section);
    }
    static void leave(void* context) {
        critical_section_exit(&static_cast<ResidentBus*>(context)->section);
    }
};
ResidentBus& resident_bus() { static ResidentBus bus; return bus; }
}

void initialize_expansion_safety() {
    // Preload high before enabling output: no active-low select glitch.
    gpio_init(board::mainboard_psram_cs_pin);
    gpio_put(board::mainboard_psram_cs_pin, true);
    gpio_set_dir(board::mainboard_psram_cs_pin, GPIO_OUT);
    // Do not clock/probe or touch the unknown external connector here.
    static_cast<void>(resident_bus());
}

expansion::Coordinator& expansion_bus() { return resident_bus().coordinator; }
} // namespace calc::hal
