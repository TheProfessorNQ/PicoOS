#pragma once
#include <calc/api.h>
#include <calc/font5x7.hpp>
#include <calc/ui.hpp>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <functional>
#include <map>
#include <string>
#include <vector>

extern "C" CalcResult calc_main(const CalcApi*, const CalcLaunchInfo*);
namespace {
void require(bool value, const char* message) {
    if (!value) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
CalcInputEvent key(CalcKey k) {
    return {sizeof(CalcInputEvent), CALC_INPUT_EVENT_KEY_DOWN, static_cast<unsigned>(k),0,0,0};
}
CalcInputEvent text(unsigned c, unsigned modifiers = 0) {
    return {sizeof(CalcInputEvent), CALC_INPUT_EVENT_TEXT,0,modifiers,c,0};
}
struct Frame {
    unsigned clears{};
    std::vector<calc::ui::Rect> rectangles;
    std::vector<CalcColor> pixels;
};
struct Harness {
    std::vector<CalcColor> pixels = std::vector<CalcColor>(320U*320U);
    std::vector<Frame> frames;
    Frame painting;
    std::vector<CalcInputEvent> events;
    std::map<std::string,std::string> files;
    std::string opened;
    std::function<void(CalcApi&)> configure_api;
    std::function<void(std::string_view)> observe_drawn_text;
    std::size_t next{}, offset{};
    void type(std::string_view s) { for (unsigned char c : s) events.push_back(text(c)); }
    void fill(int x,int y,unsigned w,unsigned h,CalcColor color) {
        for(int row=std::max(0,y);row<std::min(320,y+static_cast<int>(h));++row)
            for(int col=std::max(0,x);col<std::min(320,x+static_cast<int>(w));++col)
                pixels[static_cast<std::size_t>(row)*320U+static_cast<std::size_t>(col)]=color;
    }
    void run() {
        CalcCoreApi core{sizeof(core),this,nullptr,
            [](void* p)->std::uint64_t{return static_cast<Harness*>(p)->next*5'000U;},
            [](void*,std::uint32_t){}};
        CalcInputApi input{sizeof(input),this,[](void* c,CalcInputEvent* event)->CalcResult {
            auto& s=*static_cast<Harness*>(c);
            require(s.frames.size() < s.events.size()+8U,"app must unwind global exit"); s.painting.pixels=s.pixels;
            s.frames.push_back(std::move(s.painting)); s.painting={};
            if(s.next==s.events.size()) return CALC_ERROR_EXIT_REQUESTED;
            *event=s.events[s.next++];
            return event->type==CALC_INPUT_EVENT_NONE ? CALC_ERROR_WOULD_BLOCK : CALC_OK;
        }};
        CalcDisplayApi display{sizeof(display),this,320,320,
            [](void* c,CalcColor color)->CalcResult {
                auto& s=*static_cast<Harness*>(c); ++s.painting.clears;
                s.fill(0,0,320,320,color); return CALC_OK;
            },
            [](void* c,int x,int y,unsigned w,unsigned h,CalcColor color)->CalcResult {
                auto& s=*static_cast<Harness*>(c); s.painting.rectangles.push_back({x,y,w,h});
                s.fill(x,y,w,h,color); return CALC_OK;
            },
            [](void* c,int x,int y,const char* bytes,std::size_t size,CalcColor color,unsigned scale)->CalcResult {
                auto& s=*static_cast<Harness*>(c);
                if(s.observe_drawn_text) s.observe_drawn_text({bytes,size});
                for(std::size_t at=0;at<size;) {
                    const auto d=calc::font5x7::decode_utf8(bytes+at,size-at); at+=d.bytes;
                    const auto glyph=calc::font5x7::glyph(d.codepoint);
                    for(unsigned r=0;r<7;++r) for(unsigned col=0;col<5;++col)
                        if((glyph[r] & (1U<<(4U-col)))!=0)
                            s.fill(x+static_cast<int>(col*scale),y+static_cast<int>(r*scale),scale,scale,color);
                    x+=static_cast<int>(6U*scale);
                }
                return CALC_OK;
            },[](void*)->CalcResult{return CALC_OK;},
            [](void* c,int x,int y,unsigned w,unsigned h,const CalcColor* palette,std::size_t,
               const std::uint8_t* bytes,std::size_t,int transparent)->CalcResult {
                auto& s=*static_cast<Harness*>(c);
                s.painting.rectangles.push_back({x,y,w,h});
                for(unsigned row=0;row<h;++row) for(unsigned col=0;col<w;++col) {
                    const auto b=bytes[row*((w+1U)/2U)+col/2U];
                    const auto index=(col&1U) ? b&15U : b>>4U;
                    if(static_cast<int>(index)!=transparent) s.fill(x+static_cast<int>(col),y+static_cast<int>(row),1,1,palette[index]);
                }
                return CALC_OK;
            }};
        CalcFilesApi local{}; local.struct_size=sizeof(local); local.context=this;
        local.stat=[](void* c,const char* path,std::size_t n,CalcFileInfo* info)->CalcResult {
            auto& s=*static_cast<Harness*>(c); const auto it=s.files.find(std::string(path,n));
            if(it==s.files.end()) return CALC_ERROR_NOT_FOUND;
            info->size=it->second.size(); info->flags=0; return CALC_OK;
        };
        local.open=[](void* c,const char* path,std::size_t n,std::uint32_t,CalcFileHandle* h)->CalcResult {
            auto& s=*static_cast<Harness*>(c); s.opened.assign(path,n); s.offset=0;
            if(!s.files.contains(s.opened)) return CALC_ERROR_NOT_FOUND;
            *h=1; return CALC_OK;
        };
        local.close=[](void*,CalcFileHandle)->CalcResult{return CALC_OK;};
        local.read=[](void* c,CalcFileHandle,void* target,std::size_t n,std::size_t* got)->CalcResult {
            auto& s=*static_cast<Harness*>(c); const auto& data=s.files.at(s.opened);
            *got=std::min(n,data.size()-s.offset); std::memcpy(target,data.data()+s.offset,*got);
            s.offset+=*got; return CALC_OK;
        };
        local.replace=[](void* c,const char* path,std::size_t n,const void* data,std::size_t size)->CalcResult {
            static_cast<Harness*>(c)->files[std::string(path,n)].assign(static_cast<const char*>(data),size);
            return CALC_OK;
        };
        local.make_directory=[](void*,const char*,std::size_t)->CalcResult{return CALC_OK;}; CalcApi api{}; api.struct_size=sizeof(api); api.abi_version=CALC_ABI_VERSION;
        api.capabilities=CALC_CAPABILITY_CORE|CALC_CAPABILITY_DISPLAY|CALC_CAPABILITY_INPUT|CALC_CAPABILITY_FILES;
        api.core=&core;api.display=&display;api.input=&input;api.files=&local;
        if(configure_api) configure_api(api);
        CalcLaunchInfo launch{};launch.struct_size=sizeof(launch);
        const auto result = calc_main(&api,&launch);
        if(result != CALC_OK && result != CALC_ERROR_EXIT_REQUESTED) std::cerr<<"App result "<<result<<" after event "<<next<<'\n';
        require(result == CALC_OK || result == CALC_ERROR_EXIT_REQUESTED,"app exits normally");
        require(next == events.size(),"all events processed before exit");

    }
};
}
namespace {
bool same_content(const Frame& a, const Frame& b) {
    return std::equal(a.pixels.begin(), a.pixels.begin()+320*270, b.pixels.begin());
}
bool shows(const Frame& frame, int x, int y, std::string_view value, CalcColor ink) {
    for (const char c : value) {
        const auto glyph=calc::font5x7::glyph(c);
        for(unsigned row=0;row<7;++row) for(unsigned col=0;col<5;++col)
            if((glyph[row] & (1U<<(4U-col)))!=0 &&
               frame.pixels[(static_cast<std::size_t>(y)+row)*320U+static_cast<std::size_t>(x)+col]!=ink)
                return false;
        x+=6;
    }
    return true;
}
void only_page_entries_clear(const Harness& h, std::initializer_list<std::size_t> entries) {
    for(std::size_t i=0;i<h.frames.size();++i) {
        const bool entry=std::find(entries.begin(),entries.end(),i)!=entries.end();
        require(h.frames[i].clears==(entry?1U:0U),"only actual page entry clears the screen");
    }
}
}
