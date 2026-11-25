#include "app/network_time.hpp"
#include "app/wifi_store.hpp"

#include <pico/cyw43_arch.h>
#include <pico/time.h>

#include <lwip/apps/sntp.h>
#include <lwip/dhcp.h>
#include <lwip/dns.h>
#include <netif/ppp/ppp_opts.h>  // Completes lwIP's internal timeout-count formula.

// Enforce the upstream SNTP timer requirement in every firmware using this
// service, even if a future target supplies a different lwipopts.h.
static_assert(MEMP_NUM_SYS_TIMEOUT >= LWIP_NUM_SYS_TIMEOUT_INTERNAL + 1,
              "NetworkTime requires one SNTP timer beyond lwIP's core timers");

#include <ff.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <cstdio>
#include <cstring>
#include <new>

namespace calc::app {
namespace {

constexpr std::size_t maximum_network_config_size = 1'536U;

}  // namespace

NetworkTime* NetworkTime::active_{};
network::Config NetworkTime::config_{};
struct NetworkTime::ScanData {
    wifi::ScanResults results;
    std::uint64_t deadline{};
};

NetworkTime::NetworkTime(WallClock& wall_clock) : wall_clock_(wall_clock) {}

NetworkTime::~NetworkTime() {
    if (active_ != this) return;
    cyw43_arch_lwip_begin();
    if (active_ == this) active_ = nullptr;
    if (sntp_started_) {
        sntp_stop();
    }
    cyw43_arch_lwip_end();
    delete scan_.load();
}

bool NetworkTime::load_config() {
    config_ = {};
    FIL file{};
    const FRESULT open_result = f_open(&file, "0:/picoos/wifi.cfg", FA_READ);
    if (open_result == FR_NO_FILE || open_result == FR_NO_PATH) return false;
    if (open_result != FR_OK || f_size(&file) > maximum_network_config_size) {
        if (open_result == FR_OK) static_cast<void>(f_close(&file));
        config_error_ = network::ConfigError::too_large;
        return false;
    }
    std::array<char, maximum_network_config_size> bytes{};
    UINT count{};
    const FRESULT read_result = f_read(&file, bytes.data(), static_cast<UINT>(bytes.size()), &count);
    const FRESULT close_result = f_close(&file);
    if (read_result != FR_OK || close_result != FR_OK) {
        std::fill(bytes.begin(), bytes.end(), '\0');
        config_error_ = network::ConfigError::malformed;
        return false;
    }
    config_error_ = network::parse_config(std::span<const char>(bytes.data(), count), config_);
    std::fill(bytes.begin(), bytes.end(), '\0');
    return config_error_ == network::ConfigError::none;
}

bool NetworkTime::start_from_sd(const bool radio_ready, const bool storage_ready) {
    // One owner starts this service once, before handing polling to its task.
    if (initialized_) return true;
    if (!radio_ready || !storage_ready) {
        status_ = NetworkTimeStatus::disabled;
        return false;
    }
    const bool legacy = load_config();
    if(config_.ntp_server[0]=='\0')std::copy_n("pool.ntp.org",13,config_.ntp_server.begin());
    std::array<std::uint8_t,wifi::encoded_size> bytes{};
    std::size_t size{};
    const auto loaded=WifiStore::load(nullptr,bytes.data(),bytes.size(),size);
    writable_=loaded==CALC_ERROR_NOT_FOUND ||
        (loaded==CALC_OK && wifi::decode(std::span(bytes).first(size),profiles_));
    if(loaded==CALC_OK && writable_ && size==wifi::legacy_encoded_size){
        if(!wifi::encode(profiles_,bytes) || WifiStore::replace(nullptr,bytes.data(),bytes.size())!=CALC_OK)
            writable_=false;
    }
    if(loaded==CALC_ERROR_NOT_FOUND && legacy){
        wifi::Profile first{};first.ssid=config_.ssid;first.password=config_.password;
        if(wifi::put(profiles_,0,first)!=wifi::Error::none)profiles_={};
        // Persist the import before treating the new file as authoritative.
        if(!wifi::encode(profiles_,bytes) || WifiStore::replace(nullptr,bytes.data(),bytes.size())!=CALC_OK)
            writable_=false;
    }
    bytes.fill(0);
    initialized_=true;
    if(!writable_){status_=NetworkTimeStatus::disabled;return true;}
    active_profiles_=profiles_;
    active_ = this;
    permitted_=active_profiles_.enabled && active_profiles_.count;
    const auto now=time_us_64()/1'000U;
    time_window_until_=now+60'000U;next_time_sync_=now+6ULL*60*60*1000;
    last_demand_=now;
    attempt_index_=active_profiles_.preferred;
    if(active_profiles_.enabled && active_profiles_.count)connect(time_us_64()/1'000U);
    // This is configuration availability, not the outcome of the first join.
    // Providers must survive a transient startup failure and query wifi_ready().
    return true;
}

void NetworkTime::connect(const std::uint64_t now) {
    if(!active_profiles_.enabled || !active_profiles_.count){
        link_phase_=LinkPhase::disabled;status_=NetworkTimeStatus::disabled;return;
    }
    ensure_station();
    attempt_index_=static_cast<std::uint8_t>(attempt_index_%active_profiles_.count);
    config_.ssid=active_profiles_.profiles[attempt_index_].ssid;
    config_.password=active_profiles_.profiles[attempt_index_].password;
    current_profile_.store(attempt_index_);
    connected_ip_=active_profiles_.profiles[attempt_index_].ip;
    cyw43_arch_lwip_begin();
    auto* interface=&cyw43_state.netif[CYW43_ITF_STA];
    dhcp_stop(interface);
    ip4_addr_t ip{},mask{},gateway{};
    ip_addr_t dns{};IP_SET_TYPE_VAL(dns,IPADDR_TYPE_V4);
    if(!connected_ip_.dhcp){
        const auto& a=connected_ip_.address;const auto& m=connected_ip_.mask;
        const auto& g=connected_ip_.gateway;const auto& d=connected_ip_.dns;
        IP4_ADDR(&ip,a[0],a[1],a[2],a[3]);IP4_ADDR(&mask,m[0],m[1],m[2],m[3]);
        IP4_ADDR(&gateway,g[0],g[1],g[2],g[3]);IP4_ADDR(ip_2_ip4(&dns),d[0],d[1],d[2],d[3]);
    }
    netif_set_addr(interface,&ip,&mask,&gateway);
    for(u8_t i=0;i<DNS_MAX_SERVERS;++i)dns_setserver(i,&dns);
    const err_t addressing=connected_ip_.dhcp?dhcp_start(interface):static_cast<err_t>(ERR_OK);
    cyw43_arch_lwip_end();
    if(addressing!=ERR_OK){backoff(now);return;}
    const std::uint32_t authentication = config_.password[0] == '\0'
                                             ? CYW43_AUTH_OPEN
                                             : CYW43_AUTH_WPA2_MIXED_PSK;
    const int result = cyw43_arch_wifi_connect_async(
        config_.ssid.data(), config_.password[0] == '\0' ? nullptr : config_.password.data(),
        authentication);
    status_ = result == 0 ? NetworkTimeStatus::connecting : NetworkTimeStatus::failed;
    link_phase_ = LinkPhase::connecting;
    deadline_ms_ = now + 30'000U;
    if (result != 0) backoff(now);
}

void NetworkTime::stop_link() {
    cyw43_arch_lwip_begin();
    dhcp_stop(&cyw43_state.netif[CYW43_ITF_STA]);
    if (sntp_started_) sntp_stop();
    sntp_started_ = false;
    pending_ = false;
    // Cancel an incomplete DHCP/join attempt before the next bounded attempt.
    static_cast<void>(cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA));
    cyw43_arch_lwip_end();
}

void NetworkTime::backoff(const std::uint64_t now) {
    stop_link();
    link_phase_ = LinkPhase::backoff;
    status_ = NetworkTimeStatus::failed;
    deadline_ms_ = now + retry_ms_;
    retry_ms_ = std::min<std::uint32_t>(retry_ms_ * 2U, 30'000U);
    ++disconnects_;
    if(active_profiles_.count)attempt_index_=static_cast<std::uint8_t>((attempt_index_+1U)%active_profiles_.count);
}

void NetworkTime::start_sntp() {
    cyw43_arch_lwip_begin();
    sntp_setoperatingmode(SNTP_OPMODE_POLL);
    sntp_setservername(0, config_.ntp_server.data());
    sntp_init();
    cyw43_arch_lwip_end();
    sntp_started_ = true;
    status_ = NetworkTimeStatus::awaiting_time;
}

void NetworkTime::poll() {
    // Wired-only profiles (and failed radio/SD startup) have no CYW43 async
    // context. Maintenance still runs for the RTC, but must not take its lock.
    if(!initialized_) {
        standby_ready_.store(standby_requested_.load());
        return;
    }
    const auto now = time_us_64() / 1'000U;
    if(standby_requested_.load()) {
        // Do not run a scan or reconnect/time-sync window while asleep.
        // Existing workers must finish before the foreground requests this.
        if(scan_busy()) { static_cast<void>(poll_scan(now)); return; }
        if(!standby_ready_.load()) {
            if(station_enabled_) {
                stop_link(); cyw43_arch_disable_sta_mode(); station_enabled_=false;
                ++disconnects_;
            }
            link_phase_=LinkPhase::disabled;
            status_=permitted_.load()?NetworkTimeStatus::idle:NetworkTimeStatus::disabled;
            time_window_until_=0;
            standby_ready_.store(true);
        }
        return;
    }
    standby_ready_.store(false);
    if(poll_scan(now))return;
    if(apply_request(now))return;
    if(reconnect_requested_.load())time_window_until_=now+60'000U;
    if(poll_demand(now))return;
    if (link_phase_ == LinkPhase::disabled) return;
    if (reconnect_requested_.exchange(false)) {
        backoff(now);
        return;
    }
    if (link_phase_ == LinkPhase::backoff) {
        if (now >= deadline_ms_) connect(now);
        return;
    }
    cyw43_arch_lwip_begin();
    const int link = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);
    cyw43_arch_lwip_end();
    if (link_phase_ == LinkPhase::connecting) {
        if (link == CYW43_LINK_UP) {
            link_phase_ = LinkPhase::online;
            retry_ms_ = 2'000U;
            start_sntp();
        } else if (link < 0 || now >= deadline_ms_) {
            backoff(now);
            return;
        }
    } else if (link != CYW43_LINK_UP) {
        backoff(now);
        return;
    }
    if (!sntp_started_) return;
    cyw43_arch_lwip_begin();
    const bool pending = pending_;
    const std::uint32_t seconds = pending_seconds_;
    const std::uint32_t microseconds = pending_microseconds_;
    pending_ = false;
    cyw43_arch_lwip_end();
    if (pending) {
        if (wall_clock_.set_network(seconds, microseconds * 1'000U) == CALC_OK) {
            status_ = NetworkTimeStatus::synchronized;
            ++synchronizations_;time_window_until_=0;next_time_sync_=now+6ULL*60*60*1000;
        } else status_ = NetworkTimeStatus::failed;
    }
}

CalcResult NetworkTime::save_profiles(const wifi::Catalog& catalog, unsigned command) {
    if(!writable_ || !initialized_)return CALC_ERROR_IO;
    if(request_.load(std::memory_order_acquire)!=0 || scan_busy())return CALC_ERROR_RESOURCE_BUSY;
    std::array<std::uint8_t,wifi::encoded_size> bytes{};
    if(!wifi::encode(catalog,bytes))return CALC_ERROR_INVALID_ARGUMENT;
    const auto result=WifiStore::replace(nullptr,bytes.data(),bytes.size());
    bytes.fill(0);
    if(result!=CALC_OK)return result;
    profiles_=catalog;
    request_.store(command,std::memory_order_release);
    return CALC_OK;
}
CalcResult NetworkTime::select_profile(std::size_t index) {
    if(!initialized_ || !writable_)return CALC_ERROR_IO;
    if(index>=profiles_.count || !profiles_.enabled)return CALC_ERROR_INVALID_STATE;
    if(request_.load(std::memory_order_acquire)!=0 || scan_busy())return CALC_ERROR_RESOURCE_BUSY;
    request_.store(static_cast<unsigned>(index)+2U,std::memory_order_release);
    return CALC_OK;
}
bool NetworkTime::apply_request(std::uint64_t now) {
    const auto command=request_.load(std::memory_order_acquire);
    if(!command)return false;
    // Only maintenance mutates the working catalog, connection and SNTP state.
    active_profiles_=profiles_;
    permitted_=active_profiles_.enabled && active_profiles_.count;
    time_window_until_=now+60'000U;last_demand_=now;
    bool keep=false;
    auto reconnect_index=command>=2 ? static_cast<std::uint8_t>(command-2) : active_profiles_.preferred;
    if(command==1 && active_profiles_.enabled && link_phase_==LinkPhase::online){
        for(std::size_t i=0;i<active_profiles_.count;++i){
            const auto& p=active_profiles_.profiles[i];
            if(p.ssid==config_.ssid){
                // Editing the active network reconnects that network, even if
                // another saved network is marked preferred for startup.
                reconnect_index=static_cast<std::uint8_t>(i);
                keep=p.password==config_.password && p.ip==connected_ip_;
                if(keep){attempt_index_=reconnect_index;current_profile_=static_cast<unsigned>(i);}
                break;
            }
        }
    }
    if(!keep){
        stop_link();++disconnects_;retry_ms_=2'000;
        attempt_index_=reconnect_index;
        connect(now);
    }
    request_.store(0,std::memory_order_release);
    return true;
}
void NetworkTime::describe(char* output,std::size_t size) const {
    const auto index=current_profile_.load();
    const auto pending=request_.load();
    const bool connected=initialized_ && writable_ && !pending && profiles_.enabled &&
        profiles_.count && wifi_ready();
    const char* message=!initialized_ ? "RADIO OR SD UNAVAILABLE" : !writable_ ? "PROFILE FILE ERROR - NOT OVERWRITTEN" :
        pending ? "APPLYING WI-FI SETTINGS" : !profiles_.enabled ? "WI-FI OFF" :
        !profiles_.count ? "NO SAVED NETWORKS" : connected ? "CONNECTED" :
        status()==NetworkTimeStatus::idle ? "IDLE - CONNECTS WHEN NEEDED" :
        status()==NetworkTimeStatus::failed ? "RETRYING SAVED NETWORKS" : "CONNECTING";
    const bool show_name=initialized_ && writable_ && profiles_.enabled && !pending && index<profiles_.count;
    if(connected){
        cyw43_arch_lwip_begin();
        char address[16]{};ip4addr_ntoa_r(netif_ip4_addr(&cyw43_state.netif[CYW43_ITF_STA]),address,sizeof(address));
        cyw43_arch_lwip_end();
        std::snprintf(output,size,"CONNECTED %s%s%.20s",address,show_name?" : ":"",show_name?profiles_.profiles[index].ssid.data():"");return;
    }
    std::snprintf(output,size,"%s%s%.32s",message,show_name?": ":"",show_name?profiles_.profiles[index].ssid.data():"");
}
wifi::Backend NetworkTime::wifi_settings() {
    return {this,&profiles_,
        [](void* c,const wifi::Catalog& p){return static_cast<NetworkTime*>(c)->save_profiles(p);},
        [](void* c,std::size_t i){return static_cast<NetworkTime*>(c)->select_profile(i);},
        [](void* c,char* s,std::size_t n){static_cast<NetworkTime*>(c)->describe(s,n);},
        [](void* c){return static_cast<NetworkTime*>(c)->request_scan();},
        [](void* c,wifi::ScanResults& r){static_cast<NetworkTime*>(c)->scan_results(r);},
        [](void* c,const wifi::Catalog& p,std::size_t i) -> CalcResult {
            if(i>=p.count || !p.enabled)return CALC_ERROR_INVALID_STATE;
            return static_cast<NetworkTime*>(c)->save_profiles(p,static_cast<unsigned>(i)+2U);
        }};
}

bool NetworkTime::scan_busy() const {
    auto* scan=scan_.load(std::memory_order_acquire);
    if(!scan)return false;
    cyw43_arch_lwip_begin();
    const bool busy=scan->results.phase==wifi::ScanPhase::queued || scan->results.phase==wifi::ScanPhase::running;
    cyw43_arch_lwip_end();
    return busy;
}
CalcResult NetworkTime::request_scan() {
    if(!initialized_ || !writable_ || !profiles_.enabled)return CALC_ERROR_INVALID_STATE;
    if(request_.load(std::memory_order_acquire)!=0)return CALC_ERROR_RESOURCE_BUSY;
    auto* scan=scan_.load(std::memory_order_acquire);
    if(!scan){
        scan=new(std::nothrow) ScanData{};
        if(!scan)return CALC_ERROR_NO_SPACE;
        scan_.store(scan,std::memory_order_release);
    }
    cyw43_arch_lwip_begin();
    const bool busy=scan->results.phase==wifi::ScanPhase::queued || scan->results.phase==wifi::ScanPhase::running ||
        cyw43_wifi_scan_active(&cyw43_state);
    if(!busy){scan->results={};scan->results.phase=wifi::ScanPhase::queued;}
    cyw43_arch_lwip_end();
    return busy ? CALC_ERROR_RESOURCE_BUSY : CALC_OK;
}
void NetworkTime::scan_results(wifi::ScanResults& results) const {
    auto* scan=scan_.load(std::memory_order_acquire);
    cyw43_arch_lwip_begin();
    results=scan ? scan->results : wifi::ScanResults{};
    cyw43_arch_lwip_end();
}
bool NetworkTime::poll_scan(std::uint64_t now) {
    auto* scan=scan_.load(std::memory_order_acquire);
    if(!scan)return false;
    cyw43_arch_lwip_begin();
    auto& phase=scan->results.phase;
    if(phase==wifi::ScanPhase::queued){
        // Preserve a healthy connection; suspend an unfinished join while scanning.
        if(link_phase_==LinkPhase::connecting){stop_link();link_phase_=LinkPhase::backoff;deadline_ms_=now;}
        ensure_station();last_demand_=now;
        cyw43_wifi_scan_options_t options{};
        phase=wifi::ScanPhase::running;scan->deadline=now+30'000U;
        const int result=cyw43_wifi_scan(&cyw43_state,&options,this,
            [](void* context,const cyw43_ev_scan_result_t* result) -> int {
                // Driver callbacks hold the same radio lock. After destruction
                // active_ is null; the stale callback never dereferences context.
                if(active_!=context || !result)return 0;
                auto* state=active_->scan_.load(std::memory_order_acquire);
                if(state && state->results.phase==wifi::ScanPhase::running && result->ssid_len<=32)
                    wifi::observe(state->results,{reinterpret_cast<const char*>(result->ssid),result->ssid_len},result->rssi,result->auth_mode);
                return 0;
            });
        if(result!=0)phase=wifi::ScanPhase::failed;
    }else if(phase==wifi::ScanPhase::running){
        if(!cyw43_wifi_scan_active(&cyw43_state))phase=wifi::ScanPhase::ready;
        else if(now>=scan->deadline)phase=wifi::ScanPhase::failed;
    }
    const bool busy=phase==wifi::ScanPhase::running;
    if(busy)last_demand_=now;
    cyw43_arch_lwip_end();
    return busy;
}

bool NetworkTime::wifi_ready() const {
    const auto current = status();
    // A failed clock update is not a lost Wi-Fi link. Raw TCP/printing must
    // remain usable when the radio is up but time synchronization has failed.
    if (current == NetworkTimeStatus::disabled || current == NetworkTimeStatus::idle) return false;
    cyw43_arch_lwip_begin();
    const bool ready = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP;
    cyw43_arch_lwip_end();
    return ready;
}

bool NetworkTime::acquire(){
    if(!initialized_)return false;
    cyw43_arch_lwip_begin();
    const bool ok=permitted_.load() && leases_.load()<32;
    if(ok)++leases_;
    cyw43_arch_lwip_end();return ok;
}
void NetworkTime::release(){
    cyw43_arch_lwip_begin();if(leases_.load())--leases_;cyw43_arch_lwip_end();
}
void NetworkTime::ensure_station(){
    if(!station_enabled_){cyw43_arch_enable_sta_mode();station_enabled_=true;}
}
bool NetworkTime::poll_demand(std::uint64_t now){
    // Same lock as acquire: a new owner cannot be admitted between the final
    // demand check and station shutdown. Do not deinitialize the shared chip.
    cyw43_arch_lwip_begin();
    if(permitted_.load() && now>=next_time_sync_){time_window_until_=now+60'000U;next_time_sync_=now+6ULL*60*60*1000;}
    const bool needed=permitted_.load() && (leases_.load()!=0 || now<time_window_until_);
    if(needed){
        last_demand_=now;
        if(link_phase_==LinkPhase::disabled)connect(now);
    }else if(station_enabled_ && (!permitted_.load() || now-last_demand_>=15'000U)){
        stop_link();cyw43_arch_disable_sta_mode();station_enabled_=false;
        link_phase_=LinkPhase::disabled;status_=permitted_.load()?NetworkTimeStatus::idle:NetworkTimeStatus::disabled;
        ++disconnects_;
    }
    const bool idle=link_phase_==LinkPhase::disabled;
    cyw43_arch_lwip_end();return idle;
}
CalcResult NetworkTime::wait_ready(const std::atomic_bool* cancelled){
    const auto started=time_us_64();
    while(!wifi_ready()){
        if(cancelled && cancelled->load())return CALC_ERROR_CANCELLED;
        if(!available())return CALC_ERROR_INVALID_STATE;
        if(time_us_64()-started>=30'000'000ULL)return CALC_ERROR_TIMEOUT;
        sleep_ms(5);
    }
    return CALC_OK;
}

void NetworkTime::receive_time(const std::uint32_t seconds,
                               const std::uint32_t microseconds) {
    if (active_ == nullptr || microseconds >= 1'000'000U) return;
    active_->pending_seconds_ = seconds;
    active_->pending_microseconds_ = microseconds;
    active_->pending_ = true;
}

}  // namespace calc::app

extern "C" void picoos_sntp_set_system_time(const std::uint32_t seconds,
                                             const std::uint32_t microseconds) {
    calc::app::NetworkTime::receive_time(seconds, microseconds);
}
