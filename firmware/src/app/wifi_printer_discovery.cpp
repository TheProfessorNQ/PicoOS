#include "app/wifi_printer_discovery.hpp"
#include "app/faults.hpp"

#include <calc/ipp.hpp>
#include <calc/mdns.hpp>
#include <calc/printer_mdns.hpp>
#include <calc/printer_snmp.hpp>

#include <pico/cyw43_arch.h>
#include <pico/stdlib.h>

#include <lwip/igmp.h>
#include <lwip/netif.h>
#include <lwip/tcp.h>
#include <lwip/udp.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <span>
#include <string_view>

namespace calc::app {
namespace {

constexpr std::uint16_t mdns_port = 5353U;
constexpr std::uint32_t connect_timeout_ms = 1'500U;
constexpr std::uint32_t response_timeout_ms = 2'000U;
constexpr std::size_t maximum_mdns_packet = 9'000U;
constexpr std::size_t maximum_http_header = 1'024U;
constexpr std::size_t maximum_http_response = calc::ipp::maximum_response_bytes + 4'096U;

std::uint32_t now_ms() {
    return static_cast<std::uint32_t>(time_us_64() / 1'000U);
}

bool wait_milliseconds(const std::uint32_t duration, const std::atomic_bool& cancelled) {
    const std::uint32_t started = now_ms();
    while (now_ms() - started < duration) {
        if (cancelled.load(std::memory_order_acquire)) return false;
        sleep_ms(5U);
    }
    return true;
}

struct DiscoveryBuffers {
    calc::mdns::RecordSet records{};
    std::array<std::uint8_t, maximum_mdns_packet> mdns_packet{};
};

struct ProbeBuffers {
    std::array<std::uint8_t, calc::ipp::maximum_request_bytes> ipp_request{};
    std::array<char, maximum_http_header> http_header{};
    std::array<std::uint8_t, maximum_http_response> http_response{};
};

// mDNS collection ends and its UDP callback is detached before IPP probing.
// Keep only the current phase's scratch buffers resident; extracted candidates
// own their strings and survive the transition.
union ScanBuffers {
    DiscoveryBuffers discovery;
    ProbeBuffers probe;
    ScanBuffers() : discovery{} {}
};

struct ScanState {
    ScanBuffers* buffers{};
    std::array<calc::print::mdns_discovery::Candidate,
               calc::print::mdns_discovery::maximum_candidates> candidates{};
    std::atomic<tcp_pcb*> tcp{};
    std::atomic<bool> connected{};
    std::atomic<bool> failed{};
    std::atomic<bool> peer_closed{};
    std::atomic<bool> response_overflow{};
    std::atomic<std::size_t> response_size{};
    std::atomic<std::uint32_t> queued{};
    std::atomic<std::uint32_t> acknowledged{};
    std::atomic<std::uint32_t> last_progress_ms{};
    std::size_t packets_received{};
    const std::atomic_bool* cancelled{};
    WifiPrinterDiscoveryStats stats{};
    std::array<bool, calc::print::mdns_discovery::maximum_candidates> qualified{};

    [[nodiscard]] bool stopping() const {
        return cancelled->load(std::memory_order_acquire);
    }
};

ScanState state;

bool append_u16(std::span<std::uint8_t> output, std::size_t& size,
                const std::uint16_t value) {
    if (size + 2U > output.size()) return false;
    output[size++] = static_cast<std::uint8_t>(value >> 8U);
    output[size++] = static_cast<std::uint8_t>(value);
    return true;
}

bool append_name(std::span<std::uint8_t> output, std::size_t& size,
                 std::string_view name) {
    while (!name.empty()) {
        const std::size_t separator = name.find('.');
        const std::string_view label = name.substr(0U, separator);
        if (label.empty() || label.size() > 63U || size + 1U + label.size() > output.size())
            return false;
        output[size++] = static_cast<std::uint8_t>(label.size());
        std::copy(label.begin(), label.end(), output.begin() +
                  static_cast<std::ptrdiff_t>(size));
        size += label.size();
        name = separator == std::string_view::npos
            ? std::string_view{} : name.substr(separator + 1U);
    }
    if (size == output.size()) return false;
    output[size++] = 0U;
    return true;
}

bool build_query(const std::span<const std::string_view> names,
                 const calc::mdns::RecordType type,
                 std::span<std::uint8_t> output, std::size_t& size,
                 const bool request_unicast) {
    size = 12U;
    if (names.empty() || names.size() > 65'535U || output.size() < size) return false;
    std::fill(output.begin(), output.begin() + 12, 0U);
    output[4U] = static_cast<std::uint8_t>(names.size() >> 8U);
    output[5U] = static_cast<std::uint8_t>(names.size());
    for (const std::string_view name : names) {
        if (!append_name(output, size, name) ||
            !append_u16(output, size, static_cast<std::uint16_t>(type)) ||
            !append_u16(output, size, request_unicast ? 0x8001U : 1U)) return false;
    }
    return true;
}

void mdns_receive(void* context, udp_pcb*, pbuf* packet, const ip_addr_t*, u16_t) {
    const FaultActivityScope evidence(FaultActivity::printer_decode);
    auto& scan = *static_cast<ScanState*>(context);
    if (packet != nullptr && packet->tot_len <= scan.buffers->discovery.mdns_packet.size()) {
        const u16_t copied = pbuf_copy_partial(packet, scan.buffers->discovery.mdns_packet.data(),
                                               packet->tot_len, 0U);
        if (copied == packet->tot_len) {
            ++scan.packets_received;
            static_cast<void>(scan.buffers->discovery.records.append_response(
                std::span<const std::uint8_t>(scan.buffers->discovery.mdns_packet.data(), copied)));
        }
    }
    if (packet != nullptr) pbuf_free(packet);
}

bool send_mdns_query(udp_pcb* socket, const ip_addr_t& group,
                     const std::span<const std::string_view> names,
                     const calc::mdns::RecordType type,
                     const bool request_unicast = true) {
    std::array<std::uint8_t, 1'400U> query{};
    std::size_t query_size{};
    if (!build_query(names, type, query, query_size, request_unicast)) return false;
    pbuf* packet = pbuf_alloc(PBUF_TRANSPORT, static_cast<u16_t>(query_size), PBUF_RAM);
    if (packet == nullptr) return false;
    const err_t copied = pbuf_take(packet, query.data(), query_size);
    const err_t sent = copied == ERR_OK ? udp_sendto(socket, packet, &group, mdns_port)
                                        : copied;
    pbuf_free(packet);
    return sent == ERR_OK;
}

template <calc::mdns::RecordType Type>
std::size_t snapshot_targets(
    const calc::mdns::RecordSet& records,
    std::array<std::string_view, calc::mdns::maximum_records>& views) {
    std::size_t count{};
    for (std::size_t index = 0U; index < records.count(); ++index) {
        const calc::mdns::Record* record = records.record(index);
        if (record == nullptr || record->type != Type || record->target_text().empty()) continue;
        const std::string_view target = record->target_text();
        bool duplicate{};
        for (std::size_t prior = 0U; prior < count; ++prior)
            duplicate = duplicate || calc::mdns::equal_name(views[prior], target);
        if (duplicate || count == views.size()) continue;
        views[count++] = target;
    }
    return count;
}

bool collect_mdns(ScanState& scan) {
    scan.buffers->discovery.records.clear();
    scan.packets_received = 0U;
    ip4_addr_t group_v4{};
    if (ip4addr_aton("224.0.0.251", &group_v4) == 0) return false;
    ip_addr_t group{};
    ip_addr_copy_from_ip4(group, group_v4);

    cyw43_arch_lwip_begin();
    netif* interface = netif_default;
    udp_pcb* socket = udp_new_ip_type(IPADDR_TYPE_V4);
    const bool bound = socket != nullptr &&
                       udp_bind(socket, IP_ANY_TYPE, mdns_port) == ERR_OK;
    const bool joined = bound && interface != nullptr &&
                        igmp_joingroup_netif(interface, &group_v4) == ERR_OK;
    bool ready = joined;
    if (ready) {
        udp_set_multicast_ttl(socket, 255U);
        udp_recv(socket, mdns_receive, &scan);
        std::printf("printer scan wifi=%s joined=yes\n",
                    ip4addr_ntoa(netif_ip4_addr(interface)));
    }
    constexpr std::array services{
        std::string_view{"_pdl-datastream._tcp.local"},
        std::string_view{"_ipp._tcp.local"},
        std::string_view{"_ipps._tcp.local"}};
    if (ready) ready = send_mdns_query(socket, group, services,
                                       calc::mdns::RecordType::pointer);
    cyw43_arch_lwip_end();
    if (!ready) {
        cyw43_arch_lwip_begin();
        if (joined)
            static_cast<void>(igmp_leavegroup_netif(interface, &group_v4));
        if (socket != nullptr) udp_remove(socket);
        cyw43_arch_lwip_end();
        return false;
    }
    std::array<std::string_view, calc::mdns::maximum_records> views{};
    // A new short-lived browser has an empty cache: request unicast replies
    // initially (RFC 6762 section 5.4), but keep multicast reception enabled.
    // Retry once after a second with ordinary multicast questions. A single
    // lost query/response must not end discovery before any service is seen.
    if (wait_milliseconds(1'000U, *scan.cancelled)) {
        cyw43_arch_lwip_begin();
        static_cast<void>(send_mdns_query(socket, group, services,
                                          calc::mdns::RecordType::pointer, false));
        cyw43_arch_lwip_end();
    }
    // The views are used only under the lwIP lock that protects scan.buffers->discovery.records.
    if (wait_milliseconds(800U, *scan.cancelled)) {
        cyw43_arch_lwip_begin();
        const std::size_t count = snapshot_targets<calc::mdns::RecordType::pointer>(
            scan.buffers->discovery.records, views);
        for (std::size_t index = 0U; index < count; ++index) {
            const std::array one{views[index]};
            static_cast<void>(send_mdns_query(socket, group, one,
                                              calc::mdns::RecordType::service));
            static_cast<void>(send_mdns_query(socket, group, one,
                                              calc::mdns::RecordType::text));
        }
        cyw43_arch_lwip_end();
    }

    if (wait_milliseconds(700U, *scan.cancelled)) {
        cyw43_arch_lwip_begin();
        const std::size_t count =
            snapshot_targets<calc::mdns::RecordType::service>(scan.buffers->discovery.records, views);
        for (std::size_t index = 0U; index < count; ++index) {
            const std::array one{views[index]};
            static_cast<void>(send_mdns_query(socket, group, one,
                                              calc::mdns::RecordType::address_v4));
        }
        cyw43_arch_lwip_end();
        static_cast<void>(wait_milliseconds(500U, *scan.cancelled));
    }

    cyw43_arch_lwip_begin();
    udp_recv(socket, nullptr, nullptr);
    static_cast<void>(igmp_leavegroup_netif(interface, &group_v4));
    udp_remove(socket);
    cyw43_arch_lwip_end();
    return true;
}

err_t tcp_connected(void* context, tcp_pcb*, const err_t error) {
    auto& scan = *static_cast<ScanState*>(context);
    if (error == ERR_OK) scan.connected.store(true, std::memory_order_release);
    else scan.failed.store(true, std::memory_order_release);
    scan.last_progress_ms.store(now_ms(), std::memory_order_release);
    return ERR_OK;
}

err_t tcp_sent_data(void* context, tcp_pcb*, const u16_t length) {
    auto& scan = *static_cast<ScanState*>(context);
    scan.acknowledged.fetch_add(length, std::memory_order_release);
    scan.last_progress_ms.store(now_ms(), std::memory_order_release);
    return ERR_OK;
}

err_t tcp_received(void* context, tcp_pcb* pcb, pbuf* packet, const err_t error) {
    auto& scan = *static_cast<ScanState*>(context);
    if (packet == nullptr) {
        scan.peer_closed.store(true, std::memory_order_release);
        return ERR_OK;
    }
    if (error == ERR_OK) {
        const std::size_t offset = scan.response_size.load(std::memory_order_relaxed);
        if (offset + packet->tot_len <= scan.buffers->probe.http_response.size()) {
            const u16_t copied = pbuf_copy_partial(packet, scan.buffers->probe.http_response.data() + offset,
                                                   packet->tot_len, 0U);
            if (copied == packet->tot_len)
                scan.response_size.store(offset + copied, std::memory_order_release);
        } else {
            scan.response_overflow.store(true, std::memory_order_release);
        }
        tcp_recved(pcb, packet->tot_len);
        scan.last_progress_ms.store(now_ms(), std::memory_order_release);
    }
    pbuf_free(packet);
    return ERR_OK;
}

void tcp_failed(void* context, err_t) {
    auto& scan = *static_cast<ScanState*>(context);
    scan.tcp.store(nullptr, std::memory_order_release);
    scan.connected.store(false, std::memory_order_release);
    scan.failed.store(true, std::memory_order_release);
}

void close_tcp(ScanState& scan) {
    cyw43_arch_lwip_begin();
    tcp_pcb* pcb = scan.tcp.exchange(nullptr, std::memory_order_acq_rel);
    if (pcb != nullptr) {
        tcp_arg(pcb, nullptr);
        tcp_err(pcb, nullptr);
        tcp_recv(pcb, nullptr);
        tcp_sent(pcb, nullptr);
        const bool drained = scan.queued.load(std::memory_order_acquire) ==
                             scan.acknowledged.load(std::memory_order_acquire);
        if (!drained || tcp_close(pcb) != ERR_OK) tcp_abort(pcb);
    }
    cyw43_arch_lwip_end();
    scan.connected.store(false, std::memory_order_release);
}

// Scan scratch is needed only while this serialized worker operation runs.
// Return it to the libc heap for SMB and other OS work after every exit path.
class ScanLease {
public:
    explicit ScanLease(ScanState& scan) : scan_(scan) {
        void* memory = std::malloc(sizeof(ScanBuffers));
        if (memory != nullptr)
            scan_.buffers = std::construct_at(static_cast<ScanBuffers*>(memory));
    }
    ~ScanLease() {
        const FaultActivityScope evidence(FaultActivity::printer_cleanup);
        if (scan_.buffers == nullptr) return;
        close_tcp(scan_);
        std::destroy_at(scan_.buffers);
        std::free(scan_.buffers);
        scan_.buffers = nullptr;
        scan_.cancelled = nullptr;
    }
    ScanLease(const ScanLease&) = delete;
    ScanLease& operator=(const ScanLease&) = delete;
private:
    ScanState& scan_;
};

bool open_tcp(ScanState& scan,
              const calc::network_discovery::Ipv4Address& address,
              const std::uint16_t port) {
    close_tcp(scan);
    if (scan.stopping()) return false;
    scan.connected.store(false, std::memory_order_release);
    scan.failed.store(false, std::memory_order_release);
    scan.peer_closed.store(false, std::memory_order_release);
    scan.response_overflow.store(false, std::memory_order_release);
    scan.response_size.store(0U, std::memory_order_release);
    scan.queued.store(0U, std::memory_order_release);
    scan.acknowledged.store(0U, std::memory_order_release);
    scan.last_progress_ms.store(now_ms(), std::memory_order_release);
    ip4_addr_t destination{};
    IP4_ADDR(&destination, address.bytes[0], address.bytes[1],
             address.bytes[2], address.bytes[3]);

    cyw43_arch_lwip_begin();
    tcp_pcb* pcb = tcp_new_ip_type(IPADDR_TYPE_V4);
    scan.tcp.store(pcb, std::memory_order_release);
    err_t result = ERR_MEM;
    if (pcb != nullptr) {
        tcp_arg(pcb, &scan);
        tcp_err(pcb, tcp_failed);
        tcp_recv(pcb, tcp_received);
        tcp_sent(pcb, tcp_sent_data);
        result = tcp_connect(pcb, &destination, port, tcp_connected);
    }
    cyw43_arch_lwip_end();
    if (pcb == nullptr || result != ERR_OK) {
        close_tcp(scan);
        return false;
    }
    const std::uint32_t started = now_ms();
    while (!scan.connected.load(std::memory_order_acquire) &&
           !scan.failed.load(std::memory_order_acquire) &&
           !scan.stopping() &&
           now_ms() - started < connect_timeout_ms) {
        sleep_ms(2U);
    }
    if (scan.stopping() || !scan.connected.load(std::memory_order_acquire)) {
        close_tcp(scan);
        return false;
    }
    return true;
}

bool send_all(ScanState& scan, const void* data, const std::size_t size) {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    std::size_t offset{};
    const std::uint32_t started = now_ms();
    while (offset < size && !scan.failed.load(std::memory_order_acquire) &&
           !scan.peer_closed.load(std::memory_order_acquire) &&
           !scan.stopping() &&
           now_ms() - started < response_timeout_ms) {
        std::size_t accepted{};
        cyw43_arch_lwip_begin();
        tcp_pcb* pcb = scan.tcp.load(std::memory_order_acquire);
        if (pcb != nullptr) {
            accepted = std::min<std::size_t>(
                {size - offset, 1'024U, static_cast<std::size_t>(tcp_sndbuf(pcb))});
            if (accepted != 0U) {
                const err_t result = tcp_write(pcb, bytes + offset,
                    static_cast<u16_t>(accepted), TCP_WRITE_FLAG_COPY);
                if (result == ERR_OK) {
                    scan.queued.fetch_add(static_cast<std::uint32_t>(accepted),
                                          std::memory_order_release);
                    static_cast<void>(tcp_output(pcb));
                } else if (result != ERR_MEM) {
                    scan.failed.store(true, std::memory_order_release);
                    accepted = 0U;
                } else accepted = 0U;
            }
        }
        cyw43_arch_lwip_end();
        offset += accepted;
        if (accepted == 0U) sleep_ms(2U);
    }
    if (offset != size) return false;
    while (scan.acknowledged.load(std::memory_order_acquire) !=
               scan.queued.load(std::memory_order_acquire) &&
           !scan.failed.load(std::memory_order_acquire) &&
           !scan.stopping() &&
           now_ms() - started < response_timeout_ms) {
        sleep_ms(2U);
    }
    return !scan.stopping() && !scan.failed.load(std::memory_order_acquire) &&
           scan.acknowledged.load(std::memory_order_acquire) ==
               scan.queued.load(std::memory_order_acquire);
}

bool wait_for_response(ScanState& scan) {
    const std::uint32_t started = now_ms();
    while (!scan.failed.load(std::memory_order_acquire) &&
           !scan.response_overflow.load(std::memory_order_acquire) &&
           !scan.peer_closed.load(std::memory_order_acquire) &&
           !scan.stopping() &&
           now_ms() - started < response_timeout_ms) {
        sleep_ms(2U);
    }
    return !scan.stopping() && !scan.failed.load(std::memory_order_acquire) &&
           !scan.response_overflow.load(std::memory_order_acquire) &&
           scan.response_size.load(std::memory_order_acquire) != 0U;
}

std::size_t find_http_body(const std::span<const std::uint8_t> response) {
    constexpr std::array<std::uint8_t, 4U> marker{'\r', '\n', '\r', '\n'};
    const auto found = std::search(response.begin(), response.end(),
                                   marker.begin(), marker.end());
    return found == response.end()
        ? response.size() : static_cast<std::size_t>(found - response.begin()) + marker.size();
}

bool http_ok(const std::span<const std::uint8_t> response, const std::size_t body) {
    if (body == response.size()) return false;
    const std::string_view header(reinterpret_cast<const char*>(response.data()), body);
    const std::size_t end = header.find("\r\n");
    return end != std::string_view::npos &&
           header.substr(0U, end).find(" 200 ") != std::string_view::npos;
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

bool query_ipp(ScanState& scan,
               const calc::print::mdns_discovery::Candidate& candidate,
               calc::ipp::Capabilities& capabilities) {
    std::array<std::array<char, 80U>, 4U> path_storage{};
    std::array<std::string_view, 4U> paths{};
    std::size_t path_count{};
    const std::string_view advertised(candidate.ipp_resource.data());
    if (!advertised.empty() && advertised.size() + (advertised.front() == '/' ? 0U : 1U) <
                                   path_storage[0].size()) {
        std::size_t offset{};
        if (advertised.front() != '/') path_storage[0][offset++] = '/';
        std::copy(advertised.begin(), advertised.end(), path_storage[0].begin() +
                  static_cast<std::ptrdiff_t>(offset));
        paths[path_count++] = {path_storage[0].data(), offset + advertised.size()};
    }
    for (const std::string_view fallback : {std::string_view{"/ipp/print"},
                                            std::string_view{"/ipp/printer"},
                                            std::string_view{"/"}}) {
        bool duplicate{};
        for (std::size_t index = 0U; index < path_count; ++index)
            duplicate = duplicate || paths[index] == fallback;
        if (!duplicate) paths[path_count++] = fallback;
    }

    const std::string_view host = candidate.profile.host_text();
    for (std::size_t path_index = 0U; path_index < path_count; ++path_index) {
        if (!open_tcp(scan, candidate.address, 631U)) return false;
        std::array<char, 400U> uri{};
        const int uri_length = std::snprintf(uri.data(), uri.size(), "ipp://%.*s%.*s",
            static_cast<int>(host.size()), host.data(),
            static_cast<int>(paths[path_index].size()), paths[path_index].data());
        if (uri_length <= 0 || static_cast<std::size_t>(uri_length) >= uri.size()) {
            close_tcp(scan);
            return false;
        }
        std::size_t request_size{};
        if (calc::ipp::build_get_printer_attributes(
                std::string_view(uri.data(), static_cast<std::size_t>(uri_length)),
                scan.buffers->probe.ipp_request, request_size) != CALC_OK) {
            close_tcp(scan);
            return false;
        }
        const int header_size = std::snprintf(
            scan.buffers->probe.http_header.data(), scan.buffers->probe.http_header.size(),
            "POST %.*s HTTP/1.1\r\nHost: %.*s\r\nContent-Type: application/ipp\r\n"
            "Content-Length: %u\r\nConnection: close\r\n\r\n",
            static_cast<int>(paths[path_index].size()), paths[path_index].data(),
            static_cast<int>(host.size()), host.data(), static_cast<unsigned>(request_size));
        const bool header_valid = header_size > 0 &&
            static_cast<std::size_t>(header_size) < scan.buffers->probe.http_header.size();
        const bool sent = header_valid &&
            send_all(scan, scan.buffers->probe.http_header.data(), static_cast<std::size_t>(header_size)) &&
            send_all(scan, scan.buffers->probe.ipp_request.data(), request_size);
        const bool received = sent && wait_for_response(scan);
        const std::size_t response_size = scan.response_size.load(std::memory_order_acquire);
        const std::span<const std::uint8_t> response(scan.buffers->probe.http_response.data(), response_size);
        const std::size_t body = find_http_body(response);
        const bool parsed = received && http_ok(response, body) &&
            calc::ipp::parse_get_printer_attributes(response.subspan(body), capabilities) ==
                calc::ipp::ParseError::none;
        close_tcp(scan);
        if (parsed) return true;
    }
    return false;
}

struct SnmpProbe {
    ScanState& scan;
    ip_addr_t peer{};
    std::atomic<std::size_t> received{};
};

void snmp_received(void* context, udp_pcb*, pbuf* packet, const ip_addr_t* address, u16_t port) {
    auto& probe = *static_cast<SnmpProbe*>(context);
    if (packet != nullptr && address != nullptr && port == 161 &&
        ip_addr_cmp(address, &probe.peer) && packet->tot_len != 0 &&
        packet->tot_len <= print::snmp::maximum_packet &&
        probe.received.load(std::memory_order_acquire) == 0) {
        const u16_t copied = pbuf_copy_partial(packet, probe.scan.buffers->probe.http_response.data(),
                                               packet->tot_len, 0);
        if (copied == packet->tot_len) probe.received.store(copied, std::memory_order_release);
    }
    if (packet != nullptr) pbuf_free(packet);
}

std::uint32_t query_interpreters(ScanState& scan,
                                const calc::network_discovery::Ipv4Address& address) {
    // IPP formats are not necessarily the raw printer's interpreter list. Use a
    // bounded, optional read-only Printer-MIB walk to add explicit languages.
    // Reuse the finished HTTP phase's buffers; never allocate another response.
    close_tcp(scan);
    SnmpProbe probe{scan};
    IP_ADDR4(&probe.peer, address.bytes[0], address.bytes[1], address.bytes[2], address.bytes[3]);
    cyw43_arch_lwip_begin();
    udp_pcb* socket = udp_new_ip_type(IPADDR_TYPE_V4);
    if (socket != nullptr) udp_recv(socket, snmp_received, &probe);
    cyw43_arch_lwip_end();
    if (socket == nullptr) return 0;
    auto cursor = print::snmp::family_root;
    std::uint32_t languages{};
    const std::uint32_t started = now_ms();
    for (unsigned step = 0; step < 16 && !scan.stopping() && now_ms() - started < 6'000U; ++step) {
        const std::uint32_t id = ((started + step) & 0x3fffffffU) + 1U;
        std::size_t length{};
        if (!print::snmp::build_next(id, cursor, scan.buffers->probe.ipp_request, length)) break;
        cyw43_arch_lwip_begin();
        probe.received.store(0, std::memory_order_release);
        pbuf* packet = pbuf_alloc(PBUF_TRANSPORT, static_cast<u16_t>(length), PBUF_RAM);
        err_t result = ERR_MEM;
        if (packet != nullptr) {
            result = pbuf_take(packet, scan.buffers->probe.ipp_request.data(), static_cast<u16_t>(length));
            if (result == ERR_OK) result = udp_sendto(socket, packet, &probe.peer, 161);
            pbuf_free(packet);
        }
        cyw43_arch_lwip_end();
        if (result != ERR_OK) break;
        const std::uint32_t sent = now_ms();
        while (probe.received.load(std::memory_order_acquire) == 0 && !scan.stopping() &&
               now_ms() - sent < 1'000U && now_ms() - started < 6'000U) sleep_ms(2);
        const std::size_t count = probe.received.load(std::memory_order_acquire);
        if (count == 0 || scan.stopping()) break;
        print::snmp::Entry entry;
        const auto parsed = print::snmp::parse_next(
            {scan.buffers->probe.http_response.data(), count}, id, cursor, entry);
        if (parsed != print::snmp::Result::entry) break;
        languages |= print::snmp::language_bits(entry.family);
        cursor = entry.oid;
    }
    cyw43_arch_lwip_begin();
    udp_recv(socket, nullptr, nullptr);
    udp_remove(socket);
    cyw43_arch_lwip_end();
    return languages;
}

}  // namespace

CalcResult WifiPrinterDiscovery::scan(const std::atomic_bool& cancelled) {
    if (state.buffers != nullptr) return CALC_ERROR_RESOURCE_BUSY;
    state.stats = {};
    state.qualified = {};
    NetworkTime::Lease radio;
    if(!radio.acquire(network_))return CALC_ERROR_INVALID_STATE;
    const auto ready=network_.wait_ready(&cancelled);if(ready!=CALC_OK)return ready;
    FaultActivityScope evidence(FaultActivity::printer_allocate);
    const ScanLease lease(state);
    if (state.buffers == nullptr) return CALC_ERROR_OUT_OF_MEMORY;
    state.cancelled = &cancelled;
    evidence.set(FaultActivity::printer_mdns);
    if (!collect_mdns(state)) return CALC_ERROR_IO;
    if (state.stopping()) return CALC_ERROR_CANCELLED;
    auto& stats = state.stats;
    stats.packets_received = state.packets_received;
    print::mdns_discovery::ExtractionStats extraction{};
    std::size_t candidate_count{};
    evidence.set(FaultActivity::printer_extract);
    const CalcResult extracted = print::mdns_discovery::extract_candidates(
        state.buffers->discovery.records, state.candidates, candidate_count, extraction);
    if (extracted != CALC_OK) return extracted;
    std::destroy_at(&state.buffers->discovery);
    std::construct_at(&state.buffers->probe);
    stats.candidates = candidate_count;
    std::printf("printer discovery packets=%u raw=%u descriptive=%u incomplete=%u candidates=%u\n",
                static_cast<unsigned>(stats.packets_received),
                static_cast<unsigned>(extraction.raw_instances),
                static_cast<unsigned>(extraction.descriptive_matches),
                static_cast<unsigned>(extraction.missing_capabilities),
                static_cast<unsigned>(candidate_count));
    for (std::size_t index = 0U; index < candidate_count; ++index) {
        if (state.stopping()) return CALC_ERROR_CANCELLED;
        auto& candidate = state.candidates[index];
        evidence.set(FaultActivity::printer_raw);
        if (!open_tcp(state, candidate.address, print::raw_tcp_port)) {
            ++stats.raw_probe_failures;
            continue;
        }
        close_tcp(state);
        ipp::Capabilities capabilities{};
        evidence.set(FaultActivity::printer_ipp);
        if (query_ipp(state, candidate, capabilities))
            apply_capabilities(candidate.profile, capabilities);
        else
            ++stats.ipp_query_failures;
        evidence.set(FaultActivity::printer_snmp);
        const std::uint32_t interpreter_languages = query_interpreters(state, candidate.address);
        if (interpreter_languages != 0) {
            candidate.profile.languages |= interpreter_languages;
            candidate.profile.evidence |= print::evidence_snmp;
        }
        std::printf("printer interpreters host=%s languages=0x%lx\n",
                    candidate.profile.host.data(), static_cast<unsigned long>(interpreter_languages));
        candidate.profile.evidence |= print::evidence_raw_port;
        state.qualified[index] = print::valid(candidate.profile);
    }
    return state.stopping() ? CALC_ERROR_CANCELLED : CALC_OK;
}

CalcResult WifiPrinterDiscovery::save_results(print::Manager& manager,
                                               WifiPrinterDiscoveryStats& stats) {
    stats = state.stats;
    if (manager.state() != print::ManagerState::empty &&
        manager.state() != print::ManagerState::loaded)
        return CALC_ERROR_INVALID_STATE;
    CalcResult merge_result = CALC_OK;
    for (std::size_t index = 0U; index < stats.candidates; ++index) {
        if (!state.qualified[index]) continue;
        std::size_t profile_index{};
        const CalcResult merged = manager.merge(state.candidates[index].profile, profile_index);
        if (merged == CALC_OK) ++stats.saved_profiles;
        else if (merge_result == CALC_OK) merge_result = merged;
    }
    if (merge_result == CALC_OK && !manager.catalog().has_default &&
        manager.catalog().count == 1U)
        merge_result = manager.make_default(0U);
    return merge_result;
}

}  // namespace calc::app
