#include "host_wall_clock.hpp"
#include <calc/wall_clock.hpp>
#include <windows.h>
#include <chrono>

namespace picoos::sim {
CalcResult HostWallClock::set_utc_offset(const std::int32_t minutes) {
    if (!calc::time::valid_utc_offset(minutes)) return CALC_ERROR_INVALID_ARGUMENT;
    offset_=minutes;
    return CALC_OK;
}

CalcResult HostWallClock::read(CalcWallClock* clock) const {
    if (clock == nullptr || clock->struct_size < sizeof(CalcWallClock))
        return CALC_ERROR_INVALID_ARGUMENT;
    clock->flags=CALC_WALL_CLOCK_NONE;
    std::int32_t offset{};
    if (offset_) offset=*offset_;
    else {
        TIME_ZONE_INFORMATION zone{};
        const DWORD state=GetTimeZoneInformation(&zone);
        if (state == TIME_ZONE_ID_INVALID) return CALC_ERROR_IO;
        const LONG extra=state == TIME_ZONE_ID_STANDARD ? zone.StandardBias :
                         state == TIME_ZONE_ID_DAYLIGHT ? zone.DaylightBias : 0;
        const std::int64_t minutes=-static_cast<std::int64_t>(zone.Bias)-extra;
        if (minutes < -840 || minutes > 840) return CALC_ERROR_IO;
        offset=static_cast<std::int32_t>(minutes);
    }
    const auto now=std::chrono::system_clock::now().time_since_epoch();
    const auto seconds=std::chrono::duration_cast<std::chrono::seconds>(now);
    clock->unix_seconds=seconds.count();
    clock->nanoseconds=static_cast<std::uint32_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(now-seconds).count());
    clock->utc_offset_minutes=offset;
    clock->flags=CALC_WALL_CLOCK_KNOWN | CALC_WALL_CLOCK_HOST_PROVIDED;
    return CALC_OK;
}
}
