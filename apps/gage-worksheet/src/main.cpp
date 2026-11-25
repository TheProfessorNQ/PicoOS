#include "gage_model.hpp"

#include <calc/cpp.hpp>
#include <calc/files.hpp>
#include <calc/ui.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace {

using namespace picoos::gage;

constexpr CalcColor background = CALC_COLOR_RGB(8, 13, 24);
constexpr CalcColor panel = CALC_COLOR_RGB(20, 30, 48);
constexpr CalcColor panel_alt = CALC_COLOR_RGB(27, 42, 65);
constexpr CalcColor border = CALC_COLOR_RGB(71, 96, 126);
constexpr CalcColor text = CALC_COLOR_RGB(232, 241, 248);
constexpr CalcColor muted = CALC_COLOR_RGB(145, 166, 185);
constexpr CalcColor cyan = CALC_COLOR_RGB(64, 211, 232);
constexpr CalcColor green = CALC_COLOR_RGB(88, 219, 151);
constexpr CalcColor amber = CALC_COLOR_RGB(250, 184, 77);
constexpr CalcColor red = CALC_COLOR_RGB(241, 100, 104);

constexpr calc::ui::Style form_style{
    text, panel_alt, border, cyan, muted, panel, amber, 1U, 4U};

constexpr auto note_style = [] {
    auto style = form_style;
    style.background = background; style.foreground = muted; style.padding = 0U;
    return style;
}();

bool editing_key(std::uint32_t key) {
    return key == CALC_KEY_BACKSPACE || key == CALC_KEY_DELETE ||
           key == CALC_KEY_HOME || key == CALC_KEY_END ||
           key == CALC_KEY_LEFT || key == CALC_KEY_RIGHT;
}

std::array<std::uint8_t, maximum_database_size> database_bytes{};
std::array<char, maximum_csv_size> csv_bytes{};
volatile std::uint32_t initialized_data_anchor{0x47575331U};

bool append_char(char* output, const std::size_t capacity, std::size_t& size,
                 const char value) {
    if (output == nullptr || size + 1U >= capacity) return false;
    output[size++] = value;
    output[size] = '\0';
    return true;
}

bool append_text(char* output, const std::size_t capacity, std::size_t& size,
                 const std::string_view value) {
    for (const char character : value)
        if (!append_char(output, capacity, size, character)) return false;
    return true;
}

bool append_uint(char* output, const std::size_t capacity, std::size_t& size,
                 std::uint32_t value) {
    std::array<char, 12U> reverse{};
    std::size_t count{};
    do {
        reverse[count++] = static_cast<char>('0' + value % 10U);
        value /= 10U;
    } while (value != 0U && count < reverse.size());
    while (count > 0U)
        if (!append_char(output, capacity, size, reverse[--count])) return false;
    return true;
}

std::string_view unit_text(const LengthUnit unit) {
    return unit == LengthUnit::inch ? "IN" : "MM";
}

std::string_view state_text(const MeasurementState state) {
    if (state == MeasurementState::pass) return "IN TOLERANCE";
    if (state == MeasurementState::fail) return "OUT OF TOLERANCE";
    return "NOT MEASURED";
}

std::string_view plan_form_text(const PinPlan plan) {
    switch (plan) {
        case PinPlan::automatic: return "AUTO";
        case PinPlan::stab: return "STAB ONLY";
        case PinPlan::go_nogo: return "GO / NO-GO";
        case PinPlan::both: return "STAB + GO / NO-GO";
    }
    return "AUTO";
}

std::string_view clipped(const std::string_view value, const std::size_t maximum) {
    return {value.data(), value.size() < maximum ? value.size() : maximum};
}

class GageWorksheetApp final {
public:
    GageWorksheetApp(const CalcApi* api, const CalcLaunchInfo* launch)
        : api_(api), launch_(launch), canvas_(api->display), files_(api->files), exporter_(api) {}

