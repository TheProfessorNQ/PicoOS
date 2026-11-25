#include <calc/api.h>

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace {

constexpr CalcColor kBackground = CALC_COLOR_RGB(9, 13, 25);
constexpr CalcColor kPanel = CALC_COLOR_RGB(24, 33, 54);
constexpr CalcColor kBrandBlue = CALC_COLOR_RGB(16, 108, 255);
constexpr CalcColor kBrandBlueShadow = CALC_COLOR_RGB(0, 42, 170);
constexpr CalcColor kBrandOrange = CALC_COLOR_RGB(255, 112, 8);
constexpr CalcColor kText = CALC_COLOR_RGB(235, 239, 247);
constexpr CalcColor kMuted = CALC_COLOR_RGB(151, 163, 184);

// These exercise the device package's initialized-data and BSS segments.
volatile std::uint32_t g_launch_marker = 0x5049434fu;
volatile std::uint32_t g_event_count{};
volatile std::uint32_t g_constructor_marker{};
volatile std::uint32_t g_destructor_marker{};

class LifecycleProbe final {
public:
    LifecycleProbe() { g_constructor_marker = 0x43544f52u; }
    ~LifecycleProbe() { g_destructor_marker = 0x44544f52u; }
};

LifecycleProbe g_lifecycle_probe;

bool has_required_api(const CalcApi* api, const CalcLaunchInfo* launch_info) {
    constexpr std::size_t api_v0_1_size =
        offsetof(CalcApi, input) + sizeof(((CalcApi*)nullptr)->input);
    if (api == nullptr || launch_info == nullptr || api->struct_size < api_v0_1_size ||
        launch_info->struct_size < sizeof(CalcLaunchInfo)) {
        return false;
    }

    const auto major = api->abi_version >> 16u;
    const auto minor = api->abi_version & 0xffffu;
    if (major != CALC_ABI_VERSION_MAJOR || minor < 16U) {
        return false;
    }

    return api->core != nullptr && api->core->struct_size >= sizeof(CalcCoreApi) &&
           api->core->log != nullptr && api->core->sleep_milliseconds != nullptr &&
           api->display != nullptr &&
           api->display->struct_size >= CALC_DISPLAY_API_V0_1_SIZE &&
           api->display->clear != nullptr && api->display->fill_rectangle != nullptr &&
           api->display->draw_text != nullptr && api->display->present != nullptr &&
           api->input != nullptr && api->input->struct_size >= sizeof(CalcInputApi) &&
           api->input->poll_event != nullptr;
}

CalcResult draw_text(
    const CalcDisplayApi& display,
    const std::int32_t x,
    const std::int32_t y,
    const std::string_view text,
    const CalcColor color,
    const std::uint32_t scale) {
    return display.draw_text(display.context, x, y, text.data(), text.size(), color, scale);
}

CalcResult draw_screen(const CalcDisplayApi& display) {
    CalcResult result = display.clear(display.context, kBackground);
    if (result != CALC_OK) {
        return result;
    }

    result = display.fill_rectangle(display.context, 16, 18, display.width - 32u, 68u, kPanel);
    if (result != CALC_OK) {
        return result;
    }

    // The offset cobalt O under the orange O is the early-2000s PicOS wordmark treatment.
    if ((result = draw_text(display, 32, 35, "PIC", kBrandBlue, 4)) != CALC_OK ||
        (result = draw_text(display, 102, 38, "O", kBrandBlueShadow, 4)) != CALC_OK ||
        (result = draw_text(display, 99, 35, "OS", kBrandOrange, 4)) != CALC_OK ||
        (result = draw_text(display, 28, 116, "HELLO FROM NATIVE C++", kText, 2)) != CALC_OK ||
        (result = draw_text(display, 28, 151, "ONE APP. NO REFLASH.", kMuted, 2)) != CALC_OK ||
        (result = draw_text(display, 28, 252, "ESC: EXIT   F10: EXIT", kMuted, 1)) != CALC_OK) {
        return result;
    }

    return display.present(display.context);
}

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(
    const CalcApi* api,
    const CalcLaunchInfo* launch_info) {
    if (!has_required_api(api, launch_info)) {
        return CALC_ERROR_INCOMPATIBLE_ABI;
    }
    if (g_constructor_marker != 0x43544f52u) {
        return CALC_ERROR_IO;
    }

    constexpr std::string_view message = "Hello entered through the PicoOS application ABI.";
    g_launch_marker = g_launch_marker + 1u;
    api->core->log(api->core->context, CALC_LOG_INFO, message.data(), message.size());

    CalcResult result = draw_screen(*api->display);
    if (result != CALC_OK) {
        return result;
    }

    if ((launch_info->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0u) {
        return CALC_OK;
    }

    for (;;) {
        CalcInputEvent event{};
        event.struct_size = sizeof(event);
        result = api->input->poll_event(api->input->context, &event);
        if (result == CALC_OK) g_event_count = g_event_count + 1u;
        if (result == CALC_ERROR_EXIT_REQUESTED) {
            return CALC_OK;
        }
        if (result == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN &&
            event.key == CALC_KEY_BACK) {
            return CALC_OK;
        }
        if (result != CALC_OK && result != CALC_ERROR_WOULD_BLOCK) {
            return result;
        }
        api->core->sleep_milliseconds(api->core->context, 10u);
    }
}
