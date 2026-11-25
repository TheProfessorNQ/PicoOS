#ifndef CALC_NETWORK_CONFIG_HPP
#define CALC_NETWORK_CONFIG_HPP

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace calc::network {

struct Config {
    std::array<char, 33> ssid{};
    std::array<char, 64> password{};
    std::array<char, 64> ntp_server{};
    std::array<char, 256> smb_server{};
    std::array<char, 128> smb_share{};
    std::array<char, 128> smb_user{};
    std::array<char, 128> smb_password{};
    std::array<char, 64> smb_domain{};
    std::array<char, 256> smb_root{};

    [[nodiscard]] bool smb_enabled() const { return smb_server[0] != '\0'; }
};

enum class ConfigError {
    none,
    too_large,
    malformed,
    unknown_key,
    duplicate_key,
    missing_ssid,
    incomplete_smb,
    invalid_value,
};

[[nodiscard]] ConfigError parse_config(std::span<const char> bytes, Config& config);
[[nodiscard]] const char* config_error_text(ConfigError error);

}  // namespace calc::network

#endif
