#pragma once
#include <cstdint>
#include "hal/dormant.hpp"
namespace calc::hal {
// SRAM-retaining, bounded hardware sleep. The optional clock anchor selects
// the battery-only DORMANT path when no waveform is running.
// Returns false when USB, DMA, or multicore ownership prevents a safe interval.
struct StandbySleepStats {
    unsigned slept{}, usb{}, dma{}, scheduler{}, rendezvous{};
    std::uint64_t microseconds{}, dormant_microseconds{};
    unsigned dormant_slices{};
};
bool standby_sleep_slice(std::uint32_t milliseconds, StandbySleepStats& stats, DormantClock* clock=nullptr);
bool detach_idle_usb();
void reconnect_standby_usb();
}