    CalcResult run() {
        constexpr CalcCapability required = CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                            CALC_CAPABILITY_INPUT | CALC_CAPABILITY_FILES;
        if (!calc::sdk::compatible(api_, required, 16U) || launch_ == nullptr ||
            launch_->struct_size < sizeof(CalcLaunchInfo) || api_->input == nullptr ||
            api_->input->poll_event == nullptr || !files_.valid())
            return CALC_ERROR_INCOMPATIBLE_ABI;
        load();
        if ((launch_->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U) {
            make_preview();
            selected_worksheet_ = 0U;
            selected_element_ = 1U;
            std::size_t csv_size{};
            if (!encode_csv(document_.worksheets[0], csv_bytes, csv_size)) return CALC_ERROR_IO;
            const CalcResult directory_result = api_->files->make_directory(
                api_->files->context, "exports", 7U);
            if (directory_result != CALC_OK && directory_result != CALC_ERROR_ALREADY_EXISTS)
                return directory_result;
            const CalcResult csv_result = files_.replace(
                "exports/gage-4187.csv",
                std::span<const std::uint8_t>(
                    reinterpret_cast<const std::uint8_t*>(csv_bytes.data()), csv_size));
            if (csv_result != CALC_OK) return csv_result;
            return draw_measurements(document_.worksheets[0], 0U);
        }
        return worksheet_list();
    }

private:
    CalcResult poll(CalcInputEvent& event) const {
        event = {sizeof(CalcInputEvent), CALC_INPUT_EVENT_NONE, CALC_KEY_NONE,
                 CALC_INPUT_MODIFIER_NONE, 0U, 0U};
        const CalcResult result = api_->input->poll_event(api_->input->context, &event);
        if (result == CALC_ERROR_WOULD_BLOCK)
            api_->core->sleep_milliseconds(api_->core->context, 10U);
        return result;
    }

    CalcResult title(const std::string_view value, const std::string_view right = {}) const {
        ++scene_generation_;
        CalcResult result = canvas_.clear(background);
        if (result != CALC_OK) return result;
        result = canvas_.rectangle(0, 0, 320U, 28U, panel_alt);
        if (result != CALC_OK) return result;
        result = canvas_.text(10, 9, clipped(value, 34U), text);
        if (result != CALC_OK || right.empty()) return result;
        const std::int32_t x = 310 - static_cast<std::int32_t>(right.size() * 6U);
        return canvas_.text(x, 9, right, cyan);
    }

    // Reuse the custom row renderer under a clip; no framebuffer or duplicate
    // measurement-layout implementation is needed for a changed row/region.
    template<class Draw>
    CalcResult repaint(calc::ui::Rect area, Draw draw) const {
        const auto saved = canvas_;
        calc::sdk::ClippedCanvas clip(saved, area.x, area.y, area.width, area.height);
        canvas_ = clip.canvas();
        const auto result = draw();
        canvas_ = saved;
        return result == CALC_OK ? canvas_.present() : result;
    }

    CalcResult draw_actions(const std::span<const std::string_view> labels,
                            const std::size_t selected) const {
        const std::uint32_t width = static_cast<std::uint32_t>(312U / labels.size());
        for (std::size_t index = 0U; index < labels.size(); ++index) {
            const std::int32_t x = 4 + static_cast<std::int32_t>(index * width);
            CalcResult result = canvas_.rectangle(x, 276, width - 4U, 28U,
                                                  index == selected ? cyan : panel_alt);
            if (result != CALC_OK) return result;
            result = canvas_.text(x + 5, 286, labels[index],
                                  index == selected ? background : text);
            if (result != CALC_OK) return result;
        }
        return CALC_OK;
    }

    void load() {
        std::size_t size{};
        const CalcResult result = files_.read_all("gage-worksheets.gws", database_bytes, size);
        if (result == CALC_OK &&
            decode_document(std::span<const std::uint8_t>(database_bytes.data(), size), document_)) {
            status_ = "WORKSHEETS LOADED";
        } else if (result == CALC_ERROR_NOT_FOUND) {
            status_ = "NEW WORKSHEET FILE";
        } else {
            document_ = {};
            status_ = "SAVE FILE CORRUPT - STARTED EMPTY";
        }
    }

    bool save() {
        std::size_t size{};
        if (!encode_document(document_, database_bytes, size)) {
            status_ = "SAVE ENCODE FAILED";
            return false;
        }
        const CalcResult result = files_.replace(
            "gage-worksheets.gws",
            std::span<const std::uint8_t>(database_bytes.data(), size));
        status_ = result == CALC_OK ? "SAVED" : "SAVE FAILED";
        return result == CALC_OK;
    }

    CalcResult draw_worksheet_list(const std::size_t action) const {
        CalcResult result = title("GAGE WORKSHEETS");
        if (result != CALC_OK) return result;
        result = canvas_.text(10, 38, "SAVED JOBS", muted);
        if (result != CALC_OK) return result;
        if (document_.worksheet_count == 0U) {
            result = canvas_.rectangle(10, 62, 300U, 146U, panel);
            if (result != CALC_OK) return result;
            result = canvas_.text(49, 108, "NO WORKSHEETS YET", text, 2U);
            if (result != CALC_OK) return result;
            result = canvas_.text(52, 145, "SELECT NEW TO BEGIN", muted);
            if (result != CALC_OK) return result;
        } else {
            for (std::size_t index = 0U; index < document_.worksheet_count; ++index) {
                const std::int32_t y = 58 + static_cast<std::int32_t>(index * 31U);
                const bool selected = index == selected_worksheet_;
                result = canvas_.rectangle(10, y, 300U, 27U, selected ? panel_alt : panel);
                if (result != CALC_OK) return result;
                result = canvas_.text(17, y + 9, clipped(document_.worksheets[index].name_text(), 27U),
                                      selected ? cyan : text);
                if (result != CALC_OK) return result;
                char count[20]{};
                std::size_t count_size{};
                append_uint(count, sizeof(count), count_size,
                            document_.worksheets[index].feature_count);
                append_text(count, sizeof(count), count_size, " FEATURES");
                result = canvas_.text(302 - static_cast<std::int32_t>(count_size * 6U), y + 9,
                                      {count, count_size}, muted);
                if (result != CALC_OK) return result;
            }
        }
        constexpr std::array<std::string_view, 4U> actions{
            "F1 OPEN", "F2 NEW", "F3 DELETE", "F4 EXPORT"};
        result = draw_actions(actions, action);
        if (result != CALC_OK) return result;
        result = canvas_.text(10, 309, status_, muted);
        return result == CALC_OK ? canvas_.present() : result;
    }

    CalcResult worksheet_list() {
        std::size_t action = document_.worksheet_count == 0U ? 1U : 0U;
        CalcResult result = draw_worksheet_list(action);
        if (result != CALC_OK) return result;
        for (;;) {
            CalcInputEvent event{};
            result = poll(event);
            if (result == CALC_ERROR_WOULD_BLOCK) continue;
            if (result != CALC_OK) return result;
            if (event.type != CALC_INPUT_EVENT_KEY_DOWN) continue;
            if (event.key == CALC_KEY_BACK) return CALC_OK;
            const auto old_selection = selected_worksheet_;
            const auto old_action = action;
            const auto old_status = status_;
            const auto old_scene = scene_generation_;
            if (event.key == CALC_KEY_UP && document_.worksheet_count != 0U)
                selected_worksheet_ = selected_worksheet_ == 0U
                    ? document_.worksheet_count - 1U : selected_worksheet_ - 1U;
            else if (event.key == CALC_KEY_DOWN && document_.worksheet_count != 0U)
                selected_worksheet_ = (selected_worksheet_ + 1U) % document_.worksheet_count;
            else if (event.key == CALC_KEY_LEFT) action = action == 0U ? 3U : action - 1U;
            else if (event.key == CALC_KEY_TAB && (event.modifiers & CALC_INPUT_MODIFIER_ALT))
                action = action == 0U ? 3U : action - 1U;
            else if (event.key == CALC_KEY_RIGHT || event.key == CALC_KEY_TAB)
                action = (action + 1U) % 4U;
            else if (event.key == CALC_KEY_MENU) action = execute_worksheet_action(0U);
            else if (event.key == CALC_KEY_FUNCTION_2) action = execute_worksheet_action(1U);
            else if (event.key == CALC_KEY_FUNCTION_3) action = execute_worksheet_action(2U);
            else if (event.key == CALC_KEY_FUNCTION_4) action = execute_worksheet_action(3U);
            else if (event.key == CALC_KEY_CONFIRM) action = execute_worksheet_action(action);
            else continue;
            if (selected_worksheet_ >= document_.worksheet_count && selected_worksheet_ != 0U)
                selected_worksheet_ = document_.worksheet_count - 1U;
            const auto draw = [&] { return draw_worksheet_list(action); };
            result = CALC_OK;
            if (old_scene != scene_generation_) result = draw();
            else {
                if (old_selection != selected_worksheet_) {
                    result = repaint({10,58+static_cast<int>(old_selection*31U),300,27},draw);
                    if (result == CALC_OK) result = repaint({10,58+static_cast<int>(selected_worksheet_*31U),300,27},draw);
                }
                if (result == CALC_OK && old_action != action) {
                    result = repaint({4+static_cast<int>(old_action*78U),276,74,28},draw);
                    if (result == CALC_OK) result = repaint({4+static_cast<int>(action*78U),276,74,28},draw);
                }
                if (result == CALC_OK && old_status != status_) result = repaint({0,309,320,7},draw);
            }
            if (result != CALC_OK) return result;
        }
    }

    std::size_t execute_worksheet_action(const std::size_t action) {
        if (action == 0U) {
            if (document_.worksheet_count == 0U) status_ = "CREATE A WORKSHEET FIRST";
            else static_cast<void>(feature_list(document_.worksheets[selected_worksheet_]));
        } else if (action == 1U) {
            static_cast<void>(new_worksheet());
        } else if (action == 2U) {
            if (document_.worksheet_count == 0U) status_ = "NOTHING TO DELETE";
            else if (confirm("DELETE WORKSHEET?", document_.worksheets[selected_worksheet_].name_text())) {
                remove_worksheet(document_, selected_worksheet_);
                save();
                status_ = "WORKSHEET DELETED";
            }
        } else {
            if (document_.worksheet_count == 0U) status_ = "NOTHING TO EXPORT";
            else static_cast<void>(export_sheet(document_.worksheets[selected_worksheet_]));
        }
        return action;
    }

    bool new_worksheet() {
        if (document_.worksheet_count >= max_worksheets) {
            status_ = "WORKSHEET LIMIT REACHED";
            return false;
        }
        calc::ui::TextBox<23U> name(1U, {96, 52, 216U, 26U}, "JOB OR GAGE NUMBER",
                                    form_style);
        char default_name[24]{};
        std::size_t size{};
        append_text(default_name, sizeof(default_name), size, "GAGE ");
        append_uint(default_name, sizeof(default_name), size,
                    static_cast<std::uint32_t>(document_.worksheet_count + 1U));
        static_cast<void>(name.assign({default_name, size}));
        LengthUnit unit = LengthUnit::millimeter;
        calc::ui::Label name_label(101U, {8, 52, 84U, 26U}, "NAME", form_style);
        calc::ui::Label unit_label(102U, {8, 86, 84U, 26U}, "UNITS", form_style);
        calc::ui::Button units(2U, {96, 86, 216U, 26U}, "MILLIMETERS", form_style);
        calc::ui::Button create(3U, {96, 126, 104U, 28U}, "CREATE", form_style);
        calc::ui::Button cancel(4U, {208, 126, 104U, 28U}, "CANCEL", form_style);
        calc::ui::Label message(105U, {8,178,304U,7U}, {}, note_style);
        calc::ui::Form<7U> form;
        form.add(name_label);
        form.add(name);
        form.add(unit_label);
        form.add(units);
        form.add(create);
        form.add(cancel);
        form.add(message);

        bool name_pristine = true;
        std::string_view note = "TYPE DIRECTLY; ENTER ADVANCES";
        bool first = true;
        for (;;) {
            if (message.text() != note) message.set_text(note);
            CalcResult result = first ? title("NEW WORKSHEET") : static_cast<CalcResult>(CALC_OK);
            if (result != CALC_OK) return false;
            result = first ? form.draw(canvas_) : form.draw_updates(canvas_, background);
            if (result == CALC_OK && first)
                result = canvas_.text(8, 309, "TAB/ARROWS MOVE  F10 EXIT", muted);
            if (result == CALC_OK) result = canvas_.present();
            if (result != CALC_OK) return false;
            first = false;

            CalcInputEvent event{};
            result = poll(event);
            if (result == CALC_ERROR_WOULD_BLOCK) continue;
            if (result != CALC_OK) return false;
            if (event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                event.key == CALC_KEY_FUNCTION_10) return false;
            if (event.type == CALC_INPUT_EVENT_TEXT && form.focused_id() == 1U &&
                name_pristine) {
                name.clear();
                name_pristine = false;
            } else if (event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                       editing_key(event.key) && form.focused_id() == 1U) {
                name_pristine = false;
            }
            const calc::ui::EventResult handled = form.handle(event);
            if (handled.action == calc::ui::Action::cancelled) return false;
            if (handled.action != calc::ui::Action::activated) continue;
            if (handled.control_id == 2U) {
                unit = unit == LengthUnit::millimeter ? LengthUnit::inch
                                                       : LengthUnit::millimeter;
                units.set_text(unit == LengthUnit::inch ? "INCHES" : "MILLIMETERS");
            } else if (handled.control_id == 4U) {
                return false;
            } else if (handled.control_id == 3U) {
                if (name.empty()) {
                    note = "WORKSHEET NAME IS REQUIRED";
                    continue;
                }
                break;
            }
        }
        Worksheet* worksheet = add_worksheet(document_, name.text(), unit);
        if (worksheet == nullptr) return false;
        selected_worksheet_ = document_.worksheet_count - 1U;
        selected_feature_ = 0U;
        save();
        status_ = "WORKSHEET CREATED";
        static_cast<void>(feature_list(*worksheet));
        return true;
    }

    CalcResult draw_feature_list(const Worksheet& worksheet, const std::size_t action) const {
        CalcResult result = title(worksheet.name_text(), unit_text(worksheet.unit));
        if (result != CALC_OK) return result;
        result = canvas_.text(10, 37, "PART FEATURES", muted);
        if (result != CALC_OK) return result;
        if (worksheet.feature_count == 0U) {
            result = canvas_.rectangle(10, 58, 300U, 154U, panel);
            if (result != CALC_OK) return result;
            result = canvas_.text(63, 108, "NO FEATURES YET", text, 2U);
            if (result != CALC_OK) return result;
            result = canvas_.text(40, 146, "F2 ADD STARTS NOMINAL SETUP", muted);
            if (result != CALC_OK) return result;
        } else {
            const std::size_t first = selected_feature_ / 8U * 8U;
            for (std::size_t row = 0U; row < 8U && first + row < worksheet.feature_count; ++row) {
                const std::size_t index = first + row;
                const Feature& feature = worksheet.features[index];
                const std::int32_t y = 54 + static_cast<std::int32_t>(row * 26U);
                const bool selected = index == selected_feature_;
                result = canvas_.rectangle(8, y, 304U, 23U, selected ? panel_alt : panel);
                if (result != CALC_OK) return result;
                result = canvas_.text(14, y + 8, clipped(feature.name_text(), 20U),
                                      selected ? cyan : text);
                if (result != CALC_OK) return result;
                result = canvas_.text(140, y + 8, part_type_text(feature.part_type), amber);
                if (result != CALC_OK) return result;
                char dimensions[36]{};
                format_size(feature.size_a_nm, feature.size_b_nm, feature.shape,
                            worksheet.unit, dimensions, sizeof(dimensions));
                result = canvas_.text(162, y + 8, clipped(dimensions, 15U), muted);
                if (result != CALC_OK) return result;
                result = canvas_.text(258, y + 8, clipped(plan_text(resolved_plan(feature)), 8U),
                                      selected ? text : muted);
                if (result != CALC_OK) return result;
            }
        }
        constexpr std::array<std::string_view, 5U> actions{
            "F1 SHEET", "F2 ADD", "F3 EDIT", "F4 DELETE", "F5 EXPORT"};
        result = draw_actions(actions, action);
        if (result != CALC_OK) return result;
        result = canvas_.text(10, 309, status_, muted);
        return result == CALC_OK ? canvas_.present() : result;
    }

    CalcResult feature_list(Worksheet& worksheet) {
        std::size_t action = worksheet.feature_count == 0U ? 1U : 0U;
        CalcResult result = draw_feature_list(worksheet, action);
        if (result != CALC_OK) return result;
        for (;;) {
            CalcInputEvent event{};
            result = poll(event);
            if (result == CALC_ERROR_WOULD_BLOCK) continue;
            if (result != CALC_OK) return result;
            if (event.type != CALC_INPUT_EVENT_KEY_DOWN) continue;
            if (event.key == CALC_KEY_BACK) return CALC_OK;
            const auto old_selection = selected_feature_;
            const auto old_action = action;
            const auto old_status = status_;
            const auto old_scene = scene_generation_;
            if (event.key == CALC_KEY_UP && worksheet.feature_count != 0U)
                selected_feature_ = selected_feature_ == 0U
                    ? worksheet.feature_count - 1U : selected_feature_ - 1U;
            else if (event.key == CALC_KEY_DOWN && worksheet.feature_count != 0U)
                selected_feature_ = (selected_feature_ + 1U) % worksheet.feature_count;
            else if (event.key == CALC_KEY_LEFT) action = action == 0U ? 4U : action - 1U;
            else if (event.key == CALC_KEY_TAB && (event.modifiers & CALC_INPUT_MODIFIER_ALT))
                action = action == 0U ? 4U : action - 1U;
            else if (event.key == CALC_KEY_RIGHT || event.key == CALC_KEY_TAB)
                action = (action + 1U) % 5U;
            else if (event.key == CALC_KEY_MENU) action = execute_feature_action(worksheet, 0U);
            else if (event.key == CALC_KEY_FUNCTION_2) action = execute_feature_action(worksheet, 1U);
            else if (event.key == CALC_KEY_FUNCTION_3) action = execute_feature_action(worksheet, 2U);
            else if (event.key == CALC_KEY_FUNCTION_4) action = execute_feature_action(worksheet, 3U);
            else if (event.key == CALC_KEY_FUNCTION_5) action = execute_feature_action(worksheet, 4U);
            else if (event.key == CALC_KEY_CONFIRM) action = execute_feature_action(worksheet, action);
            else continue;
            if (selected_feature_ >= worksheet.feature_count && selected_feature_ != 0U)
                selected_feature_ = worksheet.feature_count - 1U;
            const auto draw = [&] { return draw_feature_list(worksheet, action); };
            result = CALC_OK;
            if (old_scene != scene_generation_) result = draw();
            else {
                if (old_selection/8U != selected_feature_/8U) result = repaint({8,54,304,208},draw);
                else if (old_selection != selected_feature_) {
                    result = repaint({8,54+static_cast<int>(old_selection%8U*26U),304,23},draw);
                    if (result == CALC_OK) result = repaint({8,54+static_cast<int>(selected_feature_%8U*26U),304,23},draw);
                }
                if (result == CALC_OK && old_action != action) {
                    result = repaint({4+static_cast<int>(old_action*62U),276,58,28},draw);
                    if (result == CALC_OK) result = repaint({4+static_cast<int>(action*62U),276,58,28},draw);
                }
                if (result == CALC_OK && old_status != status_) result = repaint({0,309,320,7},draw);
            }
            if (result != CALC_OK) return result;
        }
    }

    std::size_t execute_feature_action(Worksheet& worksheet, const std::size_t action) {
        if (action == 0U) {
            if (worksheet.feature_count == 0U) status_ = "ADD A FEATURE FIRST";
            else static_cast<void>(measurement_sheet(worksheet));
        } else if (action == 1U) {
            if (worksheet.feature_count >= max_features) status_ = "FEATURE LIMIT REACHED";
            else {
                Feature feature{};
                char name[24]{};
                std::size_t size{};
                append_text(name, sizeof(name), size, "FEATURE ");
                append_uint(name, sizeof(name), size,
                            static_cast<std::uint32_t>(worksheet.feature_count + 1U));
                set_name(feature, {name, size});
                if (edit_feature(worksheet, feature) && add_feature(worksheet, feature) != nullptr) {
                    selected_feature_ = worksheet.feature_count - 1U;
                    save();
                    status_ = "FEATURE ADDED";
                }
            }
        } else if (action == 2U) {
            if (worksheet.feature_count == 0U) status_ = "NO FEATURE TO EDIT";
            else {
                Feature edited = worksheet.features[selected_feature_];
                if (edit_feature(worksheet, edited)) {
                    worksheet.features[selected_feature_] = edited;
                    save();
                    status_ = "FEATURE UPDATED";
                }
            }
        } else if (action == 3U) {
            if (worksheet.feature_count == 0U) status_ = "NO FEATURE TO DELETE";
            else if (confirm("DELETE FEATURE?", worksheet.features[selected_feature_].name_text())) {
                remove_feature(worksheet, selected_feature_);
                save();
                status_ = "FEATURE DELETED";
            }
        } else {
            static_cast<void>(export_sheet(worksheet));
        }
        return action;
    }

    bool edit_feature(const Worksheet& worksheet, Feature& feature) {
        calc::ui::TextBox<23U> name(1U, {72, 32, 240U, 24U}, "FEATURE NAME", form_style);
        calc::ui::Button type(2U, {72, 60, 90U, 24U}, part_type_text(feature.part_type),
                              form_style);
        calc::ui::Button shape(3U, {168, 60, 144U, 24U}, shape_text(feature.shape), form_style);
        calc::ui::TextBox<31U> size_width(4U, {105, 88, 91U, 24U}, "DIAMETER/W", form_style);
        calc::ui::TextBox<31U> size_length(5U, {220, 88, 92U, 24U}, "LENGTH", form_style);
        calc::ui::TextBox<31U> size_tol_width(6U, {105, 116, 91U, 24U}, "0", form_style);
        calc::ui::TextBox<31U> size_tol_length(7U, {220, 116, 92U, 24U}, "0", form_style);
        calc::ui::TextBox<31U> position_tol(8U, {96, 144, 216U, 24U}, "0", form_style);
        calc::ui::Button plan(9U, {96, 172, 216U, 24U}, plan_form_text(feature.pin_plan),
                              form_style);
        calc::ui::TextBox<31U> actual_tol_width(10U, {105, 200, 91U, 24U}, "REQUIRED",
                                                form_style);
        calc::ui::TextBox<31U> actual_tol_length(11U, {220, 200, 92U, 24U}, "REQUIRED",
                                                 form_style);
        calc::ui::Button save_button(12U, {96, 232, 104U, 28U}, "SAVE", form_style);
        calc::ui::Button cancel_button(13U, {208, 232, 104U, 28U}, "CANCEL", form_style);

        calc::ui::Label name_label(101U, {5, 32, 63U, 24U}, "NAME", form_style);
        calc::ui::Label part_label(102U, {5, 60, 63U, 24U}, "PART", form_style);
        calc::ui::Label nominal_label(103U, {5, 88, 63U, 24U}, "NOMINAL", form_style);
        calc::ui::Label nominal_width_label(104U, {72, 88, 29U, 24U}, "⌀/W", form_style);
        calc::ui::Label nominal_length_label(105U, {198, 88, 18U, 24U}, "L", form_style);
        calc::ui::Label size_tol_label(106U, {5, 116, 63U, 24U}, "SIZE ±", form_style);
        calc::ui::Label size_tol_width_label(107U, {72, 116, 29U, 24U}, "W", form_style);
        calc::ui::Label size_tol_length_label(108U, {198, 116, 18U, 24U}, "L", form_style);
        calc::ui::Label position_label(109U, {5, 144, 87U, 24U}, "⌖ POSITION", form_style);
        calc::ui::Label plan_label(110U, {5, 172, 87U, 24U}, "ELEMENTS", form_style);
        calc::ui::Label actual_tol_label(111U, {5, 200, 63U, 24U}, "ACTUAL ±", form_style);
        calc::ui::Label actual_tol_width_label(112U, {72, 200, 29U, 24U}, "W", form_style);
        calc::ui::Label actual_tol_length_label(113U, {198, 200, 18U, 24U}, "L", form_style);

        static_cast<void>(name.assign(feature.name_text()));
        char formatted[32]{};
        if (feature.size_a_nm > 0) {
            format_length(feature.size_a_nm, worksheet.unit, formatted, sizeof(formatted));
            static_cast<void>(size_width.assign(formatted));
        }
        if (feature.size_b_nm > 0) {
            format_length(feature.size_b_nm, worksheet.unit, formatted, sizeof(formatted));
            static_cast<void>(size_length.assign(formatted));
        }
        format_length(feature.size_tolerance_a_nm, worksheet.unit, formatted, sizeof(formatted));
        static_cast<void>(size_tol_width.assign(formatted));
        format_length(feature.size_tolerance_b_nm, worksheet.unit, formatted, sizeof(formatted));
        static_cast<void>(size_tol_length.assign(formatted));
        format_length(feature.position_tolerance_nm, worksheet.unit, formatted, sizeof(formatted));
        static_cast<void>(position_tol.assign(formatted));
        format_length(feature.acceptance_tolerance_a_nm, worksheet.unit, formatted,
                      sizeof(formatted));
        static_cast<void>(actual_tol_width.assign(formatted));
        format_length(feature.acceptance_tolerance_b_nm, worksheet.unit, formatted,
                      sizeof(formatted));
        static_cast<void>(actual_tol_length.assign(formatted));

        calc::ui::Label message(114U, {5,267,310U,7U}, {}, note_style);
        calc::ui::Form<27U> form;
        form.add(name_label); form.add(name);
        form.add(part_label); form.add(type); form.add(shape);
        form.add(nominal_label); form.add(nominal_width_label); form.add(size_width);
        form.add(nominal_length_label); form.add(size_length);
        form.add(size_tol_label); form.add(size_tol_width_label); form.add(size_tol_width);
        form.add(size_tol_length_label); form.add(size_tol_length);
        form.add(position_label); form.add(position_tol);
        form.add(plan_label); form.add(plan);
        form.add(actual_tol_label); form.add(actual_tol_width_label); form.add(actual_tol_width);
        form.add(actual_tol_length_label); form.add(actual_tol_length);
        form.add(save_button); form.add(cancel_button);
        form.add(message);

        std::array<bool, 12U> pristine{};
        pristine.fill(true);
        auto show_shape = [&]() {
            const bool slot = feature.shape == ShapeKind::slot;
            shape.set_text(shape_text(feature.shape));
            nominal_width_label.set_text(slot ? "W" : "⌀");
            size_width.set_bounds(slot ? calc::ui::Rect{105, 88, 91U, 24U}
                                       : calc::ui::Rect{105, 88, 207U, 24U});
            size_tol_width.set_bounds(slot ? calc::ui::Rect{105, 116, 91U, 24U}
                                           : calc::ui::Rect{105, 116, 207U, 24U});
            actual_tol_width.set_bounds(slot ? calc::ui::Rect{105, 200, 91U, 24U}
                                             : calc::ui::Rect{105, 200, 207U, 24U});
            nominal_length_label.set_visible(slot);
            size_length.set_visible(slot); size_length.set_enabled(slot);
            size_tol_length_label.set_visible(slot);
            size_tol_length.set_visible(slot); size_tol_length.set_enabled(slot);
            actual_tol_length_label.set_visible(slot);
            actual_tol_length.set_visible(slot); actual_tol_length.set_enabled(slot);
        };
        show_shape();

        auto clear_focused_field = [&](const std::uint16_t id) {
            switch (id) {
                case 1U: name.clear(); break;
                case 4U: size_width.clear(); break;
                case 5U: size_length.clear(); break;
                case 6U: size_tol_width.clear(); break;
                case 7U: size_tol_length.clear(); break;
                case 8U: position_tol.clear(); break;
                case 10U: actual_tol_width.clear(); break;
                case 11U: actual_tol_length.clear(); break;
                default: break;
            }
        };
        auto suggest_acceptance = [&](calc::ui::TextBox<31U>& destination,
                                      bool& destination_pristine,
                                      const std::int64_t basis) {
            if (!destination_pristine || basis <= 0) return;
            char suggestion[32]{};
            format_length(basis / 10, worksheet.unit, suggestion, sizeof(suggestion));
            static_cast<void>(destination.assign(suggestion));
        };

        std::string_view note = "TYPE DIRECTLY; ENTER ADVANCES";
        bool first = true;
        for (;;) {
            if (message.text() != note) message.set_text(note);
            CalcResult result = first ? title("PART FEATURE", unit_text(worksheet.unit)) : static_cast<CalcResult>(CALC_OK);
            if (result != CALC_OK) return false;
            result = first ? form.draw(canvas_) : form.draw_updates(canvas_, background);
            if (result == CALC_OK && first)
                result = canvas_.text(5, 284, "F1 ID  F2 OD  F3 ROUND  F4 SLOT", cyan);
            if (result == CALC_OK && first) result = canvas_.text(5, 309, "F10 EXIT", muted);
            if (result == CALC_OK) result = canvas_.present();
            if (result != CALC_OK) return false;
            first = false;

            CalcInputEvent event{};
            result = poll(event);
            if (result == CALC_ERROR_WOULD_BLOCK) continue;
            if (result != CALC_OK) return false;
            if (event.type == CALC_INPUT_EVENT_KEY_DOWN) {
                if (event.key == CALC_KEY_FUNCTION_10) return false;
                if (event.key == CALC_KEY_MENU) {
                    feature.part_type = PartType::inside;
                    type.set_text("ID");
                    continue;
                }
                if (event.key == CALC_KEY_FUNCTION_2) {
                    feature.part_type = PartType::outside;
                    type.set_text("OD");
                    continue;
                }
                if (event.key == CALC_KEY_FUNCTION_3) {
                    feature.shape = ShapeKind::round;
                    show_shape();
                    continue;
                }
                if (event.key == CALC_KEY_FUNCTION_4) {
                    feature.shape = ShapeKind::slot;
                    show_shape();
                    continue;
                }
            }

            const std::uint16_t focused = form.focused_id();
            if (event.type == CALC_INPUT_EVENT_TEXT && focused < pristine.size() &&
                pristine[focused] && focused != 2U && focused != 3U && focused != 9U) {
                clear_focused_field(focused);
                pristine[focused] = false;
            } else if (event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                       editing_key(event.key) && focused < pristine.size()) {
                pristine[focused] = false;
            }

            const calc::ui::EventResult handled = form.handle(event);
            if (handled.action == calc::ui::Action::cancelled) return false;
            if (handled.action != calc::ui::Action::activated) continue;
            if (handled.control_id == 2U) {
                feature.part_type = feature.part_type == PartType::inside
                                        ? PartType::outside : PartType::inside;
                type.set_text(part_type_text(feature.part_type));
                continue;
            }
            if (handled.control_id == 3U) {
                feature.shape = feature.shape == ShapeKind::round ? ShapeKind::slot
                                                                  : ShapeKind::round;
                show_shape();
                continue;
            }
            if (handled.control_id == 9U) {
                feature.pin_plan = static_cast<PinPlan>(
                    (static_cast<std::size_t>(feature.pin_plan) + 1U) % 4U);
                plan.set_text(plan_form_text(feature.pin_plan));
                continue;
            }
            if (handled.control_id == 13U) return false;

            if (handled.control_id == 6U || handled.control_id == 8U) {
                const ParsedLength size_basis = parse_length(size_tol_width.text(), worksheet.unit,
                                                             false, false);
                const ParsedLength position_basis = parse_length(position_tol.text(), worksheet.unit,
                                                                 false, false);
                const std::int64_t basis = size_basis && size_basis.nanometers > 0
                                               ? size_basis.nanometers
                                               : (position_basis ? position_basis.nanometers : 0);
                suggest_acceptance(actual_tol_width, pristine[10U], basis);
            }
            if (handled.control_id == 7U || handled.control_id == 8U) {
                const ParsedLength size_basis = parse_length(size_tol_length.text(), worksheet.unit,
                                                             false, false);
                const ParsedLength position_basis = parse_length(position_tol.text(), worksheet.unit,
                                                                 false, false);
                const std::int64_t basis = size_basis && size_basis.nanometers > 0
                                               ? size_basis.nanometers
                                               : (position_basis ? position_basis.nanometers : 0);
                suggest_acceptance(actual_tol_length, pristine[11U], basis);
            }
            if (handled.control_id != 12U) continue;

            const bool slot = feature.shape == ShapeKind::slot;
            const ParsedLength parsed_size_width = parse_length(size_width.text(), worksheet.unit,
                                                                 false, true);
            const ParsedLength parsed_size_length = parse_length(size_length.text(), worksheet.unit,
                                                                  false, true);
            const ParsedLength parsed_size_tol_width = parse_length(
                size_tol_width.text(), worksheet.unit, false, false);
            const ParsedLength parsed_size_tol_length = parse_length(
                size_tol_length.text(), worksheet.unit, false, false);
            const ParsedLength parsed_position = parse_length(position_tol.text(), worksheet.unit,
                                                               false, false);
            const ParsedLength parsed_actual_tol_width = parse_length(
                actual_tol_width.text(), worksheet.unit, false, true);
            const ParsedLength parsed_actual_tol_length = parse_length(
                actual_tol_length.text(), worksheet.unit, false, true);
            if (name.empty() || !set_name(feature, name.text())) {
                note = "FEATURE NAME IS REQUIRED";
            } else if (!parsed_size_width || (slot && !parsed_size_length)) {
                note = slot ? "ENTER WIDTH AND LENGTH" : "ENTER DIAMETER";
            } else if (!parsed_size_tol_width || (slot && !parsed_size_tol_length)) {
                note = "CHECK SIZE TOLERANCE";
            } else if (!parsed_position) {
                note = "CHECK POSITION TOLERANCE";
            } else if (!parsed_actual_tol_width || (slot && !parsed_actual_tol_length)) {
                note = "ACTUAL TOLERANCE MUST BE POSITIVE";
            } else {
                feature.size_a_nm = parsed_size_width.nanometers;
                feature.size_b_nm = slot ? parsed_size_length.nanometers : 0;
                feature.size_tolerance_a_nm = parsed_size_tol_width.nanometers;
                feature.size_tolerance_b_nm = slot ? parsed_size_tol_length.nanometers : 0;
                feature.position_tolerance_nm = parsed_position.nanometers;
                feature.acceptance_tolerance_a_nm = parsed_actual_tol_width.nanometers;
                feature.acceptance_tolerance_b_nm = slot
                                                        ? parsed_actual_tol_length.nanometers : 0;
                return true;
            }
        }
    }

    CalcResult draw_measurements(
        Worksheet& worksheet, const std::size_t action,
        const calc::ui::TextBox<31U>* width_box = nullptr,
        const calc::ui::TextBox<31U>* length_box = nullptr,
        const bool action_focus = true) {
        CalcResult result = title(worksheet.name_text(), unit_text(worksheet.unit));
        if (result != CALC_OK) return result;
        result = canvas_.text(8, 37, "FEATURE / ELEMENT", muted);
        if (result == CALC_OK) result = canvas_.text(188, 37, "NOMINAL → ACTUAL", muted);
        if (result != CALC_OK) return result;
        const std::size_t total = total_elements(worksheet);
        const std::size_t first = selected_element_ / 7U * 7U;
        for (std::size_t row = 0U; row < 7U && first + row < total; ++row) {
            const std::size_t flat_index = first + row;
            Feature* feature{};
            ElementKind kind{};
            if (!element_by_flat_index(worksheet, flat_index, feature, kind) || feature == nullptr)
                continue;
            const GeneratedElement element = generate_element(*feature, kind);
            const Measurement& measurement = feature->measurements[measurement_index(kind)];
            const MeasurementState state = measurement_state(*feature, kind);
            const bool selected = flat_index == selected_element_;
            const std::int32_t y = 49 + static_cast<std::int32_t>(row * 31U);
            result = canvas_.rectangle(5, y, 310U, 29U, selected ? panel_alt : panel);
            if (result != CALC_OK) return result;
            const CalcColor state_color = state == MeasurementState::pass ? green :
                                          (state == MeasurementState::fail ? red : border);
            result = canvas_.rectangle(9, y + 5, 8U, 8U, state_color);
            if (result == CALC_OK)
                result = canvas_.text(22, y + 4, clipped(feature->name_text(), 19U),
                                      selected ? cyan : text);
            if (result == CALC_OK)
                result = canvas_.text(150, y + 4, part_type_text(feature->part_type), amber);
            if (result == CALC_OK)
                result = canvas_.text(170, y + 4, shape_text(feature->shape), muted);
            if (result == CALC_OK)
                result = canvas_.text(215, y + 4, element_text(kind), amber);
            char nominal_width[32]{};
            char nominal_length[32]{"--"};
            format_length(element.nominal_a_nm, worksheet.unit, nominal_width,
                          sizeof(nominal_width));
            if (element.shape == ShapeKind::slot)
                format_length(element.nominal_b_nm, worksheet.unit, nominal_length,
                              sizeof(nominal_length));
            if (result == CALC_OK)
                result = canvas_.text(22, y + 17,
                                      element.shape == ShapeKind::slot ? "W" : "⌀", cyan);
            if (result == CALC_OK)
                result = canvas_.text(34, y + 17, clipped(nominal_width, 7U), muted);
            if (result == CALC_OK) result = canvas_.text(82, y + 17, "→", muted);
            if (result == CALC_OK && element.shape == ShapeKind::slot)
                result = canvas_.text(154, y + 17, "L", cyan);
            if (result == CALC_OK && element.shape == ShapeKind::slot)
                result = canvas_.text(166, y + 17, clipped(nominal_length, 7U), muted);
            if (result == CALC_OK && element.shape == ShapeKind::slot)
                result = canvas_.text(214, y + 17, "→", muted);
            char actual_width[32]{"--"};
            char actual_length[32]{"--"};
            if ((measurement.flags & measurement_has_a) != 0U)
                format_length(measurement.actual_a_nm, worksheet.unit, actual_width,
                              sizeof(actual_width));
            if ((measurement.flags & measurement_has_b) != 0U)
                format_length(measurement.actual_b_nm, worksheet.unit, actual_length,
                              sizeof(actual_length));
            if (result == CALC_OK && !(selected && width_box != nullptr))
                result = canvas_.text(element.shape == ShapeKind::slot ? 94 : 100, y + 17,
                                      clipped(actual_width, 9U),
                                      state == MeasurementState::fail ? red : text);
            if (result == CALC_OK && element.shape == ShapeKind::slot &&
                !(selected && length_box != nullptr))
                result = canvas_.text(226, y + 17, clipped(actual_length, 9U),
                                      state == MeasurementState::fail ? red : text);
            if (result != CALC_OK) return result;
        }
        if (width_box != nullptr) {
            result = width_box->draw(canvas_);
            if (result != CALC_OK) return result;
        }
        if (length_box != nullptr && length_box->visible()) {
            result = length_box->draw(canvas_);
            if (result != CALC_OK) return result;
        }
        constexpr std::array<std::string_view, 4U> actions{
            "F1 CLEAR", "F2 DETAIL", "F3 EXPORT", "F4 SETUP"};
        result = canvas_.text(8,267,status_,muted);
        if (result != CALC_OK) return result;
        result = draw_actions(actions, action_focus ? action : actions.size());
        if (result != CALC_OK) return result;
        char footer[48]{};
        std::size_t footer_size{};
        append_uint(footer, sizeof(footer), footer_size,
                    total == 0U ? 0U : static_cast<std::uint32_t>(selected_element_ + 1U));
        append_char(footer, sizeof(footer), footer_size, '/');
        append_uint(footer, sizeof(footer), footer_size, static_cast<std::uint32_t>(total));
        append_text(footer, sizeof(footer), footer_size, "  TYPE  ENTER NEXT  TAB ACTIONS");
        result = canvas_.text(8, 309, {footer, footer_size}, muted);
        return result == CALC_OK ? canvas_.present() : result;
    }

    CalcResult measurement_sheet(Worksheet& worksheet) {
        if (total_elements(worksheet) == 0U) { status_ = "NO GENERATED ELEMENTS"; return CALC_OK; }
        selected_element_ = selected_element_ < total_elements(worksheet) ? selected_element_ : 0U;
        std::size_t action{};
        std::size_t actual_dimension{};
        bool action_focus{};
        bool editing{};
        bool replace_on_type{true};
        std::uint32_t measurement_revision{};
        status_ = "TYPE ACTUAL; ENTER SAVES / ESC CANCELS";
        calc::ui::Style actual_style = form_style;
        actual_style.padding = 1U;
        calc::ui::TextBox<31U> width_box(1U, {94, 63, 58U, 14U}, "WIDTH", actual_style);
        calc::ui::TextBox<31U> length_box(2U, {226, 63, 88U, 14U}, "LENGTH", actual_style);

        auto selected_actual_box = [&]() -> calc::ui::TextBox<31U>& {
            return actual_dimension == 0U ? width_box : length_box;
        };

        auto refresh_actual_boxes = [&]() {
            Feature* feature{};
            ElementKind kind{};
            if (!element_by_flat_index(worksheet, selected_element_, feature, kind) ||
                feature == nullptr) return;
            const Measurement& measurement = feature->measurements[measurement_index(kind)];
            const bool slot = feature->shape == ShapeKind::slot;
            if (!slot) actual_dimension = 0U;
            width_box.clear();
            length_box.clear();
            if ((measurement.flags & measurement_has_a) != 0U) {
                char formatted[32]{};
                format_length(measurement.actual_a_nm, worksheet.unit, formatted,
                              sizeof(formatted));
                static_cast<void>(width_box.assign(formatted));
            }
            if ((measurement.flags & measurement_has_b) != 0U) {
                char formatted[32]{};
                format_length(measurement.actual_b_nm, worksheet.unit, formatted,
                              sizeof(formatted));
                static_cast<void>(length_box.assign(formatted));
            }
            const std::int32_t y = 63 + static_cast<std::int32_t>(selected_element_ % 7U * 31U);
            width_box.set_bounds(slot ? calc::ui::Rect{94, y, 58U, 14U}
                                      : calc::ui::Rect{100, y, 120U, 14U});
            length_box.set_bounds({226, y, 88U, 14U});
            length_box.set_visible(slot);
            length_box.set_enabled(slot);
            width_box.set_focused(editing && actual_dimension == 0U);
            length_box.set_focused(editing && actual_dimension == 1U);
            width_box.set_border_color(!action_focus && actual_dimension == 0U ? cyan : border);
            length_box.set_border_color(!action_focus && actual_dimension == 1U ? cyan : border);
            const MeasurementState state = measurement_state(*feature, kind);
            const CalcColor actual_color = state == MeasurementState::fail ? red : text;
            width_box.set_foreground(actual_color);
            length_box.set_foreground(actual_color);
            replace_on_type = true;
        };

        auto commit_actual_dimension = [&]() {
            Feature* feature{};
            ElementKind kind{};
            if (!element_by_flat_index(worksheet, selected_element_, feature, kind) ||
                feature == nullptr) return false;
            const ParsedLength parsed = parse_length(selected_actual_box().text(), worksheet.unit,
                                                     false, true);
            if (!parsed) {
                status_ = actual_dimension == 0U ? "ENTER A VALID WIDTH OR DIAMETER"
                                                  : "ENTER A VALID LENGTH";
                return false;
            }
            Measurement& measurement = feature->measurements[measurement_index(kind)];
            if (actual_dimension == 0U) {
                measurement.actual_a_nm = parsed.nanometers;
                measurement.flags = static_cast<std::uint8_t>(measurement.flags |
                                                               measurement_has_a);
            } else {
                measurement.actual_b_nm = parsed.nanometers;
                measurement.flags = static_cast<std::uint8_t>(measurement.flags |
                                                               measurement_has_b);
            }
            save();
            ++measurement_revision;
            status_ = actual_dimension == 0U && feature->shape == ShapeKind::slot
                          ? "WIDTH SAVED - ENTER LENGTH" : "ACTUAL SAVED";
            return true;
        };

        auto execute_action = [&](const std::size_t selected_action) {
            Feature* feature{};
            ElementKind kind{};
            if (!element_by_flat_index(worksheet, selected_element_, feature, kind) ||
                feature == nullptr) return false;
            if (selected_action == 0U) {
                feature->measurements[measurement_index(kind)] = {};
                ++measurement_revision;
                save();
                status_ = "ACTUAL CLEARED";
                refresh_actual_boxes();
            } else if (selected_action == 1U) {
                static_cast<void>(detail_screen(worksheet, *feature, kind));
            } else if (selected_action == 2U) {
                static_cast<void>(export_sheet(worksheet));
            } else {
                return true;
            }
            return false;
        };

        refresh_actual_boxes();
        CalcResult result = draw_measurements(worksheet, action, &width_box, &length_box,
                                              action_focus);
        if (result != CALC_OK) return result;
        width_box.acknowledge_paint();
        length_box.acknowledge_paint();
        for (;;) {
            CalcInputEvent event{};
            result = poll(event);
            if (result == CALC_ERROR_WOULD_BLOCK) continue;
            if (result != CALC_OK) return result;
            const std::size_t total = total_elements(worksheet);
            const auto old_selection = selected_element_;
            const auto old_action = action;
            const auto old_action_focus = action_focus;
            const auto old_scene = scene_generation_;
            const auto old_status = status_;
            const auto old_measurement = measurement_revision;
            const auto old_width = width_box.revision();
            const auto old_length = length_box.revision();
            calc::ui::TextBox<31U>& actual_box = selected_actual_box();

            if (editing) {
                if (event.type == CALC_INPUT_EVENT_KEY_DOWN && editing_key(event.key))
                    replace_on_type = false;
                if (event.type == CALC_INPUT_EVENT_TEXT && replace_on_type) {
                    actual_box.clear();
                    replace_on_type = false;
                }
                if (event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                    event.key == CALC_KEY_BACKSPACE) {
                    replace_on_type = false;
                    static_cast<void>(actual_box.handle(event));
                } else if (event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                           event.key == CALC_KEY_BACK) {
                    replace_on_type = false;
                    editing = false;
                    refresh_actual_boxes();
                } else {
                    const calc::ui::Action edit_action = actual_box.handle(event);
                    if (edit_action == calc::ui::Action::changed) replace_on_type = false;
                    if (edit_action == calc::ui::Action::activated &&
                        commit_actual_dimension()) {
                        Feature* feature{};
                        ElementKind kind{};
                        const bool slot = element_by_flat_index(
                            worksheet, selected_element_, feature, kind) && feature != nullptr &&
                            feature->shape == ShapeKind::slot;
                        editing = false;
                        if (slot && actual_dimension == 0U) {
                            actual_dimension = 1U;
                        } else {
                            actual_dimension = 0U;
                            selected_element_ = (selected_element_ + 1U) % total;
                        }
                        refresh_actual_boxes();
                    }
                }
            } else if (event.type == CALC_INPUT_EVENT_TEXT && !action_focus) {
                editing = true;
                actual_box.set_focused(true);
                actual_box.clear();
                replace_on_type = false;
                static_cast<void>(actual_box.handle(event));
            } else if (event.type == CALC_INPUT_EVENT_KEY_DOWN) {
                if (event.key == CALC_KEY_FUNCTION_10) return CALC_OK;
                if (event.key == CALC_KEY_MENU) {
                    if (execute_action(0U)) return CALC_OK;
                } else if (event.key == CALC_KEY_FUNCTION_2) {
                    if (execute_action(1U)) return CALC_OK;
                } else if (event.key == CALC_KEY_FUNCTION_3) {
                    if (execute_action(2U)) return CALC_OK;
                } else if (event.key == CALC_KEY_FUNCTION_4) {
                    return CALC_OK;
                } else if (event.key == CALC_KEY_TAB) {
                    action_focus = !action_focus;
                    refresh_actual_boxes();
                } else if (event.key == CALC_KEY_BACK) {
                    if (action_focus) {
                        action_focus = false;
                        refresh_actual_boxes();
                    } else return CALC_OK;
                } else if (action_focus) {
                    if (event.key == CALC_KEY_LEFT || event.key == CALC_KEY_UP)
                        action = action == 0U ? 3U : action - 1U;
                    else if (event.key == CALC_KEY_RIGHT || event.key == CALC_KEY_DOWN)
                        action = (action + 1U) % 4U;
                    else if (event.key == CALC_KEY_CONFIRM && execute_action(action))
                        return CALC_OK;
                } else if (event.key == CALC_KEY_UP) {
                    selected_element_ = selected_element_ == 0U ? total - 1U
                                                                 : selected_element_ - 1U;
                    actual_dimension = 0U;
                    refresh_actual_boxes();
                } else if (event.key == CALC_KEY_DOWN) {
                    selected_element_ = (selected_element_ + 1U) % total;
                    actual_dimension = 0U;
                    refresh_actual_boxes();
                } else if (event.key == CALC_KEY_LEFT || event.key == CALC_KEY_RIGHT) {
                    Feature* feature{};
                    ElementKind kind{};
                    if (element_by_flat_index(worksheet, selected_element_, feature, kind) &&
                        feature != nullptr && feature->shape == ShapeKind::slot) {
                        actual_dimension = actual_dimension == 0U ? 1U : 0U;
                        refresh_actual_boxes();
                    }
                } else if (event.key == CALC_KEY_CONFIRM) {
                    editing = true;
                    replace_on_type = true;
                    selected_actual_box().set_focused(true);
                }
            }
            width_box.set_focused(editing && actual_dimension == 0U);
            length_box.set_focused(editing && actual_dimension == 1U);
            const auto draw = [&] { return draw_measurements(worksheet, action, &width_box,
                                                            &length_box, action_focus); };
            if (old_scene != scene_generation_) result = draw();
            else if (old_selection != selected_element_ || old_measurement != measurement_revision) {
                if (old_selection/7U != selected_element_/7U)
                    result = repaint({5,49,310,217},draw);
                else {
                    result = repaint({5,49+static_cast<int>(old_selection%7U*31U),310,29},draw);
                    if (result == CALC_OK && old_selection != selected_element_)
                        result = repaint({5,49+static_cast<int>(selected_element_%7U*31U),310,29},draw);
                }
                if (result == CALC_OK) result = repaint({0,309,320,7},draw);
            } else {
                // These fields have app-owned focus; consume the same control damage
                // rectangles used by Form without forcing a focusable editor open.
                const auto paint_editor = [&](auto& box, std::uint32_t previous) -> CalcResult {
                    if (!box.visible() || box.revision() == previous) return CALC_OK;
                    const auto paint = [&] { return box.draw(canvas_); };
                    if (box.full_damage() || box.damage().empty()) return repaint(box.bounds(),paint);
                    for (const auto area : box.damage()) {
                        const auto r = repaint(area,paint);
                        if (r != CALC_OK) return r;
                    }
                    return CALC_OK;
                };
                result = paint_editor(width_box,old_width);
                if (result == CALC_OK) result = paint_editor(length_box,old_length);
            }
            if (result == CALC_OK && (old_action != action || old_action_focus != action_focus)) {
                result = repaint({4+static_cast<int>(old_action*78U),276,74,28},draw);
                if (result == CALC_OK) result = repaint({4+static_cast<int>(action*78U),276,74,28},draw);
            }
            if (result == CALC_OK && old_status != status_) result = repaint({0,267,320,7},draw);
            if (result != CALC_OK) return result;
            width_box.acknowledge_paint(); length_box.acknowledge_paint();
            result = canvas_.present();
            if (result != CALC_OK) return result;
        }
    }

    CalcResult detail_screen(const Worksheet& worksheet, Feature& feature,
                             const ElementKind kind) {
        const GeneratedElement element = generate_element(feature, kind);
        const Measurement& measurement = feature.measurements[measurement_index(kind)];
        const MeasurementState state = measurement_state(feature, kind);
        CalcResult result = title(feature.name_text(), element_text(kind));
        if (result != CALC_OK) return result;
        char part_size[48]{};
        char size_tol[48]{};
        char position[32]{};
        char nominal[48]{};
        char acceptance[48]{};
        char actual[48]{"--"};
        format_size(feature.size_a_nm, feature.size_b_nm, feature.shape, worksheet.unit,
                    part_size, sizeof(part_size));
        format_size(feature.size_tolerance_a_nm, feature.size_tolerance_b_nm, feature.shape,
                    worksheet.unit, size_tol, sizeof(size_tol));
        format_length(feature.position_tolerance_nm, worksheet.unit, position, sizeof(position));
        format_size(element.nominal_a_nm, element.nominal_b_nm, feature.shape, worksheet.unit,
                    nominal, sizeof(nominal));
        format_size(element.tolerance_a_nm, element.tolerance_b_nm, feature.shape, worksheet.unit,
                    acceptance, sizeof(acceptance));
        if ((measurement.flags & measurement_has_a) != 0U)
            format_size(measurement.actual_a_nm, measurement.actual_b_nm, feature.shape,
                        worksheet.unit, actual, sizeof(actual));
        const std::array<std::string_view, 6U> labels{
            "PART", "SIZE ±", "⌖ POSITION", "NOMINAL", "ACTUAL ±", "ACTUAL"};
        const std::array<std::string_view, 6U> values{
            part_size, size_tol, position, nominal, acceptance, actual};
        for (std::size_t index = 0U; index < labels.size(); ++index) {
            const std::int32_t y = 43 + static_cast<std::int32_t>(index * 34U);
            result = canvas_.text(12, y, labels[index], index == 2U ? cyan : muted);
            if (result == CALC_OK) result = canvas_.text(112, y, values[index], text);
            if (result != CALC_OK) return result;
        }
        result = canvas_.rectangle(12, 250, 296U, 35U,
                                   state == MeasurementState::pass ? green :
                                   (state == MeasurementState::fail ? red : panel_alt));
        if (result == CALC_OK)
            result = canvas_.text(28, 263, state_text(state),
                                  state == MeasurementState::empty ? text : background, 2U);
        if (result == CALC_OK)
            result = canvas_.text(9, 309, "CONFIRM/ESC RETURN - VERIFY APPROVED DESIGN", muted);
        if (result != CALC_OK) return result;
        result = canvas_.present();
        while (result == CALC_OK) {
            CalcInputEvent event{};
            result = poll(event);
            if (result == CALC_ERROR_WOULD_BLOCK) { result = CALC_OK; continue; }
            if (result != CALC_OK) return result;
            if (event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                (event.key == CALC_KEY_BACK || event.key == CALC_KEY_CONFIRM)) return CALC_OK;
        }
        return result;
    }

    bool confirm(const std::string_view heading, const std::string_view detail) const {
        if (title(heading) != CALC_OK) return false;
        if (canvas_.rectangle(14, 72, 292U, 92U, panel_alt) != CALC_OK ||
            canvas_.text(24, 95, clipped(detail, 22U), text, 2U) != CALC_OK ||
            canvas_.text(24, 140, "CONFIRM YES    ESC NO", muted) != CALC_OK ||
            canvas_.present() != CALC_OK) return false;
        for (;;) {
            CalcInputEvent event{};
            const CalcResult result = poll(event);
            if (result == CALC_ERROR_WOULD_BLOCK) continue;
            if (result != CALC_OK) return false;
            if (event.type != CALC_INPUT_EVENT_KEY_DOWN) continue;
            if (event.key == CALC_KEY_CONFIRM) return true;
            if (event.key == CALC_KEY_BACK) return false;
        }
    }

    bool make_export_names(const Worksheet& worksheet, char* filename,
                           const std::size_t filename_capacity, char* local_path,
                           const std::size_t local_capacity) const {
        std::size_t filename_size{};
        for (const char character : worksheet.name_text()) {
            char value = character;
            if (value >= 'A' && value <= 'Z') value = static_cast<char>(value + ('a' - 'A'));
            const bool allowed = (value >= 'a' && value <= 'z') ||
                                 (value >= '0' && value <= '9') || value == '-' || value == '_';
            if (!allowed) value = '-';
            if (filename_size != 0U && value == '-' && filename[filename_size - 1U] == '-') continue;
            if (!append_char(filename, filename_capacity, filename_size, value)) return false;
        }
        if (filename_size == 0U && !append_text(filename, filename_capacity, filename_size, "gage"))
            return false;
        if (!append_text(filename, filename_capacity, filename_size, ".csv")) return false;
        std::size_t path_size{};
        return append_text(local_path, local_capacity, path_size, "exports/") &&
               append_text(local_path, local_capacity, path_size,
                           {filename, filename_size});
    }

    bool export_sheet(const Worksheet& worksheet) {
        if (worksheet.feature_count == 0U) { status_ = "ADD A FEATURE BEFORE EXPORT"; return false; }
        std::size_t csv_size{};
        if (!encode_csv(worksheet, csv_bytes, csv_size)) {
            status_ = "CSV TOO LARGE";
            return false;
        }
        const CalcResult directory_result = api_->files->make_directory(
            api_->files->context, "exports", 7U);
        if (directory_result != CALC_OK && directory_result != CALC_ERROR_ALREADY_EXISTS) {
            status_ = "COULD NOT CREATE EXPORTS FOLDER";
            return false;
        }
        char filename[64]{};
        char local_path[96]{};
        if (!make_export_names(worksheet, filename, sizeof(filename),
                               local_path, sizeof(local_path))) {
            status_ = "EXPORT NAME TOO LONG";
            return false;
        }
        const CalcResult write_result = files_.replace(
            local_path,
            std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(csv_bytes.data()),
                                          csv_size));
        if (write_result != CALC_OK) { status_ = "LOCAL CSV SAVE FAILED"; return false; }
        status_ = exporter_.valid() ? "LOCAL CSV SAVED - CHOOSE NETWORK FOLDER"
                                    : "LOCAL CSV SAVED - NETWORK UNAVAILABLE";
        if (!exporter_.valid()) return true;

        CalcNetworkExportHandle handle{};
        CalcResult result = exporter_.request(local_path, filename, handle);
        if (result == CALC_ERROR_EXIT_REQUESTED) { status_ = "LOCAL CSV SAVED - NETWORK CANCELLED"; return true; }
        if (result != CALC_OK) { status_ = "LOCAL CSV SAVED - NETWORK FAILED"; return true; }
        CalcNetworkExportStatus progress{};
        bool cancel_requested{};
        auto phase_style = note_style;
        phase_style.foreground = cyan;
        phase_style.text_scale = 2U;
        auto progress_style = form_style;
        progress_style.accent = green;
        calc::ui::Label phase(1U,{24,75,272,14},"CONNECTING",phase_style);
        calc::ui::ProgressBar bar(2U,{24,125,272,18},progress_style);
        calc::ui::Form<2U> form;
        form.add(phase); form.add(bar);
        bool first = true;
        for (;;) {
            result = exporter_.status(handle, progress);
            if (result != CALC_OK) break;
            if (progress.state == CALC_NETWORK_EXPORT_COMPLETED ||
                progress.state == CALC_NETWORK_EXPORT_FAILED ||
                progress.state == CALC_NETWORK_EXPORT_CANCELLED) break;
            const std::string_view caption = progress.state == CALC_NETWORK_EXPORT_TRANSFERRING
                ? "TRANSFERRING" : progress.state == CALC_NETWORK_EXPORT_PUBLISHING
                ? "PUBLISHING" : "CONNECTING";
            if (phase.text() != caption) phase.set_text(caption);
            // Generated CSVs are bounded well below UINT32_MAX.
            bar.set_progress(static_cast<std::uint32_t>(progress.bytes_transferred),
                             static_cast<std::uint32_t>(progress.bytes_total));
            auto drawing = first ? title("NETWORK EXPORT") : static_cast<CalcResult>(CALC_OK);
            if (drawing == CALC_OK && first) drawing = canvas_.text(24,175,"LOCAL CSV IS ALWAYS KEPT",text);
            if (drawing == CALC_OK && first) drawing = canvas_.text(24,260,"ESC CANCELS",muted);
            if (drawing == CALC_OK) drawing = first ? form.draw(canvas_) : form.draw_updates(canvas_,background);
            if (drawing == CALC_OK) drawing = canvas_.present();
            if (drawing != CALC_OK) cancel_requested = true;
            first = false;
            CalcInputEvent event{};
            const CalcResult poll_result = poll(event);
            if (poll_result != CALC_OK && poll_result != CALC_ERROR_WOULD_BLOCK)
                cancel_requested = true;
            if (poll_result == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                event.key == CALC_KEY_BACK) cancel_requested = true;
            if (cancel_requested) static_cast<void>(exporter_.cancel(handle));
        }
        const CalcResult job_result = result == CALC_OK ? progress.result : result;
        static_cast<void>(exporter_.release(handle));
        if (job_result == CALC_OK) status_ = "CSV EXPORTED - LOCAL COPY KEPT";
        else if (progress.state == CALC_NETWORK_EXPORT_CANCELLED)
            status_ = "LOCAL CSV SAVED - NETWORK CANCELLED";
        else status_ = "LOCAL CSV SAVED - NETWORK FAILED";
        return true;
    }

