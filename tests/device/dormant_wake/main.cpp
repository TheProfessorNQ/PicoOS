#include "hal/dormant.hpp"
#include <hardware/powman.h>
#include <hardware/sync.h>
#include <pico/stdlib.h>
#include <cstdio>

// RAM-only, with the second core parked by boot ROM. Start USB reporting
// after the clock test so the transport cannot mask a broken timer wake.
int main() {
    if (!powman_timer_is_running()) {
        powman_timer_set_1khz_tick_source_xosc();
        powman_timer_start();
    }
    const auto initial_source = powman_hw->timer &
        (POWMAN_TIMER_USING_XOSC_BITS | POWMAN_TIMER_USING_LPOSC_BITS);
    calc::hal::DormantClock clock{};
    unsigned woke = 0;
    auto const before = time_us_64();
    for (unsigned i = 0; i < 3; ++i) {
        const auto irq_state = save_and_disable_interrupts();
        const bool slept = calc::hal::dormant_slice(clock, 100);
        restore_interrupts(irq_state);
        if (!slept) break;
        ++woke;
    }
    calc::hal::end_dormant_clock(clock);
    const auto elapsed = time_us_64() - before;
    const bool restored = (powman_hw->timer &
        (POWMAN_TIMER_USING_XOSC_BITS | POWMAN_TIMER_USING_LPOSC_BITS)) == initial_source;
    stdio_init_all();
    for (;;) {
        std::printf("dormant-wake %s slices=%u elapsed_us=%llu restored=%u\n",
                    woke == 3 && elapsed >= 290000 && elapsed < 900000 && restored ? "PASS" : "FAIL",
                    woke, static_cast<unsigned long long>(elapsed), restored ? 1U : 0U);
        sleep_ms(500);
    }
}
