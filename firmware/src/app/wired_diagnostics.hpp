#ifndef CALC_FIRMWARE_APP_WIRED_DIAGNOSTICS_HPP
#define CALC_FIRMWARE_APP_WIRED_DIAGNOSTICS_HPP

#include "app/wired_settings.hpp"

#include <calc/api.h>

#include <cstdint>

namespace calc::app {

enum class WiredDiagnosticState : std::uint8_t {
    activation_locked,
    storage_unavailable,
    settings_missing,
    settings_invalid,
    backend_failed,
    link_down,
    acquiring_address,
    ready,
};

struct WiredDiagnosticInput {
    bool activation_enabled{};
    bool storage_ready{};
    WiredSettingsLoadResult settings{};
    CalcResult backend_result{CALC_ERROR_UNSUPPORTED};
    bool backend_available{};
    bool link_known{};
    bool link_up{};
    bool acquiring_address{};
};

[[nodiscard]] WiredDiagnosticState evaluate_wired_diagnostics(
    const WiredDiagnosticInput& input);
[[nodiscard]] const char* wired_diagnostic_state_text(WiredDiagnosticState state);
[[nodiscard]] bool wired_diagnostic_state_ready(WiredDiagnosticState state);

}  // namespace calc::app

#endif
