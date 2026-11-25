#ifndef PICOOS_SIM_HOST_PRINTER_DISCOVERY_HPP
#define PICOOS_SIM_HOST_PRINTER_DISCOVERY_HPP

#include <calc/printer_manager.hpp>

#include <cstddef>

namespace picoos::sim {

struct PrinterDiscoveryStats {
    std::size_t wifi_interfaces{};
    std::size_t packets_received{};
    std::size_t raw_instances{};
    std::size_t descriptive_matches{};
    std::size_t missing_capabilities{};
    std::size_t candidates{};
    std::size_t raw_probe_failures{};
    std::size_t ipp_queries{};
    std::size_t ipp_query_failures{};
    std::size_t saved_profiles{};
};

// Windows counterpart of the eventual CYW43 scanner. It sends only mDNS
// printer-service queries on active Wi-Fi interfaces, queries IPP capabilities
// and optional read-only Printer-MIB interpreter families, and probes port 9100 only for qualified
// candidates with a recognized page language.
class HostPrinterDiscovery final {
public:
    [[nodiscard]] CalcResult scan(calc::print::Manager& manager,
                                  PrinterDiscoveryStats& stats) const;
};

}  // namespace picoos::sim

#endif
