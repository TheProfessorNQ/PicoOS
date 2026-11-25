#ifndef CALC_SETTINGS_HPP
#define CALC_SETTINGS_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace calc::settings {

constexpr std::size_t encoded_size = 512U;
constexpr std::size_t maximum_favorites = 8U;
constexpr std::size_t maximum_recents = 8U;
constexpr std::uint16_t default_dim_timeout_seconds = 60U;
constexpr std::uint16_t minimum_dim_timeout_seconds = 15U;
constexpr std::uint16_t maximum_dim_timeout_seconds = 600U;
// Stock STM32 LCD PWM uses steps of16, clamped to16..240; factory default32.
constexpr std::uint8_t default_lcd_brightness = 32U;
constexpr bool valid_lcd_brightness(std::uint8_t value) {
    return value >= 16U && value <= 240U && value % 16U == 0U;
}
constexpr std::uint8_t adjust_lcd_brightness(std::uint8_t value, int direction) {
    const int next = static_cast<int>(value) + (direction < 0 ? -16 : 16);
    return static_cast<std::uint8_t>(next < 16 ? 16 : next > 240 ? 240 : next);
}
using ApplicationId = std::array<std::uint8_t, 16>;

enum class LauncherView : std::uint8_t { grid = 0, list = 1 };
enum class TcpRoute : std::uint8_t { automatic = 0, ethernet_only = 1, wifi_only = 2 };
constexpr const char* tcp_route_text(TcpRoute route) {
    return route == TcpRoute::automatic ? "ETH THEN WI-FI"
         : route == TcpRoute::ethernet_only ? "ETHERNET ONLY" : "WI-FI ONLY";
}
constexpr TcpRoute next_tcp_route(TcpRoute route, int direction) {
    return static_cast<TcpRoute>((static_cast<int>(route) + (direction < 0 ? 2 : 1)) % 3);
}

struct Values {
    std::uint32_t sequence{};
    std::int32_t utc_offset_minutes{};
    std::int64_t manual_unix_seconds{};
    bool manual_time_configured{};
    bool bluetooth_enabled{};
    bool gpio_header{}; // Applies at next boot; power off before replacing accessories.
    std::uint8_t brightness{96U};
    std::uint8_t lcd_brightness{default_lcd_brightness};
    std::uint16_t dim_timeout_seconds{default_dim_timeout_seconds};
    std::uint32_t standby_seconds{}; // Zero disables automatic standby.
    LauncherView launcher_view{LauncherView::grid};
    TcpRoute tcp_route{TcpRoute::automatic};
    std::uint32_t launcher_page{};
    std::array<ApplicationId, maximum_favorites> favorites{};
    std::uint8_t favorite_count{};
    std::array<ApplicationId, maximum_recents> recents{};
    std::uint8_t recent_count{};
    ApplicationId last_selected{};
};

enum class DecodeError { none, size, magic, version, reserved, crc, value };

[[nodiscard]] std::array<std::uint8_t, encoded_size> encode(const Values& values);
[[nodiscard]] DecodeError decode(std::span<const std::uint8_t> bytes, Values& values);
void add_recent(Values& values, const ApplicationId& application_id);
[[nodiscard]] bool is_favorite(const Values& values, const ApplicationId& application_id);
[[nodiscard]] bool set_favorite(Values& values, const ApplicationId& application_id,
                                bool favorite);
void clear_recents(Values& values);

}  // namespace calc::settings

#endif
