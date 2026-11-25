#include "app/wired_settings.hpp"
#include "app/wifi_store.hpp"

#include <ff.h>
#include <pico/unique_id.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <cstdio>

namespace calc::app {
namespace {

constexpr std::size_t maximum_wired_settings_size = 512U;
#if defined(PICOOS_VALIDATE_WIRED)
// Restricted test image only; ordinary protected configuration is untouched.
constexpr const char* wired_settings_path = "0:/shared/w5500-test.cfg";
#else
constexpr const char* wired_settings_path = "0:/picoos/wired.cfg";
#endif

}  // namespace

WiredSettingsLoadResult load_wired_configuration(
    network::w5500::NetworkConfiguration& configuration, const char* path, network::IpSettings* addressing) {
    configuration = {};
    if(WifiStore::recover_named(path==nullptr?wired_settings_path:path)!=CALC_OK)
        return {WiredSettingsLoadStatus::read_error,network::w5500::WiredSettingsError::none};
    FIL file{};
    const FRESULT open_result = f_open(&file, path == nullptr ? wired_settings_path : path, FA_READ);
    if (open_result == FR_NO_FILE || open_result == FR_NO_PATH)
        return {WiredSettingsLoadStatus::missing,
                network::w5500::WiredSettingsError::none};
    if (open_result != FR_OK)
        return {WiredSettingsLoadStatus::read_error,
                network::w5500::WiredSettingsError::none};
    if (f_size(&file) > maximum_wired_settings_size) {
        static_cast<void>(f_close(&file));
        return {WiredSettingsLoadStatus::too_large,
                network::w5500::WiredSettingsError::too_large};
    }

    std::array<char, maximum_wired_settings_size> bytes{};
    UINT count{};
    const FRESULT read_result = f_read(&file, bytes.data(), bytes.size(), &count);
    const FRESULT close_result = f_close(&file);
    if (read_result != FR_OK || close_result != FR_OK) {
        std::fill(bytes.begin(), bytes.end(), '\0');
        return {WiredSettingsLoadStatus::read_error,
                network::w5500::WiredSettingsError::none};
    }

    network::w5500::WiredSettings settings{};
    const auto parse_error = network::w5500::parse_wired_settings(
        std::span<const char>(bytes.data(), count), settings);
    const network::IpSettings ip{settings.dhcp,settings.ipv4_address,settings.subnet_mask,settings.gateway,settings.dns};
    std::fill(bytes.begin(), bytes.end(), '\0');
    if (parse_error != network::w5500::WiredSettingsError::none || network::validate_ip(ip)!=nullptr)
        return {WiredSettingsLoadStatus::invalid, parse_error};
    if(addressing)*addressing=ip;

    pico_unique_board_id_t identity{};
    pico_get_unique_board_id(&identity);
    const CalcResult result = network::w5500::make_network_configuration(
        settings,
        std::span<const std::uint8_t>(identity.id, sizeof(identity.id)),
        configuration);
    return result == CALC_OK
               ? WiredSettingsLoadResult{WiredSettingsLoadStatus::ready,
                                         network::w5500::WiredSettingsError::none}
               : WiredSettingsLoadResult{WiredSettingsLoadStatus::invalid,
                                         network::w5500::WiredSettingsError::invalid_value};
}

CalcResult save_wired_configuration(const network::IpSettings& ip,const char* path){
    if(path==nullptr || network::validate_ip(ip))return CALC_ERROR_INVALID_ARGUMENT;
    const auto a=network::ipv4_text(ip.address),m=network::ipv4_text(ip.mask),g=network::ipv4_text(ip.gateway),d=network::ipv4_text(ip.dns);
    std::array<char,160> bytes{};
    const int length=std::snprintf(bytes.data(),bytes.size(),"mode=%s\nipv4=%s\nsubnet=%s\ngateway=%s\ndns=%s\n",
        ip.dhcp?"dhcp":"static",a.data(),m.data(),g.data(),d.data());
    if(length<0 || static_cast<std::size_t>(length)>=bytes.size())return CALC_ERROR_NO_SPACE;
    return WifiStore::replace_named(path,bytes.data(),static_cast<std::size_t>(length));
}

const char* wired_settings_load_status_text(const WiredSettingsLoadStatus status) {
    switch (status) {
        case WiredSettingsLoadStatus::ready: return "ready";
        case WiredSettingsLoadStatus::missing: return "wired.cfg not found";
        case WiredSettingsLoadStatus::too_large: return "wired.cfg exceeds 512 bytes";
        case WiredSettingsLoadStatus::read_error: return "wired.cfg read failed";
        case WiredSettingsLoadStatus::invalid: return "wired.cfg is invalid";
    }
    return "unknown";
}

}  // namespace calc::app
