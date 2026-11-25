#ifndef CALC_FIRMWARE_APP_WIFI_PRINTER_DISCOVERY_HPP
#define CALC_FIRMWARE_APP_WIFI_PRINTER_DISCOVERY_HPP

#include "app/network_time.hpp"

#include <calc/printer_manager.hpp>

#include <cstddef>
#include <atomic>

namespace calc::app {

struct WifiPrinterDiscoveryStats {
    std::size_t packets_received{};
    std::size_t candidates{};
    std::size_t raw_probe_failures{};
    std::size_t ipp_query_failures{};
    std::size_t saved_profiles{};
};

// One worker-owned scan, followed by foreground-owned profile persistence.
class WifiPrinterDiscovery final {
public:
    explicit WifiPrinterDiscovery(NetworkTime& network) : network_(network) {}

    [[nodiscard]] CalcResult scan(const std::atomic_bool& cancelled);
    [[nodiscard]] CalcResult save_results(print::Manager& manager,
                                          WifiPrinterDiscoveryStats& stats);

private:
    NetworkTime& network_;
};

}  // namespace calc::app

#endif
