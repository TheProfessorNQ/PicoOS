#include <calc/foreground_exit.hpp>

namespace calc::lifecycle {

bool ForegroundExit::consume(const std::uint32_t event_type, const std::uint32_t key) {
    if (key != CALC_KEY_FUNCTION_10) {
        return false;
    }
    if (event_type == CALC_INPUT_EVENT_KEY_DOWN) {
        requested_ = true;
    }
    return true;
}

CalcResult ForegroundExit::yield_result() const {
    return requested_ ? CALC_ERROR_EXIT_REQUESTED : CALC_OK;
}

}  // namespace calc::lifecycle
