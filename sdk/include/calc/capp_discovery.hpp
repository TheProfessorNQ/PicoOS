#ifndef CALC_CAPP_DISCOVERY_HPP
#define CALC_CAPP_DISCOVERY_HPP

#include <calc/capp_format.h>

#include <array>
#include <cstdint>
#include <span>

namespace calc::capp {

struct DiscoveryHeader {
    std::uint32_t startup_flags{};
    std::uint16_t format_minor{};
    std::uint32_t metadata_offset{};
    std::uint32_t metadata_size{};
    std::uint32_t icon_offset{};
    std::uint32_t icon_size{};
    std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE> application_id{};
};

// Performs the bounded header-only validation used for launcher discovery.
// Executing a package still requires complete streaming validation.
[[nodiscard]] bool decode_discovery_header(
    std::span<const std::uint8_t> bytes, std::uint32_t physical_size,
    std::uint32_t shell_abi_version, DiscoveryHeader& header);

}  // namespace calc::capp

#endif
