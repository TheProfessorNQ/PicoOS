#pragma once
#include "app/wifi_print_backend.hpp"
namespace calc::app {
// Restricted diagnostic: preserve rendering/staging, route only its socket
// to the explicitly configured private PC endpoint on fixed port 19104.
[[nodiscard]] CalcResult prepare_print_capture(WifiPrintBackend& backend,
                                              print::ServiceBackend& callbacks);
CalcResult run_transport_validation(WifiPrintBackend& backend, const CalcApi* api,
                                   bool disable_power_save = false);
}
