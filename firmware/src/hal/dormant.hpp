#pragma once
#include <cstdint>

namespace calc::hal {
// Called exclusively inside the two-core standby rendezvous. Both monotonic
// timers must advance even though their crystal clock stops in DORMANT.
struct DormantClock {
    std::uint64_t aon_ms{}, timer_us{};
    bool anchored{}, restore_xosc{};
};
// Both free-running RP timers have 64-bit time and 32-bit equality alarms.
// Advance an unlocked timer with both cores parked. An expired alarm must be
// delivered through its normal hardware IRQ, including across low-word wrap.
template <typename Timer>
void advance_dormant_timer(Timer& timer, std::uint64_t before, std::uint32_t skipped) {
    const auto after = before + skipped;
    const auto armed = timer.armed;
    timer.timelw = static_cast<std::uint32_t>(after);
    timer.timehw = static_cast<std::uint32_t>(after >> 32);
    for (unsigned i = 0; i < 4; ++i) {
        if ((armed & timer.armed & (1U << i)) &&
            timer.alarm[i] - static_cast<std::uint32_t>(before) <= skipped) {
            timer.alarm[i] = timer.timerawl + 20;
        }
    }
}
bool dormant_slice(DormantClock& clock, std::uint32_t milliseconds);
void end_dormant_clock(DormantClock& clock);
}
