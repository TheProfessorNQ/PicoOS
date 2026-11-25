#include <cstdlib>
#include <iostream>
#include <vector>
#include <string>
#include <filesystem>
#include <fstream>
#include "../../apps/dice-roller/src/main.cpp"

namespace {
std::filesystem::path capture_root;
void require(bool ok,const char* why){if(!ok){std::cerr<<"FAIL: "<<why<<'\n';std::exit(1);}}
struct Rng {unsigned calls{};bool fail{};bool zero{};static bool next(void* p,std::uint32_t& v){auto& r=*static_cast<Rng*>(p);v=r.zero?0:120000+r.calls;++r.calls;return !r.fail;}};
void engine_tests(){
    dice::Roll r; Rng rng;
    auto eval=[&](std::string_view s){rng={};return dice::evaluate(s,r,Rng::next,&rng);};
    require(!eval("1D6+3d4") && r.count==4 && r.total==10,"mixed pools and case");
    require(!eval("(2D4+3D8)/2") && r.count==5 && r.total==7.5,"parenthesized mixed expression");
    require(!eval("20D20") && r.count==20 && r.total==210 && r.dice[19].face==20,"twenty individual dice and total");
    require(!eval("ADV") && r.count==2 && r.total==2,"standalone advantage");
    require(!eval("dis") && r.count==2 && r.total==1,"standalone disadvantage");
    require(!eval("pct") && r.count==2 && r.total==12 && r.dice[0].kind==dice::DieKind::tens && r.dice[1].kind==dice::DieKind::units,"percentile roles");
    for(unsigned tens=0;tens<10;++tens)for(unsigned units=0;units<10;++units){
        dice::Roll saved;saved.count=2;saved.dice[0].face=static_cast<std::uint16_t>(tens==0?10:tens);saved.dice[1].face=static_cast<std::uint16_t>(units==0?10:units);
        require(!dice::evaluate("PCT",r,nullptr,nullptr,&saved) && r.total==((tens+units)==0?100:tens*10+units),"all 100 percentile combinations");
        require(dice::shown_face(r.dice[0])==tens*10 && dice::shown_face(r.dice[1])==units,"percentile displayed digits");
    }
    require(!eval("MAX(PCT,20)+1") && r.total==21,"percentile in arithmetic/functions");
    require(!eval("max(2d20)") && r.total==2,"max pools");
    require(!eval("min(2d20)") && r.total==1,"min pools");
    require(!eval("avg(2d20)") && r.total==1.5,"rolled average");
    require(!eval("MAX((2D20),D8,4)") && r.total==4 && r.count==3,"multiple aggregate pools");
    require(!eval("MAX(2D20+3,8)") && r.total==8,"arithmetic reduces pool");
    require(!eval("AVG(MAX(2D20),MIN(2D6))") && r.total==2.5,"nested aggregates");
    require(!eval("-2+3*4/2+.5") && r.total==4.5,"precedence, decimal, unary");
    require(!eval("  d20 + 2 ") && r.total==3,"optional quantity and spaces");
    require(!eval("64D1000") && r.count==64,"bounded largest pool");
    for(auto s:{"","2D0","0D6","65D6","32D6+33D6","1.5D6","D4.5","2D6+","MAX()","MIN(,2)","(2D6","2D6)","ADVICE","ADV()","1 2","1/0","1/(D2-1)","1000000000*1000000000","9999999999999","D1001","D-6","2**3"})require(static_cast<bool>(eval(s)),s);
    require(eval("2D20+") && rng.calls==0,"syntax errors do not draw entropy");
    require(eval("(((((((((((((D6)))))))))))))") && rng.calls==0,"bounded recursion");
    rng={0,true,false};require(static_cast<bool>(dice::evaluate("D20",r,Rng::next,&rng)),"random failure propagated");
    rng={0,false,true};require(dice::evaluate("D20",r,Rng::next,&rng) && rng.calls==128,"bounded rejection sampling");
    dice::History history;
    for(unsigned i=1;i<=22;++i){dice::Text<20> cmd;cmd.integer(i);require(!eval(cmd.view()),"constant evaluation");history.add(r);}
    require(history.count==20 && history.rolls[19].text()=="3","history eviction");
    require(!eval("2d20"),"history roll");history.add(r);
    require(!eval(" 2D20 "),"equivalent roll");history.add(r);
    require(history.count==20 && history.rolls[0].text()==" 2D20 " && history.rolls[1].text()=="22","unique MRU history");
    std::array<std::uint8_t,dice::storage_capacity> bytes{};
    const auto length=dice::encode(history,bytes,3);dice::History restored;unsigned preferred=0;
    require(dice::decode({bytes.data(),length},restored,preferred) && restored.count==20 && restored.rolls[0].total==3,"roundtrip saved faces");
    for(unsigned n=0;n<length;++n)require(!dice::decode({bytes.data(),n},restored,preferred),"truncated history rejected");
    bytes[2]=128;require(!dice::decode({bytes.data(),length},restored,preferred),"oversize saved command");
    dice::Text<32> formatted;formatted.number(7.5);require(formatted.view()=="7.5","fraction formatter");
    formatted={};formatted.number(1.0/3);require(formatted.view()=="0.333333","fraction precision");
    formatted={};formatted.number(-12.000001);require(formatted.view()=="-12.000001","negative precision");
    require(preferred==3,"color preference roundtrip");
    for(unsigned choice=0;choice<dice::scheme_count;++choice){
        require(!eval("D20+D6+D6+D20+5D6"),"mixed color fixture");
        rng={};const auto before=r.total;
        require(!dice::assign_colors(r,choice,Rng::next,&rng),"assign colors");
        require(r.dice[0].color==choice && r.dice[1].color==choice,"first of each type has selected color");
        bool seen[6]{};
        for(unsigned d=2;d<r.count;++d){require(r.dice[d].color!=choice && r.dice[d].color<6,"duplicates use backup pool");seen[r.dice[d].color]=true;}
        for(unsigned c=0;c<6;++c)require(seen[c]==(c!=choice),"all five backup colors reachable");
        require(r.total==before,"cosmetics do not change rolled values");
        dice::History colored;colored.add(r);const auto n=dice::encode(colored,bytes,choice);
        require(dice::decode({bytes.data(),n},restored,preferred) && restored.rolls[0].dice[3].color==r.dice[3].color,"saved colors retained");
    }
}
struct Ui {
    std::array<CalcColor,320*320> pixels{};
    std::vector<CalcInputEvent> events;
    std::vector<std::uint8_t> file;
    unsigned position{},offset{},clears{},random_calls{},draws{},idle_draws{};
    bool fail_save{},fail_random{},test_idle{};
    bool animate{}, capture_toss{};
    unsigned elapsed_ms{}, tiles{}, captured_tiles{}, captured_frames{};
    std::string drawn;
    void fill(int x,int y,unsigned w,unsigned h,CalcColor color){
        for(int py=std::max(0,y);py<std::min(320,y+static_cast<int>(h));++py)
            for(int px=std::max(0,x);px<std::min(320,x+static_cast<int>(w));++px)
                pixels[static_cast<std::size_t>(py)*320+static_cast<unsigned>(px)]=color;
    }
    void capture(const char* name){
        if(capture_root.empty())return;
        std::filesystem::create_directories(capture_root);
        std::ofstream out(capture_root/(std::string(name)+".ppm"),std::ios::binary);
        out<<"P6\n320 320\n255\n";
        for(auto color:pixels){const char b[]{static_cast<char>(color>>16),static_cast<char>(color>>8),static_cast<char>(color)};out.write(b,3);}
    }
    void key(CalcKey key,std::uint32_t modifiers=0){events.push_back({sizeof(CalcInputEvent),CALC_INPUT_EVENT_KEY_DOWN,static_cast<std::uint32_t>(key),modifiers,0,0});}
    void type(std::string_view s){for(unsigned char c:s)events.push_back({sizeof(CalcInputEvent),CALC_INPUT_EVENT_TEXT,0,0,c,0});}
    void erase(){for(unsigned i=0;i<128;++i)key(CALC_KEY_BACKSPACE);}
    CalcResult run(CalcResourcesApi* library=nullptr){
        position=0;clears=0;drawn.clear();draws=0;idle_draws=0;
        CalcCoreApi core{};core.struct_size=sizeof(core);core.context=this;core.sleep_milliseconds=[](void*,std::uint32_t){};
        if (animate) {
            elapsed_ms=tiles=captured_tiles=captured_frames=0;
            core.monotonic_microseconds=[](void* p)->std::uint64_t{return 1000ULL*static_cast<Ui*>(p)->elapsed_ms;};
            core.sleep_milliseconds=[](void* p,std::uint32_t ms){static_cast<Ui*>(p)->elapsed_ms+=ms;};
        }
        CalcDisplayApi display{};display.struct_size=sizeof(display);display.context=this;display.width=320;display.height=320;
        display.clear=[](void* p,CalcColor color)->CalcResult{auto& ui=*static_cast<Ui*>(p);++ui.clears;ui.pixels.fill(color);return CALC_OK;};
        display.fill_rectangle=[](void* p,std::int32_t x,std::int32_t y,std::uint32_t w,std::uint32_t h,CalcColor color)->CalcResult{auto& ui=*static_cast<Ui*>(p);++ui.draws;ui.fill(x,y,w,h,color);return CALC_OK;};
        display.draw_text=[](void* p,std::int32_t x,std::int32_t y,const char* s,std::size_t n,CalcColor color,std::uint32_t scale)->CalcResult{
            auto& ui=*static_cast<Ui*>(p);ui.drawn.append(s,n);ui.drawn+='\n';++ui.draws;
            for(std::size_t at=0;at<n;){const auto decoded=calc::font5x7::decode_utf8(s+at,n-at);at+=decoded.bytes;const auto glyph=calc::font5x7::glyph(decoded.codepoint);
                for(unsigned row=0;row<7;++row)for(unsigned col=0;col<5;++col)if(glyph[row] & (1U<<(4-col)))ui.fill(x+static_cast<int>(col*scale),y+static_cast<int>(row*scale),scale,scale,color);
                x+=static_cast<int>(6*scale);
            }return CALC_OK;
        };
        if (animate) display.draw_indexed4=[](void* p,std::int32_t x,std::int32_t y,std::uint32_t w,std::uint32_t h,
                const CalcColor* palette,std::size_t colors,const std::uint8_t* packed,std::size_t n,std::int32_t transparent)->CalcResult {
            auto& ui=*static_cast<Ui*>(p);
            require(x>=8 && x+static_cast<int>(w)<=312 && y>=62 && y+static_cast<int>(h)<=230,"toss confined to roll area");
            require(colors==8 && n==w*h/2 && transparent==-1,"opaque indexed die tile");
            for(unsigned i=0;i<w*h;++i) {
                const auto index=(i%2) ? packed[i/2]&15U : packed[i/2]>>4U;
                require(index<colors,"valid die palette index");
                ui.pixels[(y+i/w)*320+x+i%w]=palette[index];
            }
            ++ui.tiles;
            return CALC_OK;
        };
        display.present=[](void* p)->CalcResult{
            auto& ui=*static_cast<Ui*>(p);
            if (ui.captured_tiles!=ui.tiles) {
                ui.captured_tiles=ui.tiles;
                if(ui.capture_toss) ui.capture(("toss-"+std::to_string(ui.captured_frames)).c_str());
                ++ui.captured_frames;
            }
            return CALC_OK;
        };
        CalcInputApi input{};input.struct_size=sizeof(input);input.context=this;
        input.poll_event=[](void* p,CalcInputEvent* e)->CalcResult{
            auto& ui=*static_cast<Ui*>(p);
            if(ui.test_idle && ui.position==0){ui.test_idle=false;ui.idle_draws=ui.draws;return CALC_ERROR_WOULD_BLOCK;}
            if(ui.idle_draws){require(ui.idle_draws==ui.draws,"idle loop draws nothing");ui.idle_draws=0;}
            if(ui.position==ui.events.size()) {
                if(ui.animate && ui.elapsed_ms<500) return CALC_ERROR_WOULD_BLOCK;
                return CALC_ERROR_EXIT_REQUESTED;
            }
            *e=ui.events[ui.position++];return CALC_OK;
        };
        CalcFilesApi files{};files.struct_size=sizeof(files);files.context=this;
        files.stat=[](void* p,const char*,std::size_t,CalcFileInfo* info)->CalcResult{auto& ui=*static_cast<Ui*>(p);if(ui.file.empty())return CALC_ERROR_NOT_FOUND;info->size=ui.file.size();info->flags=0;return CALC_OK;};
        files.open=[](void* p,const char*,std::size_t,std::uint32_t,CalcFileHandle* h)->CalcResult{static_cast<Ui*>(p)->offset=0;*h=1;return CALC_OK;};
        files.close=[](void*,CalcFileHandle)->CalcResult{return CALC_OK;};
        files.read=[](void* p,CalcFileHandle,void* out,std::size_t n,std::size_t* read)->CalcResult{auto& ui=*static_cast<Ui*>(p);*read=std::min(n,ui.file.size()-ui.offset);std::copy_n(ui.file.data()+ui.offset,*read,static_cast<std::uint8_t*>(out));ui.offset+=static_cast<unsigned>(*read);return CALC_OK;};
        files.replace=[](void* p,const char*,std::size_t,const void* data,std::size_t n)->CalcResult{auto& ui=*static_cast<Ui*>(p);if(ui.fail_save)return CALC_ERROR_IO;const auto* b=static_cast<const std::uint8_t*>(data);ui.file.assign(b,b+n);return CALC_OK;};
        CalcSecureRandomApi random{};random.struct_size=sizeof(random);random.context=this;
        random.fill=[](void* p,void* out,std::size_t n)->CalcResult{auto& ui=*static_cast<Ui*>(p);if(ui.fail_random)return CALC_ERROR_IO;require(n==4,"random word");const auto bits=120+ui.random_calls++;for(unsigned i=0;i<4;++i)static_cast<std::uint8_t*>(out)[i]=static_cast<std::uint8_t>(bits>>(8*i));return CALC_OK;};
        CalcApi api{};api.struct_size=sizeof(api);api.abi_version=CALC_ABI_VERSION;api.capabilities=CALC_CAPABILITY_CORE|CALC_CAPABILITY_DISPLAY|CALC_CAPABILITY_INPUT|CALC_CAPABILITY_FILES|CALC_CAPABILITY_SECURE_RANDOM;
        api.core=&core;api.input=&input;api.display=&display;api.files=&files;api.secure_random=&random;
        CalcLaunchInfo launch{};launch.struct_size=sizeof(launch);
        if (library) {
            api.capabilities |= CALC_CAPABILITY_RESOURCES;
            api.resources = library;
            return calc_main(&api,&launch);
        }
        bool back_to_menu = false;
        return run_dice(&api,&launch,back_to_menu);
    }
};
void ui_tests(){
    Ui ui;ui.test_idle=true;ui.erase();ui.type("20d20");ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && ui.position==ui.events.size(),"main workflow and empty Backspace stays open");
    require(ui.clears==1 && state.current.count==20 && state.current.total==210,"typing/roll partial redraw and individual results");
    require(!ui.file.empty(),"history saved");
    ui.capture("20d20");
    ui.events.clear();ui.key(CALC_KEY_FUNCTION_7);ui.key(CALC_KEY_CONFIRM);
    for(unsigned i=0;i<30;++i)ui.key(CALC_KEY_DOWN);
    require(ui.run()==CALC_OK && ui.random_calls==39 && ui.drawn.find("#20   D20 = 20")!=std::string::npos,"saved full detail/no reroll/scroll to final die");
    ui.capture("20d20-details");
    ui.events.clear();ui.erase();ui.key(CALC_KEY_MENU);ui.key(CALC_KEY_CONFIRM);
    ui.key(CALC_KEY_FUNCTION_2);ui.key(CALC_KEY_CONFIRM);ui.key(CALC_KEY_FUNCTION_3);ui.key(CALC_KEY_CONFIRM);
    ui.key(CALC_KEY_FUNCTION_4);ui.key(CALC_KEY_CONFIRM);ui.key(CALC_KEY_FUNCTION_5);ui.key(CALC_KEY_CONFIRM);
    ui.key(CALC_KEY_FUNCTION_6);ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && state.history.count==7 && state.current.text()=="1D4","all six die shortcuts");
    ui.capture("single-d20");
    ui.events.clear();ui.key(CALC_KEY_MENU);ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && state.current.text()=="1D20","D20 is unshifted F1");ui.capture("single-d20");
    ui.events.clear();ui.erase();ui.type("2d6?");require(ui.run()==CALC_OK && ui.drawn.find("DICE GUIDE")!=std::string::npos,"question mark opens help before textbox");ui.capture("help");
    ui.events.clear();ui.erase();ui.type("2d6?");ui.key(CALC_KEY_BACK);ui.type("+1");ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && state.current.text()=="2D6+1","help leaves draft intact without question mark");
    ui.events.clear();ui.key(CALC_KEY_TAB,CALC_INPUT_MODIFIER_ALT);ui.key(CALC_KEY_CONFIRM);ui.key(CALC_KEY_DOWN);
    require(ui.run()==CALC_OK && ui.drawn.find("DICE COLOR")!=std::string::npos,"color selector and preview");ui.capture("color-setting");
    ui.key(CALC_KEY_CONFIRM);require(ui.run()==CALC_OK && state.preferred==1,"select sapphire");
    ui.events.clear();ui.erase();ui.type("D20+D6+D6");ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && state.preferred==1 && state.current.dice[0].color==1 && state.current.dice[1].color==1 && state.current.dice[2].color!=1,"saved setting and per-type colors");ui.capture("color-rule");
    ui.events.clear();ui.erase();ui.type("PCT");ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && state.current.count==2 && ui.drawn.find("TENS")!=std::string::npos && ui.drawn.find("UNITS")!=std::string::npos,"percentile labeled dice");ui.capture("percentile");
    ui.events.clear();ui.erase();ui.type("(2d4+3d8)/2");ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && state.current.count==5 && ui.clears==1,"mixed expression UI");
    ui.capture("mixed-expression");
    ui.events.clear();ui.key(CALC_KEY_FUNCTION_7);require(ui.run()==CALC_OK,"history page");ui.capture("history");
    ui.events.clear();ui.erase();ui.type("1d4+1d6+1d8+1d10+1d12+1d20");ui.key(CALC_KEY_CONFIRM);require(ui.run()==CALC_OK,"six dice shapes");ui.capture("all-shapes");
    ui.events.clear();ui.erase();ui.type("2d6");ui.key(CALC_KEY_CONFIRM);
    ui.key(CALC_KEY_FUNCTION_7);ui.key(CALC_KEY_DOWN);ui.key(CALC_KEY_CONFIRM);ui.key(CALC_KEY_BACK);ui.key(CALC_KEY_BACK);
    require(ui.run()==CALC_OK && state.current.text()=="2D6","history viewing preserves current roll and draft");
    ui.events.clear();ui.key(CALC_KEY_CONFIRM);ui.fail_save=true;
    require(ui.run()==CALC_OK && ui.drawn.find("history not saved")!=std::string::npos,"save failure visible");
    ui.events.clear();ui.key(CALC_KEY_CONFIRM);ui.fail_save=false;ui.fail_random=true;
    require(ui.run()==CALC_OK && ui.drawn.find("Random source unavailable")!=std::string::npos,"random failure visible");
    ui.file[12]^=1;const auto original=ui.file;ui.fail_random=false;
    require(ui.run()==CALC_OK && ui.file==original && ui.drawn.find("session only")!=std::string::npos,"corrupt history preserved");
}
void companion_tests() {
    const auto directory = std::filesystem::path(__FILE__).parent_path() / "../../apps/dice-roller/resources";
    std::array<std::vector<std::uint8_t>,2> blobs;
    const char* names[]{"titles.bin", "articles.bin"};
    for (unsigned i=0; i<2; ++i) {
        std::ifstream input(directory/names[i],std::ios::binary);
        blobs[i].assign(std::istreambuf_iterator<char>(input),{});
        require(!blobs[i].empty(),"load packaged reference fixture");
    }
    CalcResourcesApi resources{};
    resources.struct_size=sizeof(resources);
    resources.context=&blobs;
    resources.open=[](void*,const char* name,std::size_t length,CalcResourceHandle* handle)->CalcResult {
        const std::string_view path{name,length};
        *handle = path=="titles.bin" ? 1 : path=="articles.bin" ? 2 : 0;
        return *handle ? CALC_OK : CALC_ERROR_NOT_FOUND;
    };
    resources.close=[](void*,CalcResourceHandle)->CalcResult { return CALC_OK; };
    resources.size=[](void* p,CalcResourceHandle h,std::uint64_t* bytes)->CalcResult {
        *bytes=(*static_cast<decltype(blobs)*>(p))[h-1].size(); return CALC_OK;
    };
    resources.read_at=[](void* p,CalcResourceHandle h,std::uint64_t offset,void* dst,std::size_t n,std::size_t* got)->CalcResult {
        const auto& data=(*static_cast<decltype(blobs)*>(p))[h-1];
        if(offset>data.size() || n>data.size()-offset || n>CALC_RESOURCE_MAX_READ_BYTES) return CALC_ERROR_IO;
        std::copy_n(data.data()+offset,n,static_cast<std::uint8_t*>(dst)); *got=n; return CALC_OK;
    };
    CalcApi api{}; api.struct_size=sizeof(api); api.resources=&resources; api.capabilities=CALC_CAPABILITY_RESOURCES;
    companion::Catalog catalog(&api);
    require(catalog.open(),"open index and page resources");
    unsigned found{};
    require(catalog.search("",nullptr,companion::matches,found) && found>4000,"browse both editions");
    for(unsigned n=0;n<found;++n) {
        companion::Article a;
        require(catalog.get(n,a) && (a.year==2014 || a.year==2024),"valid article identity");
        std::string bard;
        for(unsigned page=0;page<a.pages;++page) {
            std::array<std::uint8_t,1000> buf;
            unsigned length{};
            require(catalog.page(a,page,buf,length),"decode every article page");
            require(std::count(buf.begin(),buf.begin()+length,'\n')<20,"page height");
            if (a.title.view()=="Bard") {
                bard.append(reinterpret_cast<const char*>(buf.data()),length);
                bard.push_back('\n');
            }
        }
        if (a.title.view()=="Bard") {
            require(bard.find("Bardic Inspiration")!=bard.npos && bard.find("Spellcasting")!=bard.npos &&
                bard.find("Features by class level")!=bard.npos && bard.find("College of Lore")!=bard.npos,
                "bard joins traits, subclass and level features");
            require(bard.find(a.year==2014 ? "Song of Rest" : "Words of Creation")!=bard.npos &&
                bard.find(a.year==2014 ? "Words of Creation" : "Song of Rest")==bard.npos,"edition-specific bard");
        }
    }
    require(catalog.search("maGiC MiSSile",nullptr,companion::matches,found) && found>=2,"case-insensitive title matches");
    require(catalog.search("glowing darts of magical force",nullptr,companion::matches,found) && !found,"ignore body matches");
    Ui ui;
    ui.key(CALC_KEY_DOWN); ui.key(CALC_KEY_CONFIRM);
    ui.type("fireball"); ui.key(CALC_KEY_CONFIRM); ui.key(CALC_KEY_CONFIRM);
    ui.key(CALC_KEY_FUNCTION_4); ui.key(CALC_KEY_RIGHT); ui.key(CALC_KEY_BACK); ui.key(CALC_KEY_BACK);
    require(ui.run(&resources)==CALC_OK && ui.drawn.find("F4 Remove bookmark")!=std::string::npos && !ui.file.empty(),"search, read and bookmark from actual home");
    ui.events.clear();
    ui.key(CALC_KEY_DOWN); ui.key(CALC_KEY_DOWN); ui.key(CALC_KEY_CONFIRM);
    ui.key(CALC_KEY_TAB); ui.key(CALC_KEY_CONFIRM); ui.key(CALC_KEY_FUNCTION_4); ui.key(CALC_KEY_BACK);
    require(ui.run(&resources)==CALC_OK && ui.drawn.find("No bookmarks yet")!=std::string::npos,"saved bookmark reopens and removal refreshes list");
    ui.events.clear();
    ui.key(CALC_KEY_CONFIRM); ui.key(CALC_KEY_BACK);
    require(ui.run(&resources)==CALC_OK && ui.drawn.find("DICE ROLLER")!=std::string::npos &&
            ui.drawn.rfind("D&D Companion")>ui.drawn.find("DICE ROLLER"),"dice round trip through home");
}

