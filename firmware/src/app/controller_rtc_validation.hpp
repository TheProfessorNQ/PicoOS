#pragma once
#include "app/network_maintenance.hpp"
#include <hardware/watchdog.h>
#include <cstdio>

namespace calc::app {
// Hardware observation only: never enables the controller's services.
// No seed means read/tick verification;
// an explicit host UTC seed exercises the normal wall-clock synchronization.
inline const char* validate_controller_rtc(hal::Keyboard& keyboard, WallClock& clock,
        NetworkMaintenance& maintenance, bool background, std::uint32_t seed,
        std::int32_t offset) {
    const auto start = time_us_64();
    picoos::stm32::HardwareRtcSnapshot first{};
    bool observed{}, seeded = seed == 0;
    std::uint32_t last = UINT32_MAX;
    while (time_us_64() - start < 12'000'000U) {
        watchdog_update();
        if (!background) maintenance.poll();
        picoos::stm32::HardwareRtcSnapshot value{};
        if (keyboard.read_rtc(value)) {
            if (!observed) {
                std::printf("controller_rtc initial seconds=%lu valid=%u pending=%u oscillator=%u host_seed=%lu\n",
                    static_cast<unsigned long>(value.seconds),value.valid,value.pending,value.oscillator,
                    static_cast<unsigned long>(seed));
                observed = true;
            }
            if (value.oscillator == 2) return "RTC OSCILLATOR FAULT";
            if (value.oscillator == 1 && !value.pending) {
                if (!seeded) {
                    const auto adjusted = seed + static_cast<std::uint32_t>((time_us_64()-start)/1'000'000U);
                    if (clock.set_manual(adjusted,0,offset) != CALC_OK) return "RTC CLOCK SET FAILED";
                    seeded = true;
                } else if (value.valid) {
                    // Wait for the normal maintenance path's asynchronous write.
                    const auto expected = seed + static_cast<std::uint32_t>((time_us_64()-start)/1'000'000U);
                    const auto delta = static_cast<std::int64_t>(value.seconds)-expected;
                    if (!seed || (delta >= -2 && delta <= 2)) {
                        if (!first.valid) first = value;
                        if (last != value.seconds) {
                            std::printf("controller_rtc sample seconds=%lu valid=1 pending=0 oscillator=1 elapsed_ms=%lu\n",
                                static_cast<unsigned long>(value.seconds),
                                static_cast<unsigned long>((time_us_64()-start)/1000U));
                            last = value.seconds;
                        }
                        if (value.seconds >= first.seconds && value.seconds-first.seconds >= 2) {
                            CalcWallClock os{sizeof(CalcWallClock),0,0,0,0};
                            const auto* api=clock.api();
                            if (api->wall_clock(api->context,&os)==CALC_OK &&
                                os.unix_seconds>=static_cast<std::int64_t>(value.seconds)-2 &&
                                os.unix_seconds<=static_cast<std::int64_t>(value.seconds)+2) {
                                std::printf("controller_rtc os_seconds=%lld power_ready=%s admission_sent=no\n",
                                    static_cast<long long>(os.unix_seconds),keyboard.soft_off_available() ? "yes" : "no");
                                return "TEST PASSED";
                            }
                        }
                    }
                }
            }
        }
        sleep_ms(100);
    }
    return "RTC READBACK OR TICK FAILED";
}
}
