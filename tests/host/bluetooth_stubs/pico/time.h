#pragma once
#include <cstdint>
using absolute_time_t=std::uint64_t;
absolute_time_t get_absolute_time();
inline std::uint32_t to_ms_since_boot(absolute_time_t value) { return static_cast<std::uint32_t>(value); }
