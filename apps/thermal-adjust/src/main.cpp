#include "thermal_model.hpp"

#include <calc/api.h>
#include <calc/cpp.hpp>
#include <calc/ui.hpp>
#include <calc/versioned_settings.hpp>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace {

using picoos::thermal::LengthUnit;
using picoos::thermal::ParseError;
using picoos::thermal::TemperatureUnit;

constexpr CalcColor background = CALC_COLOR_RGB(7, 13, 24);
constexpr CalcColor surface = CALC_COLOR_RGB(18, 31, 51);
constexpr CalcColor surface_alt = CALC_COLOR_RGB(25, 43, 68);
constexpr CalcColor border = CALC_COLOR_RGB(69, 94, 124);
constexpr CalcColor blue = CALC_COLOR_RGB(56, 189, 248);
constexpr CalcColor pale_blue = CALC_COLOR_RGB(186, 230, 253);
constexpr CalcColor orange = CALC_COLOR_RGB(249, 115, 22);
constexpr CalcColor green = CALC_COLOR_RGB(34, 197, 94);
constexpr CalcColor foreground = CALC_COLOR_RGB(248, 250, 252);
constexpr CalcColor secondary = CALC_COLOR_RGB(148, 163, 184);
constexpr CalcColor result_surface = CALC_COLOR_RGB(9, 45, 38);
constexpr std::uint16_t settings_schema = 1U;
constexpr std::size_t settings_payload_size = 44U;
volatile std::uint32_t launch_marker = 0x54484144U;

constexpr calc::ui::Style form_style{
    foreground, surface_alt, border, blue, secondary, surface, orange, 1U, 4U};

constexpr calc::ui::Style label_style(CalcColor color, CalcColor fill = background,
                                      std::uint32_t scale = 1U) {
    auto style = form_style;
    style.foreground = color;
    style.background = fill;
    style.padding = 0U;
    style.text_scale = scale;
    return style;
}

// Labels retain string_views. Compare before replacing their backing bytes so
// unchanged formatted values do not invalidate a control on a focus change.
template <std::size_t N>
void assign_label(calc::ui::Label& label, std::array<char, N>& storage,
                  const std::string_view value) {
    if (label.text() == value || value.size() >= N) return;
    std::copy(value.begin(), value.end(), storage.begin());
    storage[value.size()] = '\0';
    label.set_text({storage.data(), value.size()});
}

bool editing_key(const std::uint32_t key) {
    return key == CALC_KEY_BACKSPACE || key == CALC_KEY_DELETE ||
           key == CALC_KEY_LEFT || key == CALC_KEY_RIGHT ||
           key == CALC_KEY_HOME || key == CALC_KEY_END;
}

enum class Screen : std::uint8_t { worksheet, materials, setup };

enum ControlId : std::uint16_t {
    material_id = 1U,
    nominal_id = 2U,
    uut_temperature_id = 3U,
    instrument_temperature_id = 4U,
    measured_id = 5U,
    setup_id = 6U,
};

struct State {
    std::uint8_t material{1U};
    LengthUnit length_unit{LengthUnit::inch};
    TemperatureUnit temperature_unit{TemperatureUnit::fahrenheit};
    bool nominal_set{};
    double nominal_mm{};
    double uut_temperature_c{20.0};
    double instrument_temperature_c{20.0};
    double custom_cte{11.5};
    double instrument_cte{11.5};
    bool measured_set{};
    double measured_mm{};
};

void write_u64(std::span<std::uint8_t> bytes, const std::size_t offset,
               const std::uint64_t value) {
    for (std::size_t index = 0U; index < 8U; ++index)
        bytes[offset + index] = static_cast<std::uint8_t>(value >> (index * 8U));
}

std::uint64_t read_u64(std::span<const std::uint8_t> bytes, const std::size_t offset) {
    std::uint64_t value{};
    for (std::size_t index = 0U; index < 8U; ++index)
        value |= static_cast<std::uint64_t>(bytes[offset + index]) << (index * 8U);
    return value;
}

void write_double(std::span<std::uint8_t> bytes, const std::size_t offset,
                  const double value) {
    write_u64(bytes, offset, std::bit_cast<std::uint64_t>(value));
}

double read_double(std::span<const std::uint8_t> bytes, const std::size_t offset) {
    return std::bit_cast<double>(read_u64(bytes, offset));
}

