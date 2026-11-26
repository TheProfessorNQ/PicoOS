#ifndef CALC_FIRMWARE_APP_W5500_BACKEND_HPP
#define CALC_FIRMWARE_APP_W5500_BACKEND_HPP

#include "hal/aligned_w5500_spi.hpp"
#include "app/wired_settings.hpp"
#include "app/tcp_stream_provider.hpp"

#include <calc/api.h>
#include <calc/w5500.hpp>
#include <calc/dhcp_client.hpp>
#include <calc/ethernet_diagnostics.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <calc/dns_client.hpp>

namespace calc::app {

// Resident owner for the provisional wired TCP service. The normal firmware
// does not initialize or advertise this backend until the physical profile
// passes the documented hardware gates.
class W5500Backend final : public TcpStreamProvider {
public:
    explicit W5500Backend(hal::AlignedW5500Spi& spi);
    ~W5500Backend() override;
    W5500Backend(const W5500Backend&) = delete;
    W5500Backend& operator=(const W5500Backend&) = delete;

    [[nodiscard]] CalcResult initialize(
        const network::w5500::NetworkConfiguration& configuration,
        std::uint32_t spi_clock_hz = 1'000'000U,
        bool reset_module = false,
        network::EthernetLinkMode mode = network::EthernetLinkMode::fixed10_half,
        network::Ipv4 dns = {});
    [[nodiscard]] CalcResult initialize_from_sd(
        WiredSettingsLoadResult& settings_result,
        std::uint32_t spi_clock_hz = 1'000'000U);
    [[nodiscard]] CalcResult initialize_dhcp(const std::array<std::uint8_t,6>& mac,
        network::EthernetLinkMode mode = network::EthernetLinkMode::fixed10_half);
    // Same shell/foreground owner only; never from the Wi-Fi worker.
    void poll();
    [[nodiscard]] bool module_ready() const {return spi_.healthy();}
    [[nodiscard]] bool uses_dhcp() const {return dhcp_mode_;}
    [[nodiscard]] network::DhcpClient::Status lease_status() const {return dhcp_.status(milliseconds(nullptr));}
    [[nodiscard]] const network::IpSettings& address() const {return address_;}
    [[nodiscard]] CalcResult addressing_result() const {return addressing_result_;}
    [[nodiscard]] bool available() const override { return spi_.healthy() && stream_.available(); }
    [[nodiscard]] CalcResult link_up(bool& linked);
    // Same foreground owner, at most once/second from EthernetSettings.
    void observe_link();
    [[nodiscard]] network::EthernetDiagnostics diagnostics() const { return diagnostics_; }
    // Settings-only explicit reconnect; Save/startup restores general10-half policy.
    [[nodiscard]] CalcResult test_link_mode(network::EthernetLinkMode mode);
    [[nodiscard]] const CalcTcpStreamApi* api() const override {
        return available() ? &api_ : nullptr;
    }
    [[nodiscard]] CalcResult restore_after_application() override;
    [[nodiscard]] bool connect_retry_safe() const override { return stream_.connect_retry_safe(); }
    [[nodiscard]] CalcResult abandon_open() override;
    CalcResult resolve_begin(const char*,std::uint32_t,std::uint32_t) override;
    CalcResult resolve_poll(std::uint8_t[4]) override;
    CalcResult resolve_cancel() override;
    [[nodiscard]] const CalcUdpApi* udp_api() const { return &udp_api_; }
    [[nodiscard]] CalcResult reset_udp();
    [[nodiscard]] CalcResult shutdown();
    [[nodiscard]] CalcResult standby(bool asleep);
    // Explicit owner recovery only: resets W5500 on GP28, then cleans up.
    // Caller must initialize again; never reset implicitly on app cleanup.
    [[nodiscard]] CalcResult recover();

private:
    struct DnsState;
    std::unique_ptr<DnsState> dns_;
    static CalcResult udp_query(void*,std::uint32_t,CalcUdpInterface*);
    static CalcResult udp_open(void*,std::uint32_t,std::uint16_t,CalcUdpHandle*);
    static CalcResult udp_send(void*,CalcUdpHandle,const CalcUdpEndpoint*,const void*,std::uint32_t);
    static CalcResult udp_receive(void*,CalcUdpHandle,CalcUdpEndpoint*,void*,std::uint32_t,std::uint32_t*);
    static CalcResult udp_close(void*,CalcUdpHandle);
    static CalcResult neighbor(void*,CalcUdpHandle,std::uint32_t,std::uint8_t*,std::uint8_t*);
    CalcResult stop_neighbors();
    bool neighbors_open_{}, neighbor_send_pending_{};
    CalcResult udp_ready(CalcUdpHandle);
    CalcUdpHandle udp_handle_{},udp_generation_{};
    bool udp_dirty_{};
    CalcUdpApi udp_api_{sizeof(CalcUdpApi),this,udp_query,udp_open,udp_send,udp_receive,udp_close,neighbor};
    static std::uint64_t milliseconds(void* context);
    static CalcResult open(void* context, const CalcTcpStreamOpenRequest* request,
                           CalcTcpStreamHandle* handle);
    static CalcResult status(void* context, CalcTcpStreamHandle handle,
                             CalcTcpStreamStatus* status);
    static CalcResult write(void* context, CalcTcpStreamHandle handle,
                            const void* data, std::size_t size,
                            std::size_t* written);
    static CalcResult read(void* context, CalcTcpStreamHandle handle,
                           void* destination, std::size_t capacity,
                           std::size_t* received);
    static CalcResult close(void* context, CalcTcpStreamHandle handle);

    template<class Operation> CalcResult perform(Operation operation) {
        const auto admitted=spi_.begin_operation();
        if(admitted==CALC_ERROR_RESOURCE_BUSY) return CALC_ERROR_WOULD_BLOCK;
        if(admitted!=CALC_OK) {
            if(spi_.initialized()) stream_.transport_failed(admitted);
            return admitted;
        }
        const auto result=operation();
        const auto ended=spi_.end_operation();
        if(ended!=CALC_OK) { stream_.transport_failed(ended); return ended; }
        if(!spi_.healthy()) {
            stream_.transport_failed(result);
            if(result==CALC_OK) return CALC_ERROR_IO;
        }
        return result;
    }
    hal::AlignedW5500Spi& spi_;
    network::w5500::Device device_;
    network::w5500::TcpStream stream_;
    network::DhcpClient dhcp_;
    network::w5500::NetworkConfiguration configuration_{};
    network::IpSettings address_{};
    bool dhcp_mode_{},had_link_{};
    bool asleep_{};
    std::uint64_t last_poll_{};
    CalcResult addressing_result_{CALC_OK};
    network::EthernetDiagnostics diagnostics_{};
    bool observed_link_{}, previous_link_{};
    CalcTcpStreamApi api_{};
};

// Retains the complete dormant backend in normal firmware for budget and link
// verification. Passing false performs no GPIO, SPI, or network work.
[[nodiscard]] bool w5500_backend_link_probe(bool execute);

}  // namespace calc::app

#endif
