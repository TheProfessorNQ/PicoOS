#pragma once
#include <calc/api.h>
#include <calc/dns.hpp>
namespace calc::network::dns {
struct Transport {
    void* context{};
    CalcResult (*open)(void*,std::uint16_t local_port){};
    CalcResult (*send)(void*,const Address&,std::span<const std::uint8_t>){};
    CalcResult (*receive)(void*,Address&,std::uint16_t&,std::span<std::uint8_t>,std::size_t&){};
    CalcResult (*close)(void*){};
};
// One foreground-owned query, no worker/callback pointers into application
// memory. Transport enforces the selected interface. All operations are bounded
// and polled; close failures retain ownership until cleanup succeeds.
class Client {
public:
    explicit Client(Transport io):io_(io){}
    CalcResult start(std::string_view name,const Address& server,std::uint16_t id,
                     std::uint16_t local_port,std::uint64_t now,std::uint32_t timeout);
    CalcResult poll(std::uint64_t now,Address& address);
    CalcResult cancel();
    bool owns_transport() const{return owned_;}
private:
    CalcResult finish(CalcResult result);
    Transport io_;
    Address server_{},answer_{};
    std::array<char,maximum_name+1> name_{};
    std::array<std::uint8_t,maximum_packet> packet_{};
    std::uint64_t started_{},sent_at_{};
    std::uint32_t timeout_{};
    std::uint16_t id_{},port_{};
    unsigned aliases_{},attempts_{};
    bool owned_{},active_{},opened_{},sent_{};
    CalcResult result_{CALC_ERROR_INVALID_STATE};
};
}
