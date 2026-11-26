#pragma once
#include <cstdint>
namespace picoos::ota {
enum class Stage { missing, ready, current, invalid, io };
uint32_t installed_sequence();
Stage inspect(uint32_t &sequence);
bool arm(uint32_t sequence);
} // namespace picoos::ota
