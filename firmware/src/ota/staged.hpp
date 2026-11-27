#pragma once
#include <cstdint>
namespace picoos::ota {
enum class Stage { missing, ready, current, invalid, unsupported, io };
uint32_t installed_sequence();
Stage inspect(uint32_t &sequence);
bool arm(uint32_t sequence);
Stage inspect_controller(uint32_t installed, uint32_t& build);
bool arm_controller(uint32_t installed, uint32_t expected);
} // namespace picoos::ota
