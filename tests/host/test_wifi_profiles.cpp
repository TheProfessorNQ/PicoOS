#include <calc/wifi_ui.hpp>
#include <calc/sha256.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
namespace {
void require(bool value,const char* why){if(!value){std::cerr<<why<<'\n';std::exit(1);}}
calc::wifi::Profile profile(std::string_view ssid,std::string_view pass="password8"){
    calc::wifi::Profile p{};std::copy(ssid.begin(),ssid.end(),p.ssid.begin());std::copy(pass.begin(),pass.end(),p.password.begin());return p;
}
CalcInputEvent key(std::uint32_t k,std::uint32_t mods=0){return {sizeof(CalcInputEvent),CALC_INPUT_EVENT_KEY_DOWN,k,mods,0,0};}
CalcInputEvent letter(char c){return {sizeof(CalcInputEvent),CALC_INPUT_EVENT_TEXT,0,0,static_cast<unsigned char>(c),0};}
struct Fixture {
    calc::wifi::Catalog catalog{};bool fail{};unsigned clears{},rectangles{},saves{};
    bool can_scan{};calc::wifi::ScanResults scanned{};unsigned connects{};
    std::vector<std::string> text;
    calc::wifi::Backend backend(){return {this,&catalog,
        [](void* c,const calc::wifi::Catalog& next) -> CalcResult {auto& f=*static_cast<Fixture*>(c);if(f.fail)return CALC_ERROR_IO;f.catalog=next;++f.saves;return CALC_OK;},
        [](void*,std::size_t) -> CalcResult {return CALC_OK;},
        [](void*,char* p,std::size_t n){std::snprintf(p,n,"TEST NETWORK STATUS");},
        [](void* c) -> CalcResult {auto& f=*static_cast<Fixture*>(c);if(!f.can_scan)return CALC_ERROR_UNSUPPORTED;f.scanned={};f.scanned.phase=calc::wifi::ScanPhase::running;return CALC_OK;},
        [](void* c,calc::wifi::ScanResults& r){r=static_cast<Fixture*>(c)->scanned;},
        [](void* c,const calc::wifi::Catalog& next,std::size_t index) -> CalcResult {auto& f=*static_cast<Fixture*>(c);if(index>=next.count)return CALC_ERROR_INVALID_ARGUMENT;f.catalog=next;++f.saves;++f.connects;return CALC_OK;}};}
    CalcDisplayApi display(){CalcDisplayApi d{};d.struct_size=sizeof(d);d.context=this;d.width=320;d.height=320;
        d.clear=[](void* c,CalcColor) -> CalcResult {++static_cast<Fixture*>(c)->clears;return CALC_OK;};
        d.fill_rectangle=[](void* c,std::int32_t,std::int32_t,std::uint32_t,std::uint32_t,CalcColor) -> CalcResult {++static_cast<Fixture*>(c)->rectangles;return CALC_OK;};
        d.draw_text=[](void* c,std::int32_t,std::int32_t,const char* t,std::size_t n,CalcColor,std::uint32_t) -> CalcResult {static_cast<Fixture*>(c)->text.emplace_back(t,n);return CALC_OK;};
        d.present=[](void*) -> CalcResult {return CALC_OK;};return d;}
};
}
int main(){using namespace calc::wifi;
    Catalog c{};require(put(c,0,profile("Work"))==Error::none && put(c,1,profile("Home"))==Error::none,"keep multiple profiles");
    require(put(c,2,profile("Work"))==Error::duplicate && c.count==2,"duplicate SSID rejected without changes");
    require(put(c,2,profile("bad","short"))==Error::password,"short protected password rejected");
    require(put(c,2,profile("Open",""))==Error::none,"explicit open profile supported");c.preferred=1;
    c.profiles[0].ip={false,{192,168,2,237},{255,255,255,0},{192,168,2,1},{192,168,2,1}};
    require(validate(c)==Error::none && c.profiles[1].ip.dhcp,"address settings belong to each network");
    std::array<std::uint8_t,encoded_size> bytes{};require(encode(c,bytes),"encode");
    Catalog loaded{};require(decode(bytes,loaded)&&loaded==c,"byte format roundtrip");
    for(std::size_t i=0;i<bytes.size();++i){auto corrupt=bytes;corrupt[i]^=1;require(!decode(corrupt,loaded),"each changed byte rejected");}
    require(!decode(std::span(bytes).first(bytes.size()-1),loaded),"truncation rejected");
    auto reserved=bytes;reserved[11]=1;auto digest=calc::capp::sha256(std::span(reserved).first(encoded_size-32));std::copy(digest.begin(),digest.end(),reserved.end()-32);
    require(!decode(reserved,loaded),"reserved bytes rejected even with matching digest");
    std::array<std::uint8_t,legacy_encoded_size> old{};
    const std::array<std::uint8_t,8> old_magic{'P','W','I','F','I',1,0,0};
    std::copy(old_magic.begin(),old_magic.end(),old.begin());old[8]=1;old[10]=1;
    const auto old_profile=profile("Existing","Secret123");
    std::copy(old_profile.ssid.begin(),old_profile.ssid.end(),old.begin()+16);
    std::copy(old_profile.password.begin(),old_profile.password.end(),old.begin()+49);
    const auto old_hash=calc::capp::sha256(std::span(old).first(old.size()-32));std::copy(old_hash.begin(),old_hash.end(),old.end()-32);
    require(decode(old,loaded) && loaded.profiles[0]==old_profile && loaded.profiles[0].ip.dhcp,"legacy credentials explicitly migrate to DHCP");
    old[49]^=1;require(!decode(old,loaded),"corrupt migration refuses damaged credentials");
    auto invalid=c.profiles[0];invalid.ip.mask={255,0,255,0};require(validate(invalid)==Error::address,"noncontiguous subnet rejected");
    invalid=c.profiles[0];invalid.ip.gateway={10,0,0,1};require(validate(invalid)==Error::address,"off-subnet gateway rejected");
    require(forget(c,0)&&c.preferred==0&&text(c.profiles[0].ssid)=="Home","delete adjusts preferred without changing survivor");
    while(c.count<maximum_profiles){const auto name="Network"+std::to_string(c.count);require(put(c,c.count,profile(name))==Error::none,"fill eight profiles");}
    require(put(c,c.count,profile("Overflow"))==Error::full,"full table does not replace another profile");
    require(encode(c,bytes) && decode(bytes,loaded) && loaded==c,"all eight profiles survive serialization");
    Fixture f;auto display=f.display();calc::sdk::Canvas canvas(&display);Settings ui(f.backend());
    require(ui.draw(canvas)==CALC_OK,"initial render");
    require(!ui.poll(),"unchanged poll doesn't request repaint");
    require(!ui.handle(key(CALC_KEY_CONFIRM)),"Add initially focused on empty list");ui.draw(canvas);
    ui.handle(key(CALC_KEY_CONFIRM));ui.draw(canvas); // emulator/manual fallback
    const auto clears=f.clears;
    for(char ch:std::string("Home")){ui.handle(letter(ch));ui.draw(canvas);}
    ui.handle(key(CALC_KEY_CONFIRM));
    for(char ch:std::string("Password1")){ui.handle(letter(ch));ui.draw(canvas);}
    require(f.clears==clears,"typing/focus never clears whole screen");
    for(auto& s:f.text)require(s.find("Password1")==s.npos,"password never reaches display plaintext");
    ui.handle(key(CALC_KEY_TAB));ui.handle(key(CALC_KEY_TAB));ui.handle(key(CALC_KEY_CONFIRM));
    require(f.catalog.count==1&&text(f.catalog.profiles[0].password)=="Password1","save actual password, not mask");
    ui.draw(canvas);ui.handle(key(CALC_KEY_CONFIRM)); // edit selected Home
    ui.draw(canvas);ui.handle(key(CALC_KEY_CONFIRM)); // SSID -> password
    ui.handle(key(CALC_KEY_TAB));ui.handle(key(CALC_KEY_TAB));ui.handle(key(CALC_KEY_CONFIRM));
    require(text(f.catalog.profiles[0].password)=="Password1","untouched password survives edit/save");
    ui.handle(key(CALC_KEY_CONFIRM));ui.handle(letter('x'));ui.handle(key(CALC_KEY_BACK));
    require(text(f.catalog.profiles[0].ssid)=="Home","Escape cancels unsaved SSID edit");
    require(!ui.handle(key(CALC_KEY_BACKSPACE)),"Backspace doesn't close list");
    require(ui.handle(key(CALC_KEY_BACK)),"Escape closes list");
    ScanResults scan{};
    observe(scan,"",-1,0);observe(scan,"bad\nname",-1,0);require(scan.count==0,"hidden and invalid names not selectable");
    for(unsigned i=0;i<20;++i)observe(scan,"Network"+std::to_string(i),static_cast<std::int16_t>(-90+i),5);
    require(scan.count==16 && scan.truncated && scan.networks[0].rssi==-71 && scan.networks[15].rssi==-86,"strongest sixteen retained in signal order");
    observe(scan,"Network19",-10,5);observe(scan,"Network19",-99,0);
    require(scan.count==16 && scan.networks[0].rssi==-10 && scan.networks[0].security==5,"duplicate APs preserve strongest signal/security");
    Fixture radio;radio.can_scan=true;auto rd=radio.display();calc::sdk::Canvas rc(&rd);Settings chooser(radio.backend());
    chooser.draw(rc);chooser.handle(key(CALC_KEY_CONFIRM));chooser.draw(rc);
    require(!chooser.poll(),"in-flight scan does not repaint unchanged UI");
    observe(radio.scanned,"Nearby",-30,5);radio.scanned.phase=ScanPhase::ready;
    const auto before=radio.clears;require(chooser.poll(),"scan completion requests repaint");chooser.draw(rc);
    require(radio.clears==before,"scan completion repaints list/status, not whole page");
    chooser.handle(key(CALC_KEY_CONFIRM));chooser.draw(rc);
    for(char ch:std::string("password8"))chooser.handle(letter(ch)); // password has initial focus
    chooser.handle(key(CALC_KEY_TAB));chooser.handle(key(CALC_KEY_TAB));chooser.handle(key(CALC_KEY_CONFIRM));
    require(radio.catalog.count==1 && text(radio.catalog.profiles[0].ssid)=="Nearby" &&
        text(radio.catalog.profiles[0].password)=="password8" && radio.connects==1,"scan fills SSID, focuses password and saves/connects atomically");
    const calc::network::IpSettings static_ip{false,{192,168,2,237},{255,255,255,0},{192,168,2,1},{192,168,2,1}};
    calc::network::IpEditor addresses(static_ip);
    require(addresses.draw(canvas)==CALC_OK,"address editor initial paint");
    const auto address_clears=f.clears;
    addresses.handle(letter(' '));addresses.draw(canvas);
    addresses.handle(letter(' '));addresses.draw(canvas);
    addresses.handle(key(CALC_KEY_TAB));addresses.handle(key(CALC_KEY_END));
    addresses.handle(key(CALC_KEY_BACKSPACE));addresses.handle(letter('8'));addresses.draw(canvas);
    for(int i=0;i<4;++i)addresses.handle(key(CALC_KEY_TAB));
    require(addresses.handle(key(CALC_KEY_CONFIRM))==calc::network::IpEditor::Action::accept &&
        addresses.value().address==calc::network::Ipv4{192,168,2,238} && !addresses.value().dhcp,
        "address editor accepts immediate typing and explicit save");
    require(f.clears==address_clears && static_ip.address[3]==237,"address editing repaints locally and leaves source draft unchanged");
    calc::network::IpEditor cancelled(static_ip);
    require(cancelled.handle(key(CALC_KEY_BACKSPACE))==calc::network::IpEditor::Action::none &&
        cancelled.handle(key(CALC_KEY_BACK))==calc::network::IpEditor::Action::cancel,"Backspace never cancels address editor");
    const calc::network::IpSettings isolated_ip{false,{192,168,1,237},{255,255,255,0},{},{}};
    require(calc::network::validate_ip(isolated_ip)==nullptr,"isolated static configuration needs no gateway or DNS");
    auto previous_dhcp=isolated_ip;previous_dhcp.dhcp=true;
    calc::network::IpEditor isolated_editor(previous_dhcp);
    isolated_editor.handle(letter(' ')); // disable DHCP, retaining the static draft
    for(int i=0;i<5;++i)isolated_editor.handle(key(CALC_KEY_TAB));
    require(isolated_editor.handle(key(CALC_KEY_CONFIRM))==calc::network::IpEditor::Action::accept &&
        isolated_editor.value()==isolated_ip,"Ethernet editor saves exact .1.237 static address with zero gateway/DNS");
    struct LeaseFixture {
        calc::network::IpSettings ip{};
        calc::network::DhcpClient::Status state{calc::network::DhcpClient::State::bound,true,3600,3599,1799,0};
        calc::network::EthernetDiagnostics diagnostic{CALC_OK,4,0xbf,0,true,true,0,0,0,1,1};
        unsigned mode_requests{};
        bool fail_mode{};
    } lease;
    calc::network::IpBackend backend{&lease,&lease.ip,nullptr,
        [](void*,char* p,std::size_t n){std::snprintf(p,n,"AUTO 192.168.2.20");},
        [](void* c){return static_cast<LeaseFixture*>(c)->state;},
        [](void* c){return static_cast<LeaseFixture*>(c)->diagnostic;},
        [](void* c,calc::network::EthernetLinkMode mode) -> CalcResult {
            auto& f=*static_cast<LeaseFixture*>(c);++f.mode_requests;
            if(f.fail_mode)return CALC_ERROR_IO;
            f.diagnostic.test_mode=mode;return CALC_OK;
        }};
    calc::network::IpEditor ethernet(lease.ip,"ETHERNET IP SETTINGS",backend);
    ethernet.draw(canvas);ethernet.handle(key(CALC_KEY_MENU));ethernet.draw(canvas);
    require(std::find(f.text.begin(),f.text.end(),"ETHERNET LEASE")!=f.text.end() &&
        std::find(f.text.begin(),f.text.end(),"0d 00:59:59")!=f.text.end(),"lease page shows actual countdown");
    require(!ethernet.poll(),"unchanged lease poll does not repaint");
    const auto lease_clears=f.clears;f.text.clear();
    --lease.state.remaining_seconds;--lease.state.renew_in_seconds;
    require(ethernet.poll(),"elapsed second updates lease values");ethernet.draw(canvas);
    require(f.clears==lease_clears && std::find(f.text.begin(),f.text.end(),"Lease left")==f.text.end(),
        "countdown repaints values only, not labels or page");
    lease.state.active=false;lease.state.state=calc::network::DhcpClient::State::stopped;
    require(ethernet.poll(),"lost lease updates page");f.text.clear();ethernet.draw(canvas);
    require(std::find(f.text.begin(),f.text.end(),"--")!=f.text.end(),"lost lease clears old durations");
    ethernet.handle(key(CALC_KEY_BACKSPACE));require(!ethernet.poll(),"backspace cannot leave lease page");
    ethernet.handle(key(CALC_KEY_BACK));f.text.clear();ethernet.draw(canvas);
    require(std::find(f.text.begin(),f.text.end(),"ETHERNET IP SETTINGS")!=f.text.end() && lease.ip.dhcp,
        "Escape returns to editor without saving/reconnecting");
    ethernet.handle(key(CALC_KEY_FUNCTION_2));f.text.clear();ethernet.draw(canvas);
    require(std::find(f.text.begin(),f.text.end(),"100 Mbps FULL")!=f.text.end() &&
        std::find(f.text.begin(),f.text.end(),"04 / BF / 00")!=f.text.end(),"F2 shows raw PHY and decoded link");
    require(!ethernet.poll(),"unchanged link page does not repaint");
    const auto link_clears=f.clears;
    lease.diagnostic.phy=0xb8;lease.diagnostic.link_changes=1;
    require(ethernet.poll(),"carrier drop updates link page");f.text.clear();ethernet.draw(canvas);
    require(f.clears==link_clears && std::find(f.text.begin(),f.text.end(),"DOWN")!=f.text.end() &&
        std::find(f.text.begin(),f.text.end(),"Physical link")==f.text.end(),"link changes repaint values only");
    lease.diagnostic.result=CALC_ERROR_IO;lease.diagnostic.read_errors=1;
    ethernet.poll();f.text.clear();ethernet.draw(canvas);
    require(std::find(f.text.begin(),f.text.end(),"CHIP READ ERROR")!=f.text.end(),"failed read never presented as DOWN");
    ethernet.handle(key(CALC_KEY_FUNCTION_2));f.text.clear();ethernet.draw(canvas);
    require(std::find(f.text.begin(),f.text.end(),"ETHERNET LEASE")!=f.text.end(),"F2 switches back to lease without saving");
    ethernet.handle(key(CALC_KEY_BACK));
    require(ethernet.value()==lease.ip,"observer retains editor draft unchanged");
    ethernet.handle(key(CALC_KEY_FUNCTION_2));ethernet.draw(canvas);
    const auto mode_clears=f.clears;
    ethernet.handle(key(CALC_KEY_FUNCTION_3));f.text.clear();ethernet.draw(canvas);
    require(lease.mode_requests==0 && std::find(f.text.begin(),f.text.end(),"Apply 100 Mbps HALF? Enter")!=f.text.end(),
        "F3 stages a reversible mode choice without touching hardware");
    ethernet.handle(key(CALC_KEY_BACKSPACE));ethernet.handle(key(CALC_KEY_CONFIRM));ethernet.draw(canvas);
    require(lease.mode_requests==1 && lease.diagnostic.test_mode==calc::network::EthernetLinkMode::fixed100_half,
        "Backspace cannot cancel confirmation; explicit Enter applies mode once");
    ethernet.handle(key(CALC_KEY_FUNCTION_3));ethernet.handle(key(CALC_KEY_BACK));ethernet.draw(canvas);
    require(lease.mode_requests==1 && f.clears==mode_clears,"cancel mode choice has no side effect or full-page repaint");
    ethernet.handle(key(CALC_KEY_FUNCTION_3));ethernet.handle(key(CALC_KEY_FUNCTION_3));ethernet.handle(key(CALC_KEY_CONFIRM));
    require(lease.mode_requests==2 && lease.diagnostic.test_mode==calc::network::EthernetLinkMode::automatic,
        "F3 can cycle past10 to restore AUTO explicitly");
    lease.fail_mode=true;ethernet.handle(key(CALC_KEY_FUNCTION_3));ethernet.handle(key(CALC_KEY_CONFIRM));
    f.text.clear();ethernet.draw(canvas);
    require(std::find(f.text.begin(),f.text.end(),"MODE FAILED; REBOOT TO RESTORE")!=f.text.end() &&
        lease.diagnostic.test_mode==calc::network::EthernetLinkMode::automatic,"failed mode change visible, not claimed applied");
    std::cout<<"Wi-Fi profiles, integrity, masked editor and partial redraw checks passed\n";
}

