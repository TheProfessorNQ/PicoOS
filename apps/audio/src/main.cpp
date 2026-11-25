#include <calc/api.h>
#include <calc/cpp.hpp>

#include <cstdint>

namespace {

constexpr CalcColor background = CALC_COLOR_RGB(8, 12, 22);
constexpr CalcColor text_color = CALC_COLOR_RGB(235, 239, 247);
constexpr CalcColor muted = CALC_COLOR_RGB(151, 163, 184);
constexpr CalcColor orange = CALC_COLOR_RGB(255, 112, 8);
volatile std::uint32_t initialized_marker = 0x41554449U;

CalcResult draw(const calc::sdk::Canvas& canvas, const char* status) {
    CalcResult result = canvas.clear(background);
    if (result != CALC_OK) return result;
    if ((result = canvas.text(20, 20, "AUDIO CHECK", orange, 2U)) != CALC_OK ||
        (result = canvas.text(20, 72, "ENTER: PLAY A4", text_color)) != CALC_OK ||
        (result = canvas.text(20, 94, "ESC: EXIT", muted)) != CALC_OK ||
        (result = canvas.text(20, 150, status, text_color)) != CALC_OK)
        return result;
    return canvas.present();
}

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                 const CalcLaunchInfo* launch) {
    if (!calc::sdk::compatible(api, CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                       CALC_CAPABILITY_INPUT | CALC_CAPABILITY_AUDIO, 16U) ||
        launch == nullptr || launch->struct_size < sizeof(CalcLaunchInfo) ||
        api->audio == nullptr || api->audio->struct_size < sizeof(CalcAudioApi))
        return CALC_ERROR_INCOMPATIBLE_ABI;
    if (initialized_marker != 0x41554449U) return CALC_ERROR_INVALID_STATE;
    initialized_marker = initialized_marker + 1U;
    const calc::sdk::Canvas canvas(api->display);
    CalcResult result = draw(canvas, "READY");
    if (result != CALC_OK) return result;

    if ((launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U) {
        result = api->audio->play_tone(api->audio->context, 440U, 20U, 64U);
        if (result != CALC_OK) return result;
        std::uint32_t playing{};
        result = api->audio->is_playing(api->audio->context, &playing);
        if (result != CALC_OK || playing == 0U) return CALC_ERROR_INVALID_STATE;
        return api->audio->stop(api->audio->context);
    }

    for (;;) {
        CalcInputEvent event{sizeof(CalcInputEvent), 0U, 0U, 0U, 0U, 0U};
        result = api->input->poll_event(api->input->context, &event);
        if (result == CALC_ERROR_EXIT_REQUESTED ||
            (result == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN &&
             event.key == CALC_KEY_BACK)) {
            static_cast<void>(api->audio->stop(api->audio->context));
            return CALC_OK;
        }
        if (result == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN &&
            event.key == CALC_KEY_CONFIRM) {
            result = api->audio->play_tone(api->audio->context, 440U, 500U, 128U);
            if (result != CALC_OK) return result;
            if ((result = draw(canvas, "PLAYING 440 HZ")) != CALC_OK) return result;
        } else if (result != CALC_OK && result != CALC_ERROR_WOULD_BLOCK) {
            return result;
        }
        api->core->sleep_milliseconds(api->core->context, 10U);
    }
}
