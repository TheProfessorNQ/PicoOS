#include <calc/api.h>
#include <calc/cpp.hpp>
#include <calc/data_grid.hpp>
#include <calc/ui.hpp>
#include <calc/slider.hpp>

#include <array>
#include <cstdint>

namespace {

constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
volatile std::uint32_t launch_marker = 0x55494354U;
volatile std::uint32_t event_count{};

enum ControlId : std::uint16_t {
    panel_id = 1U,
    heading_id = 2U,
    name_label_id = 3U,
    name_id = 4U,
    sound_id = 5U,
    apply_id = 6U,
    reset_id = 7U,
    status_id = 8U,
    help_id = 9U,
    list_id = 10U,
    combo_id = 11U,
    progress_id = 12U,
    image_id = 13U,
    show_grid_id = 14U,
    grid_id = 15U,
    close_grid_id = 16U,
    show_slider_id, slider_id, position_id, ticks_id, close_slider_id
};

struct InspectionRows {
    static constexpr std::size_t count = 12U;
    static constexpr std::size_t capacity = 32U;
    std::array<std::array<char, capacity + 1U>, count> readings{};
    std::array<std::array<char, capacity + 1U>, count> notes{};

    bool write(const std::size_t row, const std::size_t column, const std::string_view value) {
        if (value.size() > capacity || (column != 2U && column != 3U)) return false;
        auto& target = column == 2U ? readings[row] : notes[row];
        std::copy(value.begin(), value.end(), target.begin());
        target[value.size()] = '\0';
        return true;
    }

    static std::string_view read_cell(void* context, const std::size_t row,
                                      const std::size_t column) {
        constexpr std::string_view features[]{"Bore A", "Bore B", "Bore C", "Bore D",
            "Pin A", "Pin B", "Pin C", "Pin D", "Slot A", "Slot B", "Slot C", "Slot D"};
        const auto& model = *static_cast<InspectionRows*>(context);
        switch (column) {
            case 0U: return features[row];
            case 1U: return row < 4U ? "10.000" : "6.000";
            case 2U: return model.readings[row].data();
            default: return model.notes[row].data();
        }
    }

