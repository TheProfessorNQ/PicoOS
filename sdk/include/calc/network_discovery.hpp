#ifndef CALC_NETWORK_DISCOVERY_HPP
#define CALC_NETWORK_DISCOVERY_HPP

#include <calc/api.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::network_discovery {

enum class Transport : std::uint8_t { tcp = 1, udp = 2 };

enum class ServiceKind : std::uint8_t {
    unknown,
    raw_print,
    ipp,
    ipps,
    http,
    https,
    snmp,
    smb,
    ssh,
    workstation, media_receiver, mobile_sync, home_accessory, light, canon_management,
};

enum ObservationFlag : std::uint32_t {
    observation_none = 0,
    observation_mdns = 1U << 0U,
    observation_port_probe = 1U << 1U,
    observation_protocol_reply = 1U << 2U,
};

struct Ipv4Address {
    std::array<std::uint8_t, 4> bytes{};
    [[nodiscard]] bool valid_unicast() const;
    [[nodiscard]] bool operator==(const Ipv4Address&) const = default;
};

inline constexpr std::size_t maximum_devices = 64U;
inline constexpr std::size_t maximum_services_per_device = 8U;

struct Service {
    ServiceKind kind{ServiceKind::unknown};
    Transport transport{Transport::tcp};
    std::uint16_t port{};
    std::uint32_t flags{};
    std::array<char, 65> instance{};

    [[nodiscard]] std::string_view instance_text() const;
};

struct Observation {
    Ipv4Address address{};
    std::array<char, 65> hostname{};
    Service service{};
    std::int64_t observed_unix_seconds{};

    [[nodiscard]] std::string_view hostname_text() const;
};

struct Device {
    Ipv4Address address{};
    std::array<std::uint8_t, 6> mac{};
    bool boot_request_seen{};
    std::array<char, 65> hostname{};
    std::array<Service, maximum_services_per_device> services{};
    std::size_t service_count{};
    std::int64_t last_seen_unix_seconds{};

    [[nodiscard]] std::string_view hostname_text() const;
};

class Inventory final {
public:
    void clear();
    // One inventory per network interface. An empty address or MAC means unknown.
    [[nodiscard]] CalcResult observe_device(Ipv4Address address,
        const std::array<std::uint8_t,6>& mac, std::int64_t observed_unix_seconds,
        std::size_t& device_index);
    // A datagram delivered to the local BOOTP server port. This path only observes.
    [[nodiscard]] CalcResult observe_boot_request(std::span<const std::uint8_t> payload,
        std::uint16_t source_port, std::int64_t observed_unix_seconds, std::size_t& device_index);
    [[nodiscard]] CalcResult observe(const Observation& observation,
                                     std::size_t& device_index,
                                     std::size_t& service_index);
    [[nodiscard]] std::size_t count() const { return count_; }
    [[nodiscard]] const Device* device(std::size_t index) const;

private:
    std::array<Device, maximum_devices> devices_{};
    std::size_t count_{};
};

struct Probe {
    ServiceKind kind{ServiceKind::unknown};
    Transport transport{Transport::tcp};
    std::uint16_t port{};
};

/* Safe, bounded probes used to identify printers. These are not a broad port scan. */
inline constexpr std::array printer_probe_plan{
    Probe{ServiceKind::raw_print, Transport::tcp, 9100U},
    Probe{ServiceKind::ipp, Transport::tcp, 631U},
    Probe{ServiceKind::http, Transport::tcp, 80U},
    Probe{ServiceKind::https, Transport::tcp, 443U},
    Probe{ServiceKind::snmp, Transport::udp, 161U},
};

[[nodiscard]] bool likely_printer(const Device& device);

}  // namespace calc::network_discovery

#endif
