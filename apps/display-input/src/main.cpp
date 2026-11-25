#include <calc/api.h>
#include <calc/cpp.hpp>

#include <cstddef>

namespace {

volatile unsigned initialized_marker = 0x44495350U;

bool valid(const CalcApi* api) {
    return calc::sdk::compatible(api, CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                          CALC_CAPABILITY_INPUT, 16U) &&
           api->input != nullptr && api->input->struct_size >= sizeof(CalcInputApi) &&
           api->core != nullptr;
}

struct EventLog {
    static constexpr std::size_t capacity = 12U;
    struct Row {
        std::array<char, 51U> text{};
        std::size_t size{};
        CalcColor color{};
    };
    std::array<Row, capacity> rows{};
    std::array<bool, 22U> held_keys{};
    std::array<bool, 128U> held_printable{};
    std::uint64_t previous_timestamp{};
    std::size_t next{};
    std::size_t count{};

    void append(const CalcInputEvent& event) {
        auto& row = rows[next];
        row.size = 0U;
        const auto append_char = [&](char value) { row.text[row.size++] = value; };
        const auto append_text = [&](std::string_view value) {
            for (const char character : value) append_char(character);
        };
        const auto append_hex = [&](std::uint32_t value, unsigned digits) {
            constexpr char hexadecimal[] = "0123456789ABCDEF";
            while (digits != 0U) append_char(hexadecimal[(value >> (--digits * 4U)) & 15U]);
        };
        const auto append_milliseconds = [&](std::uint64_t value) {
            std::array<char, 5U> digits{};
            auto remaining = static_cast<std::uint32_t>(value > 99'999U ? 99'999U : value);
            for (std::size_t i = digits.size(); i != 0U; --i) {
                digits[i - 1U] = static_cast<char>('0' + remaining % 10U);
                remaining /= 10U;
            }
            append_text({digits.data(), digits.size()});
        };
        bool* held = nullptr;
        if (event.key == CALC_KEY_NONE && event.codepoint < held_printable.size())
            held = &held_printable[event.codepoint];
        else if (event.key < held_keys.size())
            held = &held_keys[event.key];

        if (event.type == CALC_INPUT_EVENT_KEY_DOWN) {
            const bool repeat = held != nullptr && *held;
            append_text(repeat ? "RPT " : "DOWN");
            row.color = repeat ? CALC_COLOR_RGB(255, 183, 88) : CALC_COLOR_RGB(112, 179, 255);
            if (held != nullptr) *held = true;
        } else if (event.type == CALC_INPUT_EVENT_KEY_UP) {
            append_text("UP  ");
            row.color = CALC_COLOR_RGB(170, 183, 201);
            if (held != nullptr) *held = false;
        } else {
            append_text("TEXT");
            row.color = CALC_COLOR_RGB(95, 224, 145);
        }
        append_text("  ");
        append_hex(event.key, 2U);
        append_text("  U+");
        append_hex(event.codepoint, 6U);
        append_char(' ');
        append_char(event.codepoint >= 0x21U && event.codepoint <= 0x7eU
                        ? static_cast<char>(event.codepoint) : ' ');
        append_text("   ");
        append_char((event.modifiers & CALC_INPUT_MODIFIER_SHIFT) != 0U ? 'S' : '-');
        append_char((event.modifiers & CALC_INPUT_MODIFIER_CONTROL) != 0U ? 'C' : '-');
        append_char((event.modifiers & CALC_INPUT_MODIFIER_ALT) != 0U ? 'A' : '-');
        append_text("   ");
        const auto delta = count != 0U && event.timestamp_microseconds >= previous_timestamp
                               ? event.timestamp_microseconds - previous_timestamp : 0U;
        append_milliseconds(delta / 1'000U);
        previous_timestamp = event.timestamp_microseconds;
        next = (next + 1U) % capacity;
        if (count < capacity) ++count;
    }

    CalcResult draw(const calc::sdk::Canvas& canvas) const {
        auto result = canvas.rectangle(12, 157, 296U, 144U, CALC_COLOR_RGB(15, 23, 40));
        const auto first = (next + capacity - count) % capacity;
        for (std::size_t i = 0U; result == CALC_OK && i < count; ++i) {
            const auto& row = rows[(first + i) % capacity];
            result = canvas.text(17, 160 + static_cast<int>(i) * 11,
                                 {row.text.data(), row.size}, row.color);
        }
        return result == CALC_OK ? canvas.present() : result;
    }
};

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                 const CalcLaunchInfo* launch) {
    if (!valid(api) || launch == nullptr) return CALC_ERROR_INCOMPATIBLE_ABI;
    if (initialized_marker != 0x44495350U) return CALC_ERROR_IO;
    initialized_marker = initialized_marker + 1U;
    const calc::sdk::Canvas display(api->display);
    CalcResult result = display.clear(CALC_COLOR_RGB(8, 12, 22));
    if (result != CALC_OK) return result;
    const CalcColor colors[] = {CALC_COLOR_RGB(16, 108, 255), CALC_COLOR_RGB(255, 112, 8),
                                CALC_COLOR_RGB(70, 210, 120), CALC_COLOR_RGB(180, 80, 230)};
    for (unsigned index = 0; index < 4U; ++index) {
        result = display.rectangle(20 + static_cast<int>(index) * 70, 54, 56, 56,
                                   colors[index]);
        if (result != CALC_OK) return result;
    }
    constexpr std::array<CalcColor, 3> sprite_palette{
        CALC_COLOR_RGB(0, 0, 0), CALC_COLOR_RGB(255, 112, 8), CALC_COLOR_RGB(255, 255, 255)};
    constexpr std::array<std::uint8_t, 32> sprite{
        0x00, 0x11, 0x11, 0x00, 0x01, 0x11, 0x11, 0x10,
        0x11, 0x21, 0x12, 0x11, 0x11, 0x21, 0x12, 0x11,
        0x11, 0x11, 0x11, 0x11, 0x11, 0x20, 0x02, 0x11,
        0x01, 0x12, 0x21, 0x10, 0x00, 0x11, 0x11, 0x00};
    if ((result = display.indexed4(250, 126, 8U, 8U, sprite_palette, sprite, 0)) != CALC_OK)
        return result;
    if ((result = display.text(20, 18, "Display + Input", 0x00ffffffU, 2U)) != CALC_OK ||
        (result = display.text(17, 143, "Event Key Codepoint     SCA  Delta ms",
                               0x00ffffffU)) != CALC_OK ||
        (result = display.text(16, 307, "Esc or F10 to exit", 0x0097a3b8U)) != CALC_OK)
        return result;
    EventLog log;
    if ((launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U) {
        log.append({sizeof(CalcInputEvent), CALC_INPUT_EVENT_KEY_DOWN, CALC_KEY_RIGHT, 0U, 0U, 1000U});
        log.append({sizeof(CalcInputEvent), CALC_INPUT_EVENT_KEY_DOWN, CALC_KEY_RIGHT, 0U, 0U, 351000U});
        log.append({sizeof(CalcInputEvent), CALC_INPUT_EVENT_KEY_UP, CALC_KEY_RIGHT, 0U, 0U, 390000U});
        log.append({sizeof(CalcInputEvent), CALC_INPUT_EVENT_TEXT, CALC_KEY_NONE,
                    CALC_INPUT_MODIFIER_SHIFT, 'A', 550000U});
        return log.draw(display);
    }
    result = log.draw(display);
    if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
    if (result != CALC_OK) return result;
    for (;;) {
        CalcInputEvent event{sizeof(CalcInputEvent), 0U, 0U, 0U, 0U, 0U};
        result = api->input->poll_event(api->input->context, &event);
        if (result == CALC_ERROR_EXIT_REQUESTED ||
            (result == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN &&
             event.key == CALC_KEY_BACK)) return CALC_OK;
        if (result == CALC_ERROR_WOULD_BLOCK) {
            api->core->sleep_milliseconds(api->core->context, 5U);
            continue;
        }
        if (result != CALC_OK) return result;
        log.append(event);
        result = log.draw(display);
        if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
        if (result != CALC_OK) return result;
    }
}
