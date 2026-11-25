#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace calc::network {
using Ipv4 = std::array<std::uint8_t,4>;
struct IpSettings {
    bool dhcp{true};
    Ipv4 address{}, mask{}, gateway{}, dns{};
    bool operator==(const IpSettings&) const = default;
};
bool parse_ipv4(std::string_view text, Ipv4& output);
std::array<char,16> ipv4_text(const Ipv4& address);
bool unicast_ipv4(const Ipv4& address);
// nullptr means valid. Static gateway/DNS may be zero for an isolated LAN.
const char* validate_ip(const IpSettings& settings);
}
