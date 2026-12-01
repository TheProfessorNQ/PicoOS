#pragma once
#include "app/network_time.hpp"
#include <calc/api.h>
#include <lwip/etharp.h>
#include <lwip/udp.h>
#include <array>
#include <memory>

namespace calc::app {
class W5500Backend;
class LocalDatagrams {
public:
    LocalDatagrams(W5500Backend* ethernet, NetworkTime* wifi);
    const CalcUdpApi* udp_api() const { return &api_; }
    CalcResult reset_udp();
private:
    static LocalDatagrams& self(void* p) { return *static_cast<LocalDatagrams*>(p); }
    CalcResult query(std::uint32_t,CalcUdpInterface*);
    CalcResult open(std::uint32_t,std::uint16_t,CalcUdpHandle*);
    CalcResult receive(CalcUdpHandle,CalcUdpEndpoint*,void*,std::uint32_t,std::uint32_t*);
    CalcResult send(CalcUdpHandle,const CalcUdpEndpoint*,const void*,std::uint32_t);
    CalcResult neighbor(CalcUdpHandle,std::uint32_t,std::uint8_t*,std::uint8_t*);
    static void received(void*,udp_pcb*,pbuf*,const ip_addr_t*,u16_t);
    W5500Backend* wired_;
    NetworkTime* wifi_;
    CalcUdpApi api_;
    CalcUdpHandle handle_{},inner_{},generation_{};
    std::uint32_t interface_{};
    bool browse_{};
    struct WifiSession {
        NetworkTime::Lease lease;
        std::uint32_t generation{};
        bool collecting{},browse{};
        udp_pcb* socket{};
        struct Packet { pbuf* data{}; CalcUdpEndpoint from{}; };
        std::array<Packet,4> queue{};
        std::uint32_t head{},count{};
        bool overflow{};
        struct Neighbor {std::uint32_t ip{};std::array<std::uint8_t,6> mac{};};
        std::array<Neighbor,ARP_TABLE_SIZE> cache{};
    };
    std::unique_ptr<WifiSession> wireless_;
};
}
