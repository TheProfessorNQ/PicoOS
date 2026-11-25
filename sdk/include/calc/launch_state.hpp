#ifndef CALC_LAUNCH_STATE_HPP
#define CALC_LAUNCH_STATE_HPP

#include <calc/api.h>

#include <cstdint>

namespace calc::lifecycle {

enum class Phase : std::uint8_t {
    idle,
    validating,
    installing,
    initializing,
    ready,
    running,
    restoring,
    finished,
    failed,
};

enum class Failure : std::uint8_t {
    none,
    validation,
    installation,
    memory,
    launch,
    restoration,
};

class LaunchState final {
public:
    [[nodiscard]] Phase phase() const { return phase_; }
    [[nodiscard]] Failure failure() const { return failure_; }
    [[nodiscard]] CalcResult application_result() const { return application_result_; }

    [[nodiscard]] bool begin();
    [[nodiscard]] bool validated(bool reusable_cache);
    [[nodiscard]] bool installed();
    [[nodiscard]] bool initialized();
    [[nodiscard]] bool started();
    [[nodiscard]] bool returned(CalcResult result);
    [[nodiscard]] bool restored();
    [[nodiscard]] bool fail(Failure failure);
    [[nodiscard]] bool reset();

private:
    Phase phase_{Phase::idle};
    Failure failure_{Failure::none};
    CalcResult application_result_{CALC_OK};
};

}  // namespace calc::lifecycle

#endif
