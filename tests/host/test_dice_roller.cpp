#include <cstdlib>
#include <iostream>
#include <memory>
#include <vector>
#include <string>
#include <filesystem>
#include <fstream>
#include "../../apps/dice-roller/src/main.cpp"

namespace {
std::filesystem::path capture_root;
void require(bool ok,const char* why){if(!ok){std::cerr<<"FAIL: "<<why<<'\n';std::exit(1);}}
struct Rng {
    unsigned calls{};
    bool fail{}, ones{};
    static bool next(void* p,unsigned width,unsigned& value) {
        auto& rng=*static_cast<Rng*>(p);
        const unsigned mask=(1U<<width)-1;
        value=rng.ones ? mask : rng.calls & mask;
        ++rng.calls;
        return !rng.fail;
    }
};

void fairness_tests() {
    struct Stream { unsigned bits, left; };
    const auto read=[](void* p,unsigned width,unsigned& value) {
        auto& stream=*static_cast<Stream*>(p);
        if (width>stream.left) return false;
        value=stream.bits & ((1U<<width)-1);
        stream.bits>>=width;
        stream.left-=width;
        return true;
    };
    for (unsigned choices : {2U,4U,5U,6U,20U,256U,257U,1000U}) {
        std::array<unsigned,1000> counts{};
        for (unsigned input=0;input<65536;++input) {
            Stream stream{input,16};
            unsigned value{};
            if (dice::uniform_index(choices,read,&stream,value)!=dice::SampleResult::ok) continue;
            require(value<choices,"sample inside range");
            ++counts[value];
            if (choices==4) require(stream.left==14,"D4 takes exactly two bits");
        }
        for (unsigned i=0;i<choices;++i)
            require(counts[i]==65536/choices,"every outcome has equal weight over all sixteen-bit streams");
    }
}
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
        require(!eval("D20+D6+D6+D20+2D6"),"mixed color fixture");
        rng={};const auto before=r.total;
        require(!dice::assign_colors(r,choice,Rng::next,&rng),"assign colors");
        require(r.dice[0].color==choice && r.dice[1].color==choice,"first of each type has selected color");
        bool seen[6]{};
        for(unsigned d=2;d<6;++d)require(r.dice[d].color!=choice && r.dice[d].color<6,"visible duplicates use backup pool");
        require(rng.calls==4,"four duplicate result drawings receive colors");
        require(r.total==before,"cosmetics do not change rolled values");
        dice::History colored;colored.add(r);const auto n=dice::encode(colored,bytes,choice);
        require(dice::decode({bytes.data(),n},restored,preferred) && restored.rolls[0].dice[3].color==r.dice[3].color,"saved colors retained");
        require(!eval("20D20"),"twenty identical dice");
        rng={};
        require(!dice::assign_colors(r,choice,Rng::next,&rng) && rng.calls==0,"large roll uses preferred color for representative");
        require(!eval("6D20"),"six graphical results");
        rng={};
        require(!dice::assign_colors(r,choice,Rng::next,&rng) && rng.calls==5,"six results retain their colors");
        for(unsigned d=1;d<6;++d)seen[r.dice[d].color]=true;
        for(unsigned c=0;c<6;++c)require(seen[c]==(c!=choice),"all five backup colors reachable");
    }
}
void toss_selection_tests() {
    const auto check=[](const char* expression, unsigned pick, unsigned expected, unsigned draws) {
        dice::Roll roll;
        Rng faces;
        require(!dice::evaluate(expression,roll,Rng::next,&faces),"valid test expression");
        Rng tie{pick};
        unsigned sides{};
        require(!dice::choose_toss(roll,Rng::next,&tie,sides) && sides==expected &&
                tie.calls==pick+draws, expression);
    };
    check("5D6",0,0,0);
    check("6D6",0,6,0);
    check("4D8+2D20",0,8,0);
    check("3D8+3D20+D4",0,20,0);
    check("3D6+3D8+D20",0,6,1);
    check("3D6+3D8+D20",1,8,1);
    check("2D4+2D6+2D8",0,4,1);
    check("2D4+2D6+2D8",1,6,1);
    check("2D4+2D6+2D8",2,8,1);
    check("2D6+3D20+2D6",0,6,0);
    check("PCT+2D20+2D10",0,10,0);
}
struct Ui {
    std::array<CalcColor,320*320> pixels{};
    std::vector<CalcInputEvent> events;
    std::vector<std::uint8_t> file;
    unsigned position{},offset{},clears{},random_calls{},draws{},idle_draws{},saves{};
    bool fail_save{},fail_random{},test_idle{};
    bool collected_since_present{}, cancel_refill{};
    unsigned fill_delay_ms{};
    std::string timing_log;
    unsigned resting_tiles{};
    bool animate{}, capture_toss{};
    bool expect_large_d8{};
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
        position=0;clears=0;drawn.clear();draws=0;idle_draws=0;collected_since_present=false;resting_tiles=0;
        CalcCoreApi core{};core.struct_size=sizeof(core);core.context=this;core.sleep_milliseconds=[](void*,std::uint32_t){};
        core.log=[](void* p,CalcLogLevel,const char* message,std::size_t size){
            auto& log=static_cast<Ui*>(p)->timing_log;
            log.append(message,size);log.push_back('\n');
        };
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
            require(x>=8 && x+static_cast<int>(w)<=312 && y>=62 && y+static_cast<int>(h)<=270,"die within control");
            require(colors<=16 && n==(w*h+1)/2 && transparent==-1,"opaque indexed die tile");
            if (ui.expect_large_d8 && colors==8 && (w==32 || w==64)) {
                require(x==128 && w==64 && h==64 && ui.tiles<6,"one centered large die per pose");
                const auto& pose=dice::geometry::tumble[2][ui.tiles];
                for(unsigned py=0;py<32;++py) for(unsigned px=0;px<32;++px) {
                    const auto pair=pose[py*16+px/2];
                    const auto expected=(px&1) ? pair&15 : pair>>4;
                    require(packed[py*64+px]==expected*17,"rendered the selected D8 artwork");
                }
            }
            for(unsigned i=0;i<w*h;++i) {
                const auto index=(i%2) ? packed[i/2]&15U : packed[i/2]>>4U;
                require(index<colors,"valid die palette index");
                ui.pixels[(y+i/w)*320+x+i%w]=palette[index];
            }
            if ((w==32 || w==64) && colors==8) ++ui.tiles;
            else ++ui.resting_tiles;
            return CALC_OK;
        };
        display.present=[](void* p)->CalcResult{
            auto& ui=*static_cast<Ui*>(p);
            if (ui.cancel_refill && ui.collected_since_present) return CALC_ERROR_EXIT_REQUESTED;
            ui.collected_since_present=false;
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
        files.replace=[](void* p,const char*,std::size_t,const void* data,std::size_t n)->CalcResult{auto& ui=*static_cast<Ui*>(p);if(ui.fail_save)return CALC_ERROR_IO;const auto* b=static_cast<const std::uint8_t*>(data);ui.file.assign(b,b+n);++ui.saves;return CALC_OK;};
        CalcSecureRandomApi random{};random.struct_size=sizeof(random);random.context=this;
        random.fill=[](void* p,void* out,std::size_t n)->CalcResult{
            auto& ui=*static_cast<Ui*>(p);
            require(n==24 && !ui.collected_since_present,"one hardware entropy block between OS checkpoints");
            ui.collected_since_present=true;
            if(ui.fail_random)return CALC_ERROR_IO;
            ui.elapsed_ms+=ui.fill_delay_ms;
            for(unsigned i=0;i<n;++i)static_cast<std::uint8_t*>(out)[i]=static_cast<std::uint8_t>(120+ui.random_calls*24+i);
            ++ui.random_calls;
            return CALC_OK;
        };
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
    require(ui.clears==1 && state.current.count==20 && state.current.total==193,"typing/roll partial redraw and individual results");
    require(!ui.file.empty(),"history saved");
    ui.capture("20d20");
    ui.events.clear();ui.key(CALC_KEY_FUNCTION_7);ui.key(CALC_KEY_CONFIRM);
    for(unsigned i=0;i<30;++i)ui.key(CALC_KEY_DOWN);
    require(ui.run()==CALC_OK && ui.random_calls==1 && ui.drawn.find("#20   D20 = 9")!=std::string::npos,"text-only 20D20 uses one block; saved detail consumes none");
    ui.capture("20d20-details");
    auto saves=ui.saves;
    ui.events.clear();ui.type("?");ui.key(CALC_KEY_MENU);
    for(auto key:{CALC_KEY_FUNCTION_2,CALC_KEY_FUNCTION_3,CALC_KEY_FUNCTION_4,CALC_KEY_FUNCTION_5,CALC_KEY_FUNCTION_6})ui.key(key);
    require(ui.run()==CALC_OK && ui.saves==saves+6 && state.history.count==7,"six shortcuts commit exactly six rolls, including F1 from Help");
    constexpr std::string_view newest_first[]{"1D4","1D12","1D10","1D8","1D6","1D20"};
    for(unsigned i=0;i<6;++i)require(state.history.rolls[i].text()==newest_first[i],"shortcut rolls the matching expression");
    saves=ui.saves;
    ui.events.clear();ui.key(CALC_KEY_FUNCTION_2);ui.key(CALC_KEY_CONFIRM);ui.type("+2");ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && ui.saves==saves+3 && state.current.text()=="1D6+2" && state.history.rolls[1].text()=="1D6","shortcut expression stays focused for reroll and editing");
    saves=ui.saves;
    ui.events.clear();ui.erase();ui.type("2D8");
    for(unsigned i=0;i<5;++i)ui.key(CALC_KEY_TAB);
    ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && ui.saves==saves+1 && state.current.text()=="1D20","focused D20 button replaces draft and rolls once");
    ui.capture("single-d20");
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
        std::string body;
        for(unsigned page=0;page<a.pages;++page) {
            std::array<std::uint8_t,1000> buf;
            unsigned length{};
            require(catalog.page(a,page,buf,length),"decode every article page");
            require(std::count(buf.begin(),buf.begin()+length,'\n')<20,"page height");
            body.append(reinterpret_cast<const char*>(buf.data()),length);
            body.push_back('\n');
        }
        if (a.title.view()=="Bard") {
            const auto& bard=body;
            require(bard.find("Bardic Inspiration")!=bard.npos && bard.find("Spellcasting")!=bard.npos &&
                bard.find("Features by class level")!=bard.npos && bard.find("College of Lore")!=bard.npos,
                "bard joins traits, subclass and level features");
            require(bard.find(a.year==2014 ? "Song of Rest" : "Words of Creation")!=bard.npos &&
                bard.find(a.year==2014 ? "Words of Creation" : "Song of Rest")==bard.npos,"edition-specific bard");
        }
        if (a.title.view()=="Bard Spell Slots") {
            require(body.find("3  4 2 -")!=body.npos && body.find("4  4 3 -")!=body.npos,
                    "bard slot table distinguishes class level and spell level");
            require(companion::current_article_id(a.year==2014 ? 0xf3abd611u : 0xe4d74547u)==a.id,
                    "old second-level slot bookmark resolves to its class and edition");
        }
        if (a.title.view()=="Greater Invisibility" && a.year==2024)
            require(body.find("Invisible condition")!=body.npos,"spell includes its effect");
        if (a.title.view()=="Experience Points by Challenge Rating" && a.year==2014)
            require(body.find("1/8: 25")!=body.npos,"fractional challenge rating retains slash");
        if (a.title.view()=="Cat" && a.year==2014)
            require(body.find("slashing damage")!=body.npos && body.find("thunder")==body.npos &&
                    body.find("Legendary action cost")==body.npos,"ordinary claws have one authoritative damage type");
        if (a.title.view()=="Grappler" && a.year==2014) {
            std::replace(body.begin(),body.end(),'\n',' ');
            require(body.find("another grapple check")!=body.npos,"2014 pin uses a grapple check");
        }
        if (a.title.view()=="Augury" && a.year==2024)
            require(body.find("25+ GP")!=body.npos && body.find("Material consumed: Yes")==body.npos,
                    "material cost does not imply consumption");
    }
    require(catalog.search("Bard Spell Slots",nullptr,companion::matches,found) && found==2,"one Bard slot table per edition");
    for (unsigned year : {2014u,2024u}) {
        companion::Article result;
        require(catalog.search("",nullptr,companion::matches,found,year,"Creature") &&
                found==(year==2014 ? 325u : 331u),"all SRD creatures in the selected edition");
        for (unsigned i=0;i<found;++i)
            require(catalog.get(companion::matches[i],result) && result.year==year &&
                    result.category.view()=="Creature","manual contains only matching creature stat blocks");
        require(catalog.search("Bard Spell Slots",nullptr,companion::matches,found,year) && found==1 &&
                catalog.get(companion::matches[0],result) && result.year==year,"title and edition intersect");
    }
    {
        auto manual = std::make_unique<Ui>();
        for(unsigned i=0;i<3;++i) manual->key(CALC_KEY_DOWN);
        manual->key(CALC_KEY_CONFIRM); manual->type("aboleth");
        manual->key(CALC_KEY_MENU); manual->key(CALC_KEY_MENU);
        manual->key(CALC_KEY_CONFIRM); manual->key(CALC_KEY_CONFIRM);
        manual->key(CALC_KEY_FUNCTION_4);
        require(manual->run(&resources)==CALC_OK && manual->drawn.find("MONSTER MANUAL")!=manual->drawn.npos &&
                manual->drawn.find("CR 10   AC 17   HP 150")!=manual->drawn.npos &&
                manual->drawn.find("F4 Remove bookmark")!=manual->drawn.npos,
                "open, search, filter and bookmark a 2024 stat block in the manual");
        manual->capture("aboleth-2024");
    }
    {
        auto fixture = std::make_unique<Ui>();
        auto& filtered = *fixture;
        filtered.key(CALC_KEY_DOWN); filtered.key(CALC_KEY_CONFIRM);
        filtered.type("Bard Spell Slots"); filtered.key(CALC_KEY_MENU);
        filtered.key(CALC_KEY_MENU); filtered.key(CALC_KEY_CONFIRM); filtered.key(CALC_KEY_CONFIRM);
        filtered.key(CALC_KEY_FUNCTION_4); filtered.key(CALC_KEY_BACK); filtered.key(CALC_KEY_BACK);
        filtered.key(CALC_KEY_DOWN); filtered.key(CALC_KEY_CONFIRM);
        filtered.key(CALC_KEY_MENU); filtered.key(CALC_KEY_MENU);
        require(filtered.run(&resources)==CALC_OK && filtered.drawn.find("2024 / Class table")!=filtered.drawn.npos &&
                filtered.drawn.find("F1: 2014 rules")!=filtered.drawn.npos &&
                filtered.drawn.find("No matching bookmarks")!=filtered.drawn.npos,
                "edition filter applies typed search, carries into bookmarks and cycles from either list");
    }
    {
        Ui reader;
        reader.key(CALC_KEY_DOWN); reader.key(CALC_KEY_CONFIRM);
        reader.type("Bard Spell Slots"); reader.key(CALC_KEY_CONFIRM); reader.key(CALC_KEY_CONFIRM);
        require(reader.run(&resources)==CALC_OK && reader.drawn.find("Level  1 2 3")!=reader.drawn.npos,
                "slot table headings visible in article reader");
        reader.capture("bard-spell-slots");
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
    require(state.history.count==1 && ui.random_calls==1 && state.current.count==2,"one committed outcome");
    ui.capture("toss-settled");
    ui.capture_toss=false;
    ui.events.clear(); ui.erase(); ui.type("7D7"); ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && ui.tiles==6 && state.current.count==7 && ui.drawn.find("Rolling D7")!=ui.drawn.npos && ui.drawn.find("7 DICE")!=ui.drawn.npos,
        "large custom pool has a bounded preview and complete results");
    ui.events.clear(); ui.key(CALC_KEY_CONFIRM); ui.key(CALC_KEY_FUNCTION_7);
    require(ui.run()==CALC_OK && ui.tiles==1 && ui.drawn.find("ROLL HISTORY")!=ui.drawn.npos,
        "history immediately interrupts a toss");
    ui.events.clear(); ui.erase(); ui.type("2+3"); ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && !ui.tiles && state.current.total==5,"arithmetic skips the toss");
    ui.expect_large_d8=true;
    ui.events.clear(); ui.erase(); ui.type("2D20+4D8"); ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK && ui.tiles==6 && ui.drawn.find("Rolling D8")!=ui.drawn.npos &&
            state.current.count==6,"D8 majority animates even when D20 comes first");
}

