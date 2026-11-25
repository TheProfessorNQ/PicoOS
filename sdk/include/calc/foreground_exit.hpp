#ifndef CALC_FOREGROUND_EXIT_HPP
#define CALC_FOREGROUND_EXIT_HPP

#include <calc/api.h>

#include <cstdint>

namespace calc::lifecycle {

/*
 * Resident policy for the global foreground-app exit shortcut. F10 is consumed
 * by PicoOS while an app is active and is never delivered as an app key event.
 * The request is cooperative: service yield points keep returning
 * CALC_ERROR_EXIT_REQUESTED until the app returns through its normal cleanup
 * path.
 */
class ForegroundExit final {
public:
    [[nodiscard]] bool consume(std::uint32_t event_type, std::uint32_t key);
    [[nodiscard]] bool requested() const { return requested_; }
    [[nodiscard]] CalcResult yield_result() const;
    void reset() { requested_ = false; }

private:
    bool requested_{};
};

}  // namespace calc::lifecycle

#endif
