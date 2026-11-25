#include "host_printer_discovery.hpp"

#include <calc/ipp.hpp>
#include <calc/mdns.hpp>
#include <calc/printer_mdns.hpp>
#include <calc/printer_snmp.hpp>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace picoos::sim {
namespace {

using Clock = std::chrono::steady_clock;

struct WinsockSession {
    bool ready{};
    WinsockSession() {
        WSADATA data{};
        ready = WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }
    ~WinsockSession() {
        if (ready) WSACleanup();
    }
};

struct WifiInterface {
    in_addr address{};
    std::uint8_t prefix_length{};
};

struct SocketGuard {
    SOCKET value{INVALID_SOCKET};
    ~SocketGuard() {
        if (value != INVALID_SOCKET) closesocket(value);
    }
};

void append_u16(std::vector<std::uint8_t>& packet, const std::uint16_t value) {
    packet.push_back(static_cast<std::uint8_t>(value >> 8U));
    packet.push_back(static_cast<std::uint8_t>(value));
}

bool append_name(std::vector<std::uint8_t>& packet, std::string_view value) {
    while (!value.empty()) {
        const std::size_t separator = value.find('.');
        const std::string_view label = value.substr(0U, separator);
        if (label.empty() || label.size() > 63U || packet.size() + label.size() + 1U > 1'400U)
            return false;
        packet.push_back(static_cast<std::uint8_t>(label.size()));
        packet.insert(packet.end(), label.begin(), label.end());
        value = separator == std::string_view::npos
            ? std::string_view{} : value.substr(separator + 1U);
    }
    packet.push_back(0U);
    return true;
}

std::vector<std::uint8_t> query_packet(
    const std::span<const std::string_view> names, const std::uint16_t type,
    const bool request_unicast) {
    std::vector<std::uint8_t> packet(12U, 0U);
    packet[4U] = static_cast<std::uint8_t>(names.size() >> 8U);
    packet[5U] = static_cast<std::uint8_t>(names.size());
    for (const std::string_view name : names) {
        if (!append_name(packet, name)) return {};
        append_u16(packet, type);
        append_u16(packet, request_unicast ? 0x8001U : 1U);
    }
    return packet;
}

CalcResult wifi_interfaces(std::vector<WifiInterface>& result) {
    result.clear();
    ULONG size = 16'384U;
    std::vector<std::uint8_t> storage(size);
    auto* adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(storage.data());
    ULONG status = GetAdaptersAddresses(
        AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                     GAA_FLAG_SKIP_DNS_SERVER,
        nullptr, adapters, &size);
    if (status == ERROR_BUFFER_OVERFLOW) {
        storage.resize(size);
        adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(storage.data());
        status = GetAdaptersAddresses(
            AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                         GAA_FLAG_SKIP_DNS_SERVER,
            nullptr, adapters, &size);
    }
    if (status != NO_ERROR) return CALC_ERROR_IO;
    for (const IP_ADAPTER_ADDRESSES* adapter = adapters; adapter != nullptr;
         adapter = adapter->Next) {
        if (adapter->OperStatus != IfOperStatusUp ||
            adapter->IfType != IF_TYPE_IEEE80211) continue;
        for (const IP_ADAPTER_UNICAST_ADDRESS* entry = adapter->FirstUnicastAddress;
             entry != nullptr; entry = entry->Next) {
            if (entry->Address.lpSockaddr == nullptr ||
                entry->Address.lpSockaddr->sa_family != AF_INET) continue;
            const auto* address =
                reinterpret_cast<const sockaddr_in*>(entry->Address.lpSockaddr);
            const std::uint32_t host = ntohl(address->sin_addr.s_addr);
            if ((host >> 24U) == 0U || (host >> 24U) == 127U ||
                (host >> 16U) == 0xa9feU) continue;
            const bool duplicate = std::any_of(
                result.begin(), result.end(), [&](const WifiInterface& existing) {
                    return existing.address.s_addr == address->sin_addr.s_addr;
                });
            if (!duplicate)
                result.push_back({address->sin_addr, entry->OnLinkPrefixLength});
        }
    }
    return result.empty() ? static_cast<CalcResult>(CALC_ERROR_NOT_FOUND) : CALC_OK;
}

bool configure_multicast_socket(SocketGuard& socket_guard,
                                const std::span<const WifiInterface> interfaces,
                                bool& unicast_reply) {
    socket_guard.value = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket_guard.value == INVALID_SOCKET) return false;
    BOOL reuse = TRUE;
    static_cast<void>(setsockopt(socket_guard.value, SOL_SOCKET, SO_REUSEADDR,
                                reinterpret_cast<const char*>(&reuse), sizeof(reuse)));
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = htons(5353U);
    unicast_reply = false;
    if (bind(socket_guard.value, reinterpret_cast<const sockaddr*>(&local),
             sizeof(local)) == SOCKET_ERROR) {
        local.sin_port = 0U;
        if (bind(socket_guard.value, reinterpret_cast<const sockaddr*>(&local),
                 sizeof(local)) == SOCKET_ERROR) return false;
        unicast_reply = true;
    } else {
        in_addr group{};
        if (InetPtonA(AF_INET, "224.0.0.251", &group) != 1) return false;
        std::size_t joined{};
        for (const WifiInterface& interface : interfaces) {
            ip_mreq membership{};
            membership.imr_multiaddr = group;
            membership.imr_interface = interface.address;
            if (setsockopt(socket_guard.value, IPPROTO_IP, IP_ADD_MEMBERSHIP,
                           reinterpret_cast<const char*>(&membership),
                           sizeof(membership)) == 0) ++joined;
        }
        if (joined == 0U) unicast_reply = true;
    }
    u_long nonblocking = 1U;
    return ioctlsocket(socket_guard.value, FIONBIO, &nonblocking) == 0;
}

bool send_query(const SOCKET socket_value,
                const std::span<const WifiInterface> interfaces,
                const std::span<const std::string_view> names,
                const std::uint16_t type, const bool unicast_reply) {
    const std::vector<std::uint8_t> packet = query_packet(names, type, unicast_reply);
    if (packet.empty()) return false;
    sockaddr_in destination{};
    destination.sin_family = AF_INET;
    destination.sin_port = htons(5353U);
    if (InetPtonA(AF_INET, "224.0.0.251", &destination.sin_addr) != 1) return false;
    bool sent{};
    for (const WifiInterface& interface : interfaces) {
        if (setsockopt(socket_value, IPPROTO_IP, IP_MULTICAST_IF,
                       reinterpret_cast<const char*>(&interface.address),
                       sizeof(interface.address)) != 0) continue;
        const int result = sendto(
            socket_value, reinterpret_cast<const char*>(packet.data()),
            static_cast<int>(packet.size()), 0,
            reinterpret_cast<const sockaddr*>(&destination), sizeof(destination));
        sent = sent || result == static_cast<int>(packet.size());
    }
    return sent;
}

CalcResult collect_responses(const SOCKET socket_value,
                             const std::chrono::milliseconds duration,
                             calc::mdns::RecordSet& records,
                             PrinterDiscoveryStats& stats) {
    const Clock::time_point deadline = Clock::now() + duration;
    std::array<std::uint8_t, 9'000U> packet{};
    while (Clock::now() < deadline) {
        fd_set readable{};
        FD_ZERO(&readable);
        FD_SET(socket_value, &readable);
        timeval wait{};
        wait.tv_usec = 100'000;
        const int selected = select(0, &readable, nullptr, nullptr, &wait);
        if (selected == SOCKET_ERROR) return CALC_ERROR_IO;
        if (selected == 0) continue;
        for (;;) {
            const int received = recvfrom(socket_value,
                reinterpret_cast<char*>(packet.data()),
                static_cast<int>(packet.size()), 0, nullptr, nullptr);
            if (received == SOCKET_ERROR) {
                const int error = WSAGetLastError();
                if (error == WSAEWOULDBLOCK) break;
                return CALC_ERROR_IO;
            }
            if (received <= 0) break;
            ++stats.packets_received;
            const calc::mdns::DecodeError decoded = records.append_response(
                std::span<const std::uint8_t>(packet.data(),
                                             static_cast<std::size_t>(received)));
            if (decoded == calc::mdns::DecodeError::capacity)
                return CALC_ERROR_NO_SPACE;
            // A LAN is untrusted input. Malformed and unrelated datagrams are
            // ignored while the bounded scan continues.
        }
    }
    return CALC_OK;
}

std::vector<std::string> record_targets(const calc::mdns::RecordSet& records,
                                         const calc::mdns::RecordType type) {
    std::vector<std::string> result;
    for (std::size_t index = 0U; index < records.count(); ++index) {
        const calc::mdns::Record* record = records.record(index);
        if (record == nullptr || record->type != type || record->target_text().empty())
            continue;
        const bool duplicate = std::any_of(result.begin(), result.end(),
            [&](const std::string& value) {
                return calc::mdns::equal_name(value, record->target_text());
            });
        if (!duplicate) result.emplace_back(record->target_text());
    }
    return result;
}

void query_targets(const SOCKET socket_value,
                   const std::span<const WifiInterface> interfaces,
                   const std::span<const std::string> targets,
                   const std::uint16_t type, const bool unicast_reply) {
    for (const std::string& target : targets) {
        const std::array<std::string_view, 1U> name{target};
        static_cast<void>(send_query(socket_value, interfaces, name, type, unicast_reply));
    }
}

bool same_subnet(const WifiInterface& interface,
                 const calc::network_discovery::Ipv4Address& destination) {
    if (interface.prefix_length > 32U) return false;
    const std::uint32_t local = ntohl(interface.address.s_addr);
    const std::uint32_t remote =
        static_cast<std::uint32_t>(destination.bytes[0]) << 24U |
        static_cast<std::uint32_t>(destination.bytes[1]) << 16U |
        static_cast<std::uint32_t>(destination.bytes[2]) << 8U |
        static_cast<std::uint32_t>(destination.bytes[3]);
    const std::uint32_t mask = interface.prefix_length == 0U ? 0U
        : 0xffff'ffffU << (32U - interface.prefix_length);
    return (local & mask) == (remote & mask);
}

void probe_raw_ports(
    const std::span<const WifiInterface> interfaces,
    const std::span<const calc::print::mdns_discovery::Candidate> candidates,
    std::array<bool, calc::print::mdns_discovery::maximum_candidates>& open) {
    struct Pending {
        SocketGuard socket;
        std::size_t candidate{};
    };
    std::array<Pending, calc::print::mdns_discovery::maximum_candidates> pending{};
    std::size_t pending_count{};
    open.fill(false);
    for (std::size_t index = 0U; index < candidates.size(); ++index) {
        const auto interface = std::find_if(interfaces.begin(), interfaces.end(),
            [&](const WifiInterface& value) {
                return same_subnet(value, candidates[index].address);
            });
        if (interface == interfaces.end()) continue;
        SocketGuard socket_guard;
        socket_guard.value = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (socket_guard.value == INVALID_SOCKET) continue;
        u_long nonblocking = 1U;
        if (ioctlsocket(socket_guard.value, FIONBIO, &nonblocking) != 0) continue;
        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_addr = interface->address;
        if (bind(socket_guard.value, reinterpret_cast<const sockaddr*>(&local),
                 sizeof(local)) != 0) continue;
        sockaddr_in remote{};
        remote.sin_family = AF_INET;
        remote.sin_port = htons(calc::print::raw_tcp_port);
        std::copy(candidates[index].address.bytes.begin(),
                  candidates[index].address.bytes.end(),
                  reinterpret_cast<std::uint8_t*>(&remote.sin_addr.s_addr));
        const int connected = connect(socket_guard.value,
            reinterpret_cast<const sockaddr*>(&remote), sizeof(remote));
        if (connected == 0) {
            open[index] = true;
            continue;
        }
        const int error = WSAGetLastError();
        if (error != WSAEWOULDBLOCK && error != WSAEINPROGRESS &&
            error != WSAEINVAL) continue;
        pending[pending_count].socket.value = socket_guard.value;
        pending[pending_count].candidate = index;
        socket_guard.value = INVALID_SOCKET;
        ++pending_count;
    }
    if (pending_count == 0U) return;
    fd_set writable{};
    fd_set errors{};
    FD_ZERO(&writable);
    FD_ZERO(&errors);
    for (std::size_t index = 0U; index < pending_count; ++index) {
        FD_SET(pending[index].socket.value, &writable);
        FD_SET(pending[index].socket.value, &errors);
    }
    timeval timeout{};
    timeout.tv_usec = 750'000;
    if (select(0, nullptr, &writable, &errors, &timeout) == SOCKET_ERROR) return;
    for (std::size_t index = 0U; index < pending_count; ++index) {
        const SOCKET value = pending[index].socket.value;
        if (!FD_ISSET(value, &writable) || FD_ISSET(value, &errors)) continue;
        int socket_error{};
        int length = sizeof(socket_error);
        if (getsockopt(value, SOL_SOCKET, SO_ERROR,
                       reinterpret_cast<char*>(&socket_error), &length) == 0 &&
            socket_error == 0) open[pending[index].candidate] = true;
    }
}

bool connect_bound(const std::span<const WifiInterface> interfaces,
                   const calc::network_discovery::Ipv4Address& destination,
                   const std::uint16_t port, SocketGuard& connected) {
    const auto interface = std::find_if(interfaces.begin(), interfaces.end(),
        [&](const WifiInterface& value) { return same_subnet(value, destination); });
    if (interface == interfaces.end()) return false;
    SocketGuard socket_guard;
    socket_guard.value = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (socket_guard.value == INVALID_SOCKET) return false;
    u_long nonblocking = 1U;
    if (ioctlsocket(socket_guard.value, FIONBIO, &nonblocking) != 0) return false;
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr = interface->address;
    if (bind(socket_guard.value, reinterpret_cast<const sockaddr*>(&local),
             sizeof(local)) != 0) return false;
    sockaddr_in remote{};
    remote.sin_family = AF_INET;
    remote.sin_port = htons(port);
    std::copy(destination.bytes.begin(), destination.bytes.end(),
              reinterpret_cast<std::uint8_t*>(&remote.sin_addr.s_addr));
    const int initial = connect(socket_guard.value,
        reinterpret_cast<const sockaddr*>(&remote), sizeof(remote));
    if (initial != 0) {
        const int error = WSAGetLastError();
        if (error != WSAEWOULDBLOCK && error != WSAEINPROGRESS && error != WSAEINVAL)
            return false;
        fd_set writable{};
        fd_set errors{};
        FD_ZERO(&writable);
        FD_ZERO(&errors);
        FD_SET(socket_guard.value, &writable);
        FD_SET(socket_guard.value, &errors);
        timeval timeout{};
        timeout.tv_sec = 1;
        if (select(0, nullptr, &writable, &errors, &timeout) <= 0 ||
            !FD_ISSET(socket_guard.value, &writable) ||
            FD_ISSET(socket_guard.value, &errors)) return false;
        int socket_error{};
        int length = sizeof(socket_error);
        if (getsockopt(socket_guard.value, SOL_SOCKET, SO_ERROR,
                       reinterpret_cast<char*>(&socket_error), &length) != 0 ||
            socket_error != 0) return false;
    }
    nonblocking = 0U;
    if (ioctlsocket(socket_guard.value, FIONBIO, &nonblocking) != 0) return false;
    const DWORD timeout_milliseconds = 1'200U;
    static_cast<void>(setsockopt(socket_guard.value, SOL_SOCKET, SO_RCVTIMEO,
        reinterpret_cast<const char*>(&timeout_milliseconds),
        sizeof(timeout_milliseconds)));
    static_cast<void>(setsockopt(socket_guard.value, SOL_SOCKET, SO_SNDTIMEO,
        reinterpret_cast<const char*>(&timeout_milliseconds),
        sizeof(timeout_milliseconds)));
    connected.value = socket_guard.value;
    socket_guard.value = INVALID_SOCKET;
    return true;
}

bool send_all(const SOCKET socket_value, const void* data, const std::size_t size) {
    const auto* bytes = static_cast<const char*>(data);
    std::size_t sent{};
    while (sent < size) {
        const int count = send(socket_value, bytes + sent,
            static_cast<int>(size - sent), 0);
        if (count <= 0) return false;
        sent += static_cast<std::size_t>(count);
    }
    return true;
}

std::optional<std::size_t> content_length(const std::string_view header) {
    std::size_t line_start{};
    while (line_start < header.size()) {
        const std::size_t line_end = header.find("\r\n", line_start);
        if (line_end == std::string_view::npos) break;
        const std::string_view line = header.substr(line_start, line_end - line_start);
        constexpr std::string_view key = "content-length:";
        if (line.size() >= key.size()) {
            bool matches = true;
            for (std::size_t index = 0U; index < key.size(); ++index) {
                const char value = line[index] >= 'A' && line[index] <= 'Z'
                    ? static_cast<char>(line[index] - 'A' + 'a') : line[index];
                if (value != key[index]) {
                    matches = false;
                    break;
                }
            }
            if (matches) {
                std::size_t offset = key.size();
                while (offset < line.size() && (line[offset] == ' ' || line[offset] == '\t'))
                    ++offset;
                std::size_t value{};
                bool any{};
                for (; offset < line.size() && line[offset] >= '0' && line[offset] <= '9';
                     ++offset) {
                    any = true;
                    const std::size_t digit = static_cast<std::size_t>(line[offset] - '0');
                    if (value > (calc::ipp::maximum_response_bytes - digit) / 10U)
                        return std::nullopt;
                    value = value * 10U + digit;
                }
                if (any) return value;
            }
        }
        line_start = line_end + 2U;
    }
    return std::nullopt;
}

bool query_ipp_capabilities(
    const std::span<const WifiInterface> interfaces,
    const calc::print::mdns_discovery::Candidate& candidate,
    calc::ipp::Capabilities& capabilities) {
    std::vector<std::string> paths;
    const std::string_view advertised(candidate.ipp_resource.data());
    if (!advertised.empty())
        paths.emplace_back(advertised.front() == '/' ? std::string(advertised)
                                                     : "/" + std::string(advertised));
    for (const std::string_view fallback : {std::string_view{"/ipp/print"},
                                            std::string_view{"/ipp/printer"},
                                            std::string_view{"/"}}) {
        if (std::find(paths.begin(), paths.end(), fallback) == paths.end())
            paths.emplace_back(fallback);
    }
    const std::string host(candidate.profile.host_text());
    for (const std::string& path : paths) {
        SocketGuard socket_guard;
        if (!connect_bound(interfaces, candidate.address, 631U, socket_guard))
            return false;
        const std::string uri = "ipp://" + host + path;
        std::array<std::uint8_t, calc::ipp::maximum_request_bytes> ipp_request{};
        std::size_t ipp_size{};
        if (calc::ipp::build_get_printer_attributes(uri, ipp_request, ipp_size) != CALC_OK)
            return false;
        const std::string http_header =
            "POST " + path + " HTTP/1.1\r\nHost: " + host +
            "\r\nContent-Type: application/ipp\r\nContent-Length: " +
            std::to_string(ipp_size) + "\r\nConnection: close\r\n\r\n";
        if (!send_all(socket_guard.value, http_header.data(), http_header.size()) ||
            !send_all(socket_guard.value, ipp_request.data(), ipp_size)) continue;

        std::array<std::uint8_t, calc::ipp::maximum_response_bytes + 4'096U> response{};
        std::size_t received{};
        std::size_t known_header_size{};
        std::optional<std::size_t> known_body_size;
        while (received < response.size()) {
            const int count = recv(socket_guard.value,
                reinterpret_cast<char*>(response.data() + received),
                static_cast<int>(response.size() - received), 0);
            if (count > 0) {
                received += static_cast<std::size_t>(count);
                if (known_header_size == 0U) {
                    constexpr std::array<std::uint8_t, 4U> marker{
                        '\r', '\n', '\r', '\n'};
                    const auto header_end = std::search(
                        response.begin(),
                        response.begin() + static_cast<std::ptrdiff_t>(received),
                        marker.begin(), marker.end());
                    if (header_end != response.begin() +
                                          static_cast<std::ptrdiff_t>(received)) {
                        known_header_size = static_cast<std::size_t>(
                            header_end - response.begin()) + marker.size();
                        known_body_size = content_length({
                            reinterpret_cast<const char*>(response.data()),
                            known_header_size});
                    }
                }
                if (known_body_size.has_value() &&
                    received >= known_header_size + *known_body_size) break;
                continue;
            }
            if (count == 0) break;
            const int error = WSAGetLastError();
            if (error == WSAETIMEDOUT || error == WSAEWOULDBLOCK) break;
            received = 0U;
            break;
        }
        if (received == 0U) continue;
        constexpr std::array<std::uint8_t, 4U> separator{'\r', '\n', '\r', '\n'};
        const auto header_end = std::search(
            response.begin(), response.begin() + static_cast<std::ptrdiff_t>(received),
            separator.begin(), separator.end());
        if (header_end == response.begin() + static_cast<std::ptrdiff_t>(received)) continue;
        const std::size_t header_size =
            static_cast<std::size_t>(header_end - response.begin()) + separator.size();
        const std::string_view header(
            reinterpret_cast<const char*>(response.data()), header_size);
        const std::size_t first_line_end = header.find("\r\n");
        if (first_line_end == std::string_view::npos ||
            header.substr(0U, first_line_end).find(" 200 ") == std::string_view::npos)
            continue;
        const std::size_t body_size = known_body_size.has_value()
            ? std::min(*known_body_size, received - header_size)
            : received - header_size;
        if (calc::ipp::parse_get_printer_attributes(
                std::span<const std::uint8_t>(response.data() + header_size,
                                              body_size),
                capabilities) == calc::ipp::ParseError::none) return true;
    }
    return false;
}

template <std::size_t Size>
void replace_text(std::array<char, Size>& destination,
                  const std::array<char, Size>& source) {
    if (source[0] != '\0') destination = source;
}

void apply_capabilities(calc::print::Profile& profile,
                        const calc::ipp::Capabilities& capabilities) {
    profile.evidence |= calc::print::evidence_ipp;
    replace_text(profile.display_name, capabilities.display_name);
    replace_text(profile.model, capabilities.model);
    profile.languages |= capabilities.languages;
    profile.paper_sizes |= capabilities.paper_sizes;
    profile.features |= capabilities.features;
    if (capabilities.resolution_dpi != 0U)
        profile.resolution_dpi = capabilities.resolution_dpi;
}

std::uint32_t query_interpreters(const std::span<const WifiInterface> interfaces,
                                 const calc::network_discovery::Ipv4Address& address) {
    const auto interface = std::find_if(interfaces.begin(), interfaces.end(),
        [&](const WifiInterface& value) { return same_subnet(value, address); });
    if (interface == interfaces.end()) return 0;
    SocketGuard socket_guard;
    socket_guard.value = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket_guard.value == INVALID_SOCKET) return 0;
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr = interface->address;
    if (bind(socket_guard.value, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) != 0) return 0;
    sockaddr_in remote{};
    remote.sin_family = AF_INET;
    remote.sin_port = htons(161);
    std::copy(address.bytes.begin(), address.bytes.end(),
              reinterpret_cast<std::uint8_t*>(&remote.sin_addr.s_addr));
    // Connected UDP restricts responses to this printer's address and port.
    if (connect(socket_guard.value, reinterpret_cast<const sockaddr*>(&remote), sizeof(remote)) != 0) return 0;
    std::array<std::uint8_t,128> request{};
    std::array<std::uint8_t,calc::print::snmp::maximum_packet> response{};
    auto cursor = calc::print::snmp::family_root;
    const auto deadline = Clock::now() + std::chrono::seconds(6);
    std::uint32_t languages{};
    for (unsigned step = 0; step < 16; ++step) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
        if (remaining <= 0) break;
        const DWORD timeout = static_cast<DWORD>(std::min<std::int64_t>(remaining, 1000));
        if (setsockopt(socket_guard.value, SOL_SOCKET, SO_RCVTIMEO,
                       reinterpret_cast<const char*>(&timeout), sizeof(timeout)) != 0) break;
        const std::uint32_t id = (static_cast<std::uint32_t>(Clock::now().time_since_epoch().count()) & 0x3fffffffU) + 1U;
        std::size_t length{};
        if (!calc::print::snmp::build_next(id, cursor, request, length) ||
            send(socket_guard.value, reinterpret_cast<const char*>(request.data()), static_cast<int>(length), 0) !=
                static_cast<int>(length)) break;
        const int received = recv(socket_guard.value, reinterpret_cast<char*>(response.data()),
                                   static_cast<int>(response.size()), 0);
        if (received <= 0) break;
        calc::print::snmp::Entry entry;
        if (calc::print::snmp::parse_next(std::span(response).first(static_cast<std::size_t>(received)),
                                         id, cursor, entry) != calc::print::snmp::Result::entry) break;
        languages |= calc::print::snmp::language_bits(entry.family);
        cursor = entry.oid;
    }
    return languages;
}

}  // namespace