bool bounded(const double value, const double minimum, const double maximum) {
    return value == value && value >= minimum && value <= maximum;
}

std::array<std::uint8_t, settings_payload_size> encode(const State& state) {
    std::array<std::uint8_t, settings_payload_size> bytes{};
    bytes[0] = state.material;
    bytes[1] = static_cast<std::uint8_t>(state.length_unit);
    bytes[2] = static_cast<std::uint8_t>(state.temperature_unit);
    bytes[3] = state.nominal_set ? 1U : 0U;
    write_double(bytes, 4U, state.nominal_mm);
    write_double(bytes, 12U, state.uut_temperature_c);
    write_double(bytes, 20U, state.instrument_temperature_c);
    write_double(bytes, 28U, state.custom_cte);
    write_double(bytes, 36U, state.instrument_cte);
    return bytes;
}

bool decode(const std::span<const std::uint8_t> bytes, State& state) {
    if (bytes.size() != settings_payload_size ||
        bytes[0] >= picoos::thermal::materials.size() || bytes[1] > 1U || bytes[2] > 1U ||
        bytes[3] > 1U)
        return false;
    State candidate;
    candidate.material = bytes[0];
    candidate.length_unit = static_cast<LengthUnit>(bytes[1]);
    candidate.temperature_unit = static_cast<TemperatureUnit>(bytes[2]);
    candidate.nominal_set = bytes[3] != 0U;
    candidate.nominal_mm = read_double(bytes, 4U);
    candidate.uut_temperature_c = read_double(bytes, 12U);
    candidate.instrument_temperature_c = read_double(bytes, 20U);
    candidate.custom_cte = read_double(bytes, 28U);
    candidate.instrument_cte = read_double(bytes, 36U);
    if ((!candidate.nominal_set && candidate.nominal_mm != 0.0) ||
        (candidate.nominal_set && !bounded(candidate.nominal_mm, 0.000001, 1.0e9)) ||
        !bounded(candidate.uut_temperature_c, -273.15, 1000.0) ||
        !bounded(candidate.instrument_temperature_c, -273.15, 1000.0) ||
        !bounded(candidate.custom_cte, 0.0, 1000.0) ||
        !bounded(candidate.instrument_cte, 0.0, 1000.0))
        return false;
    state = candidate;
    return true;
}

double uut_cte(const State& state) {
    return state.material == 0U ? state.custom_cte
                                : picoos::thermal::materials[state.material].cte_um_per_m_c;
}

bool append(char* const buffer, const std::size_t capacity, const std::string_view text) {
    std::size_t length{};
    while (length < capacity && buffer[length] != '\0') ++length;
    if (length == capacity || text.size() >= capacity - length) return false;
    for (const char value : text) buffer[length++] = value;
    buffer[length] = '\0';
    return true;
}

void format_length(const double millimeters, const LengthUnit unit, char* const buffer,
                   const std::size_t capacity, const bool signed_value = false) {
    const std::uint32_t decimals = unit == LengthUnit::inch ? 6U : 4U;
    const double value = picoos::thermal::display_length(millimeters, unit);
    if (!picoos::thermal::format_fixed(value, decimals, buffer, capacity, signed_value)) {
        if (capacity > 0U) buffer[0] = '\0';
        return;
    }
    static_cast<void>(append(buffer, capacity, unit == LengthUnit::inch ? " in" : " mm"));
}

void format_temperature(const double celsius, const TemperatureUnit unit,
                        char* const buffer, const std::size_t capacity) {
    const double value = picoos::thermal::display_temperature(celsius, unit);
    if (!picoos::thermal::format_fixed(value, 2U, buffer, capacity)) {
        if (capacity > 0U) buffer[0] = '\0';
        return;
    }
    static_cast<void>(append(buffer, capacity,
                             unit == TemperatureUnit::fahrenheit ? " °F" : " °C"));
}

void format_cte(const double value, char* const buffer, const std::size_t capacity,
                const bool include_unit = true) {
    if (!picoos::thermal::format_fixed(value, 2U, buffer, capacity)) {
        if (capacity > 0U) buffer[0] = '\0';
        return;
    }
    if (include_unit) static_cast<void>(append(buffer, capacity, " µm/m/°C"));
}

