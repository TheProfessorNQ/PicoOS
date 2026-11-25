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
        require(calc_main(&api,&launch)==CALC_OK,"Thermal Adjust exits normally");
        require(frames.size()==events.size()+1,"all events processed before exit");

    }
};
}
namespace {
bool same_content(const Frame& a, const Frame& b) {
    return std::equal(a.pixels.begin(), a.pixels.begin()+320*300, b.pixels.begin());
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
int main() {
    Harness edit;
    edit.events.push_back(key(CALC_KEY_BACKSPACE));
    edit.type("4"); edit.events.push_back(key(CALC_KEY_CONFIRM));
    edit.events.push_back(key(CALC_KEY_FUNCTION_5)); edit.type("4.00043");
    edit.events.push_back(key(CALC_KEY_CONFIRM));
    edit.events.push_back(key(CALC_KEY_FUNCTION_2));
    edit.events.push_back(key(CALC_KEY_HOME)); edit.type("1");
    edit.events.push_back(key(CALC_KEY_END)); // Move the caret off the glyph being asserted.
    const auto inserted=edit.events.size();
    edit.events.push_back(key(CALC_KEY_CONFIRM));
    const auto before_page=edit.events.size();
    edit.events.push_back(key(CALC_KEY_FUNCTION_6)); edit.events.push_back(key(CALC_KEY_BACK));
    edit.run();
    only_page_entries_clear(edit,{0,before_page+1,before_page+2});
    require(edit.frames[0].pixels==edit.frames[1].pixels && edit.frames[1].rectangles.empty(),
            "empty Backspace remains a paint-free editing no-op");
    for(const auto& r:edit.frames[2].rectangles)
        require(r.x>=104 && r.y>=73 && r.y+static_cast<int>(r.height)<=99,
                "nominal typing damages only its textbox");
    require(shows(edit.frames[inserted],108,82,"14.000000 in",0xf8fafcU),
            "Home then typing inserts into committed nominal instead of replacing it");
    require(same_content(edit.frames[before_page],edit.frames.back()),
            "incremental worksheet matches fresh full restoration including result/background");

    Harness drafts;
    drafts.type("1in"); drafts.events.push_back(key(CALC_KEY_FUNCTION_3));
    drafts.type("30C"); drafts.events.push_back(key(CALC_KEY_TAB));
    drafts.type("20C"); drafts.events.push_back(key(CALC_KEY_FUNCTION_5));
    drafts.type("2in"); drafts.events.push_back(key(CALC_KEY_CONFIRM));
    const auto positive=drafts.events.size();
    drafts.events.push_back(key(CALC_KEY_FUNCTION_2)); drafts.type("4in");
    drafts.events.push_back(key(CALC_KEY_TAB)); drafts.type("20C");
    drafts.events.push_back(key(CALC_KEY_CONFIRM));
    const auto negative=drafts.events.size();
    drafts.events.push_back(key(CALC_KEY_FUNCTION_2)); drafts.type("bad");
    drafts.events.push_back(key(CALC_KEY_FUNCTION_3));
    const auto invalid=drafts.events.size();
    drafts.events.push_back(key(CALC_KEY_HOME));
    for(int i=0;i<3;++i) drafts.events.push_back(key(CALC_KEY_DELETE));
    drafts.type("2in"); drafts.events.push_back(key(CALC_KEY_FUNCTION_6));
    const auto setup_entry=drafts.events.size();
    drafts.events.push_back(key(CALC_KEY_BACK));
    drafts.events.push_back(key(CALC_KEY_MENU));
    drafts.events.push_back(key(CALC_KEY_DOWN)); drafts.events.push_back(key(CALC_KEY_CONFIRM));
    drafts.run();
    only_page_entries_clear(drafts,{0,setup_entry,setup_entry+1,setup_entry+2,setup_entry+4});
    require(shows(drafts.frames[positive],108,82,"1.000000 in",0xf8fafcU),
            "changing temperature after a function-key focus move preserves and commits nominal");
    require(shows(drafts.frames[positive],102,238,"-0.000230 in",0xbae6fdU) &&
                shows(drafts.frames[positive],102,253,"+0.999770 in",0xbae6fdU),
            "worksheet displays measured-based correction and adjusted deviation");
    require(shows(drafts.frames[negative],102,253,"-2.000000 in",0xbae6fdU),
            "Tab commits nominal and preserves other fields, including measured");
    require(shows(drafts.frames[invalid],8,307,"INVALID NUMBER",0xf97316U) &&
                shows(drafts.frames[invalid],108,82,"bad",0xf8fafcU),
            "invalid drafts stay visible and block focus changes instead of silently disappearing");
    require(shows(drafts.frames.back(),108,82,"2.000000 in",0xf8fafcU) &&
                shows(drafts.frames.back(),102,253,"+0.000000 in",0xbae6fdU),
            "Setup and material transitions preserve drafts committed on departure");
    Harness persisted; persisted.files=drafts.files; persisted.run();
    require(shows(persisted.frames[0],108,82,"2.000000 in",0xf8fafcU),
            "focus-loss commit persists nominal across relaunch");

    Harness setup;
    setup.events={key(CALC_KEY_FUNCTION_6),key(CALC_KEY_CONFIRM),key(CALC_KEY_DOWN),key(CALC_KEY_BACK),
                  key(CALC_KEY_TAB),key(CALC_KEY_TAB),text('x'),key(CALC_KEY_TAB),key(CALC_KEY_CONFIRM)};
    setup.run();
    only_page_entries_clear(setup,{0,1});
    require(setup.frames[1].pixels==setup.frames[4].pixels,
            "setup dropdown cancel restores all covered controls exactly");
    require(shows(setup.frames.back(),8,307,"INVALID NUMBER",0xf97316U),
            "invalid Setup Save displays its error immediately without another key");

    Harness materials;
    materials.events={key(CALC_KEY_MENU),key(CALC_KEY_UP),key(CALC_KEY_DOWN),key(CALC_KEY_UP),
                      key(CALC_KEY_CONFIRM),text('x'),key(CALC_KEY_TAB),key(CALC_KEY_CONFIRM)};
    materials.run();
    only_page_entries_clear(materials,{0,1});
    require(materials.frames[1].pixels==materials.frames[3].pixels,
            "switching custom/named CTE restores field and label without stale editor pixels");
    require(shows(materials.frames.back(),8,307,"INVALID NUMBER",0xf97316U),
            "invalid Custom Use displays error immediately");

    Harness caret;
    caret.events={key(CALC_KEY_FUNCTION_6),key(CALC_KEY_TAB),key(CALC_KEY_TAB),
                  key(CALC_KEY_HOME),text('2'),key(CALC_KEY_END),key(CALC_KEY_BACKSPACE)};
    caret.run();
    only_page_entries_clear(caret,{0,1});
    require(shows(caret.frames[6],116,142,"211.50",0xf8fafcU),
            "Home preserves the custom instrument value for insertion");
    require(shows(caret.frames.back(),116,142,"211.5",0xf8fafcU),
            "End/Backspace edit the existing instrument CTE");
    auto reverse=key(CALC_KEY_TAB); reverse.modifiers=CALC_INPUT_MODIFIER_ALT;
    Harness focus;
    focus.events={key(CALC_KEY_FUNCTION_6),key(CALC_KEY_TAB),reverse}; focus.run();
    only_page_entries_clear(focus,{0,1});
    require(focus.frames[1].pixels==focus.frames[3].pixels,"Alt+Tab restores prior control focus exactly");
    std::cout << "Thermal Adjust incremental UI acceptance passed\n";
}
