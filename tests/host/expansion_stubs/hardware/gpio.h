#pragma once
#include <array>
#include <cstdint>
inline constexpr bool GPIO_OUT = true;
inline constexpr bool GPIO_IN = false;
inline constexpr unsigned GPIO_FUNC_SIO = 0U;
inline constexpr unsigned GPIO_FUNC_I2C = 3U;
namespace expansion_stub {
struct Event { unsigned operation; unsigned pin; bool value; };
inline std::array<Event, 512> events{};
inline unsigned count{};
inline void (*gpio_written)(unsigned,bool){};
}
inline void gpio_init(unsigned pin) {
    expansion_stub::events[expansion_stub::count++] = {0U, pin, false};
}
inline void gpio_put(unsigned pin, bool value) {
    expansion_stub::events[expansion_stub::count++] = {1U, pin, value};
    if(expansion_stub::gpio_written) expansion_stub::gpio_written(pin,value);
}
inline void gpio_set_dir(unsigned pin, bool value) {
    expansion_stub::events[expansion_stub::count++] = {2U, pin, value};
}
inline void gpio_set_function(unsigned pin, unsigned) {
    expansion_stub::events[expansion_stub::count++] = {3U, pin, false};
}
inline void gpio_disable_pulls(unsigned pin) {
    expansion_stub::events[expansion_stub::count++] = {4U, pin, false};
}
inline void gpio_pull_up(unsigned pin) {
    expansion_stub::events[expansion_stub::count++] = {5U, pin, true};
}
inline void gpio_pull_down(unsigned pin) {
    expansion_stub::events[expansion_stub::count++] = {6U,pin,false};
}
inline void gpio_set_input_enabled(unsigned pin,bool enabled) {
    expansion_stub::events[expansion_stub::count++] = {7U,pin,enabled};
}
inline constexpr unsigned GPIO_DRIVE_STRENGTH_2MA=0;
inline void gpio_set_drive_strength(unsigned pin,unsigned) {
    expansion_stub::events[expansion_stub::count++] = {8U,pin,false};
}
inline bool gpio_get(unsigned) { return true; }
