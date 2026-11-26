#pragma once

#include <calc/api.h>
#include <calc/capp_format.h>
#include <calc/settings.hpp>

namespace calc::app {

// One scope per foreground launch, including every early loader return.
template<class Wired, class Wifi, class Bluetooth>
class LaunchConnectivity final {
public:
    LaunchConnectivity(Wired& wired, Wifi& wifi, Bluetooth& bluetooth, settings::TcpRoute route)
        : wired_(wired), wifi_(wifi), bluetooth_(bluetooth), route_(route) {}
    ~LaunchConnectivity() { apply(0); }
    LaunchConnectivity(const LaunchConnectivity&) = delete;
    LaunchConnectivity& operator=(const LaunchConnectivity&) = delete;

    void apply(std::uint32_t flags) {
        if (flags==flags_) return;
        const auto changed=flags^flags_;
        flags_=flags;
        if (changed & CALC_CAPP_STARTUP_BLUETOOTH)
            bluetooth_.set_launch_demand((flags & CALC_CAPP_STARTUP_BLUETOOTH)!=0);
        if (!(changed & (CALC_CAPP_STARTUP_ROUTED|CALC_CAPP_STARTUP_WIFI|CALC_CAPP_STARTUP_ETHERNET))) return;
        const bool routed=(flags & CALC_CAPP_STARTUP_ROUTED)!=0;
        const bool try_wired=(flags & CALC_CAPP_STARTUP_ETHERNET) ||
            (routed && route_!=settings::TcpRoute::wifi_only);
        bool wired_ready=false;
        if (try_wired && wired_.module_ready()) {
            wired_.poll(); // Advance the existing DHCP state machine. Never reset a configured port.
            bool linked=false;
            wired_ready=wired_.available() && wired_.link_up(linked)==CALC_OK && linked;
        }
        if ((flags & CALC_CAPP_STARTUP_WIFI) ||
            (routed && route_!=settings::TcpRoute::ethernet_only && !wired_ready))
            static_cast<void>(lease_.acquire(wifi_));
        else lease_.reset();
    }
private:
    Wired& wired_;
    Wifi& wifi_;
    Bluetooth& bluetooth_;
    settings::TcpRoute route_;
    typename Wifi::Lease lease_;
    std::uint32_t flags_{};
};

} // namespace calc::app
