#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace calc::settings_menu {
enum class Item {
    lcd_brightness, kb_brightness, dim_kb_after, standby_after, launcher_view,
    wifi, ethernet, tcp_route, bluetooth,
    printers, file_shares,
    date_time, utc_offset,
    accessory_mode, update_status, clear_recents, shutdown
};
struct Row { Item item; std::string_view label; unsigned group; };
inline constexpr std::array<Row,17> rows{{
    {Item::lcd_brightness,"LCD BRIGHTNESS",0},
    {Item::kb_brightness,"KB BRIGHTNESS",0},
    {Item::dim_kb_after,"DIM KB AFTER",0},
    {Item::standby_after,"AUTO-STANDBY",0},
    {Item::launcher_view,"LAUNCHER VIEW",0},
    {Item::wifi,"WI-FI",1},
    {Item::ethernet,"ETHERNET",1},
    {Item::tcp_route,"TCP ROUTE",1},
    {Item::bluetooth,"BLUETOOTH",1},
    {Item::printers,"PRINTERS",2},
    {Item::file_shares,"FILE SHARES",2},
    {Item::date_time,"DATE AND TIME",3},
    {Item::utc_offset,"UTC OFFSET",3},
    {Item::accessory_mode,"ACCESSORY MODE",4},
    {Item::update_status,"SYSTEM UPDATE",4},
    {Item::clear_recents,"CLEAR RECENTS",4},
    {Item::shutdown,"SHUT DOWN",4},
}};
// Keep connections together on the first page and services together on the second.
inline constexpr std::size_t first_page_rows = 9;
constexpr std::size_t page_begin(std::size_t row) { return rows[row].group < 2 ? 0 : first_page_rows; }
static_assert(rows[first_page_rows].item == Item::printers && rows.size()-first_page_rows <= first_page_rows);
inline constexpr unsigned row_height = 24;
constexpr int y(std::size_t row) {
    const auto first = page_begin(row);
    return 37 + static_cast<int>((row-first)*row_height + (rows[row].group-rows[first].group)*4);
}
constexpr bool separator(std::size_t row) { return row != page_begin(row) && rows[row].group != rows[row-1].group; }
inline constexpr std::string_view standby_hint = "TYPE SECONDS   0 = NEVER";
// A first digit replaces the displayed duration. Further digits append until
// the user leaves the row or presses Enter. Backspace removes the last digit.
inline bool edit_seconds(std::uint32_t& seconds, bool& appending, unsigned key) {
    if (key == 8) {
        seconds /= 10;
    } else if (key >= '0' && key <= '9') {
        const auto prefix = appending ? seconds : 0U;
        const auto digit = key - '0';
        if (prefix > (UINT32_MAX - digit) / 10U) return false;
        seconds = prefix * 10U + digit;
    } else return false;
    appending = true;
    return true;
}
inline constexpr std::string_view restart_hint = "TAKES EFFECT AFTER RESTART";
}
