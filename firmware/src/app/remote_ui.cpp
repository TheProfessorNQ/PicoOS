#include "app/remote_ui.hpp"
#include "app/remote_ui_protocol.hpp"
#include "hal/display.hpp"
#include <calc/sha256.hpp>
#include <pico/stdlib.h>
#include <pico/stdio_usb.h>
#include <hardware/watchdog.h>
#include <array>
#include <cstdio>

namespace calc::remote_ui {
namespace {
hal::Display* display_{};
// Separate from the display writer and below the SDK's reserved core-0 stack.
std::array<std::uint8_t,960> __scratch_y("capture_row") row{};
std::array<char,481> encoded{};
void reply(void*,std::uint32_t token,std::uint32_t sequence,const char* text) {
    std::printf("@PUI1 %08lx %lx %s\n",static_cast<unsigned long>(token),
        static_cast<unsigned long>(sequence),text);
}
bool capture(void*,std::uint32_t token,std::uint32_t sequence) {
    if(!display_) return false;
    capp::Sha256 hash;
    const auto deadline=time_us_64()+15000000U;
    reply(nullptr,token,sequence,"BEGIN 320 320 RGB666");
    constexpr char digits[]="0123456789abcdef";
    for(unsigned y=0;y<320;++y) {
        watchdog_update();
        if(!stdio_usb_connected() || time_us_64()>deadline || !display_->read_row(y,row)) return false;
        hash.update(row);
        for(unsigned part=0;part<4;++part) {
            for(std::size_t i=0;i<240;++i) {
                const auto byte=row[part*240+i];
                encoded[i*2]=digits[byte>>4]; encoded[i*2+1]=digits[byte&15];
            }
            encoded.back()=0;
            std::printf("@PUI1 %08lx %lx ROW %u %u %s\n",static_cast<unsigned long>(token),
                static_cast<unsigned long>(sequence),y,part,encoded.data());
        }
        sleep_ms(1);
    }
    const auto digest=hash.finish();
    for(std::size_t i=0;i<digest.size();++i) {
        encoded[i*2]=digits[digest[i]>>4]; encoded[i*2+1]=digits[digest[i]&15];
    }
    encoded[64]=0;
    std::printf("@PUI1 %08lx %lx END %s\n",static_cast<unsigned long>(token),
        static_cast<unsigned long>(sequence),encoded.data());
    return true;
}
#if defined(PICOOS_REMOTE_UI_TEST)
constexpr bool input_enabled=true;
#else
constexpr bool input_enabled=false;
#endif
Protocol protocol(reply,capture,nullptr,input_enabled);
}
void feed(char c,hal::Display& display,bool available) {
    display_=&display;
    protocol.tick(time_us_64()/1000,stdio_usb_connected());
    protocol.feed(c,time_us_64()/1000,available);
}
void poll(hal::Display& display) {
    display_=&display;
    protocol.tick(time_us_64()/1000,stdio_usb_connected());
    for(unsigned n=0;n<128;++n) {
        const int c=getchar_timeout_us(0);
        if(c==PICO_ERROR_TIMEOUT) break;
        protocol.feed(static_cast<char>(c),time_us_64()/1000);
    }
}
bool take(input::Event& event) {
    protocol.tick(time_us_64()/1000,stdio_usb_connected());
    return protocol.take(event,time_us_64());
}
bool active() {return protocol.active();}
}
