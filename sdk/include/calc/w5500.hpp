#ifndef CALC_W5500_HPP
#define CALC_W5500_HPP

#include <calc/api.h>
#include <calc/ethernet_diagnostics.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace calc::network::w5500 {

inline constexpr std::uint8_t chip_version = 0x04U;
inline constexpr std::uint8_t socket_count = 8U;
inline constexpr std::size_t socket_buffer_bytes = 8U * 1024U;
inline constexpr std::size_t maximum_frame_data = 4U * 1024U;

struct SpiTransport {
    void* context{};
    CalcResult (*begin)(void* context){};
    CalcResult (*transfer)(void* context, const std::uint8_t* transmit,
                           std::uint8_t* receive, std::size_t size){};
    CalcResult (*end)(void* context){};
    void (*abort)(void* context){};
};

struct Clock {
    void* context{};
    std::uint64_t (*milliseconds)(void* context){};
};

struct NetworkConfiguration {
    std::array<std::uint8_t, 6U> mac_address{};
    std::array<std::uint8_t, 4U> ipv4_address{};
    std::array<std::uint8_t, 4U> subnet_mask{};
    std::array<std::uint8_t, 4U> gateway{};
};

struct RegisterSnapshot {
    NetworkConfiguration network{};
    std::uint8_t version{}, phy{}, mode{};
};

struct WiredSettings {
    std::array<std::uint8_t, 4U> ipv4_address{};
    std::array<std::uint8_t, 4U> subnet_mask{};
    std::array<std::uint8_t, 4U> gateway{};
    bool dhcp{};
    std::array<std::uint8_t,4> dns{};
};

enum class WiredSettingsError : std::uint8_t {
    none,
    too_large,
    malformed,
    unknown_key,
    duplicate_key,
    incomplete,
    invalid_value,
};

[[nodiscard]] WiredSettingsError parse_wired_settings(
    std::span<const char> bytes, WiredSettings& settings);
[[nodiscard]] const char* wired_settings_error_text(WiredSettingsError error);
[[nodiscard]] CalcResult make_network_configuration(
    const WiredSettings& settings, std::span<const std::uint8_t> device_identity,
    NetworkConfiguration& configuration);

[[nodiscard]] bool valid_network_configuration(
    const NetworkConfiguration& configuration);

enum class SocketStatus : std::uint8_t {
    closed = 0x00U,
    init = 0x13U,
    syn_sent = 0x15U,
    established = 0x17U,
    close_wait = 0x1cU,
};

class Device final {
public:
    explicit Device(SpiTransport transport) : transport_(transport) {}

    [[nodiscard]] CalcResult probe();
    // Reads only; never acknowledges interrupts, changes PHY mode or resets.
    [[nodiscard]] CalcResult inspect(RegisterSnapshot& snapshot);
    [[nodiscard]] std::uint32_t reset_requests() const { return reset_requests_; }
    // Explicit owner configuration. Applies software mode and pulses the
    // PHY reset bit; caller must first retire foreground sockets/old leases.
    [[nodiscard]] CalcResult configure_phy_mode(EthernetLinkMode mode);
    [[nodiscard]] CalcResult power_down_phy();
    [[nodiscard]] std::uint32_t phy_reset_requests() const { return phy_reset_requests_; }
    [[nodiscard]] CalcResult soft_reset();
    [[nodiscard]] CalcResult configure(const NetworkConfiguration& configuration);
    // Reserve socket 7 (2 KiB RX/TX) for DHCP; socket 0 retains 8 KiB.
    [[nodiscard]] CalcResult prepare_dhcp(const std::array<std::uint8_t,6>& mac);
    [[nodiscard]] CalcResult set_network(const NetworkConfiguration& configuration);
    [[nodiscard]] CalcResult clear_address();
    [[nodiscard]] CalcResult send_dhcp(const std::array<std::uint8_t,4>& address,
                                     std::span<const std::uint8_t> bytes);
    [[nodiscard]] CalcResult receive_dhcp(std::span<std::uint8_t> bytes,std::size_t& received);
    [[nodiscard]] CalcResult open_udp(std::uint8_t socket, std::uint16_t port);
    [[nodiscard]] CalcResult open_neighbors();
    [[nodiscard]] CalcResult request_neighbor(const NetworkConfiguration&, const std::uint8_t address[4]);
    [[nodiscard]] CalcResult read_neighbor(std::uint8_t address[4], std::uint8_t mac[6]);
    [[nodiscard]] CalcResult send_udp(std::uint8_t socket, const CalcUdpEndpoint& peer,
                                      std::span<const std::uint8_t> bytes);
    [[nodiscard]] CalcResult receive_udp(std::uint8_t socket, CalcUdpEndpoint& peer,
        std::span<std::uint8_t> bytes, std::size_t& received);
    [[nodiscard]] CalcResult link_up(bool& linked);

