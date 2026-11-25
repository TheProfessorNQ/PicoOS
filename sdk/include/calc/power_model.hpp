#ifndef CALC_POWER_MODEL_HPP
#define CALC_POWER_MODEL_HPP

#include <cstdint>

namespace calc::power {

enum class BacklightState : std::uint8_t { active, dimmed };
enum class Transition : std::uint8_t { none, dim, wake };

class IdleBacklight final {
public:
    void configure(std::uint16_t timeout_seconds, std::uint64_t now_milliseconds);
    [[nodiscard]] Transition poll(std::uint64_t now_milliseconds);
    // Lighting only: every input event must still reach its normal recipient.
    [[nodiscard]] Transition input(std::uint64_t now_milliseconds);

    [[nodiscard]] BacklightState state() const { return state_; }
    [[nodiscard]] std::uint16_t timeout_seconds() const { return timeout_seconds_; }

private:
    std::uint64_t last_activity_milliseconds_{};
    std::uint16_t timeout_seconds_{};
    BacklightState state_{BacklightState::active};
};

}  // namespace calc::power

#endif
