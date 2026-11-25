#include "app/wired_diagnostics.hpp"

#include <cstdlib>
#include <iostream>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

calc::app::WiredDiagnosticInput configured_input() {
    calc::app::WiredDiagnosticInput input{};
    input.activation_enabled = true;
    input.storage_ready = true;
    input.settings.status = calc::app::WiredSettingsLoadStatus::ready;
    input.backend_result = CALC_OK;
    input.backend_available = true;
    input.link_known = true;
    input.link_up = true;
    return input;
}

}  // namespace

int main() {
    using calc::app::WiredDiagnosticState;
    auto input = configured_input();
    input.activation_enabled = false;
    require(calc::app::evaluate_wired_diagnostics(input) ==
                WiredDiagnosticState::activation_locked,
            "disabled hardware gate always reports locked");

    input = configured_input();
    input.storage_ready = false;
    require(calc::app::evaluate_wired_diagnostics(input) ==
                WiredDiagnosticState::storage_unavailable,
            "missing SD is distinguished from configuration errors");

    input = configured_input();
    input.settings.status = calc::app::WiredSettingsLoadStatus::missing;
    require(calc::app::evaluate_wired_diagnostics(input) ==
                WiredDiagnosticState::settings_missing,
            "missing wired.cfg has a distinct diagnostic");

    input.settings.status = calc::app::WiredSettingsLoadStatus::invalid;
    require(calc::app::evaluate_wired_diagnostics(input) ==
                WiredDiagnosticState::settings_invalid,
            "invalid wired.cfg is reported before probing hardware");

    input = configured_input();
    input.backend_result = CALC_ERROR_NOT_FOUND;
    input.backend_available = false;
    require(calc::app::evaluate_wired_diagnostics(input) ==
                WiredDiagnosticState::backend_failed,
            "failed module probe is reported");

    input = configured_input();
    input.link_up = false;
    require(calc::app::evaluate_wired_diagnostics(input) ==
                WiredDiagnosticState::link_down,
            "valid module with no link reports cable disconnected");

    input = configured_input();
    const auto ready = calc::app::evaluate_wired_diagnostics(input);
    require(ready == WiredDiagnosticState::ready &&
                calc::app::wired_diagnostic_state_ready(ready) &&
                !calc::app::wired_diagnostic_state_ready(
                    WiredDiagnosticState::activation_locked),
            "only configured, initialized, linked hardware is ready");
    input.backend_available=false;input.acquiring_address=true;
    require(calc::app::evaluate_wired_diagnostics(input)==WiredDiagnosticState::acquiring_address,
        "DHCP acquisition is not a failed module");

    std::cout << "Wired diagnostic model tests passed\n";
    return 0;
}
