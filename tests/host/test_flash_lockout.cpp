#include "hal/flash_lockout_state.hpp"

#include <atomic>
#include <cstdlib>
#include <iostream>
#include <thread>

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}
}

int main() {
    calc::hal::FlashLockoutState state;
    require(state.done() && !state.ready(), "initially idle");
    require(state.request() && !state.request(), "one outstanding request only");
    state.release();
    require(!state.park() && !state.request() && !state.done(),
            "cancel before worker starts cannot be resurrected or reused");
    state.finish();
    require(state.request() && state.park() && state.ready(), "reuse after cancellation ack");
    require(!state.request(), "parked worker cannot be reused");
    state.release();
    require(!state.ready() && !state.request(), "release needs worker acknowledgement");
    state.finish();

    // Exercise cancellation racing with the worker's READY publication, and
    // immediate reuse after DONE, across far more writes than an app install.
    constexpr unsigned cycles = 20'000;
    std::atomic<unsigned> notified{0};
    std::thread worker([&] {
        for (unsigned i = 1; i <= cycles; ++i) {
            while (notified.load(std::memory_order_acquire) < i) std::this_thread::yield();
            if (state.park()) {
                while (state.ready()) std::this_thread::yield();
            }
            state.finish();
        }
    });
    for (unsigned i = 1; i <= cycles; ++i) {
        require(state.request(), "acknowledged worker is reusable");
        notified.store(i, std::memory_order_release);
        if ((i % 2U) == 0U) {
            while (!state.ready()) std::this_thread::yield();
            require(!state.request(), "flash mutation retains exclusive ownership");
        }
        state.release();
        while (!state.done()) std::this_thread::yield();
    }
    worker.join();
    std::cout << "flash lockout cancellation and 20000 reuse cycles passed\n";
}
