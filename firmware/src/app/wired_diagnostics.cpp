#include "app/wired_diagnostics.hpp"

namespace calc::app {

WiredDiagnosticState evaluate_wired_diagnostics(
    const WiredDiagnosticInput& input) {
    if (!input.activation_enabled) return WiredDiagnosticState::activation_locked;
    if (!input.storage_ready) return WiredDiagnosticState::storage_unavailable;
    switch (input.settings.status) {
        case WiredSettingsLoadStatus::missing:
            return WiredDiagnosticState::settings_missing;
        case WiredSettingsLoadStatus::too_large:
        case WiredSettingsLoadStatus::read_error:
        case WiredSettingsLoadStatus::invalid:
            return WiredDiagnosticState::settings_invalid;
        case WiredSettingsLoadStatus::ready:
            break;
    }
    if (input.backend_result != CALC_OK || (!input.backend_available && !input.acquiring_address))
        return WiredDiagnosticState::backend_failed;
    if (!input.link_known || !input.link_up) return WiredDiagnosticState::link_down;
    if(input.acquiring_address)return WiredDiagnosticState::acquiring_address;
    return WiredDiagnosticState::ready;
}

const char* wired_diagnostic_state_text(const WiredDiagnosticState state) {
    switch (state) {
        case WiredDiagnosticState::activation_locked: return "LOCKED - HW TEST";
        case WiredDiagnosticState::storage_unavailable: return "SD UNAVAILABLE";
        case WiredDiagnosticState::settings_missing: return "SETTINGS MISSING";
        case WiredDiagnosticState::settings_invalid: return "SETTINGS INVALID";
        case WiredDiagnosticState::backend_failed: return "MODULE FAILED";
        case WiredDiagnosticState::link_down: return "CABLE DISCONNECTED";
        case WiredDiagnosticState::acquiring_address: return "WAITING FOR DHCP";
        case WiredDiagnosticState::ready: return "WIRED READY";
    }
    return "UNKNOWN";
}

bool wired_diagnostic_state_ready(const WiredDiagnosticState state) {
    return state == WiredDiagnosticState::ready;
}

}  // namespace calc::app
