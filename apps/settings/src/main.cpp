#include <calc/cpp.hpp>
#include <calc/versioned_settings.hpp>

#include <array>
#include <cstdint>
#include <span>

namespace {
volatile std::uint32_t initialized_marker = 0x53455432U;
constexpr std::uint16_t legacy_schema = 1U;
constexpr std::uint16_t current_schema = 2U;

std::uint32_t read_u32(const std::span<const std::uint8_t> bytes) {
    return static_cast<std::uint32_t>(bytes.data()[0]) |
           (static_cast<std::uint32_t>(bytes.data()[1]) << 8U) |
           (static_cast<std::uint32_t>(bytes.data()[2]) << 16U) |
           (static_cast<std::uint32_t>(bytes.data()[3]) << 24U);
}

std::array<std::uint8_t, 4> legacy_payload(const std::uint32_t launches) {
    return {static_cast<std::uint8_t>(launches), static_cast<std::uint8_t>(launches >> 8U),
            static_cast<std::uint8_t>(launches >> 16U),
            static_cast<std::uint8_t>(launches >> 24U)};
}
}

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api, const CalcLaunchInfo*) {
    if (initialized_marker != 0x53455432U) return CALC_ERROR_IO;
    initialized_marker = initialized_marker + 1U;
    if (!calc::sdk::compatible(api, CALC_CAPABILITY_DISPLAY | CALC_CAPABILITY_FILES, 6U) ||
        api->display == nullptr || api->files == nullptr)
        return CALC_ERROR_INCOMPATIBLE_ABI;

    calc::sdk::VersionedSettings<16U> settings(api->files, "settings.bin");
    auto loaded = settings.load();
    if (loaded.state == calc::sdk::SettingsLoadState::missing) {
        const auto old = legacy_payload(42U);
        const CalcResult result = settings.save(legacy_schema, old);
        if (result != CALC_OK) return result;
        loaded = settings.load();
    }

    bool migrated{};
    std::uint32_t launches{};
    std::uint8_t theme{};
    if (loaded.state != calc::sdk::SettingsLoadState::loaded)
        return loaded.service_result == CALC_OK
            ? static_cast<CalcResult>(CALC_ERROR_IO) : loaded.service_result;
    if (loaded.schema == legacy_schema && loaded.payload.size() == 4U) {
        launches = read_u32(loaded.payload);
        theme = 3U;
        const std::array<std::uint8_t, 5> upgraded{
            static_cast<std::uint8_t>(launches), static_cast<std::uint8_t>(launches >> 8U),
            static_cast<std::uint8_t>(launches >> 16U),
            static_cast<std::uint8_t>(launches >> 24U), theme};
        const CalcResult result = settings.save(current_schema, upgraded);
        if (result != CALC_OK) return result;
        migrated = true;
    } else if (loaded.schema == current_schema && loaded.payload.size() == 5U) {
        launches = read_u32(std::span<const std::uint8_t>(loaded.payload.data(), 4U));
        theme = loaded.payload.data()[4];
    } else {
        return CALC_ERROR_IO;
    }
    if (launches != 42U || theme != 3U) return CALC_ERROR_IO;

    calc::sdk::Canvas canvas(api->display);
    CalcResult result = canvas.clear(CALC_COLOR_RGB(8, 12, 22));
    if (result == CALC_OK)
        result = canvas.text(22, 72, "SETTINGS", CALC_COLOR_RGB(16, 108, 255), 2U);
    if (result == CALC_OK)
        result = canvas.text(22, 120, migrated ? "V1 -> V2 MIGRATED" : "V2 LOADED",
                             0x00ffffffU, 2U);
    if (result == CALC_OK)
        result = canvas.text(22, 168, "CRC + ATOMIC REPLACE", CALC_COLOR_RGB(255, 112, 8), 1U);
    if (result == CALC_OK)
        result = canvas.text(22, 205, "PASS", CALC_COLOR_RGB(70, 210, 120), 2U);
    return result == CALC_OK ? canvas.present() : result;
}
