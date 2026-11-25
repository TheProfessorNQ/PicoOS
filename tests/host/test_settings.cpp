#include <calc/settings.hpp>

#include <cstdlib>
#include <iostream>

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

void write_crc(std::array<std::uint8_t, calc::settings::encoded_size>& bytes) {
    bytes[12] = bytes[13] = bytes[14] = bytes[15] = 0U;
    std::uint32_t value = 0xffff'ffffU;
    for (const std::uint8_t byte : bytes) {
        value ^= byte;
        for (int bit = 0; bit < 8; ++bit)
            value = (value >> 1U) ^ (0xedb8'8320U & (0U - (value & 1U)));
    }
    value = ~value;
    for (std::size_t index = 0U; index < 4U; ++index)
        bytes[12U + index] = static_cast<std::uint8_t>(value >> (index * 8U));
}
}

int main() {
    calc::settings::Values input{};
    input.sequence = 42U;
    input.utc_offset_minutes = -300;
    input.manual_unix_seconds = 1'700'000'000;
    input.manual_time_configured = true;
    input.brightness = 120U;
    input.lcd_brightness = 96U;
    input.dim_timeout_seconds = 180U;
    input.standby_seconds = 86437U;
    input.launcher_view = calc::settings::LauncherView::list;
    input.tcp_route = calc::settings::TcpRoute::ethernet_only;
    input.launcher_page = 3U;
    calc::settings::ApplicationId first{};
    first[0] = 1U;
    calc::settings::ApplicationId second{};
    second[0] = 2U;
    calc::settings::add_recent(input, first);
    calc::settings::add_recent(input, second);
    calc::settings::add_recent(input, first);
    require(input.recent_count == 2U && input.recents[0] == first && input.recents[1] == second,
            "recents deduplicate and move to front");
    input.favorites[0] = second;
    input.favorite_count = 1U;
    require(calc::settings::is_favorite(input, second), "favorite lookup");
    require(calc::settings::set_favorite(input, first, true) &&
                calc::settings::is_favorite(input, first),
            "favorite added");
    require(!calc::settings::set_favorite(input, first, true), "duplicate favorite unchanged");
    require(calc::settings::set_favorite(input, second, false) &&
                !calc::settings::is_favorite(input, second),
            "favorite removed");
    require(calc::settings::set_favorite(input, second, true), "favorite restored");
    input.last_selected = first;

    auto encoded = calc::settings::encode(input);
    calc::settings::Values output{};
    require(calc::settings::decode(encoded, output) == calc::settings::DecodeError::none,
            "settings decode");
    require(output.sequence == input.sequence && output.utc_offset_minutes == -300 &&
                output.manual_time_configured && output.manual_unix_seconds == 1'700'000'000 &&
                output.brightness == 120U && output.launcher_view == calc::settings::LauncherView::list &&
                output.dim_timeout_seconds == 180U &&
                output.standby_seconds == 86437U &&
                output.lcd_brightness == 96U &&
                output.tcp_route == calc::settings::TcpRoute::ethernet_only &&
                output.recents[0] == first && output.favorites == input.favorites &&
                output.favorite_count == input.favorite_count,
            "settings round trip");
    auto legacy = encoded;
    for(unsigned version=1;version<5;++version){
        legacy[4]=static_cast<std::uint8_t>(version);write_crc(legacy);
        require(calc::settings::decode(legacy,output)==calc::settings::DecodeError::version,"old development settings fail closed");
    }
    input.gpio_header=true;
    require(calc::settings::decode(calc::settings::encode(input),output)==calc::settings::DecodeError::none && output.gpio_header,"GPIO header preference persists");
    input.bluetooth_enabled=true;
    require(calc::settings::decode(calc::settings::encode(input),output)==calc::settings::DecodeError::none && output.bluetooth_enabled,"Bluetooth enable preference persists");
    auto invalid = encoded;
    invalid[314] = 3U;
    write_crc(invalid);
    require(calc::settings::decode(invalid, output) == calc::settings::DecodeError::value,
            "unknown route rejected");
    invalid = encoded;
    invalid[320] = 1U;
    write_crc(invalid);
    require(calc::settings::decode(invalid, output) == calc::settings::DecodeError::reserved,
            "reserved bytes rejected");
    auto previous = encoded;
    for (unsigned i = 316; i < 320; ++i) previous[i] = 0;
    write_crc(previous);
    require(calc::settings::decode(previous, output) == calc::settings::DecodeError::none &&
        output.standby_seconds == 0 && output.utc_offset_minutes == -300,
        "existing valid settings preserve preferences and default to never");
    for (const auto bad : std::array<std::uint8_t, 5>{0U, 15U, 17U, 241U, 255U}) {
        invalid = encoded; invalid[315] = bad; write_crc(invalid);
        require(calc::settings::decode(invalid, output) == calc::settings::DecodeError::value,
                "unsupported or dark LCD PWM rejected");
    }
    require(calc::settings::adjust_lcd_brightness(16U, -1) == 16U &&
            calc::settings::adjust_lcd_brightness(240U, 1) == 240U &&
            calc::settings::adjust_lcd_brightness(32U, 1) == 48U,
            "LCD steps match stock firmware and cannot wrap to off");
    legacy[4] = 0U;
    write_crc(legacy);
    require(calc::settings::decode(legacy, output) == calc::settings::DecodeError::version,
            "obsolete settings format is not silently reinterpreted");
    for (const auto route : {calc::settings::TcpRoute::automatic, calc::settings::TcpRoute::ethernet_only,
                             calc::settings::TcpRoute::wifi_only}) {
        input.tcp_route = route;
        require(calc::settings::decode(calc::settings::encode(input), output) == calc::settings::DecodeError::none &&
                output.tcp_route == route, "all route choices persist");
        require(calc::settings::next_tcp_route(calc::settings::next_tcp_route(route, 1), -1) == route,
                "arrows cycle in both directions");
    }
    calc::settings::clear_recents(output);
    require(output.recent_count == 0U, "recents clear");
    encoded[100] ^= 1U;
    require(calc::settings::decode(encoded, output) == calc::settings::DecodeError::crc,
            "settings corruption rejected");
    std::cout << "settings tests passed\n";
    return 0;
}
