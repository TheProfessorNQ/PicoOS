#include <calc/cpp.hpp>
#include <calc/ui.hpp>

namespace {
volatile unsigned initialized_marker = 0x50415050U;
constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
}

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                 const CalcLaunchInfo* launch) {
    if (!calc::sdk::compatible(api, CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                   CALC_CAPABILITY_INPUT, 6U) ||
        api->display == nullptr || api->input == nullptr || api->core == nullptr ||
        launch == nullptr) {
        return CALC_ERROR_INCOMPATIBLE_ABI;
    }
    if (initialized_marker != 0x50415050U) return CALC_ERROR_IO;
    initialized_marker = initialized_marker + 1U;

    const calc::sdk::Canvas canvas(api->display);
    calc::ui::Style title_style = calc::ui::default_style;
    title_style.foreground = CALC_COLOR_RGB(255, 112, 8);
    title_style.text_scale = 2U;
    title_style.padding = 0U;
    calc::ui::Style action_style = calc::ui::default_style;
    action_style.background = CALC_COLOR_RGB(16, 58, 126);

    calc::ui::Label title(1U, {18, 18, 284U, 24U}, "__NAME__", title_style);
    calc::ui::Label prompt(2U, {18, 58, 284U, 18U}, "VALUE");
    calc::ui::TextBox<32U> value(3U, {18, 80, 284U, 30U}, "TYPE HERE");
    calc::ui::Button apply(4U, {18, 126, 112U, 30U}, "APPLY", action_style);
    calc::ui::Label status(5U, {18, 176, 284U, 18U}, "READY");
    calc::ui::Form<5U> form;
    if (!form.add(title) || !form.add(prompt) || !form.add(value) ||
        !form.add(apply) || !form.add(status)) {
        return CALC_ERROR_OUT_OF_MEMORY;
    }

    CalcResult result = canvas.clear(background);
    if (result == CALC_OK) result = form.draw(canvas);
    if (result == CALC_OK) result = canvas.present();
    if (result != CALC_OK || (launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U)
        return result;

    for (;;) {
        CalcInputEvent event{sizeof(CalcInputEvent), CALC_INPUT_EVENT_NONE,
                             CALC_KEY_NONE, 0U, 0U, 0U};
        result = api->input->poll_event(api->input->context, &event);
        if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
        if (result == CALC_ERROR_WOULD_BLOCK) {
            api->core->sleep_milliseconds(api->core->context, 10U);
            continue;
        }
        if (result != CALC_OK) return result;

        const calc::ui::EventResult ui_event = form.handle(event);
        if (ui_event.action == calc::ui::Action::cancelled) return CALC_OK;
        if (ui_event.action == calc::ui::Action::activated &&
            ui_event.control_id == apply.id()) {
            status.set_text(value.empty() ? "ENTER A VALUE" : "APPLIED");
        }
        if (ui_event.action != calc::ui::Action::ignored) {
            result = form.draw_updates(canvas, background);
            if (result == CALC_OK) result = canvas.present();
            if (result != CALC_OK) return result;
        }
    }
}
