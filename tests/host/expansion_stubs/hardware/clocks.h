#pragma once
#include <cstdint>
inline constexpr unsigned clk_sys = 0;
namespace expansion_stub { inline std::uint32_t system_hz = 150000000U; }
inline std::uint32_t clock_get_hz(unsigned) { return expansion_stub::system_hz; }
