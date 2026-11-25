#include "app/clock_validation.hpp"
#include <cstdio>

namespace calc::app {
CalcResult run_clock_validation(WallClock& clock) {
    CalcWallClock before{sizeof(CalcWallClock),0U,0,0U,0};
    const auto* api=clock.api();
    CalcResult result=api->wall_clock(api->context,&before);
    if (result!=CALC_OK) return result;
    const auto check=[&](std::int32_t offset) {
        CalcWallClock value{sizeof(CalcWallClock),0U,0,0U,0};
        if(api->wall_clock(api->context,&value)!=CALC_OK) return false;
        return value.utc_offset_minutes==offset && value.flags==before.flags &&
            value.unix_seconds>=before.unix_seconds &&
            value.unix_seconds-before.unix_seconds<=5 &&
            (value.unix_seconds!=before.unix_seconds || value.nanoseconds>=before.nanoseconds);
    };
    constexpr std::int32_t offsets[]{-30,345,-840,840};
    for(const std::int32_t offset : offsets) {
        if(clock.set_utc_offset(offset)!=CALC_OK || !check(offset)) {
            result=CALC_ERROR_IO; break;
        }
    }
    if(result==CALC_OK && (clock.set_utc_offset(841)!=CALC_ERROR_INVALID_ARGUMENT || !check(840)))
        result=CALC_ERROR_IO;
    if(clock.set_utc_offset(before.utc_offset_minutes)!=CALC_OK || !check(before.utc_offset_minutes))
        result=CALC_ERROR_IO;
    std::printf("clock_test result=%d restored_offset=%ld source_flags=%lu\n",
        static_cast<int>(result),static_cast<long>(before.utc_offset_minutes),
        static_cast<unsigned long>(before.flags));
    return result;
}
}
