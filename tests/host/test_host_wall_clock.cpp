#include "host_wall_clock.hpp"
#include <calc/wall_clock.hpp>
#include <chrono>
#include <cstdlib>
#include <iostream>

namespace {
void require(bool ok,const char* message){if(!ok){std::cerr<<message<<'\n';std::exit(1);}}
std::int64_t utc_now(){return std::chrono::duration_cast<std::chrono::seconds>(
    std::chrono::system_clock::now().time_since_epoch()).count();}
}
int main(){
    picoos::sim::HostWallClock clock;
    CalcWallClock value{sizeof(CalcWallClock),0U,0,0U,0};
    require(clock.read(&value)==CALC_OK && calc::time::valid_utc_offset(value.utc_offset_minutes),
            "standalone clock defaults to host local offset");
    const auto before=utc_now();
    require(clock.set_utc_offset(-30)==CALC_OK && clock.read(&value)==CALC_OK,
            "launcher timezone applies to host app clock");
    require(value.utc_offset_minutes==-30 && value.unix_seconds>=before && value.unix_seconds<=utc_now() &&
            value.flags==(CALC_WALL_CLOCK_KNOWN | CALC_WALL_CLOCK_HOST_PROVIDED),
            "presentation changes, host UTC and source remain intact");
    require(clock.set_utc_offset(841)==CALC_ERROR_INVALID_ARGUMENT && clock.read(&value)==CALC_OK &&
            value.utc_offset_minutes==-30,"invalid offset rejected without mutation");
    require(clock.set_utc_offset(345)==CALC_OK && clock.read(&value)==CALC_OK &&
            value.utc_offset_minutes==345,"live change uses current setting");
    require(clock.read(nullptr)==CALC_ERROR_INVALID_ARGUMENT,"null ABI output rejected");
    value.struct_size=0;
    require(clock.read(&value)==CALC_ERROR_INVALID_ARGUMENT,"short ABI output rejected");
    std::cout<<"Windows host clock timezone checks passed\n";
}
