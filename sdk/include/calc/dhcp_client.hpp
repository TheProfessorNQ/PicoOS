#pragma once
#include <calc/api.h>
#include <calc/ip_settings.hpp>
#include <span>

namespace calc::network {
struct DhcpTransport {
    void* context{};
    CalcResult (*send)(void*,const Ipv4&,std::span<const std::uint8_t>){};
    CalcResult (*receive)(void*,std::span<std::uint8_t>,std::size_t&){};
};
class DhcpClient final {
public:
    enum class State { stopped, selecting, requesting, bound, renewing, rebinding };
    struct Status {
        State state{State::stopped};
        bool active{};
        std::uint32_t lease_seconds{},remaining_seconds{},renew_in_seconds{},renewals{};
    };
    explicit DhcpClient(DhcpTransport transport):transport_(transport){}
    void start(const std::array<std::uint8_t,6>& mac,std::uint32_t transaction,std::uint64_t now);
    void stop();
    CalcResult poll(std::uint64_t now);
    bool leased() const {return leased_;}
    const IpSettings& address() const {return address_;}
    State state() const {return state_;}
    // Read-only owner-task snapshot. Count only accepted renewal/rebind ACKs,
    // never initial grants, retries or duplicated replies. Resets on start/stop.
    Status status(std::uint64_t now) const;
private:
    bool consume(std::span<const std::uint8_t> bytes,std::uint64_t now);
    std::size_t packet(std::span<std::uint8_t> bytes,std::uint64_t now) const;
    void discover(std::uint64_t now);
    DhcpTransport transport_;
    std::array<std::uint8_t,6> mac_{};
    IpSettings address_{};
    Ipv4 server_{},offer_{};
    State state_{State::stopped};
    bool leased_{},request_sent_{};
    std::uint32_t transaction_{};
    std::uint64_t started_{},next_send_{},phase_deadline_{},renew_{},rebind_{},expires_{};
    std::uint64_t request_sent_at_{};
    std::uint32_t retry_{4000};
    std::uint32_t lease_seconds_{},renewals_{};
};
}