    static bool write_cell(void* context, const std::size_t row, const std::size_t column,
                           const std::string_view value) {
        return static_cast<InspectionRows*>(context)->write(row, column, value);
    }
};

bool valid(const CalcApi* api) {
    return calc::sdk::compatible(api, CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                          CALC_CAPABILITY_INPUT, 16U) &&
           api->core != nullptr && api->input != nullptr &&
           api->input->struct_size >= sizeof(CalcInputApi) &&
           api->input->poll_event != nullptr;
}

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                 const CalcLaunchInfo* launch) {
    if (!valid(api) || launch == nullptr) return CALC_ERROR_INCOMPATIBLE_ABI;
    if (launch_marker < 0x55494354U) return CALC_ERROR_IO;
    launch_marker = launch_marker + 1U;

    const calc::sdk::Canvas canvas(api->display);
    const calc::sdk::Resources resources(api);
    calc::ui::Style heading_style = calc::ui::default_style;
    heading_style.foreground = CALC_COLOR_RGB(255, 112, 8);
    heading_style.text_scale = 2U;
    heading_style.padding = 0U;

    calc::ui::Style action_style = calc::ui::default_style;
    action_style.background = CALC_COLOR_RGB(16, 58, 126);
    action_style.focus = CALC_COLOR_RGB(255, 112, 8);

    calc::ui::Panel panel(panel_id, {10, 10, 300U, 297U});
    calc::ui::Label heading(heading_id, {22, 20, 276U, 24U}, "CONTROLS DEMO",
                            heading_style);
    calc::ui::Label name_label(name_label_id, {22, 52, 160U, 14U}, "Profile name");
    calc::ui::TextBox<40U> name(name_id, {22, 67, 168U, 24U}, "Type here");
    calc::ui::CheckBox sound(sound_id, {200, 67, 94U, 24U}, "Sound", true);
    calc::ui::ComboBox units(combo_id, {190, 108, 104U, 22U});
    calc::ui::ListBox presets(list_id, {22, 108, 154U, 76U});
    constexpr std::string_view preset_items[]{"Draft", "Standard", "Fine", "Proof", "Archive",
                                              "Custom", "Review", "Final"};
    constexpr std::string_view unit_items[]{"mm", "in", "cm"};
    units.set_items(unit_items);
    presets.set_items(preset_items);
    calc::ui::ProgressBar progress(progress_id, {22, 204, 272U, 12U});
    progress.set_progress(1U, std::size(preset_items));
    calc::ui::Image image(image_id, {217, 20, 76U, 28U}, resources, "preview.pim4");
    calc::ui::Button apply(apply_id, {22, 226, 84U, 26U}, "Apply", action_style);
    calc::ui::Button reset(reset_id, {116, 226, 84U, 26U}, "Reset");
    calc::ui::Button show_grid(show_grid_id, {210, 226, 84U, 26U}, "DataGrid");
    calc::ui::Button show_slider(show_slider_id, {190, 148, 104U, 26U}, "Slider");
    calc::ui::Label status(status_id, {22, 257, 276U, 18U}, "Ready");
    status.set_opaque(true);  // Erase the old status when painting this label alone.
    calc::ui::Label help(help_id, {22, 280, 276U, 16U}, "Tab: next    Enter: select    Esc: exit");

    if (!resources.valid()) image.set_visible(false);
    calc::ui::Form<15U> form;
    if (!form.add(panel) || !form.add(heading) || !form.add(image) ||
        !form.add(name_label) || !form.add(name) || !form.add(sound) ||
        !form.add(presets) || !form.add(units) || !form.add(progress) ||
        !form.add(show_slider) || !form.add(apply) || !form.add(reset) || !form.add(show_grid) || !form.add(status) || !form.add(help))
        return CALC_ERROR_OUT_OF_MEMORY;

    // Retained demo data belongs in app storage, not the UI call stack.
    static InspectionRows inspection;
    for(auto& row:inspection.readings) row.fill(0);
    for(auto& row:inspection.notes) row.fill(0);
    static_cast<void>(inspection.write(0U, 2U, "10.004"));
    static_cast<void>(inspection.write(1U, 2U, "9.998"));
    static_cast<void>(inspection.write(0U, 3U, "First pass"));
    calc::ui::DataGridColumn columns[]{
        {"Feature", 78U}, {"Nominal", 78U, false, true},
        {"Actual", 90U, true, true}, {"Notes", 78U, true},
    };
    calc::ui::DataGrid<InspectionRows::capacity> grid(grid_id, {12, 52, 296U, 184U});
    grid.set_data(InspectionRows::count, columns, {&inspection, InspectionRows::read_cell,
                                                   InspectionRows::write_cell});
    grid.set_row_height(20U);
    static_cast<void>(grid.set_column_width(3U, 126U));
    static_cast<void>(grid.select_cell({0U, 2U}));
    calc::ui::Label grid_title(heading_id, {12, 12, 296U, 22U}, "INSPECTION GRID", heading_style);
    calc::ui::Label grid_units(name_label_id, {12, 35, 296U, 14U}, "Nominal and actual in mm");
    calc::ui::Label grid_help(help_id, {12, 242, 296U, 16U}, "Arrows move   Type to replace   F2 edit");
    calc::ui::Label grid_commit(status_id, {12, 260, 296U, 16U}, "Enter saves   Esc cancels   Tab leaves grid");
    calc::ui::Button close_grid(close_grid_id, {12, 282, 132U, 24U}, "Back to controls");
    calc::ui::Form<6U> grid_form;
    if (!grid_form.add(grid_title) || !grid_form.add(grid_units) || !grid_form.add(grid) ||
        !grid_form.add(grid_help) || !grid_form.add(grid_commit) || !grid_form.add(close_grid))
        return CALC_ERROR_OUT_OF_MEMORY;
    calc::ui::Label slider_title(heading_id,{12,12,296,24},"SLIDER",heading_style);
    calc::ui::Label slider_intro(name_label_id,{12,44,296,16},"Range 0 to 100   Step 1");
    auto slider_style=calc::ui::default_style;
    slider_style.background=background;
    slider_style.accent=CALC_COLOR_RGB(16,108,255);
    calc::ui::Slider slider(slider_id,{12,76,296,32},slider_style);
    slider.set_value(85);
    calc::ui::Label position_label(22,{12,130,140,16},"Value position");
    calc::ui::Label ticks_label(23,{170,130,138,16},"Tick count");
    calc::ui::ComboBox value_position(position_id,{12,150,140,26});
    calc::ui::ComboBox tick_count(ticks_id,{170,150,138,26});
    constexpr std::string_view positions[]{"None","Left","Right"};
    constexpr std::string_view tick_labels[]{"0","1","5","11","21"};
    constexpr std::uint32_t tick_values[]{0,1,5,11,21};
    value_position.set_items(positions); value_position.set_selected(2);
    tick_count.set_items(tick_labels); tick_count.set_selected(3);
    calc::ui::Label slider_help(help_id,{12,210,296,18},"Left/Right adjust   Home/End endpoints");
    calc::ui::Label slider_tab(status_id,{12,236,296,18},"Tab next   Alt+Tab previous");
    calc::ui::Button close_slider(close_slider_id,{12,282,132,24},"Back to controls");
    calc::ui::Form<10> slider_form;
    if(!slider_form.add(slider_title) || !slider_form.add(slider_intro) || !slider_form.add(slider) ||
       !slider_form.add(position_label) || !slider_form.add(ticks_label) || !slider_form.add(value_position) ||
       !slider_form.add(tick_count) || !slider_form.add(slider_help) || !slider_form.add(slider_tab) ||
       !slider_form.add(close_slider)) return CALC_ERROR_OUT_OF_MEMORY;
    bool showing_grid = false;
    bool showing_slider = (launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U;

    auto redraw = [&]() -> CalcResult {
        CalcResult result = canvas.clear(background);
        if (result == CALC_OK) result = showing_grid ? grid_form.draw(canvas) :
            showing_slider ? slider_form.draw(canvas) : form.draw(canvas);
        if (result == CALC_OK) result = canvas.present();
        return result;
    };

    CalcResult result = redraw();
    if (result != CALC_OK) return result;
    if ((launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U) return CALC_OK;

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
        event_count = event_count + 1U;

        const bool was_showing_grid = showing_grid;
        const bool was_showing_slider = showing_slider;
        const auto ui_event = showing_grid ? grid_form.handle(event) :
            showing_slider ? slider_form.handle(event) : form.handle(event);
        if(showing_slider) {
            if(ui_event.action==calc::ui::Action::cancelled ||
                (ui_event.action==calc::ui::Action::activated && ui_event.control_id==close_slider_id)) showing_slider=false;
            if(ui_event.control_id==position_id)
                slider.set_value_position(static_cast<calc::ui::SliderValuePosition>(value_position.selected_index()));
            if(ui_event.control_id==ticks_id) slider.set_tick_count(tick_values[tick_count.selected_index()]);
        } else if (showing_grid) {
            if (ui_event.action == calc::ui::Action::cancelled ||
                (ui_event.action == calc::ui::Action::activated && ui_event.control_id == close_grid_id)) {
                showing_grid = false;
            }
        } else {
            if (ui_event.action == calc::ui::Action::cancelled) return CALC_OK;
            if(ui_event.action==calc::ui::Action::activated && ui_event.control_id==show_slider_id) {
                showing_slider=true; static_cast<void>(slider_form.focus(slider_id));
            }
            if (ui_event.action == calc::ui::Action::activated && ui_event.control_id == show_grid_id) {
                showing_grid = true;
                static_cast<void>(grid_form.focus(grid_id));
            }
            if (ui_event.control_id == list_id &&
                (ui_event.action == calc::ui::Action::activated ||
                 ui_event.action == calc::ui::Action::changed)) {
                progress.set_progress(static_cast<std::uint32_t>(presets.selected_index() + 1U),
                                      std::size(preset_items));
                status.set_text(preset_items[presets.selected_index()]);
            }
            if (ui_event.action == calc::ui::Action::activated && ui_event.control_id == apply_id) {
                status.set_text(name.empty() ? "ENTER A NAME" : "APPLIED");
            } else if (ui_event.action == calc::ui::Action::activated &&
                       ui_event.control_id == reset_id) {
                name.clear();
                sound.set_checked(false);
                presets.set_selected(0U);
                units.set_selected(0U);
                progress.set_progress(1U, std::size(preset_items));
                status.set_text("RESET COMPLETE");
            } else if (ui_event.action == calc::ui::Action::changed &&
                       ui_event.control_id == sound_id) {
                status.set_text(sound.checked() ? "SOUND ENABLED" : "SOUND DISABLED");
            }
        }
        if (ui_event.action != calc::ui::Action::ignored) {
            if (was_showing_grid != showing_grid || was_showing_slider != showing_slider) {
                result = redraw();  // A new page needs a complete initial paint.
            } else {
                result = showing_grid ? grid_form.draw_updates(canvas, background)
                    : showing_slider ? slider_form.draw_updates(canvas,background) : form.draw_updates(canvas, background);
                if (result == CALC_OK) result = canvas.present();
            }
            if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
            if (result != CALC_OK) return result;
        }
    }
}
