#include <calc/network_discovery.hpp>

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
    return kind >= ServiceKind::unknown && kind <= ServiceKind::ssh;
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
    if (bytes[0] == 169U && bytes[1] == 254U) return false;
    if (bytes == std::array<std::uint8_t, 4>{255U, 255U, 255U, 255U}) return false;
    return true;
}

std::string_view Service::instance_text() const { return text(instance); }
std::string_view Observation::hostname_text() const { return text(hostname); }
std::string_view Device::hostname_text() const { return text(hostname); }

void Inventory::clear() {
    devices_ = {};
    count_ = 0U;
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

    for (device_index = 0U; device_index < count_; ++device_index)
        if (devices_[device_index].address == observation.address) break;
    if (device_index == count_) {
        if (count_ == maximum_devices) return CALC_ERROR_NO_SPACE;
        devices_[count_] = {};
        devices_[count_].address = observation.address;
        device_index = count_++;
    }
    Device& device = devices_[device_index];
    if (!observation.hostname_text().empty()) device.hostname = observation.hostname;
    device.last_seen_unix_seconds = std::max(device.last_seen_unix_seconds,
                                             observation.observed_unix_seconds);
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
