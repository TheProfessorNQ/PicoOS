#pragma once
#include <cstdint>
using absolute_time_t = std::uint64_t;
namespace expansion_stub { inline std::uint64_t now_us{}; }
inline std::uint64_t time_us_64() { return expansion_stub::now_us; }
inline absolute_time_t make_timeout_time_ms(std::uint32_t) { return 1U; }
inline absolute_time_t make_timeout_time_us(std::uint32_t) { return 1U; }
namespace expansion_stub { inline unsigned reset_low_waits{}, reset_settle_waits{}; }
inline void busy_wait_us_32(std::uint32_t us) {
    if(us==5'000U) ++expansion_stub::reset_low_waits;
    if(us==250'000U) ++expansion_stub::reset_settle_waits;
}
inline bool time_reached(absolute_time_t) { return true; }
inline void tight_loop_contents() { ++expansion_stub::now_us; }