    [[nodiscard]] CalcResult open_tcp(std::uint8_t socket,
                                      std::uint16_t source_port,
                                      const std::array<std::uint8_t, 4U>& address,
                                      std::uint16_t destination_port);
    [[nodiscard]] CalcResult close_socket(std::uint8_t socket,
                                          bool disconnect_first);
    [[nodiscard]] CalcResult socket_status(std::uint8_t socket,
                                           SocketStatus& status);
    [[nodiscard]] CalcResult socket_interrupts(std::uint8_t socket,
                                               std::uint8_t& interrupts);
    [[nodiscard]] CalcResult clear_socket_interrupts(std::uint8_t socket,
                                                     std::uint8_t interrupts);
    [[nodiscard]] CalcResult socket_rx_available(std::uint8_t socket,
                                                 std::uint16_t& bytes);
    [[nodiscard]] CalcResult socket_tx_free(std::uint8_t socket,
                                            std::uint16_t& bytes);
    [[nodiscard]] CalcResult write_socket(std::uint8_t socket,
                                          std::span<const std::uint8_t> bytes,
                                          bool use_destination_mac = false);
    [[nodiscard]] CalcResult read_socket(std::uint8_t socket,
                                         std::span<std::uint8_t> bytes);

private:
    [[nodiscard]] bool transport_valid() const;
    [[nodiscard]] CalcResult read(std::uint8_t block, std::uint16_t address,
                                  std::span<std::uint8_t> bytes);
    [[nodiscard]] CalcResult write(std::uint8_t block, std::uint16_t address,
                                   std::span<const std::uint8_t> bytes);
    [[nodiscard]] CalcResult read_u8(std::uint8_t block, std::uint16_t address,
                                     std::uint8_t& value);
    [[nodiscard]] CalcResult write_u8(std::uint8_t block, std::uint16_t address,
                                      std::uint8_t value);
    [[nodiscard]] CalcResult read_u16(std::uint8_t block, std::uint16_t address,
                                      std::uint16_t& value);
    [[nodiscard]] CalcResult read_u16_stable(std::uint8_t block,
                                             std::uint16_t address,
                                             std::uint16_t& value);
    [[nodiscard]] CalcResult write_u16(std::uint8_t block, std::uint16_t address,
                                       std::uint16_t value);
    [[nodiscard]] CalcResult command(std::uint8_t socket, std::uint8_t command);
    [[nodiscard]] CalcResult transfer_memory(std::uint8_t block,
                                             std::uint16_t pointer,
                                             std::span<std::uint8_t> read_bytes,
                                             std::span<const std::uint8_t> write_bytes);

    SpiTransport transport_{};
    std::uint32_t reset_requests_{};
    std::uint32_t phy_reset_requests_{};
    [[nodiscard]] CalcResult open_dhcp();
    bool dhcp_buffers_{};
    bool udp_send_pending_{};
    bool app_udp_send_pending_{};
};

class TcpStream final {
public:
    TcpStream(Device& device, Clock clock) : device_(device), clock_(clock) {}

    [[nodiscard]] CalcResult initialize(const NetworkConfiguration& configuration);
    // DHCP owner already initialized the chip/socket partition. Do not reset it.
    [[nodiscard]] CalcResult adopt(const NetworkConfiguration& configuration);
    [[nodiscard]] bool available() const { return initialized_ && !cleanup_pending_; }
    [[nodiscard]] bool cleanup_pending() const { return cleanup_pending_; }
    [[nodiscard]] bool in_use() const { return handle_ != 0 || cleanup_pending_; }
    [[nodiscard]] bool connect_retry_safe() const { return retry_safe_; }
    [[nodiscard]] CalcResult open(const CalcTcpStreamOpenRequest& request,
                                  CalcTcpStreamHandle& handle);
    [[nodiscard]] CalcResult status(CalcTcpStreamHandle handle,
                                    CalcTcpStreamStatus& status);
    // Resident transport owner can report a quarantined bus without more I/O.
    [[nodiscard]] CalcResult snapshot(CalcTcpStreamHandle handle,
                                      CalcTcpStreamStatus& status) const;
    void transport_failed(CalcResult result);
    [[nodiscard]] CalcResult write(CalcTcpStreamHandle handle,
                                   const void* data, std::size_t size,
                                   std::size_t& written);
    [[nodiscard]] CalcResult read(CalcTcpStreamHandle handle,
                                  void* destination, std::size_t capacity,
                                  std::size_t& received);
    [[nodiscard]] CalcResult close(CalcTcpStreamHandle handle);
    [[nodiscard]] CalcResult reset();
    [[nodiscard]] CalcResult shutdown();

private:
    [[nodiscard]] bool valid_handle(CalcTcpStreamHandle handle) const;
    [[nodiscard]] std::uint64_t now() const;
    [[nodiscard]] CalcResult poll();
    void fail(CalcResult result, std::uint32_t state = CALC_TCP_STREAM_FAILED);
    void clear_state();

    Device& device_;
    Clock clock_{};
    bool initialized_{};
    bool cleanup_pending_{};
    bool send_pending_{};
    bool retry_safe_{};
    CalcTcpStreamHandle handle_{};
    CalcTcpStreamHandle next_handle_{};
    std::uint32_t state_{};
    CalcResult result_{CALC_OK};
    std::uint32_t timeout_milliseconds_{};
    std::uint64_t opened_at_{};
    std::uint64_t bytes_sent_{};
    std::uint64_t bytes_received_{};
    std::uint16_t next_source_port_{49'152U};
};

}  // namespace calc::network::w5500

#endif
