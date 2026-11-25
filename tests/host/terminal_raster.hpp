#pragma once
#include <calc/cpp.hpp>
#include <calc/font5x7.hpp>
#include <algorithm>
#include <vector>

// Host-only framebuffer oracle for checking incremental paints against a fresh
// full rendering. This memory is not part of either native app.
struct TerminalRaster {
    std::vector<CalcColor> pixels=std::vector<CalcColor>(320*320);
    unsigned clears{}, rectangles{}, texts{}, filled_pixels{};
    bool fail{};
    CalcDisplayApi api{sizeof(CalcDisplayApi),this,320,320,
        [](void* ctx,CalcColor color) -> CalcResult {
            auto& self=*static_cast<TerminalRaster*>(ctx); ++self.clears;
            std::fill(self.pixels.begin(),self.pixels.end(),color); return CALC_OK;
        },
        [](void* ctx,int x,int y,unsigned width,unsigned height,CalcColor color) -> CalcResult {
            auto& self=*static_cast<TerminalRaster*>(ctx);
            if(self.fail) return CALC_ERROR_IO;
            ++self.rectangles; self.filled_pixels+=width*height;
            for(unsigned row=0;row<height;++row) for(unsigned col=0;col<width;++col)
                self.pixel(x+static_cast<int>(col),y+static_cast<int>(row),color);
            return CALC_OK;
        },
        [](void* ctx,int x,int y,const char* value,std::size_t size,CalcColor color,unsigned scale) -> CalcResult {
            auto& self=*static_cast<TerminalRaster*>(ctx);
            if(self.fail) return CALC_ERROR_IO;
            ++self.texts;
            while(size!=0) {
                const auto decoded=calc::font5x7::decode_utf8(value,size);
                const auto glyph=calc::font5x7::glyph(decoded.codepoint);
                for(int col=0;col<5;++col) for(int row=0;row<7;++row)
                    if((glyph[row]&(1U<<(4-col)))!=0)
                        for(unsigned dy=0;dy<scale;++dy) for(unsigned dx=0;dx<scale;++dx)
                            self.pixel(x+col*static_cast<int>(scale)+static_cast<int>(dx),
                                y+row*static_cast<int>(scale)+static_cast<int>(dy),color);
                x+=6*static_cast<int>(scale); value+=decoded.bytes; size-=decoded.bytes;
            }
            return CALC_OK;
        },
        [](void*) -> CalcResult { return CALC_OK; },nullptr};
    void pixel(int x,int y,CalcColor color) {
        if(x>=0 && x<320 && y>=0 && y<320) pixels[static_cast<std::size_t>(y*320+x)]=color;
    }
    void reset_counts() { clears=rectangles=texts=filled_pixels=0; }
};
