#include "hal/i2c_read_completion.hpp"
#include <cstdlib>
#include <iostream>

namespace {
void require(bool value, const char* message) {
    if (!value) { std::cerr << message << '\n'; std::exit(1); }
}
struct Bus {
    std::uint64_t now{}, stop_at{35};
    unsigned clears{}, polls{};
    int result{32};
    bool stop{true}, pending{}, missing{};
    std::uint64_t now_us() { return now; }
    void clear_stop() { stop = false; ++clears; }
    int read(std::uint32_t) {
        require(!stop, "previous STOP must be cleared before this read");
        now += 30; pending = true; return result;
    }
    bool stopped() { return stop; }
    void poll() {
        ++now; ++polls;
        if (!missing && now >= stop_at) { stop = true; pending = false; }
    }
};
}
int main() {
    Bus b;
    require(calc::hal::read_with_stop(b, 100, -2) == 32, "valid read");
    require(!b.pending && b.now == 35 && b.polls == 5 && b.clears == 2,
            "returning the last byte must not expose an unfinished bus");
    b.stop_at = 70;
    require(calc::hal::read_with_stop(b, 100, -2) == 32 && !b.pending,
            "back-to-back transfers each finish their own STOP");
    Bus stuck; stuck.missing = true;
    require(calc::hal::read_with_stop(stuck, 40, -2) == -2 && stuck.now == 40,
            "STOP wait shares the read deadline, without an unbounded wait");
    Bus failed; failed.result = -1;
    require(calc::hal::read_with_stop(failed, 100, -2) == -1 && !failed.pending,
            "failed read preserves its error while draining its STOP");
    std::cout << "I2C read completion passed\n";
}
