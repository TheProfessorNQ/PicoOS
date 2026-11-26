#include "app/w5500_backend.hpp"

#include <calc/accessory_spi.hpp>
#include <algorithm>
#include <new>

#include <pico/stdlib.h>

namespace calc::app {
namespace {
bool valid_link_mode(network::EthernetLinkMode mode) {
    return mode==network::EthernetLinkMode::automatic || mode==network::EthernetLinkMode::fixed100_half ||
        mode==network::EthernetLinkMode::fixed10_half;
}
}

struct W5500Backend::DnsState {
    W5500Backend& owner;
    CalcUdpHandle handle{};
    network::dns::Client client;
    explicit DnsState(W5500Backend& backend):owner(backend),client({this,
        [](void* p,std::uint16_t port){auto& s=*static_cast<DnsState*>(p);
            return udp_open(&s.owner,CALC_NETWORK_INTERFACE_ETHERNET,port,&s.handle);},
        [](void* p,const network::dns::Address& address,std::span<const std::uint8_t> bytes){
            auto& s=*static_cast<DnsState*>(p);CalcUdpEndpoint peer{};peer.port=53;
            std::copy(address.begin(),address.end(),peer.address);
            return udp_send(&s.owner,s.handle,&peer,bytes.data(),static_cast<std::uint32_t>(bytes.size()));},
        [](void* p,network::dns::Address& address,std::uint16_t& port,std::span<std::uint8_t> bytes,std::size_t& count){
            auto& s=*static_cast<DnsState*>(p);CalcUdpEndpoint peer{};std::uint32_t received{};
            const auto r=udp_receive(&s.owner,s.handle,&peer,bytes.data(),static_cast<std::uint32_t>(bytes.size()),&received);
            std::copy_n(peer.address,4,address.begin());port=peer.port;count=received;
            return r==CALC_ERROR_NO_SPACE?static_cast<CalcResult>(CALC_ERROR_WOULD_BLOCK):r;},
        [](void* p){auto& s=*static_cast<DnsState*>(p);if(!s.handle)return static_cast<CalcResult>(CALC_OK);
            // Retain the handle on failure; retry the owner's pending cleanup.
            const auto r=s.owner.reset_udp();if(r==CALC_OK)s.handle=0;return r;}}){}
};
W5500Backend::~W5500Backend()=default;
CalcResult W5500Backend::resolve_begin(const char* name,std::uint32_t timeout,std::uint32_t seed){
    if(dns_)return CALC_ERROR_RESOURCE_BUSY;
    poll();if(!available())return CALC_ERROR_NOT_FOUND;
    if(address_.dns==network::Ipv4{})return CALC_ERROR_NOT_FOUND;
    dns_.reset(new(std::nothrow) DnsState(*this));if(!dns_)return CALC_ERROR_OUT_OF_MEMORY;
    return dns_->client.start(name,address_.dns,static_cast<std::uint16_t>(seed),
        static_cast<std::uint16_t>(49152U|((seed>>16U)&16383U)),milliseconds(nullptr),timeout);
}
CalcResult W5500Backend::resolve_poll(std::uint8_t address[4]){
    if(!dns_)return CALC_ERROR_INVALID_STATE;
    network::dns::Address value{};const auto r=dns_->client.poll(milliseconds(nullptr),value);
    std::copy(value.begin(),value.end(),address);return r;
}
CalcResult W5500Backend::resolve_cancel(){
    if(!dns_)return CALC_OK;
    const auto r=dns_->client.cancel();if(r==CALC_OK)dns_.reset();return r;
}

W5500Backend::W5500Backend(hal::AlignedW5500Spi& spi)
    : spi_(spi), device_(spi_.interface()),
      stream_(device_, {this, milliseconds}),
      dhcp_({this,
          [](void* c,const network::Ipv4& a,std::span<const std::uint8_t> b){
              auto& self=*static_cast<W5500Backend*>(c);
              if(!self.dhcp_.leased() && self.address_.address!=network::Ipv4{}){
                  self.udp_handle_=0;
                  auto r=self.device_.close_socket(6,false);if(r==CALC_OK)self.udp_dirty_=false;
                  if(r==CALC_OK)r=self.stream_.shutdown();
                  if(r==CALC_OK)r=self.device_.clear_address();
                  if(r!=CALC_OK)return r;
                  self.address_={};
              }
              return self.device_.send_dhcp(a,b);
          },
          [](void* c,std::span<std::uint8_t> b,std::size_t& n){return static_cast<W5500Backend*>(c)->device_.receive_dhcp(b,n);}}),
      api_{static_cast<std::uint32_t>(sizeof(CalcTcpStreamApi)), this, open,
           status, write, read, close, nullptr} {}

CalcResult W5500Backend::initialize(
    const network::w5500::NetworkConfiguration& configuration,
    const std::uint32_t spi_clock_hz, const bool reset_module, const network::EthernetLinkMode mode,
    const network::Ipv4 dns) {
    if (!network::w5500::valid_network_configuration(configuration) || !valid_link_mode(mode))
        return CALC_ERROR_INVALID_ARGUMENT;
    const CalcResult cleaned = shutdown();
    if (cleaned != CALC_OK) return cleaned;
    CalcResult result = spi_.initialize(spi_clock_hz);
    if (result == CALC_OK && reset_module) result = spi_.hard_reset();
    if (result == CALC_OK) result = perform([&]{return device_.probe();});
    if (result == CALC_OK) result = perform([&]{return stream_.initialize(configuration);});
    if (result == CALC_OK) result = perform([&]{return device_.configure_phy_mode(mode);});
    if (result != CALC_OK) static_cast<void>(shutdown());
    if(result==CALC_OK)diagnostics_.test_mode=mode;
    observed_link_=false;
    configuration_=configuration;
    address_={false,configuration.ipv4_address,configuration.subnet_mask,configuration.gateway,dns};
    addressing_result_=result;
    return result;
}

CalcResult W5500Backend::initialize_dhcp(const std::array<std::uint8_t,6>& mac,const network::EthernetLinkMode mode){
    if(!valid_link_mode(mode))return CALC_ERROR_INVALID_ARGUMENT;
    auto result=shutdown();if(result!=CALC_OK)return result;
    result=spi_.initialize(1'000'000U);
    if(result==CALC_OK)result=spi_.hard_reset();
    if(result==CALC_OK)result=perform([&]{return device_.prepare_dhcp(mac);});
    if(result==CALC_OK)result=perform([&]{return device_.configure_phy_mode(mode);});
    if(result!=CALC_OK){static_cast<void>(shutdown());addressing_result_=result;return result;}
    configuration_={};configuration_.mac_address=mac;address_={};
    diagnostics_.test_mode=mode;observed_link_=false;
    dhcp_mode_=true;had_link_=false;last_poll_=0;addressing_result_=CALC_OK;
    return CALC_OK;
}
void W5500Backend::poll(){
    if(asleep_)return;
    if(!dhcp_mode_ || !spi_.healthy() || addressing_result_!=CALC_OK)return;
    const auto now=milliseconds(nullptr);if(now-last_poll_<100)return;last_poll_=now;
    const auto result=perform([&]() -> CalcResult {
        bool linked=false;auto r=device_.link_up(linked);if(r!=CALC_OK)return r;
        if(!linked){
            if(had_link_){
                dhcp_.stop();udp_handle_=0;r=device_.close_socket(6,false);if(r==CALC_OK)udp_dirty_=false;
                if(r==CALC_OK)r=stream_.shutdown();
                if(r==CALC_OK)r=device_.clear_address();
                address_={};
            }
            had_link_=false;return r;
        }
        if(!had_link_){
            dhcp_.start(configuration_.mac_address,static_cast<std::uint32_t>(now)^0x5049434fU,now);
            had_link_=true;
        }
        r=dhcp_.poll(now);if(r!=CALC_OK)return r;
        if(dhcp_.leased()){
            if(address_!=dhcp_.address()){
                const auto& ip=dhcp_.address();configuration_.ipv4_address=ip.address;
                configuration_.subnet_mask=ip.mask;configuration_.gateway=ip.gateway;
                if(address_.address!=ip.address || address_.mask!=ip.mask || address_.gateway!=ip.gateway){
                    udp_handle_=0;r=device_.close_socket(6,false);if(r==CALC_OK)udp_dirty_=false;
                    if(r==CALC_OK)r=stream_.adopt(configuration_);
                }
                if(r==CALC_OK)address_=ip;
            }
        }else if(address_.address!=network::Ipv4{}){
            udp_handle_=0;r=device_.close_socket(6,false);if(r==CALC_OK)udp_dirty_=false;
            if(r==CALC_OK)r=stream_.shutdown();
                if(r==CALC_OK)r=device_.clear_address();
                address_={};
        }
        return r;
    });
    if(result!=CALC_OK && result!=CALC_ERROR_WOULD_BLOCK){
        addressing_result_=result;dhcp_.stop();udp_handle_=0;stream_.transport_failed(result);
        // Fail closed: no foreground traffic may continue with an expired lease.
        static_cast<void>(perform([&]{return device_.clear_address();}));address_={};
    }
}

CalcResult W5500Backend::initialize_from_sd(
    WiredSettingsLoadResult& settings_result,
    const std::uint32_t spi_clock_hz) {
    network::w5500::NetworkConfiguration configuration{};
    network::IpSettings ip{};
    settings_result = load_wired_configuration(configuration,nullptr,&ip);
    switch (settings_result.status) {
        case WiredSettingsLoadStatus::ready:
            return ip.dhcp?initialize_dhcp(configuration.mac_address):initialize(configuration, spi_clock_hz,false,network::EthernetLinkMode::fixed10_half,ip.dns);
        case WiredSettingsLoadStatus::missing:
            return CALC_ERROR_NOT_FOUND;
        case WiredSettingsLoadStatus::too_large:
        case WiredSettingsLoadStatus::invalid:
            return CALC_ERROR_INVALID_ARGUMENT;
        case WiredSettingsLoadStatus::read_error:
            return CALC_ERROR_IO;
    }
    return CALC_ERROR_INVALID_STATE;
}

CalcResult W5500Backend::link_up(bool& linked) {
    linked = false;
    if (!spi_.healthy()) return CALC_ERROR_UNSUPPORTED;
    return perform([&]{return device_.link_up(linked);});
}

void W5500Backend::observe_link() {
    auto increment=[](std::uint32_t& value){if(value!=UINT32_MAX)++value;};
    diagnostics_.hard_resets=spi_.reset_requests();
    diagnostics_.soft_resets=device_.reset_requests();
    diagnostics_.phy_resets=device_.phy_reset_requests();
    network::w5500::RegisterSnapshot chip{};
    diagnostics_.result=perform([&]{return device_.inspect(chip);});
    diagnostics_.sampled=true;
    diagnostics_.version=chip.version;diagnostics_.phy=chip.phy;diagnostics_.mode=chip.mode;
    diagnostics_.registers_match=false;
    if(diagnostics_.result!=CALC_OK || chip.version!=network::w5500::chip_version){
        // Contention is neither a successful read nor proof of a bad wire.
        if(diagnostics_.result!=CALC_ERROR_WOULD_BLOCK)increment(diagnostics_.read_errors);
        observed_link_=false;return;
    }
    const bool linked=(chip.phy&1U)!=0;
    if(observed_link_ && previous_link_!=linked)increment(diagnostics_.link_changes);
    previous_link_=linked;observed_link_=true;
    diagnostics_.registers_match=chip.network.mac_address==configuration_.mac_address &&
        chip.network.ipv4_address==address_.address && chip.network.subnet_mask==address_.mask &&
        chip.network.gateway==address_.gateway && (chip.mode&0x80U)==0;
    if(!diagnostics_.registers_match)increment(diagnostics_.register_mismatches);
}

CalcResult W5500Backend::test_link_mode(network::EthernetLinkMode mode) {
    if(!valid_link_mode(mode))return CALC_ERROR_INVALID_ARGUMENT;
    if(!spi_.initialized())return CALC_ERROR_INVALID_STATE;
    // Copy before initialize/shutdown modifies the owner. Retire any TCP/UDP
    // handle and DHCP lease, then restore the SAME intended addressing mode.
    const auto configuration=configuration_;
    const auto dns=address_.dns;
    auto result=dhcp_mode_?initialize_dhcp(configuration.mac_address,mode):initialize(configuration,1'000'000U,true,mode,dns);
    addressing_result_=result;
    if(result==CALC_OK)diagnostics_.test_mode=mode;
    else {dhcp_.stop();stream_.transport_failed(result);}
    observed_link_=false;observe_link();
    return result;
}

CalcResult W5500Backend::restore_after_application() {
    const auto dns=resolve_cancel();if(dns!=CALC_OK)return dns;
    const auto udp=reset_udp();if(udp!=CALC_OK)return udp;
    return abandon_open();
}

CalcResult W5500Backend::abandon_open() {
    // Failed cleanup keeps the stream unavailable and retains its SPI owner.
    // A later reset/shutdown retries; it never publishes a fresh app handle.
    if(!spi_.initialized()) return stream_.cleanup_pending() ? CALC_ERROR_IO : CALC_OK;
    return perform([&]{return stream_.reset();});
}

CalcResult W5500Backend::shutdown() {
    const auto dns=resolve_cancel();if(dns!=CALC_OK)return dns;
    const auto udp=reset_udp();if(udp!=CALC_OK)return udp;
    dhcp_.stop();dhcp_mode_=false;had_link_=false;
    if(!spi_.initialized()) return stream_.shutdown();
    const CalcResult cleaned = perform([&]{
        const auto result=stream_.shutdown();
        return result==CALC_OK?device_.close_socket(7,false):result;
    });
    if (cleaned != CALC_OK) return cleaned;
    return spi_.close();
}

CalcResult W5500Backend::standby(bool asleep) {
    if(asleep==asleep_ || !spi_.initialized())return CALC_OK;
    if(asleep) {
        // Retire sockets and leases before stopping the PHY. No app replay.
        auto result=restore_after_application();
        if(result!=CALC_OK)return result;
        result=perform([&]() -> CalcResult {
            auto r=device_.close_socket(7,false);
            if(r==CALC_OK && dhcp_mode_)r=device_.clear_address();
            if(r==CALC_OK)r=device_.power_down_phy();
            return r;
        });
        // Even an uncertain PHY write requires a wake attempt.
        asleep_=true;dhcp_.stop();had_link_=false;
        if(dhcp_mode_)address_={};
        return result;
    }
    const auto result=perform([&]{return device_.configure_phy_mode(diagnostics_.test_mode);});
    asleep_=false;last_poll_=0;addressing_result_=result;
    // DHCP starts afresh when link returns; never reuse an expired sleep lease.
    return result;
}

CalcResult W5500Backend::recover() {
    if(!spi_.initialized()) return shutdown();
    const auto reset=spi_.hard_reset();
    if(reset!=CALC_OK) return reset;
    return shutdown();
}

std::uint64_t W5500Backend::milliseconds(void*) {
    return time_us_64() / 1'000U;
}

CalcResult W5500Backend::open(void* context,
                              const CalcTcpStreamOpenRequest* request,
                              CalcTcpStreamHandle* handle) {
    if (context == nullptr || request == nullptr || handle == nullptr)
        return CALC_ERROR_INVALID_ARGUMENT;
    *handle=CALC_INVALID_TCP_STREAM_HANDLE;
    auto& self=*static_cast<W5500Backend*>(context);
    if(self.neighbors_open_)return CALC_ERROR_RESOURCE_BUSY;
    self.poll();
    return self.perform([&]{return self.stream_.open(*request,*handle);});
}

CalcResult W5500Backend::status(void* context, const CalcTcpStreamHandle handle,
                                CalcTcpStreamStatus* status) {
    if (context == nullptr || status == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    auto& self=*static_cast<W5500Backend*>(context);
    self.poll();
    if(!self.spi_.healthy() || self.stream_.cleanup_pending()) return self.stream_.snapshot(handle,*status);
    const auto result=self.perform([&]{return self.stream_.status(handle,*status);});
    if(result!=CALC_OK && result!=CALC_ERROR_WOULD_BLOCK && !self.spi_.healthy())
        return self.stream_.snapshot(handle,*status);
    return result;
}

CalcResult W5500Backend::write(void* context, const CalcTcpStreamHandle handle,
                               const void* data, const std::size_t size,
                               std::size_t* written) {
    if (context == nullptr || written == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    *written=0;
    auto& self=*static_cast<W5500Backend*>(context);
    self.poll();
    return self.perform([&]{return self.stream_.write(handle,data,size,*written);});
}

CalcResult W5500Backend::read(void* context, const CalcTcpStreamHandle handle,
                              void* destination, const std::size_t capacity,
                              std::size_t* received) {
    if (context == nullptr || received == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    *received=0;
    auto& self=*static_cast<W5500Backend*>(context);
    self.poll();
    return self.perform([&]{return self.stream_.read(handle,destination,capacity,*received);});
}

CalcResult W5500Backend::close(void* context,
                               const CalcTcpStreamHandle handle) {
    if (context == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    auto& self=*static_cast<W5500Backend*>(context);
    return self.perform([&]{return self.stream_.close(handle);});
}

CalcResult W5500Backend::stop_neighbors() {
    if (!neighbors_open_) return CALC_OK;
    const auto r = perform([&]{return device_.close_socket(0,false);});
    if (r == CALC_OK) neighbors_open_ = neighbor_send_pending_ = false;
    return r;
}

CalcResult W5500Backend::neighbor(void* context, CalcUdpHandle handle, std::uint32_t op,
                                 std::uint8_t* ip, std::uint8_t* mac) {
    if (!context) return CALC_ERROR_INVALID_ARGUMENT;
    auto& self = *static_cast<W5500Backend*>(context);
    if (!handle || handle != self.udp_handle_) return CALC_ERROR_INVALID_ARGUMENT;
    if (op == CALC_NEIGHBOR_STOP) return self.stop_neighbors();
    const auto ready = self.udp_ready(handle);
    if (ready != CALC_OK) return ready;
    if (op == CALC_NEIGHBOR_START) {
        if (self.neighbors_open_ || self.stream_.in_use()) return CALC_ERROR_RESOURCE_BUSY;
        const auto r = self.perform([&]{
            self.neighbors_open_ = true;
            return self.device_.open_neighbors();
        });
        if (r == CALC_ERROR_RESOURCE_BUSY) self.neighbors_open_ = false;
        else if (r != CALC_OK && self.neighbors_open_) static_cast<void>(self.stop_neighbors());
        return r;
    }
    if (!self.neighbors_open_ || !ip) return CALC_ERROR_INVALID_STATE;
    if (op == CALC_NEIGHBOR_READ && mac)
        return self.perform([&]{return self.device_.read_neighbor(ip,mac);});
    if (op != CALC_NEIGHBOR_REQUEST) return CALC_ERROR_INVALID_ARGUMENT;
    return self.perform([&]() -> CalcResult {
        if (self.neighbor_send_pending_) {
            std::uint8_t flags{};
            auto r = self.device_.socket_interrupts(0,flags);
            if (r != CALC_OK) return r;
            if (!(flags & 0x18)) return CALC_ERROR_WOULD_BLOCK;
            r = self.device_.clear_socket_interrupts(0,0x18);
            if (r != CALC_OK) return r;
            self.neighbor_send_pending_ = false;
            if (flags & 0x08) return CALC_ERROR_TIMEOUT;
        }
        const auto r = self.device_.request_neighbor(self.configuration_,ip);
        if (r == CALC_OK) self.neighbor_send_pending_ = true;
        return r;
    });
}

CalcResult W5500Backend::reset_udp(){
    udp_handle_=0;
    const auto stopped = stop_neighbors();
    if (stopped != CALC_OK) return stopped;
    if(!udp_dirty_)return CALC_OK;
    const auto r=perform([&]{return device_.close_socket(6,false);});
    if(r==CALC_OK)udp_dirty_=false;
    return r;
}
CalcResult W5500Backend::udp_ready(CalcUdpHandle h){
    if(!h || h!=udp_handle_)return CALC_ERROR_INVALID_ARGUMENT;
    poll();bool linked=false;auto r=link_up(linked);
    if(r==CALC_ERROR_WOULD_BLOCK)return r;
    if(r!=CALC_OK || !linked || !available()){
        static_cast<void>(reset_udp());return r!=CALC_OK?r:static_cast<CalcResult>(CALC_ERROR_INVALID_STATE);
    }
    return CALC_OK;
}
CalcResult W5500Backend::udp_query(void* c,std::uint32_t id,CalcUdpInterface* out){
    if(!c || !out || out->struct_size<sizeof(*out) || id!=CALC_NETWORK_INTERFACE_ETHERNET)return CALC_ERROR_INVALID_ARGUMENT;
    auto& s=*static_cast<W5500Backend*>(c);s.poll();
    *out={};out->struct_size=sizeof(*out);out->interface_id=id;
    if(!s.spi_.healthy())return CALC_ERROR_UNSUPPORTED;
    bool linked=false;auto r=s.link_up(linked);if(r!=CALC_OK)return r;
    out->linked=linked;out->configured=s.available();
    std::copy(s.address_.address.begin(),s.address_.address.end(),out->address);
    std::copy(s.address_.mask.begin(),s.address_.mask.end(),out->mask);
    std::copy(s.address_.gateway.begin(),s.address_.gateway.end(),out->gateway);
    std::copy(s.configuration_.mac_address.begin(),s.configuration_.mac_address.end(),out->mac);
    return CALC_OK;
}
CalcResult W5500Backend::udp_open(void* c,std::uint32_t id,std::uint16_t port,CalcUdpHandle* h){
    if(!c || !h || id!=CALC_NETWORK_INTERFACE_ETHERNET || !port || port==68)return CALC_ERROR_INVALID_ARGUMENT;
    *h=0;auto& s=*static_cast<W5500Backend*>(c);
    if(s.udp_handle_ || s.udp_dirty_)return CALC_ERROR_RESOURCE_BUSY;
    CalcUdpInterface info{};info.struct_size=sizeof(info);auto r=udp_query(c,id,&info);
    if(r!=CALC_OK)return r;
    if(!info.linked || !info.configured)return CALC_ERROR_INVALID_STATE;
    r=s.perform([&]{s.udp_dirty_=true;return s.device_.open_udp(6,port);});
    if(r!=CALC_OK){static_cast<void>(s.reset_udp());return r;}
    if(++s.udp_generation_==0)++s.udp_generation_;
    *h=s.udp_handle_=s.udp_generation_;return CALC_OK;
}
CalcResult W5500Backend::udp_send(void* c,CalcUdpHandle h,const CalcUdpEndpoint* peer,const void* b,std::uint32_t n){
    if(!c || !peer || !b || !n || n>CALC_UDP_MAX_DATAGRAM)return CALC_ERROR_INVALID_ARGUMENT;
    auto& s=*static_cast<W5500Backend*>(c);auto r=s.udp_ready(h);if(r!=CALC_OK)return r;
    return s.perform([&]{return s.device_.send_udp(6,*peer,{static_cast<const std::uint8_t*>(b),n});});
}
CalcResult W5500Backend::udp_receive(void* c,CalcUdpHandle h,CalcUdpEndpoint* peer,void* b,std::uint32_t cap,std::uint32_t* n){
    if(!c || !peer || !b || !cap || !n)return CALC_ERROR_INVALID_ARGUMENT;
    *n=0;auto& s=*static_cast<W5500Backend*>(c);auto r=s.udp_ready(h);if(r!=CALC_OK)return r;
    std::size_t count{};r=s.perform([&]{return s.device_.receive_udp(6,*peer,{static_cast<std::uint8_t*>(b),cap},count);});
    *n=static_cast<std::uint32_t>(count);return r;
}
CalcResult W5500Backend::udp_close(void* c,CalcUdpHandle h){
    if(!c)return CALC_ERROR_INVALID_ARGUMENT;
    auto& s=*static_cast<W5500Backend*>(c);
    if(!h || h!=s.udp_handle_)return CALC_ERROR_INVALID_ARGUMENT;
    return s.reset_udp();
}

bool w5500_backend_link_probe(const bool execute) {
    if (!execute) return false;
    static hal::AlignedW5500Spi spi;
    static W5500Backend backend(spi);
    WiredSettingsLoadResult settings_result{};
    const bool success = backend.initialize_from_sd(settings_result) == CALC_OK;
    const auto cleaned = backend.shutdown();
    return success && cleaned == CALC_OK;
}

}  // namespace calc::app