void animation_tests() {
    Ui ui;
    ui.animate=true;
    ui.capture_toss=true;
    ui.erase(); ui.type("D20+D6"); ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && ui.tiles==12 && ui.captured_frames==6 && ui.clears==1,"two dice animate six frames");
    require(state.history.count==1 && ui.random_calls==2 && state.current.count==2,"one committed outcome");
    ui.capture("toss-settled");
    ui.capture_toss=false;
    ui.events.clear(); ui.erase(); ui.type("7D7"); ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && ui.tiles==36 && state.current.count==7 && ui.drawn.find("7 DICE")!=ui.drawn.npos,
        "large custom pool has a bounded preview and complete results");
    ui.events.clear(); ui.key(CALC_KEY_CONFIRM); ui.key(CALC_KEY_FUNCTION_7);
    require(ui.run()==CALC_OK && ui.tiles==1 && ui.drawn.find("ROLL HISTORY")!=ui.drawn.npos,
        "history immediately interrupts a toss");
    ui.events.clear(); ui.erase(); ui.type("2+3"); ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && !ui.tiles && state.current.total==5,"arithmetic skips the toss");
}

}
int main(int argc,char** argv){if(argc>1)capture_root=argv[1];engine_tests();ui_tests();animation_tests();companion_tests();std::cout<<"Dice, Companion navigation, title search, article decoding and persistent bookmarks passed.\n";}
