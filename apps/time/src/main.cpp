#include <calc/api.h>

#include <string_view>

namespace {

volatile unsigned initialized_marker = 0x54494d45U;

struct ClockText {
    char data[6];
};

ClockText hhmm(const CalcWallClock& clock) {
    ClockText value{{'-', '-', ':', '-', '-', '\0'}};
    if ((clock.flags & CALC_WALL_CLOCK_KNOWN) == 0U) return value;
    long long local = clock.unix_seconds + static_cast<long long>(clock.utc_offset_minutes) * 60;
    local %= 86'400;
    if (local < 0) local += 86'400;
    const unsigned hour = static_cast<unsigned>(local / 3'600);
    const unsigned minute = static_cast<unsigned>((local / 60) % 60);
    value.data[0] = static_cast<char>('0' + hour / 10U);
    value.data[1] = static_cast<char>('0' + hour % 10U);
    value.data[3] = static_cast<char>('0' + minute / 10U);
    value.data[4] = static_cast<char>('0' + minute % 10U);
    return value;
}

CalcResult draw(const CalcDisplayApi& display, int y, std::string_view text, CalcColor color,
                unsigned scale) {
    return display.draw_text(display.context, 26, y, text.data(), text.size(), color, scale);
}

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                 const CalcLaunchInfo*) {
    constexpr std::size_t api_v0_3_size =
        offsetof(CalcApi, time) + sizeof(((CalcApi*)nullptr)->time);
    if (api == nullptr || api->struct_size < api_v0_3_size ||
        !calc_abi_is_compatible((CALC_ABI_VERSION_MAJOR << 16U) | 4U, api->abi_version) ||
        api->time == nullptr ||
        api->time->struct_size < sizeof(CalcTimeApi) || api->display == nullptr)
        return CALC_ERROR_INCOMPATIBLE_ABI;
    if (initialized_marker != 0x54494d45U) return CALC_ERROR_IO;
    initialized_marker = initialized_marker + 1U;
    CalcWallClock clock{sizeof(CalcWallClock), 0U, 0, 0U, 0};
    const CalcResult clock_result = api->time->wall_clock(api->time->context, &clock);
    if (clock_result != CALC_OK && clock_result != CALC_ERROR_WOULD_BLOCK) return clock_result;
    const auto text = hhmm(clock);
    const CalcDisplayApi& display = *api->display;
    CalcResult result = display.clear(display.context, CALC_COLOR_RGB(8, 12, 22));
    if (result != CALC_OK ||
        (result = draw(display, 55, "WALL CLOCK", CALC_COLOR_RGB(16, 108, 255), 2U)) != CALC_OK ||
        (result = draw(display, 125, std::string_view(text.data, 5U), 0x00ffffffU, 5U)) != CALC_OK ||
        (result = draw(display, 215,
                       clock_result == CALC_OK ? "KNOWN TIME" : "UNKNOWN IS HONEST",
                       clock_result == CALC_OK ? CALC_COLOR_RGB(70, 210, 120)
                                               : CALC_COLOR_RGB(255, 112, 8),
                       1U)) != CALC_OK) return result;
    return display.present(display.context);
}
