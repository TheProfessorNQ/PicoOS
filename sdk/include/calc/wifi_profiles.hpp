#pragma once
#include <calc/api.h>
#include <calc/ip_settings.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::wifi {
inline constexpr std::size_t maximum_profiles = 8;
inline constexpr std::size_t encoded_size = 16 + maximum_profiles * 120 + 32;
inline constexpr std::size_t legacy_encoded_size = 848;
struct Profile {
    std::array<char,33> ssid{};
    std::array<char,64> password{};
    network::IpSettings ip{};
    bool operator==(const Profile&) const = default;
};
struct Catalog {
    std::array<Profile,maximum_profiles> profiles{};
    std::uint8_t count{};
    std::uint8_t preferred{};
    bool enabled{true};
    bool operator==(const Catalog&) const = default;
};
enum class Error { none, ssid, password, duplicate, full, index, corrupt, address };
std::string_view text(std::span<const char> bytes);
Error validate(const Profile& profile);
Error validate(const Catalog& catalog);
Error put(Catalog& catalog, std::size_t index, const Profile& profile);
bool forget(Catalog& catalog, std::size_t index);
bool encode(const Catalog& catalog, std::span<std::uint8_t> bytes);
bool decode(std::span<const std::uint8_t> bytes, Catalog& catalog);
const char* error_text(Error error);
inline constexpr std::size_t maximum_scan_results = 16;
enum class ScanPhase : std::uint8_t { idle, queued, running, ready, failed };
struct AccessPoint {
    std::array<char,33> ssid{};
    std::int16_t rssi{};
    std::uint8_t security{}; // CYW43 scan bits: 0=open, 1=privacy, 2=WPA, 4=RSN.
};
struct ScanResults {
    std::array<AccessPoint,maximum_scan_results> networks{};
    std::uint8_t count{};
    bool truncated{};
    ScanPhase phase{ScanPhase::idle};
};
void observe(ScanResults& results, std::string_view ssid, std::int16_t rssi, std::uint8_t security);
// Shell-owned catalog. save publishes a durable change before queuing it to
// the network owner; connect does not silently save a draft or change preference.
struct Backend {
    void* context{};
    const Catalog* catalog{};
    CalcResult (*save)(void*, const Catalog&){};
    CalcResult (*connect)(void*, std::size_t){};
    void (*status)(void*, char*, std::size_t){};
    CalcResult (*scan)(void*){};
    void (*scan_results)(void*, ScanResults&){};
    CalcResult (*save_connect)(void*, const Catalog&, std::size_t){};
};
struct Store {
    void* context{};
    CalcResult (*load)(void*,void*,std::size_t,std::size_t&){};
    CalcResult (*replace)(void*,const void*,std::size_t){};
};
}
