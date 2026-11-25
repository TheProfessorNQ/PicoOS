#include <calc/settings.hpp>

#include <calc/wall_clock.hpp>

#include <algorithm>

namespace calc::settings {
namespace {

constexpr std::array<std::uint8_t, 4> magic{'P', 'O', 'S', '0'};

void u16(std::span<std::uint8_t> out, std::size_t offset, std::uint16_t value) {
    out[offset] = static_cast<std::uint8_t>(value);
    out[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
}

void u32(std::span<std::uint8_t> out, std::size_t offset, std::uint32_t value) {
    for (std::size_t index = 0; index < 4U; ++index)
        out[offset + index] = static_cast<std::uint8_t>(value >> (index * 8U));
}

void u64(std::span<std::uint8_t> out, std::size_t offset, std::uint64_t value) {
    for (std::size_t index = 0; index < 8U; ++index)
        out[offset + index] = static_cast<std::uint8_t>(value >> (index * 8U));
}

std::uint16_t read16(std::span<const std::uint8_t> in, std::size_t offset) {
    return static_cast<std::uint16_t>(in[offset]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(in[offset + 1U]) << 8U);
}

std::uint32_t read32(std::span<const std::uint8_t> in, std::size_t offset) {
    std::uint32_t value{};
    for (std::size_t index = 0; index < 4U; ++index)
        value |= static_cast<std::uint32_t>(in[offset + index]) << (index * 8U);
    return value;
}

std::uint64_t read64(std::span<const std::uint8_t> in, std::size_t offset) {
    std::uint64_t value{};
    for (std::size_t index = 0; index < 8U; ++index)
        value |= static_cast<std::uint64_t>(in[offset + index]) << (index * 8U);
    return value;
}

std::uint32_t crc(std::span<const std::uint8_t> bytes) {
    std::uint32_t value = 0xffff'ffffU;
    for (std::size_t index = 0U; index < bytes.size(); ++index) {
        const std::uint8_t byte = index >= 12U && index < 16U ? 0U : bytes[index];
        value ^= byte;
        for (int bit = 0; bit < 8; ++bit)
            value = (value >> 1U) ^ (0xedb8'8320U & (0U - (value & 1U)));
    }
    return ~value;
}

bool zero_id(const ApplicationId& id) {
    return std::all_of(id.begin(), id.end(), [](std::uint8_t value) { return value == 0U; });
}

}  // namespace

std::array<std::uint8_t, encoded_size> encode(const Values& values) {
    std::array<std::uint8_t, encoded_size> bytes{};
    std::copy(magic.begin(), magic.end(), bytes.begin());
    u16(bytes, 4U, 5U);
    u16(bytes, 6U, encoded_size);
    u32(bytes, 8U, values.sequence);
    u32(bytes, 16U, static_cast<std::uint32_t>(values.utc_offset_minutes));
    u32(bytes, 20U, (values.manual_time_configured ? 1U : 0U) | (values.bluetooth_enabled ? 2U : 0U) | (values.gpio_header ? 4U : 0U));
    u64(bytes, 24U, static_cast<std::uint64_t>(values.manual_unix_seconds));
    bytes[32] = values.brightness;
    bytes[33] = static_cast<std::uint8_t>(values.launcher_view);
    bytes[34] = std::min<std::uint8_t>(values.favorite_count, maximum_favorites);
    bytes[35] = std::min<std::uint8_t>(values.recent_count, maximum_recents);
    u32(bytes, 36U, values.launcher_page);
    for (std::size_t index = 0U; index < maximum_favorites; ++index)
        std::copy(values.favorites[index].begin(), values.favorites[index].end(),
                  bytes.begin() + static_cast<std::ptrdiff_t>(40U + index * 16U));
    for (std::size_t index = 0U; index < maximum_recents; ++index)
        std::copy(values.recents[index].begin(), values.recents[index].end(),
                  bytes.begin() + static_cast<std::ptrdiff_t>(168U + index * 16U));
    std::copy(values.last_selected.begin(), values.last_selected.end(), bytes.begin() + 296);
    u16(bytes, 312U, values.dim_timeout_seconds);
    bytes[314] = static_cast<std::uint8_t>(values.tcp_route);
    bytes[315] = values.lcd_brightness;
    u32(bytes, 316U, values.standby_seconds);
    u32(bytes, 12U, crc(bytes));
    return bytes;
}

DecodeError decode(const std::span<const std::uint8_t> bytes, Values& values) {
    if (bytes.size() != encoded_size) return DecodeError::size;
    if (!std::equal(magic.begin(), magic.end(), bytes.begin())) return DecodeError::magic;
    const std::uint16_t version = read16(bytes, 4U);
    if (version != 5U || read16(bytes, 6U) != encoded_size)
        return DecodeError::version;
    if (read32(bytes, 12U) != crc(bytes)) return DecodeError::crc;
    const std::size_t reserved_offset = 320U;
    if (!std::all_of(bytes.begin() + static_cast<std::ptrdiff_t>(reserved_offset), bytes.end(),
                     [](std::uint8_t value) { return value == 0U; }))
        return DecodeError::reserved;
    Values decoded{};
    decoded.sequence = read32(bytes, 8U);
    decoded.utc_offset_minutes = static_cast<std::int32_t>(read32(bytes, 16U));
    const std::uint32_t flags = read32(bytes, 20U);
    decoded.manual_unix_seconds = static_cast<std::int64_t>(read64(bytes, 24U));
    decoded.manual_time_configured = (flags & 1U) != 0U;
    decoded.bluetooth_enabled = (flags & 2U) != 0U;
    decoded.gpio_header = (flags & 4U) != 0U;
    decoded.brightness = bytes[32];
    decoded.dim_timeout_seconds = read16(bytes, 312U);
    decoded.tcp_route = static_cast<TcpRoute>(bytes[314]);
    decoded.lcd_brightness = bytes[315];
    decoded.standby_seconds = read32(bytes, 316U);
    decoded.launcher_view = static_cast<LauncherView>(bytes[33]);
    decoded.favorite_count = bytes[34];
    decoded.recent_count = bytes[35];
    decoded.launcher_page = read32(bytes, 36U);
    if ((flags & ~7U) != 0U || !time::valid_utc_offset(decoded.utc_offset_minutes) ||
        decoded.manual_unix_seconds < 0 ||
        decoded.dim_timeout_seconds < minimum_dim_timeout_seconds ||
        decoded.dim_timeout_seconds > maximum_dim_timeout_seconds ||
        !valid_lcd_brightness(decoded.lcd_brightness) ||
        static_cast<std::uint8_t>(decoded.tcp_route) > static_cast<std::uint8_t>(TcpRoute::wifi_only) ||
        (decoded.launcher_view != LauncherView::grid && decoded.launcher_view != LauncherView::list) ||
        decoded.favorite_count > maximum_favorites || decoded.recent_count > maximum_recents) {
        return DecodeError::value;
    }
    for (std::size_t index = 0U; index < maximum_favorites; ++index)
        std::copy_n(bytes.begin() + static_cast<std::ptrdiff_t>(40U + index * 16U), 16U,
                    decoded.favorites[index].begin());
    for (std::size_t index = 0U; index < maximum_recents; ++index)
        std::copy_n(bytes.begin() + static_cast<std::ptrdiff_t>(168U + index * 16U), 16U,
                    decoded.recents[index].begin());
    std::copy_n(bytes.begin() + 296, 16U, decoded.last_selected.begin());
    values = decoded;
    return DecodeError::none;
}

void add_recent(Values& values, const ApplicationId& application_id) {
    if (zero_id(application_id)) return;
    auto end = values.recents.begin() + values.recent_count;
    const auto existing = std::find(values.recents.begin(), end, application_id);
    if (existing != end) std::move_backward(values.recents.begin(), existing, existing + 1);
    else {
        const std::size_t count = std::min<std::size_t>(values.recent_count, maximum_recents - 1U);
        std::move_backward(values.recents.begin(), values.recents.begin() + count,
                           values.recents.begin() + count + 1U);
        values.recent_count = static_cast<std::uint8_t>(count + 1U);
    }
    values.recents[0] = application_id;
}

bool is_favorite(const Values& values, const ApplicationId& application_id) {
    const std::size_t count = std::min<std::size_t>(values.favorite_count, maximum_favorites);
    return std::find(values.favorites.begin(), values.favorites.begin() + count,
                     application_id) != values.favorites.begin() + count;
}

bool set_favorite(Values& values, const ApplicationId& application_id, const bool favorite) {
    if (zero_id(application_id)) return false;
    const std::size_t count = std::min<std::size_t>(values.favorite_count, maximum_favorites);
    const auto end = values.favorites.begin() + count;
    const auto existing = std::find(values.favorites.begin(), end, application_id);
    if (favorite) {
        if (existing != end) return false;
        if (count >= maximum_favorites) return false;
        values.favorites[count] = application_id;
        values.favorite_count = static_cast<std::uint8_t>(count + 1U);
        return true;
    }
    if (existing == end) return false;
    std::move(existing + 1, end, existing);
    values.favorites[count - 1U] = {};
    values.favorite_count = static_cast<std::uint8_t>(count - 1U);
    return true;
}

void clear_recents(Values& values) {
    values.recents = {};
    values.recent_count = 0U;
}

}  // namespace calc::settings
