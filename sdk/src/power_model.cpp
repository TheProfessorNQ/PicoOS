#include <calc/power_model.hpp>

namespace calc::power {

void IdleBacklight::configure(const std::uint16_t timeout_seconds,
                              const std::uint64_t now_milliseconds) {
    timeout_seconds_ = timeout_seconds;
    last_activity_milliseconds_ = now_milliseconds;
    state_ = BacklightState::active;
}

Transition IdleBacklight::poll(const std::uint64_t now_milliseconds) {
    if (state_ != BacklightState::active || timeout_seconds_ == 0U ||
        now_milliseconds < last_activity_milliseconds_)
        return Transition::none;
    const std::uint64_t timeout_milliseconds =
        static_cast<std::uint64_t>(timeout_seconds_) * 1'000U;
    if (now_milliseconds - last_activity_milliseconds_ < timeout_milliseconds)
        return Transition::none;
    state_ = BacklightState::dimmed;
    return Transition::dim;
}

Transition IdleBacklight::input(const std::uint64_t now_milliseconds) {
    last_activity_milliseconds_ = now_milliseconds;
    if (state_ == BacklightState::dimmed) {
        state_ = BacklightState::active;
        return Transition::wake;
    }
    return Transition::none;
}

}  // namespace calc::power
