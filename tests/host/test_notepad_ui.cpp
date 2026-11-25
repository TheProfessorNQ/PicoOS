#include <calc/api.h>
#include <calc/font5x7.hpp>
#include <calc/ui.hpp>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>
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
    std::size_t next{}, offset{};
    void type(std::string_view s) { for (unsigned char c : s) events.push_back(text(c)); }
    void fill(int x,int y,unsigned w,unsigned h,CalcColor color) {
        for(int row=std::max(0,y);row<std::min(320,y+static_cast<int>(h));++row)
            for(int col=std::max(0,x);col<std::min(320,x+static_cast<int>(w));++col)
                pixels[static_cast<std::size_t>(row)*320U+static_cast<std::size_t>(col)]=color;
    }
    void run() {
        CalcCoreApi core{sizeof(core),this,nullptr,nullptr,[](void*,std::uint32_t){}};
        CalcInputApi input{sizeof(input),this,[](void* c,CalcInputEvent* event)->CalcResult {
            auto& s=*static_cast<Harness*>(c);
            s.painting.pixels=s.pixels;
            s.frames.push_back(std::move(s.painting)); s.painting={};
            if(s.next==s.events.size()) return CALC_ERROR_EXIT_REQUESTED;
            *event=s.events[s.next++]; return CALC_OK;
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
                for(std::size_t at=0;at<size;) {
                    const auto d=calc::font5x7::decode_utf8(bytes+at,size-at); at+=d.bytes;
                    const auto glyph=calc::font5x7::glyph(d.codepoint);
                    for(unsigned r=0;r<7;++r) for(unsigned col=0;col<5;++col)
                        if((glyph[r] & (1U<<(4U-col)))!=0)
                            s.fill(x+static_cast<int>(col*scale),y+static_cast<int>(r*scale),scale,scale,color);
                    x+=static_cast<int>(6U*scale);
                }
                return CALC_OK;
            },[](void*)->CalcResult{return CALC_OK;},nullptr};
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
        CalcApi api{}; api.struct_size=sizeof(api); api.abi_version=CALC_ABI_VERSION;
        api.capabilities=CALC_CAPABILITY_CORE|CALC_CAPABILITY_DISPLAY|CALC_CAPABILITY_INPUT|CALC_CAPABILITY_FILES;
        api.core=&core;api.display=&display;api.input=&input;api.files=&local;
        CalcLaunchInfo launch{};launch.struct_size=sizeof(launch);
        require(calc_main(&api,&launch)==CALC_OK,"Notepad exits normally");
        require(frames.size()==events.size()+1,"all events processed before exit");
        for(std::size_t i=0;i<frames.size();++i)
            require(frames[i].clears==(i==0?1U:0U),"Notepad clears the screen only on initial paint");
    }
};
}
int main() {
    Harness edit;
    edit.type("one two");edit.events.push_back(key(CALC_KEY_CONFIRM));edit.type("three");
    edit.events.push_back(text('s',CALC_INPUT_MODIFIER_CONTROL));
    edit.run();
    require(edit.files.at("notes.txt")=="one two\nthree","spaces remain spaces and only Enter inserts newline");
    for(const auto& r:edit.frames[2].rectangles)
        require(r.y>=61 && (r.y+static_cast<int>(r.height)<=254 || r.y>=293),
                "typing damages document text and status only");

    Harness popup;
    popup.files["notes.txt"]="A long line beneath the symbol picker\nSecond line\nThird line";
    popup.events={key(CALC_KEY_FUNCTION_2),key(CALC_KEY_RIGHT),key(CALC_KEY_LEFT),key(CALC_KEY_BACK),
                  key(CALC_KEY_FUNCTION_2),key(CALC_KEY_TAB),key(CALC_KEY_BACK),
                  key(CALC_KEY_FUNCTION_2),key(CALC_KEY_CONFIRM),text('s',CALC_INPUT_MODIFIER_CONTROL)};
    popup.run();
    require(popup.frames[0].pixels==popup.frames[4].pixels && popup.frames[0].pixels==popup.frames[7].pixels,
            "symbol cancel restores exact document pixels including after category change");
    for(const auto& r:popup.frames[2].rectangles)
        require(r.y>=130 && r.height<=36,"symbol movement damages cells and description, not full popup");
    require(popup.files.at("notes.txt").size()>std::string("A long line beneath the symbol picker\nSecond line\nThird line").size(),
            "symbol insertion saves UTF-8 text");

    Harness scrolling;
    for(unsigned i=0;i<30;++i) scrolling.files["notes.txt"]+="Row "+std::to_string(i)+" has words for wrapping.\n";
    const auto original=scrolling.files.at("notes.txt");
    for(unsigned i=0;i<40;++i) scrolling.events.push_back(key(CALC_KEY_UP));
    for(unsigned i=0;i<40;++i) scrolling.events.push_back(key(CALC_KEY_DOWN));
    scrolling.events.push_back(text('s',CALC_INPUT_MODIFIER_CONTROL));
    scrolling.run();
    require(scrolling.files.at("notes.txt")==original,"scrolling preserves stored text");
    require(scrolling.frames[0].pixels==scrolling.frames[80].pixels,"scroll round trip restores exact editor pixels");
    std::cout<<"Notepad partial redraw and file workflows passed\n";
}
