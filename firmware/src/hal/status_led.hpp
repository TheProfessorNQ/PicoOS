#pragma once
#include <pico/cyw43_arch.h>

namespace calc::hal {
// The heartbeat's desired state survives sleep, but the physical LED does not.
// Foreground-owned, like the launcher heartbeat and suspend transition.
class StatusLed {
public:
    explicit StatusLed(bool available, bool (*radio_powered)()=nullptr)
        : available_(available), radio_powered_(radio_powered) {}
    void toggle() { on_=!on_; apply(); }
    void suspend(bool value) { suspended_=value; apply(); }
private:
    void apply() const {
        if(available_ && (!radio_powered_ || radio_powered_()))
            cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN,on_ && !suspended_);
    }
    bool available_, on_{}, suspended_{};
    bool (*radio_powered_)();
};
}