    void make_preview() {
        document_ = {};
        Worksheet* worksheet = add_worksheet(document_, "GAGE 4187", LengthUnit::millimeter);
        if (worksheet == nullptr) return;
        Feature slot{};
        set_name(slot, "LOCATOR SLOT");
        slot.part_type = PartType::inside;
        slot.shape = ShapeKind::slot;
        slot.pin_plan = PinPlan::both;
        slot.size_a_nm = 8'100'000;
        slot.size_b_nm = 10'100'000;
        slot.size_tolerance_a_nm = 50'000;
        slot.size_tolerance_b_nm = 100'000;
        slot.position_tolerance_nm = 200'000;
        slot.acceptance_tolerance_a_nm = 10'000;
        slot.acceptance_tolerance_b_nm = 10'000;
        const GeneratedElement stab = generate_element(slot, ElementKind::stab);
        slot.measurements[0] = {stab.nominal_a_nm + 4'000, stab.nominal_b_nm - 5'000,
                                static_cast<std::uint8_t>(measurement_has_a | measurement_has_b)};
        const GeneratedElement go = generate_element(slot, ElementKind::go);
        slot.measurements[1] = {go.nominal_a_nm + 18'000, go.nominal_b_nm,
                                static_cast<std::uint8_t>(measurement_has_a | measurement_has_b)};
        add_feature(*worksheet, slot);

        Feature hole{};
        set_name(hole, "DATUM HOLE B");
        hole.part_type = PartType::inside;
        hole.shape = ShapeKind::round;
        hole.pin_plan = PinPlan::stab;
        hole.size_a_nm = 12'000'000;
        hole.size_tolerance_a_nm = 20'000;
        hole.position_tolerance_nm = 100'000;
        hole.acceptance_tolerance_a_nm = 5'000;
        add_feature(*worksheet, hole);
    }

    const CalcApi* api_{};
    const CalcLaunchInfo* launch_{};
    mutable calc::sdk::Canvas canvas_;
    mutable std::uint32_t scene_generation_{};
    calc::sdk::Files files_;
    calc::sdk::NetworkExport exporter_;
    Document document_{};
    std::size_t selected_worksheet_{};
    std::size_t selected_feature_{};
    std::size_t selected_element_{};
    std::string_view status_{"READY"};
};

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                  const CalcLaunchInfo* launch) {
    if (initialized_data_anchor != 0x47575331U) return CALC_ERROR_IO;
    GageWorksheetApp app(api, launch);
    return app.run();
}
