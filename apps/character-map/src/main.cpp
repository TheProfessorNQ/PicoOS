#include <calc/api.h>
#include <calc/cpp.hpp>
#include <calc/font5x7.hpp>
#include <calc/font_symbols.hpp>
#include <calc/symbol_grid.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace {

constexpr CalcColor background = CALC_COLOR_RGB(8, 12, 22);
constexpr CalcColor panel = CALC_COLOR_RGB(24, 33, 54);
constexpr CalcColor text = CALC_COLOR_RGB(235, 239, 247);
constexpr CalcColor muted = CALC_COLOR_RGB(151, 163, 184);
constexpr CalcColor blue = CALC_COLOR_RGB(16, 108, 255);
constexpr CalcColor orange = CALC_COLOR_RGB(255, 112, 8);
volatile std::uint32_t launch_marker = 0x434D4150U;

struct Buffer {
    std::array<char, 32> data{};
    std::size_t size{};
    void push(char value) { if (size < data.size()) data[size++] = value; }
    void append(std::string_view value) { for (char c : value) push(c); }
    void hex(std::uint32_t value, unsigned digits) {
        constexpr char hexes[] = "0123456789ABCDEF";
        for (unsigned shift = digits; shift > 0U; --shift)
            push(hexes[(value >> ((shift - 1U) * 4U)) & 0xFU]);
    }
    void decimal(std::size_t value) {
        // Character Map categories are deliberately bounded below 100 entries.
        if (value >= 10U) push(static_cast<char>('0' + (value / 10U) % 10U));
        push(static_cast<char>('0' + value % 10U));
    }
    [[nodiscard]] std::string_view view() const { return {data.data(), size}; }
};

CalcResult label(const calc::sdk::Canvas& canvas, int x, int y, std::string_view value,
                 CalcColor color = text, unsigned scale = 1U) {
    return canvas.text(x, y, value, color, scale);
}

CalcResult changed_label(const calc::sdk::Canvas& canvas, int x, int y,
                         std::string_view value, std::string_view previous,
                         CalcColor color, unsigned scale, bool initial) {
    if (initial) return label(canvas, x, y, value, color, scale);
    std::size_t prefix{};
    while (prefix < std::min(value.size(), previous.size()) && value[prefix] == previous[prefix]) ++prefix;
    const auto changed = std::max(value.size(), previous.size()) - prefix;
    if (changed == 0U) return CALC_OK;
    x += static_cast<int>(prefix * 6U * scale);
    auto result = canvas.rectangle(x, y, static_cast<unsigned>(changed * 6U * scale), 7U * scale, panel);
    // prefix is bounded by value.size(); avoid the throwing substr route in
    // the freestanding app runtime.
    if (result == CALC_OK) result = label(canvas, x, y,
        {value.data() + prefix, value.size() - prefix}, color, scale);
    return result;
}

Buffer codepoint_text(const calc::ui::SymbolGrid& symbols) {
    Buffer value;
    value.append("U+"); value.hex(symbols.selected().codepoint, 4U);
    return value;
}
Buffer bytes_text(const calc::ui::SymbolGrid& symbols) {
    char encoded[5]{};
    const auto count = calc::font5x7::encode_utf8(symbols.selected().codepoint, encoded);
    Buffer value;
    value.append("UTF-8");
    for (std::size_t i = 0; i < count; ++i) {
        value.push(' '); value.hex(static_cast<std::uint8_t>(encoded[i]), 2U);
    }
    return value;
}
Buffer position_text(const calc::ui::SymbolGrid& symbols) {
    Buffer value;
    value.append("ITEM "); value.decimal(symbols.ordinal());
    value.append(" OF "); value.decimal(symbols.count());
    return value;
}

CalcResult draw(const calc::sdk::Canvas& canvas, const calc::ui::SymbolGrid& symbols,
                const calc::ui::SymbolGrid* previous = nullptr) {
    const bool initial = previous == nullptr;
    CalcResult result = CALC_OK;
    if (initial) {
        result = canvas.clear(background);
        if (result == CALC_OK) result = label(canvas, 10, 9, "CHARACTER MAP", blue, 2U);
        if (result == CALC_OK) result = canvas.rectangle(10, 151, 300U, 132U, panel);
        if (result == CALC_OK) result = label(canvas, 10, 300, "ARROWS MOVE  TAB CATEGORY  ESC EXIT", muted);
        if (result != CALC_OK) return result;
    }
    result = symbols.draw_updates(canvas, 10, 31);
    if (result != CALC_OK) return result;
    const auto& item = symbols.selected();
    if (!initial) {
        result = canvas.rectangle(24, 174, 35U, 49U, panel);
        if (result != CALC_OK) return result;
    }
    char encoded[5]{};
    const std::size_t encoded_size = calc::font5x7::encode_utf8(item.codepoint, encoded);
    result = label(canvas, 24, 174, {encoded, encoded_size}, orange, 7U);
    if (result != CALC_OK) return result;

    const auto codepoint = codepoint_text(symbols);
    const auto old_codepoint = initial ? Buffer{} : codepoint_text(*previous);
    result = changed_label(canvas, 86, 166, codepoint.view(), old_codepoint.view(), blue, 2U, initial);
    if (result != CALC_OK) return result;
    const auto old_name = initial ? std::string_view{} : previous->selected().name;
    result = changed_label(canvas, 86, 194, item.name, old_name, text, 1U, initial);
    if (result != CALC_OK) return result;
    const auto bytes = bytes_text(symbols);
    const auto old_bytes = initial ? Buffer{} : bytes_text(*previous);
    result = changed_label(canvas, 86, 216, bytes.view(), old_bytes.view(), muted, 1U, initial);
    if (result != CALC_OK) return result;
    const auto page = position_text(symbols);
    const auto old_page = initial ? Buffer{} : position_text(*previous);
    result = changed_label(canvas, 86, 238, page.view(), old_page.view(), muted, 1U, initial);
    if (result != CALC_OK) return result;
    return canvas.present();
}

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                 const CalcLaunchInfo* launch) {
    if (!calc::sdk::compatible(api, CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                       CALC_CAPABILITY_INPUT, 16U) ||
        api->input == nullptr || api->input->poll_event == nullptr || launch == nullptr)
        return CALC_ERROR_INCOMPATIBLE_ABI;
    if (launch_marker < 0x434D4150U) return CALC_ERROR_IO;
    launch_marker = launch_marker + 1U;
    const calc::sdk::Canvas canvas(api->display);
    calc::ui::SymbolGrid symbols;
    CalcResult result = draw(canvas, symbols);
    if (result != CALC_OK || (launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U)
        return result;
    for (;;) {
        CalcInputEvent event{sizeof(CalcInputEvent), CALC_INPUT_EVENT_NONE,
                             CALC_KEY_NONE, 0U, 0U, 0U};
        result = api->input->poll_event(api->input->context, &event);
        if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
        if (result == CALC_ERROR_WOULD_BLOCK) {
            api->core->sleep_milliseconds(api->core->context, 10U); continue;
        }
        if (result != CALC_OK) return result;
        if (event.type != CALC_INPUT_EVENT_KEY_DOWN) continue;
        if (event.key == CALC_KEY_BACK || event.key == CALC_KEY_MENU) return CALC_OK;
        const auto previous = symbols;
        if (!symbols.move(static_cast<CalcKey>(event.key))) continue;
        result = draw(canvas, symbols, &previous);
        if (result != CALC_OK) return result;
    }
}
