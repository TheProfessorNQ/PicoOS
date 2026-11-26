#pragma once
#include "engine.hpp"
#include <calc/api.h>

namespace dice {
struct Scheme { const char* name; CalcColor body, edge, ink; };
// Six selectable schemes; the other five form the backup pool for that choice.
inline constexpr Scheme schemes[]{
    {"Ruby",CALC_COLOR_RGB(223,58,74),CALC_COLOR_RGB(255,178,133),CALC_COLOR_RGB(255,246,224)},
    {"Sapphire",CALC_COLOR_RGB(62,116,232),CALC_COLOR_RGB(157,207,255),CALC_COLOR_RGB(239,249,255)},
    {"Emerald",CALC_COLOR_RGB(40,166,112),CALC_COLOR_RGB(140,248,190),CALC_COLOR_RGB(233,255,240)},
    {"Amethyst",CALC_COLOR_RGB(165,77,215),CALC_COLOR_RGB(231,172,255),CALC_COLOR_RGB(255,239,255)},
    {"Amber",CALC_COLOR_RGB(222,143,28),CALC_COLOR_RGB(255,220,128),CALC_COLOR_RGB(255,252,227)},
    {"Slate",CALC_COLOR_RGB(112,133,160),CALC_COLOR_RGB(207,226,245),CALC_COLOR_RGB(255,255,255)}
};
inline constexpr unsigned scheme_count=6;
inline constexpr unsigned max_result_drawings = 6;
inline Error assign_colors(Roll& roll,unsigned preferred,Random random,void* context) {
    if(preferred>=scheme_count)return {"Invalid dice color",0};
    if (roll.count > max_result_drawings) return {};
    for(unsigned i=0;i<roll.count;++i){
        bool first=true;
        for(unsigned j=0;j<i;++j)if(roll.dice[j].sides==roll.dice[i].sides){first=false;break;}
        unsigned color=preferred;
        if(!first){
            const auto result = uniform_index(scheme_count - 1, random, context, color);
            if (result != SampleResult::ok)
                return {result == SampleResult::unavailable ? "Color random source unavailable" : "Color random source retry limit", 0};
            if (color >= preferred) ++color;
        }
        roll.dice[i].color=static_cast<std::uint8_t>(color);
    }
    return {};
}
}
