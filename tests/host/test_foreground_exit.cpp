#include <calc/foreground_exit.hpp>

#include <cstdlib>
#include <iostream>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

int main() {
    calc::lifecycle::ForegroundExit exit;
    require(!exit.requested() && exit.yield_result() == CALC_OK,
            "new foreground launch has no exit request");
    require(!exit.consume(CALC_INPUT_EVENT_KEY_DOWN, CALC_KEY_FUNCTION_9),
            "ordinary function keys remain application input");
    require(!exit.requested(), "ordinary key does not request exit");
    require(exit.consume(CALC_INPUT_EVENT_KEY_UP, CALC_KEY_FUNCTION_10),
            "F10 release is reserved and consumed");
    require(!exit.requested(), "release alone does not request exit");
    require(exit.consume(CALC_INPUT_EVENT_KEY_DOWN, CALC_KEY_FUNCTION_10),
            "F10 press is reserved and consumed");
    require(exit.requested() && exit.yield_result() == CALC_ERROR_EXIT_REQUESTED,
            "F10 press latches the cooperative exit request");
    require(exit.yield_result() == CALC_ERROR_EXIT_REQUESTED,
            "exit request remains latched across yield points");
    require(exit.consume(CALC_INPUT_EVENT_KEY_UP, CALC_KEY_FUNCTION_10),
            "F10 release remains hidden after the request");
    exit.reset();
    require(!exit.requested() && exit.yield_result() == CALC_OK,
            "application cleanup resets the shortcut state");

    std::cout << "foreground exit policy tests passed\n";
    return 0;
}
