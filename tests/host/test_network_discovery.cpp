#include <calc/network_discovery.hpp>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

template <std::size_t Size>
void assign(std::array<char, Size>& destination, const std::string_view source) {
    require(source.size() < Size, "test text fits");
    std::copy(source.begin(), source.end(), destination.begin());
    destination[source.size()] = '\0';
}

calc::network_discovery::Observation observation(
    const calc::network_discovery::ServiceKind kind, const std::uint16_t port,
    const std::uint32_t flags) {
    calc::network_discovery::Observation value{};
    value.address.bytes = {192U, 168U, 1U, 44U};
    assign(value.hostname, "office-printer.local");
    value.service.kind = kind;
    value.service.transport = calc::network_discovery::Transport::tcp;
    value.service.port = port;
    value.service.flags = flags;
    assign(value.service.instance, "Office Laser");
    value.observed_unix_seconds = 1'794'000'000;
    return value;
}

}  // namespace

int main() {
    using namespace calc::network_discovery;
    require(printer_probe_plan.size() == 5U &&
                printer_probe_plan[0].kind == ServiceKind::raw_print &&
                printer_probe_plan[0].port == 9100U &&
                printer_probe_plan[4].kind == ServiceKind::snmp,
            "printer probing is explicit and bounded");
    Inventory inventory;
    std::size_t device_index{};
    std::size_t service_index{};
    auto raw = observation(ServiceKind::raw_print, 9100U, observation_port_probe);
    require(inventory.observe(raw, device_index, service_index) == CALC_OK &&
                device_index == 0U && service_index == 0U && inventory.count() == 1U,
            "first service creates device");
    raw.service.flags = observation_protocol_reply;
    assign(raw.service.instance, "Confirmed Laser");
    require(inventory.observe(raw, device_index, service_index) == CALC_OK &&
                inventory.device(0U)->service_count == 1U &&
                inventory.device(0U)->services[0].flags ==
                    (observation_port_probe | observation_protocol_reply) &&
                inventory.device(0U)->services[0].instance_text() == "Confirmed Laser",
            "duplicate observation enriches service");
    const auto ipp = observation(ServiceKind::ipp, 631U,
                                 observation_mdns | observation_protocol_reply);
    require(inventory.observe(ipp, device_index, service_index) == CALC_OK &&
                inventory.device(0U)->service_count == 2U &&
                likely_printer(*inventory.device(0U)),
            "raw printing plus descriptive service identifies printer");

    auto another = observation(ServiceKind::ssh, 22U, observation_port_probe);
    another.address.bytes[3] = 45U;
    assign(another.hostname, "controller.local");
    assign(another.service.instance, "");
    require(inventory.observe(another, device_index, service_index) == CALC_OK &&
                device_index == 1U && !likely_printer(*inventory.device(1U)),
            "generic discovery inventory also represents non-printers");

    auto invalid = raw;
    invalid.address.bytes = {224U, 0U, 0U, 1U};
    require(inventory.observe(invalid, device_index, service_index) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "multicast address is not stored as a device");
    invalid = raw;
    invalid.service.port = 0U;
    require(inventory.observe(invalid, device_index, service_index) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "zero port rejected");
    inventory.clear();
    require(inventory.count() == 0U && inventory.device(0U) == nullptr,
            "inventory clears deterministically");
    std::cout << "network discovery model tests passed\n";
    return 0;
}
