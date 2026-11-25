#include "app/wifi_dns.hpp"
#include <pico/cyw43_arch.h>
#include <pico/stdlib.h>
#include <lwip/dns.h>
#include <algorithm>
namespace calc::app {
namespace {
network::dns::Address bytes(const ip_addr_t* ip){
    return {ip4_addr1(ip_2_ip4(ip)),ip4_addr2(ip_2_ip4(ip)),ip4_addr3(ip_2_ip4(ip)),ip4_addr4(ip_2_ip4(ip))};
}
}
WifiDns::WifiDns(NetworkTime& network,const char* name,std::uint32_t timeout,std::uint32_t seed)
    :network_(network),client_({this,
        [](void* p,std::uint16_t port)->CalcResult{
            auto& s=*static_cast<WifiDns*>(p);s.socket_=udp_new_ip_type(IPADDR_TYPE_V4);
            if(!s.socket_)return CALC_ERROR_OUT_OF_MEMORY;
            if(udp_bind(s.socket_,IP_ANY_TYPE,port)!=ERR_OK){udp_remove(s.socket_);s.socket_=nullptr;return CALC_ERROR_IO;}
            udp_recv(s.socket_,received,&s);return CALC_OK;},
        [](void* p,const network::dns::Address& address,std::span<const std::uint8_t> data)->CalcResult{
            auto& s=*static_cast<WifiDns*>(p);ip_addr_t ip{};IP_ADDR4(&ip,address[0],address[1],address[2],address[3]);
            auto* packet=pbuf_alloc(PBUF_TRANSPORT,static_cast<u16_t>(data.size()),PBUF_RAM);
            if(!packet)return CALC_ERROR_WOULD_BLOCK;
            auto r=pbuf_take(packet,data.data(),static_cast<u16_t>(data.size()));
            if(r==ERR_OK)r=udp_sendto(s.socket_,packet,&ip,53);
            pbuf_free(packet);return r==ERR_OK?CALC_OK:r==ERR_MEM?CALC_ERROR_WOULD_BLOCK:CALC_ERROR_IO;},
        [](void* p,network::dns::Address& address,std::uint16_t& port,std::span<std::uint8_t> data,std::size_t& count)->CalcResult{
            auto& s=*static_cast<WifiDns*>(p);count=0;if(!s.pending_)return CALC_ERROR_WOULD_BLOCK;
            const auto size=s.pending_->tot_len;
            if(size<=data.size())count=pbuf_copy_partial(s.pending_,data.data(),size,0);
            pbuf_free(s.pending_);s.pending_=nullptr;address=s.source_;port=s.source_port_;
            return count==size?CALC_OK:CALC_ERROR_WOULD_BLOCK;},
        [](void* p)->CalcResult{
            auto& s=*static_cast<WifiDns*>(p);
            if(s.socket_){udp_recv(s.socket_,nullptr,nullptr);udp_remove(s.socket_);s.socket_=nullptr;}
            if(s.pending_){pbuf_free(s.pending_);s.pending_=nullptr;}return CALC_OK;}}),
      started_(time_us_64()/1000),timeout_(timeout),seed_(seed){
    std::size_t n=0;if(name)while(n<name_.size() && name[n])++n;
    if(!name||n==name_.size()||!network::dns::valid_name({name,n}))error_=CALC_ERROR_INVALID_ARGUMENT;
    else if(!lease_.acquire(network))error_=CALC_ERROR_INVALID_STATE;
    else std::copy_n(name,n,name_.begin());
}
WifiDns::~WifiDns(){static_cast<void>(cancel());}
void WifiDns::received(void* p,udp_pcb*,pbuf* packet,const ip_addr_t* source,u16_t port){
    if(!packet)return;
    auto& s=*static_cast<WifiDns*>(p);
    if(!source||s.pending_||packet->tot_len>network::dns::maximum_packet){pbuf_free(packet);return;}
    s.pending_=packet;s.source_=bytes(source);s.source_port_=port;
}
CalcResult WifiDns::poll(std::uint8_t address[4]){
    std::fill_n(address,4,std::uint8_t{0});
    if(error_!=CALC_OK)return error_;
    const auto now=time_us_64()/1000;
    if(now-started_>=timeout_){static_cast<void>(cancel());return error_=CALC_ERROR_TIMEOUT;}
    cyw43_arch_lwip_begin();
    if(!begun_){
        if(!network_.wifi_ready()){cyw43_arch_lwip_end();return CALC_ERROR_WOULD_BLOCK;}
        const auto server=bytes(dns_getserver(0));
        if(server==network::dns::Address{}){cyw43_arch_lwip_end();return error_=CALC_ERROR_NOT_FOUND;}
        const auto remaining=static_cast<std::uint32_t>(timeout_-(now-started_));
        generation_=network_.disconnect_count();
        error_=client_.start(name_.data(),server,static_cast<std::uint16_t>(seed_),
            static_cast<std::uint16_t>(49152U|((seed_>>16U)&16383U)),now,remaining);
        begun_=error_==CALC_OK;
    }
    if(error_==CALC_OK && (!network_.wifi_ready()||generation_!=network_.disconnect_count()))error_=CALC_ERROR_IO;
    network::dns::Address result{};
    const auto r=error_==CALC_OK?client_.poll(now,result):error_;
    std::copy(result.begin(),result.end(),address);cyw43_arch_lwip_end();return r;
}
CalcResult WifiDns::cancel(){
    cyw43_arch_lwip_begin();const auto r=client_.cancel();cyw43_arch_lwip_end();lease_.reset();return r;
}
}
