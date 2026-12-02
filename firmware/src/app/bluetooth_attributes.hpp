#pragma once
#include "app/bluetooth.hpp"
#include <string_view>
#include <span>
namespace calc::app::bluetooth {
// One ATT server and resident callbacks. Caller holds Manager::Lock.
// Generic apps replace the table only while disconnected; the schema-derived
// unbonded identity separates cached layouts. The HID lab restores this default.
void attribute_battery_level(std::uint8_t percent);
void poll_attribute_changes();
bool initialize_attributes(Manager& manager);
std::span<const std::uint8_t> default_attributes();
void attribute_identity(std::string_view name,std::uint16_t appearance);
}
