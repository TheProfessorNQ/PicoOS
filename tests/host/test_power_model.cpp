#include <calc/power_model.hpp>

#include <cstdlib>
#include <iostream>

namespace {
void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}
}

int main() {
    calc::power::IdleBacklight model;
    model.configure(60U, 1'000U);
    require(model.poll(60'999U) == calc::power::Transition::none,
            "does not dim before deadline");
    require(model.poll(61'000U) == calc::power::Transition::dim &&
                model.state() == calc::power::BacklightState::dimmed,
            "dims at deadline");
    require(model.input(62'000U) == calc::power::Transition::wake &&
                model.state() == calc::power::BacklightState::active,
            "first input restores lighting without a consume/suppression policy");
    require(model.input(62'100U) == calc::power::Transition::none,
            "held/repeated activity does not request a second lighting write");
    require(model.input(62'200U) == calc::power::Transition::none,
            "release activity remains ordinary input");
    require(model.input(63'000U) == calc::power::Transition::none,
            "later input remains ordinary input");
    require(model.poll(122'999U) == calc::power::Transition::none &&
                model.poll(123'000U) == calc::power::Transition::dim,
            "delivered activity restarts deadline");
    require(model.input(123'100U) == calc::power::Transition::wake,
            "subsequent idle period wakes independently with no stale key latch");

    model.configure(0U, 200'000U);
    require(model.poll(UINT64_MAX) == calc::power::Transition::none,
            "zero timeout disables dimming in generic model");
    model.configure(15U, 500U);
    require(model.poll(100U) == calc::power::Transition::none,
            "backwards clock does not dim");
    std::cout << "power model tests passed\n";
    return 0;
}
