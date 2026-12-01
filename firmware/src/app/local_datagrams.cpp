#include "app/local_datagrams.hpp"
#include <calc/mdns.hpp>
#include "app/w5500_backend.hpp"
#include <pico/cyw43_arch.h>
#include <algorithm>
#include <cstring>

namespace calc::app {
namespace {
struct LwipGuard {
    LwipGuard(){cyw43_arch_lwip_begin();}
    ~LwipGuard(){cyw43_arch_lwip_end();}
};
void copy_ip(std::uint8_t* dest,const ip4_addr_t* ip) {
    std::memcpy(dest,&ip->addr,4); // lwIP stores addr in network byte order.
}
}
LocalDatagrams::LocalDatagrams(W5500Backend* wired,NetworkTime* wifi):wired_(wired),wifi_(wifi),
    api_{sizeof(CalcUdpApi),this,
    [](void* c,std::uint32_t id,CalcUdpInterface* out){return self(c).query(id,out);},
    [](void* c,std::uint32_t id,std::uint16_t p,CalcUdpHandle* out){return self(c).open(id,p,out);},
    [](void* c,CalcUdpHandle h,const CalcUdpEndpoint* dst,const void* bytes,std::uint32_t n)->CalcResult {
        return self(c).send(h,dst,bytes,n);
    },
    [](void* c,CalcUdpHandle h,CalcUdpEndpoint* from,void* bytes,std::uint32_t n,std::uint32_t* size){return self(c).receive(h,from,bytes,n,size);},
    [](void* c,CalcUdpHandle h)->CalcResult {
        auto& s=self(c);return h && h==s.handle_?s.reset_udp():static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);
    },
    [](void* c,CalcUdpHandle h,std::uint32_t op,std::uint8_t* ip,std::uint8_t* mac){return self(c).neighbor(h,op,ip,mac);}
} {}

CalcResult LocalDatagrams::send(CalcUdpHandle h,const CalcUdpEndpoint* dst,const void* bytes,std::uint32_t n) {
    if (!h || h!=handle_ || !dst || !bytes || !n || n>CALC_UDP_MAX_DATAGRAM)
        return CALC_ERROR_INVALID_ARGUMENT;
    const bool mdns=dst->port==5353 && !dst->reserved && dst->address[0]==224 &&
                    dst->address[1]==0 && dst->address[2]==0 && dst->address[3]==251;
    if(mdns && !browse_) return CALC_ERROR_UNSUPPORTED;
    if(interface_==CALC_NETWORK_INTERFACE_ETHERNET) {
        const auto* a=wired_->udp_api();return a->send(a->context,inner_,dst,bytes,n);
    }
    if(!mdns) return CALC_ERROR_UNSUPPORTED;
    if(!wifi_->wifi_ready()) return CALC_ERROR_WOULD_BLOCK;
    LwipGuard lock;
    auto& s=*wireless_;
    if(!s.socket) return CALC_ERROR_WOULD_BLOCK;
    if(s.generation!=wifi_->disconnect_count()) return CALC_ERROR_INVALID_STATE;
    auto* p=pbuf_alloc(PBUF_TRANSPORT,static_cast<u16_t>(n),PBUF_RAM);
    if(!p) return CALC_ERROR_WOULD_BLOCK;
    ip_addr_t group;IP_ADDR4(&group,224,0,0,251);
    udp_set_multicast_ttl(s.socket,255);
    const auto copied=pbuf_take(p,bytes,static_cast<u16_t>(n));
    const auto r=copied==ERR_OK ? udp_sendto_if(s.socket,p,&group,5353,&cyw43_state.netif[CYW43_ITF_STA]) : copied;
    pbuf_free(p);
    return r==ERR_OK?CALC_OK:r==ERR_MEM?CALC_ERROR_WOULD_BLOCK:CALC_ERROR_IO;
}

