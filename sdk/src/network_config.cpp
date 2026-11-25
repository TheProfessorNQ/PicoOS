#include <calc/network_config.hpp>

#include <algorithm>
#include <cstring>
#include <string_view>

namespace calc::network {
namespace {

bool safe_value(const std::string_view value) {
    return std::all_of(value.begin(), value.end(), [](const unsigned char character) {
        return character >= 0x20U && character <= 0x7eU;
    });
}

bool safe_smb_root(const std::string_view value) {
    if (value.empty()) return true;
    if (value.front() == '/' || value.back() == '/' || value.find('\\') != value.npos) {
        return false;
    }
    std::size_t offset{};
    while (offset < value.size()) {
        const std::size_t end = value.find('/', offset);
        const std::string_view component = value.substr(
            offset, end == value.npos ? value.size() - offset : end - offset);
        if (component.empty() || component == "." || component == "..") return false;
        if (end == value.npos) break;
        offset = end + 1U;
    }
    return safe_value(value);
}

template <std::size_t Size>
bool copy_value(const std::string_view value, std::array<char, Size>& output) {
    if (value.empty() || value.size() >= Size || !safe_value(value)) return false;
    std::copy(value.begin(), value.end(), output.begin());
    output[value.size()] = '\0';
    return true;
}

}  // namespace

ConfigError parse_config(const std::span<const char> bytes, Config& config) {
    config = {};
    constexpr std::size_t maximum_size = 1'536U;
    if (bytes.size() > maximum_size) return ConfigError::too_large;
    bool have_ssid{};
    bool have_password{};
    bool have_ntp{};
    bool have_smb_server{};
    bool have_smb_share{};
    bool have_smb_user{};
    bool have_smb_password{};
    bool have_smb_domain{};
    bool have_smb_root{};
    std::size_t offset{};
    while (offset < bytes.size()) {
        std::size_t end = offset;
        while (end < bytes.size() && bytes[end] != '\n') ++end;
        std::string_view line(bytes.data() + offset, end - offset);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1U);
        offset = end < bytes.size() ? end + 1U : end;
        if (line.empty() || line.front() == '#') continue;
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos || equals == 0U) return ConfigError::malformed;
        const std::string_view key = line.substr(0U, equals);
        const std::string_view value = line.substr(equals + 1U);
        if (key == "ssid") {
            if (have_ssid) return ConfigError::duplicate_key;
            if (!copy_value(value, config.ssid)) return ConfigError::invalid_value;
            have_ssid = true;
        } else if (key == "password") {
            if (have_password) return ConfigError::duplicate_key;
            if (!value.empty()) {
                if (!copy_value(value, config.password)) return ConfigError::invalid_value;
            }
            have_password = true;
        } else if (key == "ntp_server") {
            if (have_ntp) return ConfigError::duplicate_key;
            if (!copy_value(value, config.ntp_server)) return ConfigError::invalid_value;
            have_ntp = true;
        } else if (key == "smb_server") {
            if (have_smb_server) return ConfigError::duplicate_key;
            if (!copy_value(value, config.smb_server)) return ConfigError::invalid_value;
            have_smb_server = true;
        } else if (key == "smb_share") {
            if (have_smb_share) return ConfigError::duplicate_key;
            if (!copy_value(value, config.smb_share) || value.find('/') != value.npos ||
                value.find('\\') != value.npos) {
                return ConfigError::invalid_value;
            }
            have_smb_share = true;
        } else if (key == "smb_user") {
            if (have_smb_user) return ConfigError::duplicate_key;
            if (!copy_value(value, config.smb_user)) return ConfigError::invalid_value;
            have_smb_user = true;
        } else if (key == "smb_password") {
            if (have_smb_password) return ConfigError::duplicate_key;
            if (!value.empty() && !copy_value(value, config.smb_password)) {
                return ConfigError::invalid_value;
            }
            have_smb_password = true;
        } else if (key == "smb_domain") {
            if (have_smb_domain) return ConfigError::duplicate_key;
            if (!value.empty() && !copy_value(value, config.smb_domain)) {
                return ConfigError::invalid_value;
            }
            have_smb_domain = true;
        } else if (key == "smb_root") {
            if (have_smb_root) return ConfigError::duplicate_key;
            if (!safe_smb_root(value)) return ConfigError::invalid_value;
            if (!value.empty() && !copy_value(value, config.smb_root)) {
                return ConfigError::invalid_value;
            }
            have_smb_root = true;
        } else {
            return ConfigError::unknown_key;
        }
    }
    if (!have_ssid) return ConfigError::missing_ssid;
    const bool have_any_smb = have_smb_server || have_smb_share || have_smb_user ||
                              have_smb_password || have_smb_domain || have_smb_root;
    if (have_any_smb && (!have_smb_server || !have_smb_share || !have_smb_user)) {
        return ConfigError::incomplete_smb;
    }
    if (!have_ntp) {
        constexpr char default_server[] = "pool.ntp.org";
        std::copy(std::begin(default_server), std::end(default_server), config.ntp_server.begin());
    }
    return ConfigError::none;
}

const char* config_error_text(const ConfigError error) {
    switch (error) {
        case ConfigError::none: return "none";
        case ConfigError::too_large: return "configuration exceeds 1536 bytes";
        case ConfigError::malformed: return "expected key=value";
        case ConfigError::unknown_key: return "unknown key";
        case ConfigError::duplicate_key: return "duplicate key";
        case ConfigError::missing_ssid: return "missing ssid";
        case ConfigError::incomplete_smb: return "SMB requires server, share, and user";
        case ConfigError::invalid_value: return "invalid value";
    }
    return "unknown";
}

}  // namespace calc::network
