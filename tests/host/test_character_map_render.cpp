#include <calc/symbol_grid.hpp>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <vector>

extern "C" CalcResult calc_main(const CalcApi*, const CalcLaunchInfo*);
namespace {
void require(bool ok, const char* why) {
    if (!ok) { std::cerr << why << '\n'; std::exit(1); }
}
struct Raster {
    std::vector<CalcColor> pixels = std::vector<CalcColor>(320U*320U, 0x080c16U);
    unsigned clears{}, calls{};
    void fill(int x, int y, unsigned w, unsigned h, CalcColor color) {
        ++calls;
        for (int row=std::max(0,y); row<std::min(320,y+static_cast<int>(h)); ++row)
            for (int col=std::max(0,x); col<std::min(320,x+static_cast<int>(w)); ++col)
                pixels[static_cast<std::size_t>(row)*320U+static_cast<std::size_t>(col)]=color;
    }
    CalcDisplayApi display{sizeof(display),this,320U,320U,
        [](void* p,CalcColor c)->CalcResult {auto& r=*static_cast<Raster*>(p);++r.clears;r.fill(0,0,320,320,c);return CALC_OK;},
        [](void* p,int x,int y,unsigned w,unsigned h,CalcColor c)->CalcResult {static_cast<Raster*>(p)->fill(x,y,w,h,c);return CALC_OK;},
        [](void* p,int x,int y,const char* text,std::size_t size,CalcColor c,unsigned scale)->CalcResult {
            auto& r=*static_cast<Raster*>(p);
            while(size!=0) {
                const auto decoded=calc::font5x7::decode_utf8(text,size);
                const auto glyph=calc::font5x7::glyph(decoded.codepoint);
                text+=decoded.bytes;size-=decoded.bytes;
                for(unsigned row=0;row<7;++row) for(unsigned col=0;col<5;++col)
                    if((glyph[row]&(1U<<(4U-col)))!=0)
                        r.fill(x+static_cast<int>(col*scale),y+static_cast<int>(row*scale),scale,scale,c);
                x+=static_cast<int>(6U*scale);
            }
            return CALC_OK;
        },[](void*)->CalcResult{return CALC_OK;},nullptr};
};
struct AppRun {
    Raster raster;
    std::vector<CalcKey> keys;
    std::vector<std::vector<CalcColor>> frames;
    std::vector<unsigned> calls;
    std::size_t next{};
    void run() {
        CalcCoreApi core{sizeof(core),nullptr,nullptr,nullptr,[](void*,std::uint32_t){}};
        CalcInputApi input{sizeof(input),this,[](void* p,CalcInputEvent* event)->CalcResult {
            auto& h=*static_cast<AppRun*>(p);
            h.frames.push_back(h.raster.pixels);h.calls.push_back(h.raster.calls);
            if(h.next==h.keys.size()) return CALC_ERROR_EXIT_REQUESTED;
            const auto code=h.keys[h.next++];
            *event={sizeof(*event),CALC_INPUT_EVENT_KEY_DOWN,static_cast<std::uint32_t>(code),0U,0U,0U};
            return CALC_OK;
        }};
        CalcApi api{};api.struct_size=sizeof(api);api.abi_version=CALC_ABI_VERSION;
        api.capabilities=CALC_CAPABILITY_CORE|CALC_CAPABILITY_DISPLAY|CALC_CAPABILITY_INPUT;
        api.core=&core;api.display=&raster.display;api.input=&input;
        CalcLaunchInfo launch{};launch.struct_size=sizeof(launch);
        require(calc_main(&api,&launch)==CALC_OK,"actual Character Map returns cleanly");
    }
};
}
int main() {
    // Compare incremental composition against a fresh full grid at every symbol,
    // including short final pages, category wraps and a non-default background.
    for(const CalcColor background : {0x080c16U,0x222f44U}) {
        calc::ui::SymbolGrid symbols;
        Raster incremental;
        std::fill(incremental.pixels.begin(),incremental.pixels.end(),background);
        calc::sdk::Canvas canvas(&incremental.display);
        for(unsigned category=0;category<4;++category) {
            const auto count=symbols.count();
            for(std::size_t n=0;n<count;++n) {
                require(symbols.draw_updates(canvas,10,31,background)==CALC_OK,"incremental paint");
                Raster fresh;
                std::fill(fresh.pixels.begin(),fresh.pixels.end(),background);
                auto copy=symbols;
                require(copy.draw(calc::sdk::Canvas(&fresh.display),10,31,background)==CALC_OK,"full oracle paint");
                require(fresh.pixels==incremental.pixels,"incremental grid equals complete render");
                const auto before=incremental.calls;
                require(symbols.draw_updates(canvas,10,31,background)==CALC_OK && incremental.calls==before,
                        "unchanged grid does not repaint");
                require(symbols.move(CALC_KEY_RIGHT),"advance through category");
            }
            require(symbols.move(CALC_KEY_TAB),"advance category");
        }
    }
    AppRun app;
    app.keys={CALC_KEY_BACKSPACE,CALC_KEY_UP,CALC_KEY_RIGHT,CALC_KEY_LEFT};
    for(unsigned i=0;i<4;++i) app.keys.push_back(CALC_KEY_TAB);
    app.run();
    require(app.raster.clears==1U,"Character Map clears only on initial entry");
    require(app.calls[0]==app.calls[1] && app.calls[1]==app.calls[2],"Backspace/boundary are paint-free no-ops");
    require(app.frames[2]!=app.frames[3],"arrow key-down changes selection");
    require(app.frames[0]==app.frames[4],"returning to degree restores all detail pixels");
    require(app.frames.front()==app.frames.back(),"category cycle restores exact initial page");
    std::cout<<"Character Map and SymbolGrid incremental pixel acceptance passed\n";
}