CalcResult LocalDatagrams::query(std::uint32_t id,CalcUdpInterface* out) {
    if (!out || out->struct_size<sizeof(*out)) return CALC_ERROR_INVALID_ARGUMENT;
    if (id==CALC_NETWORK_INTERFACE_ETHERNET) {
        if (!wired_) return CALC_ERROR_UNSUPPORTED;
        const auto* a=wired_->udp_api(); return a->query(a->context,id,out);
    }
    if (id!=CALC_NETWORK_INTERFACE_WIFI || !wifi_ || !wifi_->available()) return CALC_ERROR_UNSUPPORTED;
    *out={};out->struct_size=sizeof(*out);out->interface_id=id;
    if (!wifi_->wifi_ready()) return CALC_OK;
    LwipGuard lock;
    auto* station=&cyw43_state.netif[CYW43_ITF_STA];
    out->linked=netif_is_link_up(station)!=0;
    out->configured=out->linked && !ip4_addr_isany(netif_ip4_addr(station));
    copy_ip(out->address,netif_ip4_addr(station));copy_ip(out->mask,netif_ip4_netmask(station));
    copy_ip(out->gateway,netif_ip4_gw(station));std::copy_n(station->hwaddr,6,out->mac);
    return CALC_OK;
}

CalcResult LocalDatagrams::open(std::uint32_t id,std::uint16_t port,CalcUdpHandle* out) {
    if (!out) return CALC_ERROR_INVALID_ARGUMENT;
    *out=0; if (handle_) return CALC_ERROR_RESOURCE_BUSY;
    if (id==CALC_NETWORK_INTERFACE_ETHERNET && wired_) {
        const auto* a=wired_->udp_api();const auto r=a->open(a->context,id,port,&inner_); if (r!=CALC_OK) return r;
    } else if (id==CALC_NETWORK_INTERFACE_WIFI && port==67 && wifi_) {
        auto session=std::unique_ptr<WifiSession>(new(std::nothrow) WifiSession{});
        if (!session) return CALC_ERROR_OUT_OF_MEMORY;
        if (!session->lease.acquire(*wifi_)) return CALC_ERROR_INVALID_STATE;
        wireless_=std::move(session);
    } else return CALC_ERROR_UNSUPPORTED;
    interface_=id; if (++generation_==0) ++generation_;
    *out=handle_=generation_;return CALC_OK;
}

void LocalDatagrams::received(void* context,udp_pcb*,pbuf* packet,const ip_addr_t* source,u16_t port) {
    if (!packet) return;
    auto& s=*static_cast<WifiSession*>(context);
    const bool mdns=s.browse && port==5353;
    const auto limit=mdns?mdns::maximum_ipv4_udp_payload:CALC_UDP_MAX_DATAGRAM;
    if ((port!=68 && !mdns) || !IP_IS_V4(source) || packet->tot_len>limit || s.count==s.queue.size()) {
        if (port==68 && s.count==s.queue.size()) s.overflow=true;
        pbuf_free(packet);return;
    }
    auto& slot=s.queue[(s.head+s.count)%s.queue.size()];
    slot.data=packet;slot.from.port=port;copy_ip(slot.from.address,ip_2_ip4(source));++s.count;
}

CalcResult LocalDatagrams::receive(CalcUdpHandle h,CalcUdpEndpoint* from,void* bytes,std::uint32_t capacity,std::uint32_t* size) {
    if (!h || h!=handle_ || !from || !bytes || !capacity || !size) return CALC_ERROR_INVALID_ARGUMENT;
    *size=0;
    if (interface_==CALC_NETWORK_INTERFACE_ETHERNET) {
        const auto* a=wired_->udp_api();return a->receive(a->context,inner_,from,bytes,capacity,size);
    }
    auto& s=*wireless_;
    if (!wifi_->wifi_ready()) return s.socket?CALC_ERROR_INVALID_STATE:CALC_ERROR_WOULD_BLOCK;
    LwipGuard lock;
    if (!s.socket) {
        s.socket=udp_new_ip_type(IPADDR_TYPE_V4);
        if (!s.socket) return CALC_ERROR_OUT_OF_MEMORY;
        udp_bind_netif(s.socket,&cyw43_state.netif[CYW43_ITF_STA]);
        ip_set_option(s.socket,SOF_BROADCAST);
        if (udp_bind(s.socket,IP_ANY_TYPE,67)!=ERR_OK) { udp_remove(s.socket);s.socket=nullptr;return CALC_ERROR_RESOURCE_BUSY; }
        s.generation=wifi_->disconnect_count();
        udp_recv(s.socket,received,&s);
    } else if (s.generation!=wifi_->disconnect_count()) return CALC_ERROR_INVALID_STATE;
    if (s.overflow) { s.overflow=false;return CALC_ERROR_NO_SPACE; }
    if (!s.count) return CALC_ERROR_WOULD_BLOCK;
    auto& slot=s.queue[s.head];const auto length=slot.data->tot_len;
    if (capacity>=length) *size=pbuf_copy_partial(slot.data,bytes,length,0);
    *from=slot.from;pbuf_free(slot.data);slot={};s.head=(s.head+1)%s.queue.size();--s.count;
    return capacity<length?CALC_ERROR_NO_SPACE:*size==length?CALC_OK:CALC_ERROR_IO;
}

