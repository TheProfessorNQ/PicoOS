#pragma once
#include <cstdint>

namespace calc::hal {
// Some controllers deliver the last RX byte before generating the requested
// STOP. Do not let the next transfer disable/reconfigure that active controller.
template<class Bus>
int read_with_stop(Bus& bus, std::uint32_t timeout_us, int timeout_result) {
    const auto deadline = bus.now_us() + timeout_us;
    bus.clear_stop();
    const int result = bus.read(timeout_us);
    while (!bus.stopped()) {
        if (bus.now_us() >= deadline) return timeout_result;
        bus.poll();
    }
    bus.clear_stop();
    return result;
}
}