CalcResult HostPrinterDiscovery::scan(calc::print::Manager& manager,
                                      PrinterDiscoveryStats& stats) const {
    stats = {};
    if (manager.state() != calc::print::ManagerState::empty &&
        manager.state() != calc::print::ManagerState::loaded)
        return CALC_ERROR_INVALID_STATE;
    WinsockSession winsock;
    if (!winsock.ready) return CALC_ERROR_UNSUPPORTED;
    std::vector<WifiInterface> interfaces;
    CalcResult result = wifi_interfaces(interfaces);
    if (result != CALC_OK) return result;
    stats.wifi_interfaces = interfaces.size();

    SocketGuard discovery_socket;
    bool unicast_reply{};
    if (!configure_multicast_socket(discovery_socket, interfaces, unicast_reply))
        return CALC_ERROR_IO;
    constexpr std::array<std::string_view, 3U> services{
        "_pdl-datastream._tcp.local", "_ipp._tcp.local", "_ipps._tcp.local"};
    if (!send_query(discovery_socket.value, interfaces, services, 12U, unicast_reply))
        return CALC_ERROR_IO;

    calc::mdns::RecordSet records;
    result = collect_responses(discovery_socket.value, std::chrono::milliseconds(800),
                               records, stats);
    if (result != CALC_OK) return result;
    const std::vector<std::string> instances =
        record_targets(records, calc::mdns::RecordType::pointer);
    query_targets(discovery_socket.value, interfaces, instances, 33U, unicast_reply);
    query_targets(discovery_socket.value, interfaces, instances, 16U, unicast_reply);
    result = collect_responses(discovery_socket.value, std::chrono::milliseconds(700),
                               records, stats);
    if (result != CALC_OK) return result;
    const std::vector<std::string> hosts =
        record_targets(records, calc::mdns::RecordType::service);
    query_targets(discovery_socket.value, interfaces, hosts, 1U, unicast_reply);
    result = collect_responses(discovery_socket.value, std::chrono::milliseconds(500),
                               records, stats);
    if (result != CALC_OK) return result;

    std::array<calc::print::mdns_discovery::Candidate,
               calc::print::mdns_discovery::maximum_candidates> candidates{};
    calc::print::mdns_discovery::ExtractionStats extraction{};
    std::size_t candidate_count{};
    result = calc::print::mdns_discovery::extract_candidates(
        records, candidates, candidate_count, extraction);
    if (result != CALC_OK) return result;
    stats.raw_instances = extraction.raw_instances;
    stats.descriptive_matches = extraction.descriptive_matches;
    stats.missing_capabilities = extraction.missing_capabilities;
    stats.candidates = candidate_count;

    std::array<bool, calc::print::mdns_discovery::maximum_candidates> raw_open{};
    probe_raw_ports(interfaces,
        std::span<const calc::print::mdns_discovery::Candidate>(
            candidates.data(), candidate_count), raw_open);
    const std::time_t now = std::time(nullptr);
    CalcResult merge_result = CALC_OK;
    for (std::size_t index = 0U; index < candidate_count; ++index) {
        if (!raw_open[index]) {
            ++stats.raw_probe_failures;
            continue;
        }
        ++stats.ipp_queries;
        calc::ipp::Capabilities capabilities{};
        if (query_ipp_capabilities(interfaces, candidates[index], capabilities))
            apply_capabilities(candidates[index].profile, capabilities);
        else
            ++stats.ipp_query_failures;
        const std::uint32_t interpreter_languages = query_interpreters(interfaces, candidates[index].address);
        if (interpreter_languages != 0) {
            candidates[index].profile.languages |= interpreter_languages;
            candidates[index].profile.evidence |= calc::print::evidence_snmp;
        }
        candidates[index].profile.evidence |= calc::print::evidence_raw_port;
        candidates[index].profile.last_seen_unix_seconds = now < 0 ? 0 : now;
        if (!calc::print::valid(candidates[index].profile)) continue;
        std::size_t profile_index{};
        const CalcResult merged = manager.merge(candidates[index].profile, profile_index);
        if (merged == CALC_OK) ++stats.saved_profiles;
        else if (merge_result == CALC_OK) merge_result = merged;
    }
    if (merge_result != CALC_OK) return merge_result;
    if (!manager.catalog().has_default && manager.catalog().count == 1U)
        return manager.make_default(0U);
    return CALC_OK;
}

}  // namespace picoos::sim
