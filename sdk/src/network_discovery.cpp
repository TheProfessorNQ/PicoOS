#include <calc/network_discovery.hpp>
#include <calc/bootp.hpp>

#include <algorithm>

namespace calc::network_discovery {
namespace {

template <std::size_t Size>
std::string_view text(const std::array<char, Size>& value) {
    const auto end = std::find(value.begin(), value.end(), '\0');
    return {value.data(), static_cast<std::size_t>(end - value.begin())};
}

template <std::size_t Size>
bool safe_text(const std::array<char, Size>& value, const bool allow_empty) {
    const auto end = std::find(value.begin(), value.end(), '\0');
    if (end == value.end() || (!allow_empty && end == value.begin())) return false;
    return std::all_of(value.begin(), end, [](const unsigned char character) {
        return character >= 0x20U && character <= 0x7eU;
    });
}

bool valid_kind(const ServiceKind kind) {
    return kind >= ServiceKind::unknown && kind <= ServiceKind::canon_management;
}

bool valid_transport(const Transport transport) {
    return transport == Transport::tcp || transport == Transport::udp;
}

bool same_service(const Service& left, const Service& right) {
    return left.transport == right.transport && left.port == right.port &&
           left.kind == right.kind;
}

}  // namespace

bool Ipv4Address::valid_unicast() const {
    if (bytes[0] == 0U || bytes[0] == 127U || bytes[0] >= 224U) return false;
    if (bytes == std::array<std::uint8_t, 4>{255U, 255U, 255U, 255U}) return false;
    return true;
}

std::string_view Service::instance_text() const { return text(instance); }
std::string_view Observation::hostname_text() const { return text(hostname); }
std::string_view Device::hostname_text() const { return text(hostname); }

void Inventory::clear() {
    count_ = 0U;
}

CalcResult Inventory::observe_device(Ipv4Address address, const std::array<std::uint8_t,6>& mac,
                                    std::int64_t when, std::size_t& index) {
    const bool has_ip = address != Ipv4Address{};
    const bool has_mac = mac != decltype(Device::mac){};
    if ((!has_ip && !has_mac) || (has_ip && !address.valid_unicast()) ||
        (mac[0] & 1U) || when < 0) return CALC_ERROR_INVALID_ARGUMENT;

    std::size_t by_mac = count_, by_ip = count_;
    for (std::size_t i = 0; i < count_; ++i) {
        if (has_mac && devices_[i].mac == mac) by_mac = i;
        if (has_ip && devices_[i].address == address) by_ip = i;
    }
    if (by_ip < count_ && has_mac && devices_[by_ip].mac != decltype(Device::mac){} &&
        devices_[by_ip].mac != mac) {
        // An address changed owners. Observations from the old owner cannot
        // describe the new one. Preserve the old device's MAC-only row.
        if (by_mac == count_ && count_ == maximum_devices) return CALC_ERROR_NO_SPACE;
        devices_[by_ip].address = {};
        devices_[by_ip].hostname = {};
        devices_[by_ip].service_count = 0;
        by_ip = count_;
    }
    if (by_mac < count_ && by_ip < count_ && by_mac != by_ip) {
        // A service was seen by IP before ARP associated it with a known MAC.
        devices_[by_ip].mac = mac;
        if (devices_[by_ip].hostname_text().empty())
            devices_[by_ip].hostname = devices_[by_mac].hostname;
        devices_[by_ip].boot_request_seen |= devices_[by_mac].boot_request_seen;
        devices_[by_ip].last_seen_unix_seconds = std::max(devices_[by_ip].last_seen_unix_seconds,
                                                          devices_[by_mac].last_seen_unix_seconds);
        std::move(devices_.begin()+by_mac+1,devices_.begin()+count_,devices_.begin()+by_mac);
        --count_;
        if (by_ip > by_mac) --by_ip;
        by_mac = by_ip;
    }
    index = by_mac < count_ ? by_mac : by_ip;
    if (index == count_) {
        if (count_ == maximum_devices) return CALC_ERROR_NO_SPACE;
        devices_[count_++] = {};
    }
    auto& device = devices_[index];
    if (has_ip && device.address != address) {
        device.address = address;
        device.service_count = 0;
    }
    if (has_mac) device.mac = mac;
    device.last_seen_unix_seconds = std::max(device.last_seen_unix_seconds,when);
    return CALC_OK;
}

CalcResult Inventory::observe_boot_request(std::span<const std::uint8_t> payload,
                                          std::uint16_t source_port, std::int64_t when,
                                          std::size_t& device_index) {
    bootp::Request request{};
    decltype(Device::hostname) hostname{};
    if (source_port != 68 || !bootp::parse(payload,request,hostname) || request.type == 4 || request.type == 7)
        return CALC_ERROR_INVALID_ARGUMENT;
    // Only ciaddr denotes an address already in use. Option 50 is a request.
    Ipv4Address current{};
    std::copy_n(request.header.begin()+12,current.bytes.size(),current.bytes.begin());
    const auto result = observe_device(current,request.mac,when,device_index);
    if (result == CALC_OK) {
        devices_[device_index].boot_request_seen = true;
        if (hostname.front()) devices_[device_index].hostname = hostname;
    }
    return result;
}

CalcResult Inventory::observe(const Observation& observation,
                              std::size_t& device_index,
                              std::size_t& service_index) {
    constexpr std::uint32_t known_flags = observation_mdns | observation_port_probe |
                                          observation_protocol_reply;
    if (!observation.address.valid_unicast() || !safe_text(observation.hostname, true) ||
        !valid_kind(observation.service.kind) ||
        !valid_transport(observation.service.transport) || observation.service.port == 0U ||
        (observation.service.flags & ~known_flags) != 0U ||
        !safe_text(observation.service.instance, true) ||
        observation.observed_unix_seconds < 0) return CALC_ERROR_INVALID_ARGUMENT;

    const auto result = observe_device(observation.address,{},observation.observed_unix_seconds,device_index);
    if (result != CALC_OK) return result;
    Device& device = devices_[device_index];
    if (!observation.hostname_text().empty()) device.hostname = observation.hostname;
    for (service_index = 0U; service_index < device.service_count; ++service_index)
        if (same_service(device.services[service_index], observation.service)) break;
    if (service_index == device.service_count) {
        if (device.service_count == maximum_services_per_device) return CALC_ERROR_NO_SPACE;
        device.services[device.service_count] = observation.service;
        service_index = device.service_count++;
        return CALC_OK;
    }
    Service& service = device.services[service_index];
    service.flags |= observation.service.flags;
    if (!observation.service.instance_text().empty())
        service.instance = observation.service.instance;
    return CALC_OK;
}

const Device* Inventory::device(const std::size_t index) const {
    return index < count_ ? &devices_[index] : nullptr;
}

bool likely_printer(const Device& device) {
    bool raw{};
    bool descriptive{};
    for (std::size_t index = 0U; index < device.service_count; ++index) {
        switch (device.services[index].kind) {
            case ServiceKind::raw_print: raw = true; break;
            case ServiceKind::ipp:
            case ServiceKind::ipps: descriptive = true; break;
            default: break;
        }
    }
    return raw && descriptive;
}

}  // namespace calc::network_discovery
