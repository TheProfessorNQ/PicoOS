#include "app/network_validation.hpp"
#include "app/trampoline.h"
#include <calc/capp_format.h>
#include <hardware/watchdog.h>
#include <cstdio>

namespace calc::app {
namespace {
NetworkTime* validation_network{};
CalcResult recovery_entry(const CalcApi* api, const CalcLaunchInfo*) {
    auto& network = *validation_network;
    if (!network.wifi_ready()) return CALC_ERROR_INVALID_STATE;
    const auto disconnected = network.disconnect_count();
    const auto synchronized = network.synchronization_count();
    const auto started = api->core->monotonic_microseconds(api->core->context);
    network.request_reconnect();
    bool observed_down{};
    while (api->core->monotonic_microseconds(api->core->context) - started < 60'000'000U) {
        if (network.disconnect_count() != disconnected && !network.wifi_ready())
            observed_down = true;
        if (observed_down && network.wifi_ready() &&
            network.synchronization_count() != synchronized) {
            std::printf("wifi_recovery app_task=yes observed_down=yes link=up ntp=resynchronized elapsed_ms=%llu\n",
                static_cast<unsigned long long>((api->core->monotonic_microseconds(api->core->context)-started)/1'000U));
            return CALC_OK;
        }
        // This diagnostic owns a bounded wait. sleep_milliseconds alone does
        // not feed the watchdog; do so here, never in background maintenance.
        watchdog_update();
        api->core->sleep_milliseconds(api->core->context,50U);
    }
    std::printf("wifi_recovery timeout down=%u up=%u synced=%u\n",
        static_cast<unsigned>(observed_down),static_cast<unsigned>(network.wifi_ready()),
        static_cast<unsigned>(network.synchronization_count()!=synchronized));
    return CALC_ERROR_TIMEOUT;
}
}
CalcResult run_network_validation(NetworkTime& network, const CalcApi* api) {
    if (api == nullptr || api->core == nullptr ||
        api->core->monotonic_microseconds == nullptr || api->core->sleep_milliseconds == nullptr)
        return CALC_ERROR_UNSUPPORTED;
    validation_network = &network;
    // Known resident fixture on the ordinary app task/stack handoff. No SD write,
    // package install or arbitrary remote address is accepted by this command.
    const PicoOsAppCall call{
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&recovery_entry)),
        CALC_CAPP_APP_RAM_LIMIT_V0 - 16'384U, CALC_CAPP_APP_RAM_LIMIT_V0, api, nullptr};
    const auto result = picoos_call_with_stack(&call);
    validation_network = nullptr;
    return result;
}
}
