#pragma once

#include "hal/display.hpp"
#include "hal/keyboard.hpp"

#include <cstdio>
#include <memory>
#include <new>

namespace calc::app {

// Called synchronously at a foreground input boundary. The foreground app
// cannot paint over the saved area while the notice is visible.
template<class Display, class Wait>
void show_battery_popup(Display& display, const hal::BatteryState& battery, Wait wait) {
    constexpr int w=136, h=36, x=(hal::Display::width-w)/2, y=(hal::Display::height-h)/2;
    constexpr std::size_t bytes=w*h*3;
    std::unique_ptr<std::uint8_t[]> saved(new(std::nothrow) std::uint8_t[bytes]);
    if (!saved || !display.read_region(x,y,w,h,{saved.get(),bytes})) return;

    using namespace hal::colors;
    using Status=hal::BatteryState::Status;
    display.fill_rectangle(x,y,w,h,muted);
    display.fill_rectangle(x+1,y+1,w-2,h-2,slate);
    constexpr int bx=x+8, by=y+11;
    display.fill_rectangle(bx,by,25,14,white);
    display.fill_rectangle(bx+25,by+4,3,6,white);
    display.fill_rectangle(bx+2,by+2,21,10,slate);
    char reading[24]{};
    const char* label="Unavailable";
    if (battery.status==Status::valid) {
        const int fill=(21*battery.percent+50)/100;
        if (fill) display.fill_rectangle(bx+2,by+2,fill,10,battery.charging ? green : brand_blue);
        std::snprintf(reading,sizeof(reading),"%u%%%s",static_cast<unsigned>(battery.percent),
                      battery.charging ? "  Charging" : "");
        label=reading;
    } else if (battery.status==Status::absent) {
        label="No battery";
        for (int i=0;i<14;++i) {
            display.fill_rectangle(bx+5+i,by+i,3,1,red);
            display.fill_rectangle(bx+18-i,by+i,3,1,red);
        }
    } else if (battery.status==Status::settling) {
        label="Estimating...";
    }
    display.draw_text(x+43,y+7,"BATTERY",brand_orange,slate,1);
    display.draw_text(x+43,y+21,label,white,slate,1);
    wait();
    display.restore_region(x,y,w,h,{saved.get(),bytes});
}

} // namespace calc::app
