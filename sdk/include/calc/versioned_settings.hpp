#ifndef CALC_VERSIONED_SETTINGS_HPP
#define CALC_VERSIONED_SETTINGS_HPP

#include <calc/files.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::sdk {

enum class SettingsLoadState : std::uint8_t {
    loaded,
    missing,
    corrupt,
    too_large,
    service_error,
};

struct SettingsLoadResult {
    SettingsLoadState state{SettingsLoadState::service_error};
    std::uint16_t schema{};
    std::span<const std::uint8_t> payload{};
    CalcResult service_result{CALC_ERROR_IO};
};

namespace detail {
constexpr std::size_t settings_header_size = 16U;
constexpr std::array<std::uint8_t, 4> settings_magic{'P', 'S', 'E', 'T'};

inline std::uint16_t read_u16(const std::span<const std::uint8_t> bytes,
                              const std::size_t offset) {
    return static_cast<std::uint16_t>(bytes.data()[offset]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes.data()[offset + 1U]) << 8U);
}

inline std::uint32_t read_u32(const std::span<const std::uint8_t> bytes,
                              const std::size_t offset) {
    std::uint32_t value{};
    for (std::size_t index = 0U; index < 4U; ++index)
        value |= static_cast<std::uint32_t>(bytes.data()[offset + index]) << (index * 8U);
    return value;
}

inline void write_u16(const std::span<std::uint8_t> bytes, const std::size_t offset,
                      const std::uint16_t value) {
    bytes.data()[offset] = static_cast<std::uint8_t>(value);
    bytes.data()[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
}

inline void write_u32(const std::span<std::uint8_t> bytes, const std::size_t offset,
                      const std::uint32_t value) {
    for (std::size_t index = 0U; index < 4U; ++index)
        bytes.data()[offset + index] = static_cast<std::uint8_t>(value >> (index * 8U));
}

inline std::uint32_t settings_crc(const std::span<const std::uint8_t> bytes) {
    std::uint32_t value = 0xffff'ffffU;
    for (std::size_t index = 0U; index < bytes.size(); ++index) {
        const std::uint8_t byte = index >= 12U && index < 16U ? 0U : bytes.data()[index];
        value ^= byte;
        for (int bit = 0; bit < 8; ++bit)
            value = (value >> 1U) ^ (0xedb8'8320U & (0U - (value & 1U)));
    }
    return ~value;
}
}  // namespace detail

template <std::size_t MaximumPayload>
class VersionedSettings final {
    static_assert(MaximumPayload > 0U);

public:
    VersionedSettings(const CalcFilesApi* files, const std::string_view path)
        : files_(files), path_(path) {}

    [[nodiscard]] SettingsLoadResult load() {
        std::size_t size{};
        const CalcResult read_result = files_.read_all(path_, bytes_, size);
        if (read_result == CALC_ERROR_NOT_FOUND)
            return {SettingsLoadState::missing, 0U, {}, CALC_OK};
        if (read_result == CALC_ERROR_NO_SPACE)
            return {SettingsLoadState::too_large, 0U, {}, read_result};
        if (read_result != CALC_OK)
            return {SettingsLoadState::service_error, 0U, {}, read_result};
        const auto encoded = std::span<const std::uint8_t>(bytes_.data(), size);
        if (size < detail::settings_header_size ||
            !std::equal(detail::settings_magic.begin(), detail::settings_magic.end(),
                        encoded.begin()) ||
            detail::read_u16(encoded, 4U) != 0U ||
            detail::read_u32(encoded, 8U) != size - detail::settings_header_size ||
            detail::read_u32(encoded, 12U) != detail::settings_crc(encoded))
            return {SettingsLoadState::corrupt, 0U, {}, CALC_ERROR_IO};
        return {SettingsLoadState::loaded, detail::read_u16(encoded, 6U),
                std::span<const std::uint8_t>(encoded.data() + detail::settings_header_size,
                                              size - detail::settings_header_size), CALC_OK};
    }

    CalcResult save(const std::uint16_t schema,
                    const std::span<const std::uint8_t> payload) {
        if (schema == 0U || payload.size() > MaximumPayload)
            return CALC_ERROR_INVALID_ARGUMENT;
        const std::size_t size = detail::settings_header_size + payload.size();
        std::fill(bytes_.begin(), bytes_.end(), std::uint8_t{0U});
        std::copy(detail::settings_magic.begin(), detail::settings_magic.end(), bytes_.begin());
        detail::write_u16(bytes_, 4U, 0U);
        detail::write_u16(bytes_, 6U, schema);
        detail::write_u32(bytes_, 8U, static_cast<std::uint32_t>(payload.size()));
        std::copy(payload.begin(), payload.end(),
                  bytes_.begin() + static_cast<std::ptrdiff_t>(detail::settings_header_size));
        detail::write_u32(bytes_, 12U,
                          detail::settings_crc(std::span<const std::uint8_t>(bytes_.data(), size)));
        return files_.replace(path_, std::span<const std::uint8_t>(bytes_.data(), size));
    }

    // Drop any retained record bytes after a caller has finished using them.
    void clear_buffer() {
        volatile std::uint8_t* data = bytes_.data();
        for (std::size_t i = 0; i < bytes_.size(); ++i) data[i] = 0U;
    }

private:
    Files files_;
    std::string_view path_;
    std::array<std::uint8_t, detail::settings_header_size + MaximumPayload> bytes_{};
};

}  // namespace calc::sdk

#endif
