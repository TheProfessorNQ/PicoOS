#include "app/wall_clock.hpp"
#include <picoos/stm32/f103_rtc.hpp>
#include "app/network_time.hpp"
#include "app/wifi_store.hpp"
#include "app/clock_validation.hpp"
#include <pico/aon_timer.h>
#include <pico/cyw43_arch.h>
#include <lwip/apps/sntp.h>
#include <lwip/dns.h>
#include <cstdio>
#include <ff.h>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <thread>

namespace {
void require(bool ok,const char* message) {
    if(!ok){std::cerr<<message<<'\n';std::exit(1);}
}
timespec hardware_time{};
bool running{}, fail_read{}, fail_write{};
unsigned timer_writes{}, starts{}, stops{}, timer_reads{}, fail_read_at{};
int lock_depth{};
bool radio_lock_available=true;
std::uint64_t now_ms{};
int link_state=CYW43_LINK_UP, connect_result{};
unsigned joins{}, leaves{};
std::array<ip_addr_t,DNS_MAX_SERVERS> dns_servers{};
bool profile_file{},profile_write_fail{};
std::array<std::uint8_t,calc::wifi::encoded_size> profile_bytes{};
std::string joined_ssid;
bool scanning{};int scan_start_error{};
int (*scan_callback)(void*,const cyw43_ev_scan_result_t*){};
void* scan_context{};
constexpr std::string_view config="ssid=clock-test\npassword=\n";
CalcWallClock read(calc::app::WallClock& clock) {
    CalcWallClock value{sizeof(CalcWallClock),0U,0,0U,0};
    require(clock.api()->wall_clock(clock.api()->context,&value)==CALC_OK,"clock read");
    return value;
}
}
bool aon_timer_is_running(){return running;}
bool aon_timer_set_time(const timespec* value){
    if(fail_write)return false;
    hardware_time=*value;++timer_writes;return true;
}
bool aon_timer_start(const timespec* value){
    if(!aon_timer_set_time(value))return false;
    running=true;return true;
}
bool aon_timer_get_time(timespec* value){
    ++timer_reads;
    if(fail_read || (fail_read_at && timer_reads==fail_read_at))return false;
    *value=hardware_time;return true;
}
Cyw43State cyw43_state{};
void netif_set_addr(netif* n,const ip4_addr_t* ip,const ip4_addr_t* mask,const ip4_addr_t* gw){
    require(lock_depth>0,"interface addressing under lock");n->ip=*ip;n->mask=*mask;n->gateway=*gw;
}
void dhcp_stop(netif* n){require(lock_depth>0,"DHCP stop under lock");n->dhcp=false;}
err_t dhcp_start(netif* n){require(lock_depth>0,"DHCP start under lock");n->dhcp=true;return ERR_OK;}
void dns_setserver(u8_t i,const ip_addr_t* dns){require(lock_depth>0,"DNS under lock");dns_servers.at(i)=*dns;}
char* ip4addr_ntoa_r(const ip4_addr_t* ip,char* out,int size){
    std::snprintf(out,static_cast<std::size_t>(size),"%u.%u.%u.%u",ip->bytes[0],ip->bytes[1],ip->bytes[2],ip->bytes[3]);return out;
}
void cyw43_arch_lwip_begin(){require(radio_lock_available,"uninitialized radio must not acquire lwIP lock");++lock_depth;}
void cyw43_arch_lwip_end(){require(lock_depth>0,"balanced network lock");--lock_depth;}
void cyw43_arch_enable_sta_mode(){}
void cyw43_arch_disable_sta_mode(){link_state=0;}
std::uint64_t time_us_64(){return now_ms*1'000U;}
void sleep_ms(std::uint32_t duration){now_ms+=duration;}
int cyw43_arch_wifi_connect_async(const char* ssid,const char*,std::uint32_t){joined_ssid=ssid;++joins;return connect_result;}
int cyw43_tcpip_link_status(Cyw43State*,int){require(lock_depth>0,"link read under lock");return link_state;}
int cyw43_wifi_leave(Cyw43State*,int){require(lock_depth>0,"leave under lock");++leaves;link_state=0;return 0;}
bool cyw43_wifi_scan_active(Cyw43State*){require(lock_depth>0,"scan state under radio lock");return scanning;}
int cyw43_wifi_scan(Cyw43State*,cyw43_wifi_scan_options_t*,void* context,int(*callback)(void*,const cyw43_ev_scan_result_t*)){
    require(lock_depth>0,"scan start under radio lock");scan_context=context;scan_callback=callback;
    scanning=scan_start_error==0;return scan_start_error;
}
void sntp_setoperatingmode(std::uint8_t){require(lock_depth>0,"SNTP configured under lock");}
void sntp_setservername(std::uint8_t,char*){}
void sntp_init(){++starts;}
void sntp_stop(){++stops;}
FRESULT f_open(FIL*,const char* path,unsigned){return std::string_view(path)=="0:/picoos/wifi.cfg"?FR_OK:FR_NO_FILE;}
FRESULT f_close(FIL*){return FR_OK;}
FSIZE_t f_size(FIL*){return static_cast<FSIZE_t>(config.size());}
FRESULT f_read(FIL*,void* out,UINT size,UINT* count){
    *count=static_cast<UINT>(std::min<std::size_t>(size,config.size()));
    std::copy_n(config.data(),*count,static_cast<char*>(out));return FR_OK;
}

CalcResult calc::app::WifiStore::load(void*,void* out,std::size_t capacity,std::size_t& size){
    size=0;if(!profile_file)return CALC_ERROR_NOT_FOUND;
    if(capacity!=profile_bytes.size())return CALC_ERROR_IO;
    std::copy(profile_bytes.begin(),profile_bytes.end(),static_cast<std::uint8_t*>(out));size=capacity;return CALC_OK;
}
CalcResult calc::app::WifiStore::replace(void*,const void* data,std::size_t size){
    if(profile_write_fail || size!=profile_bytes.size())return CALC_ERROR_IO;
    std::copy_n(static_cast<const std::uint8_t*>(data),size,profile_bytes.begin());profile_file=true;return CALC_OK;
}
int main(){
    using calc::app::NetworkTime;
    calc::app::WallClock clock;
    {
        radio_lock_available=false;
        NetworkTime absent(clock);
        require(!absent.start_from_sd(false,true),"missing radio rejected");
        absent.poll();
        NetworkTime::Lease denied;
        require(!denied.acquire(absent),"no demand lease on uninitialized radio");
        absent.request_reconnect();absent.poll();
        absent.request_standby(true);absent.poll();
        require(absent.standby_ready(),"absent radio does not block standby");
        absent.request_standby(false);absent.poll();
        require(!absent.standby_ready() && !absent.available(),"absent radio stays unavailable after wake");
        radio_lock_available=true;
    }
    require(clock.set_utc_offset(-300)==CALC_OK,"configure offset before time is known");
    CalcWallClock unknown{sizeof(CalcWallClock),0U,0,0U,0};
    require(clock.api()->wall_clock(clock.api()->context,&unknown)==CALC_ERROR_WOULD_BLOCK &&
            unknown.flags==CALC_WALL_CLOCK_NONE && timer_writes==0,"timezone does not invent time");
    require(calc::app::run_clock_validation(clock)==CALC_ERROR_WOULD_BLOCK,
            "diagnostic rejects unknown time");
    {
        NetworkTime network(clock);
        require(network.start_from_sd(true,true),"network setup with fake radio/config");
        network.poll();
        require(starts==1,"SNTP starts after link up");
        NetworkTime::receive_time(1'700'000'000U,123'456U);
        network.poll();
        auto value=read(clock);
        const auto source=CALC_WALL_CLOCK_KNOWN | CALC_WALL_CLOCK_NETWORK_SYNCHRONIZED;
        require(value.unix_seconds==1'700'000'000 && value.nanoseconds==123'456'000 &&
                value.utc_offset_minutes==-300 && value.flags==source,"first sync keeps saved offset");
        const auto writes=timer_writes;
        require(clock.set_utc_offset(-30)==CALC_OK,"live negative half-hour timezone");
        value=read(clock);
        require(value.utc_offset_minutes==-30 && value.flags==source &&
                value.unix_seconds==1'700'000'000 && value.nanoseconds==123'456'000 &&
                timer_writes==writes,"timezone edit preserves UTC, fraction, source and timer");
        NetworkTime::receive_time(1'700'000'020U,999'999U);
        require(clock.set_utc_offset(345)==CALC_OK,"timezone changes while SNTP callback queued");
        network.poll();
        value=read(clock);
        require(value.utc_offset_minutes==345 && value.unix_seconds==1'700'000'020 &&
                value.nanoseconds==999'999'000 && value.flags==source,"queued sync uses current offset");
        const auto diagnostic_writes=timer_writes;
        require(calc::app::run_clock_validation(clock)==CALC_OK &&
                read(clock).utc_offset_minutes==345 && timer_writes==diagnostic_writes,
                "physical diagnostic restores offset without timer writes");
        fail_read_at=timer_reads+2;
        require(calc::app::run_clock_validation(clock)==CALC_ERROR_IO,"diagnostic reports timer failure");
        fail_read_at=0;
        require(clock.set_network(value.unix_seconds,value.nanoseconds)==CALC_OK &&
                read(clock).utc_offset_minutes==345,"diagnostic restores original offset on failure too");
        require(clock.set_utc_offset(841)==CALC_ERROR_INVALID_ARGUMENT &&
                clock.set_utc_offset(-841)==CALC_ERROR_INVALID_ARGUMENT &&
                read(clock).utc_offset_minutes==345,"invalid timezone preserves existing value");
        NetworkTime::receive_time(1'700'000'099U,1'000'000U);
        network.poll();
        require(read(clock).unix_seconds==1'700'000'020,"invalid SNTP fraction ignored");
        require(clock.set_manual(1'700'000'050,25U,0)==CALC_OK,"manual date/time entry");
        const auto manual_writes=timer_writes;
        require(clock.set_utc_offset(-840)==CALC_OK && clock.set_utc_offset(840)==CALC_OK,
                "both timezone limits accepted");
        value=read(clock);
        require(value.flags==(CALC_WALL_CLOCK_KNOWN | CALC_WALL_CLOCK_MANUALLY_SET) &&
                value.nanoseconds==25U && timer_writes==manual_writes,"manual source also preserved");
        fail_write=true;
        require(clock.set_network(1'700'000'060,0U)==CALC_ERROR_IO &&
                read(clock).unix_seconds==1'700'000'050,"failed timer update preserves prior state");
        NetworkTime::receive_time(1'700'000'060U,0U);network.poll();
        require(network.status()==calc::app::NetworkTimeStatus::failed && network.wifi_ready(),
                "clock synchronization failure must not hide a live Wi-Fi connection");
        fail_write=false;fail_read=true;
        require(clock.api()->wall_clock(clock.api()->context,&unknown)==CALC_ERROR_IO,
                "timer read failure invalidates time");
        fail_read=false;
        require(clock.set_utc_offset(-30)==CALC_OK &&
                clock.api()->wall_clock(clock.api()->context,&unknown)==CALC_ERROR_WOULD_BLOCK,
                "timezone does not make failed clock known");
        NetworkTime::receive_time(1'700'000'070U,0U);network.poll();
        require(read(clock).utc_offset_minutes==-30 && read(clock).flags==source,
                "resynchronization retains current timezone");
    }
    require(stops==1 && lock_depth==0,"network cleanup");
    {
        NetworkTime network(clock);
        connect_result=-1;
        require(network.start_from_sd(true,true),"join failure retains configured providers");
        NetworkTime::Lease ongoing;require(ongoing.acquire(network),"keep retry test demand active");
        require(!network.wifi_ready(),"failed join is not ready");
        auto count=joins;
        now_ms=1'999;network.poll();require(joins==count,"no retry storm");
        now_ms=2'000;network.poll();require(joins==++count,"first retry at two seconds");
        now_ms=5'999;network.poll();require(joins==count,"backoff doubles");
        now_ms=6'000;connect_result=0;network.poll();require(joins==++count,"retry accepted");
        now_ms=35'999;network.poll();require(joins==count,"DHCP attempt bounded but not premature");
        now_ms=36'000;network.poll();require(network.status()==calc::app::NetworkTimeStatus::failed,"hung join times out");
        now_ms=44'000;network.poll();require(joins==++count,"retry after DHCP timeout");
        link_state=CYW43_LINK_UP;network.poll();require(network.wifi_ready() && starts==2,"recovery restarts SNTP");
        NetworkTime::receive_time(1'700'001'000U,0U);
        link_state=0;network.poll();
        require(!network.wifi_ready() && stops==2,"link loss stops SNTP");
        now_ms=46'000;network.poll();require(joins==++count,"successful join resets backoff");
        link_state=CYW43_LINK_UP;network.poll();
        require(read(clock).unix_seconds==1'700'000'070,"stale queued time discarded on loss");
        NetworkTime::receive_time(1'700'002'000U,0U);network.poll();
        require(read(clock).unix_seconds==1'700'002'000 && read(clock).utc_offset_minutes==-30,"time sync after reconnection");
        link_state=-1;network.poll();
        connect_result=-1;
        // Repeated errors eventually cap at 30 seconds, without tight loops.
        now_ms=48'000;network.poll();
        now_ms=52'000;network.poll();
        now_ms=60'000;network.poll();
        now_ms=76'000;network.poll();count=joins;
        now_ms=105'999;network.poll();require(joins==count,"backoff cap delay");
        now_ms=106'000;network.poll();require(joins==count+1,"backoff caps at thirty seconds");
    }
    require(lock_depth==0 && leaves>0,"recovery locks balanced");
    // Actual NetworkTime implementation: multi-profile update handoff, fallbacks,
    // edits while online, explicit selection, durable failure and authoritative empty file.
    connect_result=0;link_state=CYW43_LINK_UP;
    {
        NetworkTime network(clock);require(network.start_from_sd(true,true),"profile boot");network.poll();
        auto backend=network.wifi_settings();auto next=*backend.catalog;
        require(next.count==1 && next.profiles[0].ssid[0]=='c',"old wifi.cfg imported once");
        calc::wifi::Profile home{};std::copy_n("home",4,home.ssid.begin());std::copy_n("password8",9,home.password.begin());
        require(calc::wifi::put(next,1,home)==calc::wifi::Error::none,"add home alongside work");
        auto count=joins;
        require(backend.save(backend.context,next)==CALC_OK,"persist multiple networks");
        require(backend.save(backend.context,next)==CALC_ERROR_RESOURCE_BUSY,"single mailbox prevents overwrite race");
        network.poll();require(joins==count && network.wifi_ready(),"adding profile does not disconnect live work network");
        require(backend.connect(backend.context,1)==CALC_OK,"manual select home");network.poll();
        require(joined_ssid=="home","explicit selected profile attempted");
        link_state=-1;network.poll();now_ms+=2'000;network.poll();
        require(joined_ssid=="clock-test","failed home falls back to another saved profile");
        link_state=CYW43_LINK_UP;network.poll();
        next=*backend.catalog;next.preferred=1;
        profile_write_fail=true;
        require(backend.save(backend.context,next)==CALC_ERROR_IO && backend.catalog->preferred==0,"failed durable write preserves live catalog");
        profile_write_fail=false;
        require(backend.save(backend.context,next)==CALC_OK,"preferred persists");network.poll();
        count=leaves;
        require(backend.scan(backend.context)==CALC_OK,"scan queued without blocking foreground");
        require(backend.connect(backend.context,0)==CALC_ERROR_RESOURCE_BUSY,"scan owns radio while queued");
        network.poll();require(scanning && leaves==count,"online scan preserves current link");
        cyw43_ev_scan_result_t ap{};ap.ssid_len=4;std::copy_n("home",4,ap.ssid);ap.rssi=-40;ap.auth_mode=5;
        cyw43_arch_lwip_begin();scan_callback(scan_context,&ap);cyw43_arch_lwip_end();
        scanning=false;network.poll();calc::wifi::ScanResults results{};
        backend.scan_results(backend.context,results);
        require(results.phase==calc::wifi::ScanPhase::ready && results.count==1 && results.networks[0].rssi==-40,"completed scan publishes real results");
        require(backend.scan(backend.context)==CALC_OK,"scan can restart");network.poll();now_ms+=30'001;network.poll();
        backend.scan_results(backend.context,results);require(results.phase==calc::wifi::ScanPhase::failed,"scan deadline bounds UI wait");
        require(backend.scan(backend.context)==CALC_ERROR_RESOURCE_BUSY,"timed-out driver not reused while still scanning");scanning=false;
        scan_start_error=-1;require(backend.scan(backend.context)==CALC_OK,"queue failed-start test");network.poll();
        backend.scan_results(backend.context,results);require(results.phase==calc::wifi::ScanPhase::failed,"driver scan failure reported");scan_start_error=0;
        require(backend.save_connect(backend.context,*backend.catalog,0)==CALC_OK,"save and connect publishes one command");network.poll();
        require(joined_ssid=="clock-test","save and connect selected requested network");
        link_state=CYW43_LINK_UP;network.poll();
        next=*backend.catalog;
        next.profiles[0].ip={false,{192,168,2,17},{255,255,255,0},{192,168,2,1},{192,168,2,1}};
        count=joins;
        require(backend.save(backend.context,next)==CALC_OK,"save current static address");network.poll();
        require(joins==count+1 && !cyw43_state.netif[0].dhcp &&
                cyw43_state.netif[0].ip.bytes==next.profiles[0].ip.address &&
                dns_servers[0].ip.bytes==next.profiles[0].ip.dns,"static change reconnects and applies interface/DNS");
        link_state=CYW43_LINK_UP;network.poll();
        next=*backend.catalog;next.profiles[1].ip={false,{192,0,2,10},{255,255,255,0},{},{}};
        count=joins;require(backend.save(backend.context,next)==CALC_OK,"edit other profile addressing");network.poll();
        require(joins==count && cyw43_state.netif[0].ip.bytes==next.profiles[0].ip.address,
                "other profile addressing does not disconnect or replace current interface");
        next=*backend.catalog;next.profiles[0].ip.dhcp=true;
        require(backend.save(backend.context,next)==CALC_OK,"restore DHCP");network.poll();
        require(cyw43_state.netif[0].dhcp && cyw43_state.netif[0].ip.bytes==calc::network::Ipv4{} &&
                dns_servers[0].ip.bytes==calc::network::Ipv4{},"DHCP clears old static interface and DNS");
        link_state=CYW43_LINK_UP;network.poll();
        next=*backend.catalog;next.enabled=false;
        require(backend.save(backend.context,next)==CALC_OK,"disable persisted");
        char description[80]{};backend.status(backend.context,description,sizeof(description));
        require(!std::string_view(description).starts_with("CONNECTED"),"pending disable must not display connected");
        network.poll();
        backend.status(backend.context,description,sizeof(description));
        require(std::string_view(description)=="WI-FI OFF","disabled status takes priority over address");
        require(!network.wifi_ready(),"disable disconnects");
        next=*backend.catalog;next.enabled=true;
        require(backend.save(backend.context,next)==CALC_OK,"enable persisted");network.poll();
        require(joined_ssid=="home","enable tries preferred first");
        next={};require(backend.save(backend.context,next)==CALC_OK,"forget all saved profiles");network.poll();
        require(!network.wifi_ready(),"empty catalog disconnects");
    }
    {
        NetworkTime network(clock);const auto count=joins;
        require(network.start_from_sd(true,true) && network.profiles().count==0 && joins==count,
                "saved empty catalog does not resurrect legacy credentials");
        auto b=network.wifi_settings();auto next=*b.catalog;calc::wifi::Profile p{};std::copy_n("new",3,p.ssid.begin());
        require(calc::wifi::put(next,0,p)==calc::wifi::Error::none && b.save(b.context,next)==CALC_OK,"first setup without boot config");
        network.poll();require(joined_ssid=="new","first profile connects without reboot");
        NetworkTime::Lease retained;require(retained.acquire(network),"standby with a retained demand owner");
        network.request_standby(true);
        require(!network.standby_ready(),"standby request is not an early acknowledgement");
        network.poll();require(network.standby_ready() && !network.wifi_ready(),"maintenance disables station before ack");
        const auto before_sleep=joins;
        now_ms+=9ULL*60*60*1000;network.poll();
        require(joins==before_sleep,"no periodic NTP wake or reconnect during nine-hour standby");
        network.request_standby(false);network.poll();
        require(!network.standby_ready() && joins>before_sleep,"demand can reconnect after resume");
    }
    profile_bytes[20]^=1;
    {
        NetworkTime network(clock);const auto count=joins;require(network.start_from_sd(true,true),"corrupt store keeps provider setup available");
        require(joins==count && !network.wifi_ready(),"corrupt store never falls back to stale wifi.cfg");
        const auto b=network.wifi_settings();require(b.save(b.context,{})==CALC_ERROR_IO,"corrupt file not silently overwritten");
    }
    // Real WallClock locking with concurrent app reads, UI timezone edits and
    // background SNTP writes. AON stub state is protected by that same lock.
    std::thread reader([&]{for(unsigned i=0;i<10'000;++i){
        const auto v=read(clock);
        require(v.nanoseconds<1'000'000'000U && v.utc_offset_minutes>=-840 &&
                v.utc_offset_minutes<=840,"concurrent clock snapshot remains valid");
    }});
    std::thread writer([&]{for(unsigned i=0;i<10'000;++i)
        require(clock.set_network(1'700'003'000+i,i*100U)==CALC_OK,"background clock update");});
    for(unsigned i=0;i<10'000;++i)
        require(clock.set_utc_offset(i%2 ? -300 : 345)==CALC_OK,"concurrent offset update");
    reader.join();writer.join();
    {
        struct Rtc {
            picoos::stm32::HardwareRtcSnapshot value{1'795'300'000U, true, false, 1};
            unsigned sets{}; bool online{true}, fail_set{};
            calc::app::ControllerClockIo io() { return {this,
                [](void* c, picoos::stm32::HardwareRtcSnapshot& out) {
                    auto& self = *static_cast<Rtc*>(c); out = self.value; return self.online;
                }, [](void* c, std::uint32_t seconds) {
                    auto& self = *static_cast<Rtc*>(c); ++self.sets;
                    if (self.fail_set) return false;
                    self.value.seconds = seconds; self.value.pending = true; self.value.valid = false;
                    return true;
                }}; }
        } rtc;
        calc::app::WallClock restored;
        require(restored.set_saved(1'700'000'000, -300) == CALC_OK, "saved manual fallback");
        require(!restored.controller_sync_pending(),"old saved time must not block shutdown or overwrite RTC");
        now_ms += 1000; restored.sync_controller(rtc.io());
        require(read(restored).unix_seconds == rtc.value.seconds && read(restored).utc_offset_minutes == -300 &&
            rtc.sets == 0, "retained hardware time replaces old saved time without re-seeding RTC");
        require(restored.set_saved(1'600'000'000, 0) == CALC_OK && read(restored).unix_seconds == rtc.value.seconds,
            "late SD does not replace restored time");
        require(restored.set_network(1'800'000'000, 0) == CALC_OK, "fresh network time");
        require(restored.controller_sync_pending(),"fresh time must be retained before shutdown");
        now_ms += 1000; restored.sync_controller(rtc.io());
        require(rtc.sets == 1 && rtc.value.pending, "network queues controller write");
        require(restored.controller_sync_pending(),"write acknowledgement alone cannot allow shutdown");
        now_ms += 1000; restored.sync_controller(rtc.io());
        require(rtc.sets == 1, "pending write not resent");
        rtc.value.pending = false; rtc.value.valid = true;
        now_ms += 1000; restored.sync_controller(rtc.io());
        now_ms += 1000; restored.sync_controller(rtc.io());
        require(rtc.sets == 1, "readback confirms seed, no periodic flash-like rewrites");
        require(!restored.controller_sync_pending(),"confirmed RTC readback releases shutdown barrier");
        require(restored.set_manual(1'800'000'020, 0, -300) == CALC_OK, "fresh manual time");
        rtc.fail_set = true; now_ms += 1000; restored.sync_controller(rtc.io());
        require(restored.controller_sync_pending(),"failed RTC write keeps the shutdown barrier");
        rtc.fail_set = false; now_ms += 1000; restored.sync_controller(rtc.io());
        require(rtc.sets == 3 && rtc.value.seconds == 1'800'000'020, "failed RTC write retries without reverting OS time");
        calc::app::WallClock unseeded;
        rtc.value = {}; now_ms += 1000; unseeded.sync_controller(rtc.io());
        CalcWallClock v{sizeof(CalcWallClock),0,0,0,0};
        require(unseeded.api()->wall_clock(unseeded.api()->context,&v) == CALC_ERROR_WOULD_BLOCK,
            "invalid hardware time never invents wall time");
    }
    {
        // A successful boot sync releases radio demand; live users retain it.
        profile_file=false;profile_write_fail=false;now_ms=0;link_state=CYW43_LINK_UP;connect_result=0;
        NetworkTime network(clock);require(network.start_from_sd(true,true),"demand setup");network.poll();
        NetworkTime::receive_time(1'800'100'000U,0);network.poll();
        now_ms=15'001;network.poll();
        require(network.status()==calc::app::NetworkTimeStatus::idle && !network.wifi_ready() && network.available(),"synced idle Wi-Fi powers down but remains available");
        NetworkTime::Lease tcp,print;
        require(tcp.acquire(network),"first network owner");network.poll();
        link_state=CYW43_LINK_UP;network.poll();
        require(network.wifi_ready() && print.acquire(network),"on-demand join and concurrent print owner");
        tcp.reset();now_ms+=60'000;network.poll();require(network.wifi_ready(),"another owner's live operation prevents idle shutdown");
        print.reset();now_ms+=15'001;network.poll();require(!network.wifi_ready(),"last release permits station shutdown");
        require(tcp.acquire(network),"second wake");network.poll();
        std::atomic_bool cancel{true};require(network.wait_ready(&cancel)==CALC_ERROR_CANCELLED,"worker association cancellation");tcp.reset();
        now_ms+=90'000;network.poll();require(!network.wifi_ready(),"failed joins do not retry forever without demand");
        auto settings=network.wifi_settings();require(settings.scan(settings.context)==CALC_OK,"scan while idle");
        network.poll();require(scanning,"idle scan wakes station");scanning=false;network.poll();
        now_ms+=15'001;network.poll();require(!network.wifi_ready(),"scan completion releases station");
        const auto before=joins;now_ms=6ULL*60*60*1000+1;network.poll();require(joins>before,"bounded periodic time-sync wake");
    }
    std::cout<<"Real firmware wall-clock/network-time regression checks passed\n";
}

