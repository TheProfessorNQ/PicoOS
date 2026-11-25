#ifndef CALC_FIRMWARE_APP_WIRED_SETTINGS_HPP
#define CALC_FIRMWARE_APP_WIRED_SETTINGS_HPP

#include <calc/w5500.hpp>
#include <calc/ip_settings.hpp>

#include <cstdint>

namespace calc::app {

enum class WiredSettingsLoadStatus : std::uint8_t {
    ready,
    missing,
    too_large,
    read_error,
    invalid,
};

struct WiredSettingsLoadResult {
    WiredSettingsLoadStatus status{WiredSettingsLoadStatus::missing};
    network::w5500::WiredSettingsError parse_error{
        network::w5500::WiredSettingsError::none};
};

[[nodiscard]] WiredSettingsLoadResult load_wired_configuration(
    network::w5500::NetworkConfiguration& configuration,
    const char* path = nullptr, network::IpSettings* addressing = nullptr);
[[nodiscard]] CalcResult save_wired_configuration(const network::IpSettings& addressing, const char* path);
[[nodiscard]] const char* wired_settings_load_status_text(
    WiredSettingsLoadStatus status);

}  // namespace calc::app

#endif
