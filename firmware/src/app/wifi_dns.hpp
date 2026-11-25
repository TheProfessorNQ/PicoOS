#pragma once
#include "app/network_time.hpp"
#include <calc/dns_client.hpp>
#include <lwip/udp.h>
namespace calc::app {
class WifiDns {
public:
    WifiDns(NetworkTime& network,const char* name,std::uint32_t timeout,std::uint32_t seed);
    ~WifiDns();
    CalcResult poll(std::uint8_t[4]);
    CalcResult cancel();
private:
    static void received(void*,udp_pcb*,pbuf*,const ip_addr_t*,u16_t);
    NetworkTime& network_;
    NetworkTime::Lease lease_;
    std::array<char,254> name_{};
    network::dns::Client client_;
    udp_pcb* socket_{};
    pbuf* pending_{};
    network::dns::Address source_{};
    std::uint16_t source_port_{};
    std::uint64_t started_{};
    std::uint32_t timeout_{},seed_{},generation_{};
    bool begun_{};
    CalcResult error_{CALC_OK};
};
}
