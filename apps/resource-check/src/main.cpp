#include <calc/cpp.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace {

constexpr std::string_view resource_name = "text/greeting.txt";
constexpr std::string_view expected = "Hello from PicoOS resources!\n";
volatile std::uint32_t initialized_marker = 0x52535243U;

CalcResult load_greeting(const calc::sdk::Resources& resources,
                         std::array<std::uint8_t, 64U>& buffer,
                         std::size_t& length) {
    CalcResourceHandle handle{};
    CalcResult result = resources.open(resource_name, handle);
    if (result != CALC_OK) return result;
    std::uint64_t size{};
    result = resources.size(handle, size);
    if (result != CALC_OK || size != expected.size() || size > buffer.size()) {
        resources.close(handle);
        return CALC_ERROR_IO;
    }
    result = resources.read_at(handle, 0U,
                               std::span<std::uint8_t>(buffer).first(
                                   static_cast<std::size_t>(size)), length);
    const CalcResult close_result = resources.close(handle);
    if (result != CALC_OK || close_result != CALC_OK || length != size ||
        !std::equal(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(length),
                    expected.begin(), expected.end())) return CALC_ERROR_IO;

    CalcResourceHandle missing{};
    if (resources.open("missing.file", missing) != CALC_ERROR_NOT_FOUND ||
        missing != CALC_INVALID_RESOURCE_HANDLE) return CALC_ERROR_IO;
    return CALC_OK;
}

CalcResult draw(const CalcDisplayApi& display, const std::span<const std::uint8_t> greeting) {
    constexpr CalcColor background = CALC_COLOR_RGB(8, 12, 22);
    constexpr CalcColor blue = CALC_COLOR_RGB(16, 108, 255);
    constexpr CalcColor white = CALC_COLOR_RGB(245, 247, 250);
    constexpr CalcColor green = CALC_COLOR_RGB(70, 210, 120);
    constexpr CalcColor muted = CALC_COLOR_RGB(151, 163, 184);
    CalcResult result = display.clear(display.context, background);
    if (result == CALC_OK)
        result = display.draw_text(display.context, 18, 46, "PACKAGED RESOURCE", 17U,
                                   blue, 2U);
    if (result == CALC_OK)
        result = display.draw_text(display.context, 18, 112,
                                   reinterpret_cast<const char*>(greeting.data()),
                                   greeting.size() - 1U, white, 1U);
    if (result == CALC_OK)
        result = display.draw_text(display.context, 18, 170, "OPEN + READ + CLOSE", 19U,
                                   green, 1U);
    if (result == CALC_OK)
        result = display.draw_text(display.context, 18, 246, "ESC/F10: EXIT", 13U,
                                   muted, 1U);
    return result == CALC_OK ? display.present(display.context) : result;
}

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                  const CalcLaunchInfo* launch) {
    constexpr CalcCapability required = CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                        CALC_CAPABILITY_INPUT |
                                        CALC_CAPABILITY_RESOURCES;
    if (launch == nullptr || !calc::sdk::compatible(api, required, 17U) ||
        api->display == nullptr || api->input == nullptr || api->core == nullptr)
        return CALC_ERROR_INCOMPATIBLE_ABI;
    if (initialized_marker != 0x52535243U) return CALC_ERROR_IO;
    initialized_marker += 1U;

    calc::sdk::Resources resources(api);
    std::array<std::uint8_t, 64U> greeting{};
    std::size_t length{};
    CalcResult result = load_greeting(resources, greeting, length);
    if (result != CALC_OK) return result;
    result = draw(*api->display, std::span<const std::uint8_t>(greeting).first(length));
    if (result != CALC_OK ||
        (launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U) return result;

    for (;;) {
        CalcInputEvent event{};
        event.struct_size = sizeof(event);
        result = api->input->poll_event(api->input->context, &event);
        if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
        if (result == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN &&
            event.key == CALC_KEY_BACK) return CALC_OK;
        if (result != CALC_OK && result != CALC_ERROR_WOULD_BLOCK) return result;
        api->core->sleep_milliseconds(api->core->context, 10U);
    }
}