void repeated_roll_tests() {
    Ui repeated;
    repeated.erase(); repeated.type("D4");
    for (unsigned i=0;i<96;++i) repeated.key(CALC_KEY_CONFIRM);
    require(repeated.run()==CALC_OK && repeated.random_calls==1,"96 individual D4 rolls consume exactly one hardware block");
    repeated.key(CALC_KEY_CONFIRM);
    const auto before=repeated.random_calls;
    require(repeated.run()==CALC_OK && repeated.random_calls==before+2,"97 D4 rolls cross the block boundary once");
}

void large_roll_tests() {
    for (const auto count : {5U,6U,20U,64U}) {
        Ui ui;
        ui.animate=true;
        ui.fill_delay_ms=2;
        ui.erase(); ui.type(std::to_string(count)+"D20"); ui.key(CALC_KEY_CONFIRM);
        require(ui.run()==CALC_OK && state.current.count==count && state.history.count==1,"large roll committed");
        require(ui.random_calls==(count==64 ? 2U : 1U),"packed faces and visible colors share hardware blocks");
        require(ui.timing_log.find("dice rng_us="+std::to_string(ui.random_calls*2000)+"\n")!=std::string::npos &&
                ui.timing_log.find("dice history_us=")!=std::string::npos &&
                ui.timing_log.find("dice toss_elapsed_us=")!=std::string::npos &&
                ui.timing_log.find("dice settled_draw_us=")!=std::string::npos,"timing separates RNG, history, toss and final draw");
        require(ui.tiles==6*(count<=5 ? count : 1U),"exactly one animated die per pose above five");
        if(count==5)require(ui.resting_tiles==6,"one resting tile per die plus splash");
        if(count==6)require(ui.resting_tiles==7,"six resting dice still drawn");
        unsigned sum=0;
        for (unsigned i=0;i<count;++i) sum+=state.current.dice[i].face;
        require(state.current.total==sum && !ui.file.empty(),"saved sum agrees with all faces");
    }
    Ui ui;
    ui.erase(); ui.type("D6"); ui.key(CALC_KEY_CONFIRM);
    require(ui.run()==CALC_OK,"seed saved history");
    const auto saved=ui.file;
    ui.events.clear(); ui.erase(); ui.type("64D1000"); ui.key(CALC_KEY_CONFIRM);
    ui.cancel_refill=true;
    require(ui.run()==CALC_OK && ui.file==saved && state.history.count==1,"exit during refill preserves prior history");
    ui.cancel_refill=false;
    require(ui.run()==CALC_OK && state.current.count==64 && state.history.count==2,"full two-byte dice pool");
}

}
int main(int argc,char** argv){if(argc>1)capture_root=argv[1];fairness_tests();engine_tests();toss_selection_tests();ui_tests();animation_tests();repeated_roll_tests();large_roll_tests();companion_tests();std::cout<<"Dice, Companion navigation, title search, article decoding and persistent bookmarks passed.\n";}
