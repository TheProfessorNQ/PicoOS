#ifndef CALC_WALL_CLOCK_HPP
#define CALC_WALL_CLOCK_HPP

#include <calc/api.h>

#include <array>
#include <cstdint>
#include <string_view>

namespace calc::time {

class WallClockModel final {
public:
    [[nodiscard]] bool set(std::int64_t unix_seconds, std::uint32_t nanoseconds,
                           std::int32_t utc_offset_minutes, std::uint32_t flags,
                           std::uint64_t monotonic_microseconds);
    void clear();
    [[nodiscard]] bool get(std::uint64_t monotonic_microseconds, CalcWallClock& output) const;

private:
    std::int64_t unix_seconds_{};
    std::uint32_t nanoseconds_{};
    std::int32_t utc_offset_minutes_{};
    std::uint32_t flags_{};
    std::uint64_t monotonic_microseconds_{};
    bool known_{};
};

[[nodiscard]] bool valid_utc_offset(std::int32_t minutes);
[[nodiscard]] std::array<char, 7> utc_offset_text(std::int32_t minutes);
[[nodiscard]] std::array<char, 6> local_hhmm(const CalcWallClock& clock);
[[nodiscard]] std::array<char, 17> local_datetime(const CalcWallClock& clock);
[[nodiscard]] bool parse_local_datetime(std::string_view text,
                                        std::int32_t utc_offset_minutes,
                                        std::int64_t& unix_seconds);

}  // namespace calc::time

#endif
