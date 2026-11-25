#pragma once
#include <calc/api.h>
#include <cstdint>

namespace calc::network {
enum class EthernetLinkMode : std::uint8_t { automatic, fixed100_half, fixed10_half };
// Resident-only snapshot; not an application ABI. Counts are volatile since
// boot. These are sampled observations, not a capture of every PHY transition.
struct EthernetDiagnostics {
    CalcResult result{CALC_ERROR_INVALID_STATE};
    std::uint8_t version{}, phy{}, mode{};
    bool sampled{}, registers_match{};
    std::uint32_t link_changes{}, read_errors{}, register_mismatches{};
    std::uint32_t hard_resets{}, soft_resets{};
    std::uint32_t phy_resets{};
    EthernetLinkMode test_mode{EthernetLinkMode::automatic};
};
}