CalcResult LocalDatagrams::neighbor(CalcUdpHandle h,std::uint32_t op,std::uint8_t* ip,std::uint8_t* mac) {
    if (!h || h!=handle_) return CALC_ERROR_INVALID_ARGUMENT;
    if(op==CALC_NEIGHBOR_ENABLE_MDNS) {
        if(wireless_) {LwipGuard lock; wireless_->browse=true;}
        browse_=true;return CALC_OK;
    }
    if (interface_==CALC_NETWORK_INTERFACE_ETHERNET) {
        const auto* a=wired_->udp_api();return a->neighbor(a->context,inner_,op,ip,mac);
    }
    auto& s=*wireless_;
    if (op==CALC_NEIGHBOR_STOP) { s.collecting=false;return CALC_OK; }
    if (!wifi_->wifi_ready()) return CALC_ERROR_INVALID_STATE;
    LwipGuard lock;
    auto* station=&cyw43_state.netif[CYW43_ITF_STA];
    if (op==CALC_NEIGHBOR_START) { s.collecting=true;s.cache={};return CALC_OK; }
    if (!s.collecting || !ip) return CALC_ERROR_INVALID_STATE;
    if (op==CALC_NEIGHBOR_REQUEST) {
        ip4_addr_t dest;std::memcpy(&dest.addr,ip,4);
        const auto* own=netif_ip4_addr(station);const auto* mask=netif_ip4_netmask(station);
        if (!ip4_addr_net_eq(own,&dest,mask) || dest.addr==own->addr || !(dest.addr & ~mask->addr) ||
            ip4_addr_isbroadcast(&dest,station) || ip[0]==0 || ip[0]==127 || ip[0]>=224) return CALC_ERROR_INVALID_ARGUMENT;
        const auto r=etharp_request(station,&dest);
        return r==ERR_OK?CALC_OK:r==ERR_MEM?CALC_ERROR_WOULD_BLOCK:CALC_ERROR_IO;
    }
    if (op!=CALC_NEIGHBOR_READ || !mac) return CALC_ERROR_INVALID_ARGUMENT;
    for (std::size_t i=0;i<s.cache.size();++i) {
        ip4_addr_t* addr{};eth_addr* eth{};netif* owning{};
        if (!etharp_get_entry(i,&addr,&owning,&eth) || owning!=station) {s.cache[i]={};continue;}
        auto& seen=s.cache[i];
        if (seen.ip==addr->addr && std::equal(seen.mac.begin(),seen.mac.end(),eth->addr)) continue;
        seen.ip=addr->addr;std::copy_n(eth->addr,6,seen.mac.begin());
        copy_ip(ip,addr);std::copy(seen.mac.begin(),seen.mac.end(),mac);return CALC_OK;
    }
    return CALC_ERROR_WOULD_BLOCK;
}

CalcResult LocalDatagrams::reset_udp() {
    if (wired_ && interface_==CALC_NETWORK_INTERFACE_ETHERNET) {
        const auto r=wired_->reset_udp();if (r!=CALC_OK) return r;
    }
    if (wireless_) {
        { LwipGuard lock;
          if (wireless_->socket) { udp_recv(wireless_->socket,nullptr,nullptr);udp_remove(wireless_->socket); }
          for (auto& packet:wireless_->queue) if (packet.data) pbuf_free(packet.data);
        }
        wireless_.reset();
    }
    handle_=inner_=interface_=0;browse_=false;return CALC_OK;
}
}