const char* parse_error_text(const ParseError error) {
    switch (error) {
        case ParseError::none: return "OK";
        case ParseError::empty: return "ENTER A VALUE";
        case ParseError::invalid: return "INVALID NUMBER";
        case ParseError::unit: return "CHECK UNIT SUFFIX";
        case ParseError::range: return "VALUE OUT OF RANGE";
    }
    return "INVALID VALUE";
}

bool valid_api(const CalcApi* api) {
    return calc::sdk::compatible(api, CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                          CALC_CAPABILITY_INPUT | CALC_CAPABILITY_FILES,
                                 16U) &&
           api->core != nullptr && api->input != nullptr && api->files != nullptr &&
           api->input->struct_size >= sizeof(CalcInputApi) &&
           api->input->poll_event != nullptr;
}

CalcResult draw_header(const calc::sdk::Canvas& canvas, const std::string_view title,
                       const std::string_view subtitle) {
    CalcResult result = canvas.rectangle(0, 0, 320U, 38U, CALC_COLOR_RGB(12, 53, 89));
    if (result == CALC_OK) result = canvas.rectangle(0, 36, 320U, 2U, blue);
    if (result == CALC_OK) result = canvas.text(10, 6, title, foreground, 2U);
    if (result == CALC_OK) result = canvas.text(10, 27, subtitle, pale_blue);
    return result;
}

