#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::network::dns {
constexpr std::size_t maximum_name=253;
constexpr std::size_t maximum_packet=512;
using Address=std::array<std::uint8_t,4>;
enum class Result { answer, unrelated, malformed, not_found, server_error, truncated, alias };
struct Answer {
    Address address{};
    std::array<char,maximum_name+1> canonical{};
    std::uint32_t ttl{};
};
// ASCII DNS hostnames, with optional final dot. No URLs, paths, search suffixes
// or implicit mDNS. Transport must match source IP/port and use a random ID and
// source port. A truncated UDP answer must never be consumed as a complete one.
bool valid_name(std::string_view name);
std::size_t query(std::string_view name,std::uint16_t id,std::span<std::uint8_t> out);
Result response(std::span<const std::uint8_t> packet,std::uint16_t id,
                std::string_view name,Answer& answer);
}
