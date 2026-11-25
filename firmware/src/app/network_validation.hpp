#pragma once
#include "app/network_time.hpp"
namespace calc::app {
// Restricted diagnostic: intentionally cycles only this Pico's Wi-Fi connection.
CalcResult run_network_validation(NetworkTime& network, const CalcApi* api);
}