CalcResult poll(const CalcApi* api, CalcInputEvent& event) {
    const CalcResult result = api->input->poll_event(api->input->context, &event);
    if (result == CALC_ERROR_WOULD_BLOCK)
        api->core->sleep_milliseconds(api->core->context, 10U);
    return result;
}

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                 const CalcLaunchInfo* launch) {
    if (!valid_api(api) || launch == nullptr) return CALC_ERROR_INCOMPATIBLE_ABI;
    if (launch_marker < 0x54484144U) return CALC_ERROR_IO;
    launch_marker = launch_marker + 1U;

    calc::sdk::VersionedSettings<64U> settings(api->files, "settings.bin");
    State state;
    std::string_view status = "READY";
    const auto loaded = settings.load();
    if (loaded.state == calc::sdk::SettingsLoadState::loaded &&
        loaded.schema == settings_schema && decode(loaded.payload, state)) {
        status = "SETTINGS LOADED";
    } else {
        const auto payload = encode(state);
        const CalcResult save_result = settings.save(settings_schema, payload);
        if (save_result != CALC_OK) return save_result;
        status = loaded.state == calc::sdk::SettingsLoadState::missing
                     ? "READY" : "SETTINGS RESET";
    }

    if ((launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U) {
        state.material = 1U;
        state.length_unit = LengthUnit::inch;
        state.temperature_unit = TemperatureUnit::fahrenheit;
        state.nominal_set = true;
        state.nominal_mm = 4.0 * 25.4;
        state.uut_temperature_c = (72.0 - 32.0) * (5.0 / 9.0);
        state.instrument_temperature_c = (68.5 - 32.0) * (5.0 / 9.0);
        state.measured_set = true;
        state.measured_mm = 4.00043 * 25.4;
    }

    const calc::sdk::Canvas canvas(api->display);
    calc::ui::Button material(material_id, {104, 43, 208U, 22U},
                              picoos::thermal::materials[state.material].name, form_style);
    calc::ui::TextBox<28U> nominal(nominal_id, {104, 73, 208U, 26U}, "REQUIRED", form_style);
    calc::ui::TextBox<28U> uut_temperature(uut_temperature_id, {104, 103, 208U, 26U},
                                          "REQUIRED", form_style);
    calc::ui::TextBox<28U> instrument_temperature(
        instrument_temperature_id, {104, 133, 208U, 26U}, "REQUIRED", form_style);
    calc::ui::TextBox<28U> measured(measured_id, {104, 163, 208U, 26U}, "REQUIRED", form_style);
    calc::ui::Button setup(setup_id, {216, 274, 96U, 26U}, "F6 SETUP", form_style);
    auto result_style = label_style(foreground, result_surface);
    result_style.border = result_surface;
    calc::ui::Panel result_panel(40U, {8, 196, 304U, 70U}, result_style);
    auto stripe_style = result_style;
    stripe_style.background = stripe_style.border = green;
    calc::ui::Panel result_stripe(41U, {8, 196, 4U, 70U}, stripe_style);
    calc::ui::Label cte_label(42U, {104, 66, 208U, 7U}, "", label_style(pale_blue));
    calc::ui::Label result_title(43U, {18, 203, 284U, 7U}, "RESULT", label_style(secondary, result_surface));
    calc::ui::Label result_value(44U, {18, 216, 284U, 18U}, "", label_style(foreground, result_surface, 2U));
    calc::ui::Label correction_caption(45U, {18, 238, 84U, 7U}, "", label_style(secondary, result_surface));
    calc::ui::Label correction_value(46U, {102, 238, 200U, 7U}, "", label_style(pale_blue, result_surface));
    calc::ui::Label deviation_caption(48U, {18, 253, 84U, 7U}, "", label_style(secondary, result_surface));
    calc::ui::Label deviation_value(49U, {102, 253, 200U, 7U}, "", label_style(pale_blue, result_surface));
    calc::ui::Label status_line(47U, {8, 307, 304U, 7U}, "", label_style(orange));
    for (auto* label : {&cte_label, &result_title, &result_value, &correction_caption,
                        &correction_value, &deviation_caption, &deviation_value,
                        &status_line}) label->set_opaque(true);
    std::array<char, 48U> cte_storage{}, result_storage{}, correction_storage{}, deviation_storage{};
    calc::ui::Form<16U> worksheet;
    worksheet.add(result_panel);
    worksheet.add(result_stripe);
    worksheet.add(material);
    worksheet.add(nominal);
    worksheet.add(uut_temperature);
    worksheet.add(instrument_temperature);
    worksheet.add(measured);
    worksheet.add(setup);
    worksheet.add(cte_label);
    worksheet.add(result_title);
    worksheet.add(result_value);
    worksheet.add(correction_caption);
    worksheet.add(correction_value);
    worksheet.add(deviation_caption);
    worksheet.add(deviation_value);
    worksheet.add(status_line);
    static_cast<void>(worksheet.focus(nominal_id));

    std::array<bool, 7U> pristine{};
    std::array<bool, 7U> dirty{};
    pristine.fill(true);
    char nominal_text[32]{};
    char uut_text[32]{};
    char instrument_text[32]{};
    char measured_text[32]{};
    char cte_text[32]{};

    auto assign_worksheet = [&]() {
        if (material.text() != picoos::thermal::materials[state.material].name)
            material.set_text(picoos::thermal::materials[state.material].name);
        if (state.nominal_set) {
            format_length(state.nominal_mm, state.length_unit, nominal_text, sizeof(nominal_text));
            static_cast<void>(nominal.assign(nominal_text));
        } else {
            nominal.clear();
        }
        format_temperature(state.uut_temperature_c, state.temperature_unit,
                           uut_text, sizeof(uut_text));
        static_cast<void>(uut_temperature.assign(uut_text));
        format_temperature(state.instrument_temperature_c, state.temperature_unit,
                           instrument_text, sizeof(instrument_text));
        static_cast<void>(instrument_temperature.assign(instrument_text));
        if (state.measured_set) {
            format_length(state.measured_mm, state.length_unit,
                          measured_text, sizeof(measured_text));
            static_cast<void>(measured.assign(measured_text));
        } else {
            measured.clear();
        }
        format_cte(uut_cte(state), cte_text, sizeof(cte_text));
        assign_label(cte_label, cte_storage, cte_text);
        const auto correction = picoos::thermal::calculate(
            state.nominal_mm, state.measured_mm, uut_cte(state), state.uut_temperature_c,
            state.instrument_cte, state.instrument_temperature_c);
        const std::string_view title = correction.valid ? "ADJUSTED TO 20 °C" : "RESULT";
        if (result_title.text() != title) result_title.set_text(title);
        result_title.set_foreground(correction.valid ? green : secondary);
        result_value.set_style(label_style(correction.valid ? foreground : secondary,
                                           result_surface, correction.valid ? 2U : 1U));
        char adjusted[32]{}, correction_text[40]{}, deviation_text[40]{};
        if (correction.valid) {
            format_length(correction.adjusted_mm, state.length_unit, adjusted, sizeof(adjusted));
            format_length(correction.correction_mm, state.length_unit, correction_text,
                          sizeof(correction_text), true);
            format_length(correction.deviation_mm, state.length_unit, deviation_text,
                          sizeof(deviation_text), true);
        }
        assign_label(result_value, result_storage,
                     correction.valid ? std::string_view(adjusted) : "ENTER NOMINAL + MEASURED");
        assign_label(correction_value, correction_storage, correction_text);
        assign_label(deviation_value, deviation_storage, deviation_text);
        const std::string_view caption = correction.valid ? "CORRECTION" : "";
        if (correction_caption.text() != caption) correction_caption.set_text(caption);
        const std::string_view deviation = correction.valid ? "DEVIATION" : "";
        if (deviation_caption.text() != deviation) deviation_caption.set_text(deviation);
        pristine.fill(true);
    };

    auto save = [&]() -> CalcResult {
        const auto payload = encode(state);
        const CalcResult result = settings.save(settings_schema, payload);
        status = result == CALC_OK ? "SAVED" : "SAVE FAILED";
        return result;
    };

    auto draw_worksheet = [&](const bool full) -> CalcResult {
        if (status_line.text() != status) status_line.set_text(status);
        if (!full) {
            const auto result = worksheet.draw_updates(canvas, background);
            return result == CALC_OK ? canvas.present() : result;
        }
        CalcResult result = canvas.clear(background);
        if (result == CALC_OK)
            result = draw_header(canvas, "THERMAL ADJUST", "REFERENCE 20 °C / 68 °F");
        if (result == CALC_OK) result = canvas.text(8, 52, "F1 MATERIAL", secondary);
        if (result == CALC_OK) result = canvas.text(8, 82, "F2 NOMINAL", secondary);
        if (result == CALC_OK) result = canvas.text(8, 112, "F3 UUT TEMP", secondary);
        if (result == CALC_OK) result = canvas.text(8, 142, "F4 INST TEMP", secondary);
        if (result == CALC_OK) result = canvas.text(8, 172, "F5 MEASURED", secondary);
        if (result == CALC_OK) result = worksheet.draw(canvas);
        if (result == CALC_OK)
            result = canvas.text(8, 278, "TYPE DIRECTLY; ENTER ADVANCES", secondary);
        return result == CALC_OK ? canvas.present() : result;
    };

    std::array<std::string_view, picoos::thermal::materials.size()> material_names{};
    for (std::size_t index = 0U; index < material_names.size(); ++index)
        material_names[index] = picoos::thermal::materials[index].name;
    calc::ui::ListBox material_list(20U, {8, 43, 304U, 164U}, form_style);
    material_list.set_items(material_names);
    calc::ui::TextBox<20U> custom_cte(21U, {104, 215, 208U, 26U}, "11.50", form_style);
    calc::ui::Button use_material(22U, {104, 249, 100U, 28U}, "USE", form_style);
    calc::ui::Button back_material(23U, {212, 249, 100U, 28U}, "BACK", form_style);
    calc::ui::Label selected_cte_label(24U, {104, 215, 208U, 26U}, "", label_style(pale_blue));
    selected_cte_label.set_opaque(true);
    std::array<char, 48U> selected_cte_storage{};
    calc::ui::Form<6U> material_form;
    material_form.add(material_list);
    material_form.add(custom_cte);
    material_form.add(use_material);
    material_form.add(back_material);
    material_form.add(selected_cte_label);
    material_form.add(status_line);
    bool custom_pristine{true};
    char custom_cte_text[24]{};

    auto prepare_materials = [&]() {
        material_list.set_selected(state.material);
        format_cte(state.custom_cte, custom_cte_text, sizeof(custom_cte_text), false);
        static_cast<void>(custom_cte.assign(custom_cte_text));
        custom_pristine = true;
        static_cast<void>(material_form.focus(20U));
        status = "SELECT MATERIAL OR CUSTOM CTE";
    };

    auto draw_materials = [&](const bool full) -> CalcResult {
        const bool custom = material_list.selected_index() == 0U;
        custom_cte.set_visible(custom);
        custom_cte.set_enabled(custom);
        selected_cte_label.set_visible(!custom);
        char selected_cte[32]{};
        format_cte(custom ? state.custom_cte
                          : picoos::thermal::materials[material_list.selected_index()].cte_um_per_m_c,
                   selected_cte, sizeof(selected_cte));
        assign_label(selected_cte_label, selected_cte_storage, selected_cte);
        if (status_line.text() != status) status_line.set_text(status);
        CalcResult result = CALC_OK;
        if (full) {
            result = canvas.clear(background);
            if (result == CALC_OK)
                result = draw_header(canvas, "UUT MATERIAL", "NOMINAL CTE; USE CERTIFIED VALUE");
            if (result == CALC_OK) result = canvas.text(8, 224, "CUSTOM CTE", secondary);
            if (result == CALC_OK) result = canvas.text(8, 286, "ARROWS MOVE  ENTER SELECT", secondary);
        }
        if (result == CALC_OK) result = full ? material_form.draw(canvas)
            : material_form.draw_updates(canvas, background);
        return result == CALC_OK ? canvas.present() : result;
    };

    constexpr std::array<std::string_view, 2U> length_units{"INCH", "MILLIMETER"};
    constexpr std::array<std::string_view, 2U> temperature_units{"FAHRENHEIT", "CELSIUS"};
    calc::ui::ComboBox length_unit(30U, {112, 61, 200U, 26U}, form_style);
    calc::ui::ComboBox temperature_unit(31U, {112, 97, 200U, 26U}, form_style);
    calc::ui::TextBox<20U> instrument_cte(32U, {112, 133, 200U, 26U}, "11.50", form_style);
    calc::ui::Button save_setup(33U, {112, 169, 96U, 28U}, "SAVE", form_style);
    calc::ui::Button cancel_setup(34U, {216, 169, 96U, 28U}, "CANCEL", form_style);
    length_unit.set_items(length_units);
    temperature_unit.set_items(temperature_units);
    calc::ui::Form<6U> setup_form;
    setup_form.add(length_unit);
    setup_form.add(temperature_unit);
    setup_form.add(instrument_cte);
    setup_form.add(save_setup);
    setup_form.add(cancel_setup);
    setup_form.add(status_line);
    bool instrument_cte_pristine{true};
    char instrument_cte_text[24]{};

    auto prepare_setup = [&]() {
        length_unit.set_selected(state.length_unit == LengthUnit::inch ? 0U : 1U);
        temperature_unit.set_selected(state.temperature_unit == TemperatureUnit::fahrenheit ? 0U : 1U);
        format_cte(state.instrument_cte, instrument_cte_text,
                   sizeof(instrument_cte_text), false);
        static_cast<void>(instrument_cte.assign(instrument_cte_text));
        instrument_cte_pristine = true;
        static_cast<void>(setup_form.focus(30U));
        status = "LEFT/RIGHT OR ENTER CHANGES UNITS";
    };

    auto draw_setup = [&](const bool full) -> CalcResult {
        if (status_line.text() != status) status_line.set_text(status);
        if (!full) {
            const auto result = setup_form.draw_updates(canvas, background);
            return result == CALC_OK ? canvas.present() : result;
        }
        CalcResult result = canvas.clear(background);
        if (result == CALC_OK)
            result = draw_header(canvas, "SETUP", "STICKY DISPLAY UNITS + INSTRUMENT");
        if (result == CALC_OK) result = canvas.text(8, 70, "LENGTH UNIT", secondary);
        if (result == CALC_OK) result = canvas.text(8, 106, "TEMP UNIT", secondary);
        if (result == CALC_OK) result = canvas.text(8, 142, "INST CTE", secondary);
        if (result == CALC_OK) result = setup_form.draw(canvas);
        if (result == CALC_OK)
            result = canvas.text(8, 216, "ENTRY SUFFIX OVERRIDES ONE VALUE", blue);
        if (result == CALC_OK)
            result = canvas.text(8, 237, "72.5°F  22.5°C  1.25IN  31.75MM", foreground);
        if (result == CALC_OK) result = canvas.text(8, 258, "CTE UNIT: µm/m/°C", pale_blue);
        if (result == CALC_OK)
            result = canvas.text(8, 286, "ENTER ADVANCES  ESC CANCELS", secondary);
        return result == CALC_OK ? canvas.present() : result;
    };

    assign_worksheet();
    Screen screen = Screen::worksheet;
    CalcResult result = draw_worksheet(true);
    if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
    if (result != CALC_OK) return result;
    if ((launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U) return CALC_OK;

    // Focus changes are commits too. Never refresh the worksheet from State
    // while the field being left still contains an uncommitted draft.
    auto commit_field = [&](const std::uint16_t id, const bool force = false) {
        if (id < nominal_id || id > measured_id || (!force && !dirty[id])) return true;
        picoos::thermal::ParsedValue parsed;
        if (id == nominal_id)
            parsed = picoos::thermal::parse_length(nominal.text(), state.length_unit);
        else if (id == uut_temperature_id)
            parsed = picoos::thermal::parse_temperature(uut_temperature.text(), state.temperature_unit);
        else if (id == instrument_temperature_id)
            parsed = picoos::thermal::parse_temperature(instrument_temperature.text(), state.temperature_unit);
        else
            parsed = picoos::thermal::parse_length(measured.text(), state.length_unit);
        if (parsed.error != ParseError::none) {
            status = parse_error_text(parsed.error);
            static_cast<void>(worksheet.focus(id));
            return false;
        }
        if (id == nominal_id) {
            state.nominal_mm = parsed.value;
            state.nominal_set = true;
        } else if (id == uut_temperature_id) {
            state.uut_temperature_c = parsed.value;
        } else if (id == instrument_temperature_id) {
            state.instrument_temperature_c = parsed.value;
        } else {
            state.measured_mm = parsed.value;
            state.measured_set = true;
        }
        if (id != measured_id) {
            result = save();
            if (result != CALC_OK) return false;
        } else {
            status = "MEASUREMENT UPDATED";
        }
        dirty[id] = false;
        assign_worksheet();
        return true;
    };

    for (;;) {
        CalcInputEvent event{sizeof(CalcInputEvent), CALC_INPUT_EVENT_NONE,
                             CALC_KEY_NONE, 0U, 0U, 0U};
        result = poll(api, event);
        if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
        if (result == CALC_ERROR_WOULD_BLOCK) continue;
        if (result != CALC_OK) return result;

        bool redraw{};
        const auto previous_screen = screen;
        const bool key_down = event.type == CALC_INPUT_EVENT_KEY_DOWN;
        if (screen == Screen::worksheet) {
            if (key_down && event.key == CALC_KEY_BACK) return CALC_OK;
            if (key_down && event.key == CALC_KEY_MENU) {
                if (commit_field(worksheet.focused_id())) {
                    prepare_materials();
                    screen = Screen::materials;
                }
                redraw = true;
            } else if (key_down && event.key >= CALC_KEY_FUNCTION_2 &&
                       event.key <= CALC_KEY_FUNCTION_5) {
                const auto id = static_cast<std::uint16_t>(
                    nominal_id + (event.key - CALC_KEY_FUNCTION_2));
                if (commit_field(worksheet.focused_id())) {
                    static_cast<void>(worksheet.focus(id));
                    status = "TYPE TO REPLACE; ENTER COMMITS";
                }
                redraw = true;
            } else if (key_down && event.key == CALC_KEY_FUNCTION_6) {
                if (commit_field(worksheet.focused_id())) {
                    prepare_setup();
                    screen = Screen::setup;
                }
                redraw = true;
            } else {
                const std::uint16_t focused = worksheet.focused_id();
                if (event.type == CALC_INPUT_EVENT_TEXT && focused < pristine.size() &&
                    focused >= nominal_id && focused <= measured_id && pristine[focused]) {
                    if (focused == nominal_id) nominal.clear();
                    else if (focused == uut_temperature_id) uut_temperature.clear();
                    else if (focused == instrument_temperature_id) instrument_temperature.clear();
                    else if (focused == measured_id) measured.clear();
                    pristine[focused] = false;
                } else if (key_down && editing_key(event.key) &&
                           focused < pristine.size()) {
                    pristine[focused] = false;
                }
                const calc::ui::EventResult handled = worksheet.handle(event);
                if (handled.action == calc::ui::Action::changed &&
                    focused >= nominal_id && focused <= measured_id) dirty[focused] = true;
                redraw = handled.action != calc::ui::Action::ignored;
                if (handled.action == calc::ui::Action::cancelled) return CALC_OK;
                const bool activated = handled.action == calc::ui::Action::activated;
                const bool committed = (worksheet.focused_id() == focused && !activated) ||
                                       commit_field(focused, activated);
                if (committed && handled.action == calc::ui::Action::activated) {
                    if (handled.control_id == material_id) {
                        prepare_materials();
                        screen = Screen::materials;
                    } else if (handled.control_id == setup_id) {
                        prepare_setup();
                        screen = Screen::setup;
                    }
                    redraw = true;
                }
            }
        } else if (screen == Screen::materials) {
            if (event.type == CALC_INPUT_EVENT_TEXT && material_form.focused_id() == 21U &&
                custom_pristine) {
                custom_cte.clear();
                custom_pristine = false;
            } else if (key_down && editing_key(event.key) &&
                       material_form.focused_id() == 21U) {
                custom_pristine = false;
            }
            const calc::ui::EventResult handled = material_form.handle(event);
            redraw = handled.action != calc::ui::Action::ignored;
            if (handled.action == calc::ui::Action::cancelled ||
                (handled.action == calc::ui::Action::activated && handled.control_id == 23U)) {
                screen = Screen::worksheet;
                status = "MATERIAL UNCHANGED";
            } else if (handled.action == calc::ui::Action::activated && handled.control_id == 20U) {
                if (material_list.selected_index() == 0U) {
                    static_cast<void>(material_form.focus(21U));
                    status = "ENTER CUSTOM CTE, THEN USE";
                } else {
                    state.material = static_cast<std::uint8_t>(material_list.selected_index());
                    result = save();
                    if (result != CALC_OK) return result;
                    assign_worksheet();
                    screen = Screen::worksheet;
                }
            } else if (handled.action == calc::ui::Action::activated &&
                       handled.control_id == 21U) {
                const auto parsed = picoos::thermal::parse_cte(custom_cte.text());
                if (parsed.error != ParseError::none) {
                    status = parse_error_text(parsed.error);
                    static_cast<void>(material_form.focus(21U));
                } else {
                    status = "CUSTOM CTE VALID; CHOOSE USE";
                }
            } else if (handled.action == calc::ui::Action::activated &&
                       handled.control_id == 22U) {
                const std::size_t selected = material_list.selected_index();
                bool valid = true;
                if (selected == 0U) {
                    const auto parsed = picoos::thermal::parse_cte(custom_cte.text());
                    if (parsed.error != ParseError::none) {
                        status = parse_error_text(parsed.error);
                        static_cast<void>(material_form.focus(21U));
                        valid = false;
                    } else {
                        state.custom_cte = parsed.value;
                    }
                }
                if (valid) {
                    state.material = static_cast<std::uint8_t>(selected);
                    result = save();
                    if (result != CALC_OK) return result;
                    assign_worksheet();
                    screen = Screen::worksheet;
                }
            }
        } else {
            if (event.type == CALC_INPUT_EVENT_TEXT && setup_form.focused_id() == 32U &&
                instrument_cte_pristine) {
                instrument_cte.clear();
                instrument_cte_pristine = false;
            } else if (key_down && editing_key(event.key) &&
                       setup_form.focused_id() == 32U) {
                instrument_cte_pristine = false;
            }
            const calc::ui::EventResult handled = setup_form.handle(event);
            redraw = handled.action != calc::ui::Action::ignored;
            if (handled.action == calc::ui::Action::cancelled ||
                (handled.action == calc::ui::Action::activated && handled.control_id == 34U)) {
                screen = Screen::worksheet;
                status = "SETUP UNCHANGED";
            } else if (handled.action == calc::ui::Action::activated &&
                       handled.control_id == 32U) {
                const auto parsed = picoos::thermal::parse_cte(instrument_cte.text());
                if (parsed.error != ParseError::none) {
                    status = parse_error_text(parsed.error);
                    static_cast<void>(setup_form.focus(32U));
                } else {
                    status = "INSTRUMENT CTE VALID; CHOOSE SAVE";
                }
            } else if (handled.action == calc::ui::Action::activated &&
                       handled.control_id == 33U) {
                const auto parsed = picoos::thermal::parse_cte(instrument_cte.text());
                if (parsed.error != ParseError::none) {
                    status = parse_error_text(parsed.error);
                    static_cast<void>(setup_form.focus(32U));
                } else {
                    state.length_unit = length_unit.selected_index() == 0U
                                            ? LengthUnit::inch : LengthUnit::millimeter;
                    state.temperature_unit = temperature_unit.selected_index() == 0U
                                                 ? TemperatureUnit::fahrenheit
                                                 : TemperatureUnit::celsius;
                    state.instrument_cte = parsed.value;
                    result = save();
                    if (result != CALC_OK) return result;
                    assign_worksheet();
                    screen = Screen::worksheet;
                }
            }
        }

        if (result != CALC_OK) return result;
        if (redraw) {
            const bool full = screen != previous_screen;
            result = screen == Screen::worksheet ? draw_worksheet(full)
                     : screen == Screen::materials ? draw_materials(full)
                                                   : draw_setup(full);
            if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
            if (result != CALC_OK) return result;
        }
    }
}
