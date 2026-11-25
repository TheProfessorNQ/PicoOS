#include <calc/wall_clock.hpp>

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

int main() {
    require(std::string_view(calc::time::utc_offset_text(-30).data()) == "-00:30",
            "negative sub-hour offset keeps sign");
    require(std::string_view(calc::time::utc_offset_text(345).data()) == "+05:45",
            "quarter-hour offset formats exactly");
    require(std::string_view(calc::time::utc_offset_text(0).data()) == "+00:00" &&
            std::string_view(calc::time::utc_offset_text(-840).data()) == "-14:00" &&
            std::string_view(calc::time::utc_offset_text(840).data()) == "+14:00",
            "zero and both limits format");
    require(std::string_view(calc::time::utc_offset_text(-2'147'483'647 - 1).data()) == "--:--",
            "invalid offset does not overflow or invent time");
    calc::time::WallClockModel clock;
    CalcWallClock value{};
    require(!clock.get(0U, value) && value.flags == CALC_WALL_CLOCK_NONE,
            "unknown clock reports no invented time");
    require(!clock.set(1'700'000'000, 1'000'000'000U, 0, 0U, 0U),
            "invalid nanoseconds rejected");
    require(!clock.set(1'700'000'000, 0U, 14 * 60 + 1, 0U, 0U),
            "invalid timezone offset rejected");
    require(clock.set(1'700'000'000, 900'000'000U, -300,
                      CALC_WALL_CLOCK_MANUALLY_SET, 10'000U),
            "manual wall clock accepted");
    require(clock.get(1'210'000U, value), "known clock can be read");
    require(value.unix_seconds == 1'700'000'002 && value.nanoseconds == 100'000'000U,
            "elapsed monotonic time carries nanoseconds");
    require((value.flags & (CALC_WALL_CLOCK_KNOWN | CALC_WALL_CLOCK_MANUALLY_SET)) ==
                (CALC_WALL_CLOCK_KNOWN | CALC_WALL_CLOCK_MANUALLY_SET),
            "manual source flags retained");
    CalcWallClock midnight{sizeof(CalcWallClock), CALC_WALL_CLOCK_KNOWN,
                           5 * 3'600 + 7 * 60, 0U, -300};
    const auto formatted = calc::time::local_hhmm(midnight);
    require(std::string_view(formatted.data()) == "00:07", "timezone applied to HH:MM");
    std::int64_t parsed{};
    require(calc::time::parse_local_datetime("2024-02-29 23:58", -300, parsed),
            "valid leap-day local datetime parses");
    CalcWallClock parsed_clock{sizeof(CalcWallClock), CALC_WALL_CLOCK_KNOWN,
                               parsed, 0U, -300};
    const auto date_text = calc::time::local_datetime(parsed_clock);
    require(std::string_view(date_text.data()) == "2024-02-29 23:58",
            "local datetime round trip");
    require(!calc::time::parse_local_datetime("2023-02-29 12:00", 0, parsed),
            "invalid date rejected");
    require(!calc::time::parse_local_datetime("2024-01-01 24:00", 0, parsed),
            "invalid time rejected");
    clock.clear();
    require(!clock.get(2'000'000U, value), "clear returns to unknown");
    std::cout << "wall clock tests passed\n";
    return 0;
}
