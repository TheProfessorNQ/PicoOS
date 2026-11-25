#include "hal/expansion_bus.hpp"
#include <hardware/gpio.h>
#include <cstdlib>
#include <iostream>

int main() {
    calc::hal::initialize_expansion_safety();
    const auto& events = expansion_stub::events;
    if (expansion_stub::count != 3U || events[0].operation != 0U ||
        events[1].operation != 1U || !events[1].value ||
        events[2].operation != 2U || !events[2].value) return EXIT_FAILURE;
    for (unsigned i = 0; i < expansion_stub::count; ++i)
        if (events[i].pin != 20U) return EXIT_FAILURE;
    calc::expansion::Lease lease{};
    if (calc::hal::expansion_bus().acquire(calc::expansion::Client::memory, lease) !=
        CALC_ERROR_PROFILE_RESTRICTION) return EXIT_FAILURE;
    if (calc::hal::expansion_bus().acquire(calc::expansion::Client::generic_spi, lease) !=
        CALC_ERROR_PROFILE_RESTRICTION) return EXIT_FAILURE;
    if (expansion_stub::count != 3U) return EXIT_FAILURE;
    std::cout << "Actual boot adapter preloads GP20 high, leaves connector untouched and denies unknown profiles\n";
}
