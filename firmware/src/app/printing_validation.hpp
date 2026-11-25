#pragma once
#include <calc/api.h>

namespace calc::app {
// Explicit restricted-firmware diagnostic: one page to the saved default.
// Caller owns exclusive service access and performs final service reclamation.
CalcResult run_print_validation(const CalcApi* api, bool cancel_immediately);
}
