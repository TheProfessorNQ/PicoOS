#pragma once
#include "hal/display.hpp"
#include <array>
#include <algorithm>
#include <cstring>
namespace calc::app {
// Allocated only while Bluetooth Settings is open. Compare text, not hashes;
// unchanged polls write no pixels, and same-style text changes paint a suffix.
class BluetoothView {
    struct Line {std::array<char,49> text{};hal::Color fg{},bg{};bool valid{};};
    std::array<Line,16> lines_{};
    int page_{-1};
public:
    void invalidate(){page_=-1;}
    bool begin(hal::Display& d,int page){
        if(page==page_)return false;
        page_=page;lines_={};d.clear(hal::colors::black);return true;
    }
    void line(hal::Display& d,unsigned slot,int x,int y,int width,int height,const char* text,
              hal::Color fg=hal::colors::white,hal::Color bg=hal::colors::black,int scale=1){
        auto& old=lines_[slot];std::array<char,49> next{};
        std::copy_n(text,std::min<std::size_t>(std::strlen(text),next.size()-1),next.begin());
        if(old.valid && old.text==next && old.fg==fg && old.bg==bg)return;
        std::size_t first{};
        if(old.valid && old.fg==fg && old.bg==bg){
            while(first<48 && old.text[first] && old.text[first]==next[first])++first;
            while(first && (static_cast<unsigned char>(next[first])&0xc0U)==0x80U)--first;
        }
        const int start=static_cast<int>(first)*6*scale;
        if(start<width){
            d.fill_rectangle(x+start,y,width-start,height,bg);
            d.draw_text(x+start,y+2,next.data()+first,fg,bg,scale);
        }
        old={next,fg,bg,true};
    }
};
}
