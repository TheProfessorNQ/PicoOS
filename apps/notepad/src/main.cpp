#include <calc/cpp.hpp>
#include <calc/files.hpp>
#include <calc/symbol_grid.hpp>
#include <calc/ui.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace {

constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
constexpr std::size_t document_capacity = 8U * 1024U;
std::uint8_t file_buffer[document_capacity]{};
volatile std::uint32_t launch_marker = 0x4e4f5445U;

enum ControlId : std::uint16_t {
    title_id = 1U,
    file_label_id = 2U,
    filename_id = 3U,
    document_id = 4U,
    new_id = 5U,
    load_id = 6U,
    save_id = 7U,
    status_id = 8U,
    help_id = 9U,
    symbols_id = 10U,
    export_id = 11U,
    export_progress_id = 12U,
};

enum class PendingAction : std::uint8_t { none, new_document, load, exit };

// Register the overlay with the Form so closing it restores covered text,
// and moving selection damages only its old/new cells and description.
class SymbolPopup final : public calc::ui::Control {
public:
    SymbolPopup() : Control(13U, {8, 83, 304U, 155U}) { set_visible(false); }
    bool focusable() const { return false; }
    calc::ui::Action handle(const CalcInputEvent&) { return calc::ui::Action::ignored; }
    calc::ui::SymbolGrid symbols{calc::font_symbols::plus_minus};
    bool move(CalcKey key) {
        const auto old = symbols.ordinal() - 1U;
        const auto category = symbols.selected().category;
        if (!symbols.move(key)) return false;
        const auto next = symbols.ordinal() - 1U;
        if (category != symbols.selected().category || old / 16U != next / 16U)
            invalidate({12, 112, 296U, 96U});
        else if (old != next) {
            for (const auto cell : {old % 16U, next % 16U})
                invalidate({12 + static_cast<int>(cell % 8U) * 38,
                            130 + static_cast<int>(cell / 8U) * 42, 32U, 36U});
        }
        if (old != next || category != symbols.selected().category)
            invalidate({14, 213, 292U, 8U});
        return true;
    }
    CalcResult draw(const calc::sdk::Canvas& canvas) const {
        if (!visible()) return CALC_OK;
        auto result = canvas.rectangle(x(), y(), width(), height(), CALC_COLOR_RGB(34,47,68));
        if (result == CALC_OK) result = canvas.text(14,91,"Insert symbol",0x00ffffffU,2U);
        if (result == CALC_OK) result = symbols.draw(canvas,12,112,CALC_COLOR_RGB(34,47,68));
        if (result == CALC_OK) result = canvas.text(14,213,symbols.selected().name,0x00ffffffU);
        if (result == CALC_OK) result = canvas.text(14,226,
            "Arrows Move  Tab Group  Enter Insert  Esc Cancel",0x00d3deedU);
        return result;
    }
};

bool valid(const CalcApi* api) {
    return calc::sdk::compatible(api, CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                          CALC_CAPABILITY_INPUT | CALC_CAPABILITY_FILES, 16U) &&
           api->core != nullptr && api->input != nullptr && api->files != nullptr &&
           api->input->struct_size >= sizeof(CalcInputApi) &&
           api->input->poll_event != nullptr;
}

bool valid_filename(const std::string_view name) {
    if (name.empty() || name == "." || name == "..") return false;
    for (const char value : name) {
        const bool alpha_numeric = (value >= 'a' && value <= 'z') ||
                                   (value >= 'A' && value <= 'Z') ||
                                   (value >= '0' && value <= '9');
        if (!alpha_numeric && value != '-' && value != '_' && value != '.' && value != ' ')
            return false;
    }
    return true;
}

const char* result_status(const CalcResult result) {
    switch (result) {
        case CALC_ERROR_NOT_FOUND: return "FILE NOT FOUND";
        case CALC_ERROR_NO_SPACE: return "FILE TOO LARGE";
        case CALC_ERROR_PERMISSION_DENIED: return "ACCESS DENIED";
        default: return "SD CARD ERROR";
    }
}

CalcResult finish_frame(const CalcResult result) {
    if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
    return result;
}

const char* export_result_status(const CalcResult result) {
    switch (result) {
        case CALC_ERROR_ALREADY_EXISTS: return "DESTINATION EXISTS";
        case CALC_ERROR_RESOURCE_BUSY: return "EXPORT BUSY";
        case CALC_ERROR_PERMISSION_DENIED: return "EXPORT DENIED";
        case CALC_ERROR_NO_SPACE: return "DESTINATION FULL";
        case CALC_ERROR_TIMEOUT: return "EXPORT TIMED OUT";
        case CALC_ERROR_CANCELLED: return "EXPORT CANCELLED";
        case CALC_ERROR_UNSUPPORTED: return "EXPORT UNAVAILABLE";
        default: return "EXPORT FAILED";
    }
}

std::string_view automated_export_name(const std::uint64_t stamp,
                                       std::array<char, 64U>& storage) {
    constexpr std::string_view prefix = "notepad-smoke-";
    constexpr std::string_view suffix = ".txt";
    std::size_t length{};
    for (const char character : prefix) storage[length++] = character;
    std::array<char, 20U> reversed{};
    std::size_t digits{};
    std::uint64_t remaining = stamp;
    do {
        reversed[digits++] = static_cast<char>('0' + remaining % 10U);
        remaining /= 10U;
    } while (remaining != 0U);
    while (digits != 0U) storage[length++] = reversed[--digits];
    for (const char character : suffix) storage[length++] = character;
    return {storage.data(), length};
}

template <std::size_t Capacity>
CalcResult load_document(const calc::sdk::Files& files, const std::string_view filename,
                         calc::ui::TextArea<Capacity>& document) {
    std::size_t size{};
    CalcResult result = files.read_all(
        filename, std::span<std::uint8_t>(file_buffer, document_capacity), size);
    if (result != CALC_OK) return result;

    std::size_t output{};
    for (std::size_t input = 0U; input < size; ++input) {
        const std::uint8_t value = file_buffer[input];
        if (value == '\r') {
            if (input + 1U < size && file_buffer[input + 1U] == '\n') ++input;
            file_buffer[output++] = '\n';
        } else {
            file_buffer[output++] = value;
        }
    }
    const auto* text = reinterpret_cast<const char*>(file_buffer);
    if (!document.assign({text, output})) return CALC_ERROR_INVALID_ARGUMENT;
    return CALC_OK;
}

template <std::size_t Capacity>
CalcResult save_document(const calc::sdk::Files& files, const std::string_view filename,
                         const calc::ui::TextArea<Capacity>& document) {
    const auto text = document.text();
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(text.data());
    return files.replace(filename, std::span<const std::uint8_t>(bytes, text.size()));
}

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                 const CalcLaunchInfo* launch) {
    if (!valid(api) || launch == nullptr) return CALC_ERROR_INCOMPATIBLE_ABI;
    if (launch_marker < 0x4e4f5445U) return CALC_ERROR_IO;
    launch_marker = launch_marker + 1U;

    const calc::sdk::Canvas canvas(api->display);
    const calc::sdk::Files files(api->files);
    const calc::sdk::NetworkExport exporter(api);

    calc::ui::Style title_style = calc::ui::default_style;
    title_style.foreground = CALC_COLOR_RGB(255, 112, 8);
    title_style.text_scale = 2U;
    title_style.padding = 0U;

    calc::ui::Style action_style = calc::ui::default_style;
    action_style.background = CALC_COLOR_RGB(16, 58, 126);
    action_style.focus = CALC_COLOR_RGB(255, 112, 8);

    calc::ui::Style document_style = calc::ui::default_style;
    document_style.background = CALC_COLOR_RGB(15, 22, 37);
    document_style.focus = CALC_COLOR_RGB(255, 112, 8);
    document_style.padding = 4U;

    calc::ui::Label title(title_id, {12, 7, 296U, 18U}, "NOTEPAD", title_style);
    calc::ui::Label file_label(file_label_id, {12, 31, 38U, 22U}, "FILE");
    calc::ui::TextBox<40U> filename(filename_id, {50, 28, 258U, 27U}, "notes.txt");
    calc::ui::TextArea<document_capacity> document(
        document_id, {12, 61, 296U, 193U}, "Type your note…", document_style);
    calc::ui::Button symbols_button(symbols_id, {12, 261, 62U, 27U}, "F2 Sym");
    calc::ui::Button new_button(new_id, {79, 261, 45U, 27U}, "New");
    calc::ui::Button load_button(load_id, {129, 261, 45U, 27U}, "Load");
    calc::ui::Button save_button(save_id, {179, 261, 45U, 27U}, "Save", action_style);
    calc::ui::Button export_button(export_id, {229, 261, 79U, 27U}, "Export", action_style);
    calc::ui::ProgressBar export_progress(export_progress_id, {12, 293, 80U, 12U});
    calc::ui::Label status(status_id, {12, 293, 180U, 13U}, "NEW FILE");
    calc::ui::Label help(help_id, {196, 293, 112U, 13U}, "Esc Back F10 Exit");

    export_progress.set_visible(false);
    export_button.set_enabled(exporter.valid());

    SymbolPopup symbol_popup;
    calc::ui::Form<13U> form;
    if (!form.add(title) || !form.add(file_label) || !form.add(filename) ||
        !form.add(document) || !form.add(symbols_button) || !form.add(new_button) ||
        !form.add(load_button) || !form.add(save_button) || !form.add(export_button) ||
        !form.add(export_progress) || !form.add(status) || !form.add(help) ||
        !form.add(symbol_popup))
        return CALC_ERROR_OUT_OF_MEMORY;
    static_cast<void>(form.focus(document_id));
    if (!filename.assign("notes.txt")) return CALC_ERROR_OUT_OF_MEMORY;

    bool dirty{};
    PendingAction pending{PendingAction::none};
    bool choosing_symbol{};
    auto& symbols = symbol_popup.symbols;
    CalcNetworkExportHandle export_handle{CALC_INVALID_NETWORK_EXPORT_HANDLE};
    CalcNetworkExportStatus export_status{};
    bool export_cancel_requested{};

    auto picker_key = [&](const CalcInputEvent& event) {
        if (event.type != CALC_INPUT_EVENT_KEY_DOWN) return false;
        if (event.key == CALC_KEY_BACK || event.key == CALC_KEY_FUNCTION_2) {
            choosing_symbol = false;
            return true;
        }
        if (event.key != CALC_KEY_CONFIRM) return symbol_popup.move(static_cast<CalcKey>(event.key));

        choosing_symbol = false;
        const CalcInputEvent insert{sizeof(CalcInputEvent), CALC_INPUT_EVENT_TEXT,
                                    CALC_KEY_NONE, 0U, symbols.selected().codepoint,
                                    event.timestamp_microseconds};
        if (document.handle(insert) == calc::ui::Action::changed) {
            dirty = true;
            pending = PendingAction::none;
            status.set_text("UNSAVED CHANGES");
        } else {
            status.set_text("DOCUMENT IS FULL");
        }
        return true;
    };

    bool painted{};
    auto redraw = [&]() -> CalcResult {
        symbol_popup.set_visible(choosing_symbol);
        CalcResult result = painted ? static_cast<CalcResult>(CALC_OK) : canvas.clear(background);
        if (result == CALC_OK)
            result = painted ? form.draw_updates(canvas, background) : form.draw(canvas);
        if (result == CALC_OK) result = canvas.present();
        painted = result == CALC_OK;
        return result;
    };

    auto set_export_mode = [&](const bool active) {
        filename.set_enabled(!active);
        document.set_enabled(!active);
        symbols_button.set_enabled(!active);
        new_button.set_enabled(!active);
        load_button.set_enabled(!active);
        save_button.set_enabled(!active);
        export_button.set_enabled(active || exporter.valid());
        export_button.set_text(active ? "Cancel" : "Export");
        export_progress.set_visible(active);
        status.set_bounds(active ? calc::ui::Rect{96, 293, 96U, 13U}
                                 : calc::ui::Rect{12, 293, 180U, 13U});
        static_cast<void>(form.focus(active ? export_id : document_id));
    };

    auto cancel_export = [&]() {
        if (export_handle == CALC_INVALID_NETWORK_EXPORT_HANDLE || export_cancel_requested)
            return;
        const CalcResult result = exporter.cancel(export_handle);
        if (result == CALC_OK) {
            export_cancel_requested = true;
            status.set_text("CANCELLING...");
        } else {
            status.set_text(export_result_status(result));
        }
    };

    auto poll_export = [&](bool& changed) {
        changed = false;
        if (export_handle == CALC_INVALID_NETWORK_EXPORT_HANDLE) return;

        CalcNetworkExportStatus current{};
        const CalcResult result = exporter.status(export_handle, current);
        if (result != CALC_OK) {
            static_cast<void>(exporter.release(export_handle));
            export_handle = CALC_INVALID_NETWORK_EXPORT_HANDLE;
            export_status = {};
            export_cancel_requested = false;
            set_export_mode(false);
            status.set_text(export_result_status(result));
            changed = true;
            return;
        }

        changed = current.state != export_status.state ||
                  current.bytes_transferred != export_status.bytes_transferred ||
                  current.bytes_total != export_status.bytes_total;
        export_status = current;
        export_progress.set_progress(static_cast<std::uint32_t>(current.bytes_transferred),
                                     static_cast<std::uint32_t>(current.bytes_total));
        switch (current.state) {
            case CALC_NETWORK_EXPORT_CONNECTING: status.set_text("CONNECTING..."); break;
            case CALC_NETWORK_EXPORT_TRANSFERRING: status.set_text("EXPORTING..."); break;
            case CALC_NETWORK_EXPORT_PUBLISHING: status.set_text("FINISHING..."); break;
            default: break;
        }

        if (current.state != CALC_NETWORK_EXPORT_COMPLETED &&
            current.state != CALC_NETWORK_EXPORT_FAILED &&
            current.state != CALC_NETWORK_EXPORT_CANCELLED)
            return;

        const CalcResult job_result = current.result;
        const std::uint32_t terminal_state = current.state;
        const CalcResult release_result = exporter.release(export_handle);
        export_handle = CALC_INVALID_NETWORK_EXPORT_HANDLE;
        export_status = {};
        export_cancel_requested = false;
        set_export_mode(false);
        if (release_result != CALC_OK) status.set_text("EXPORT CLEANUP ERROR");
        else if (terminal_state == CALC_NETWORK_EXPORT_COMPLETED && job_result == CALC_OK)
            status.set_text("EXPORT COMPLETE");
        else if (terminal_state == CALC_NETWORK_EXPORT_CANCELLED)
            status.set_text("EXPORT CANCELLED");
        else
            status.set_text(export_result_status(job_result));
        changed = true;
    };

    auto start_export = [&]() -> CalcResult {
        pending = PendingAction::none;
        if (!exporter.valid()) {
            status.set_text("EXPORT UNAVAILABLE");
            return CALC_OK;
        }
        if (!valid_filename(filename.text())) {
            status.set_text("INVALID FILE NAME");
            return CALC_OK;
        }

        CalcResult result = save_document(files, filename.text(), document);
        if (result != CALC_OK) {
            status.set_text(result_status(result));
            return CALC_OK;
        }
        dirty = false;

        CalcNetworkExportHandle handle{};
        result = exporter.request(filename.text(), filename.text(), handle);
        if (result == CALC_ERROR_EXIT_REQUESTED) return result;
        if (result != CALC_OK) {
            status.set_text(export_result_status(result));
            return CALC_OK;
        }
        export_handle = handle;
        export_status = {};
        export_cancel_requested = false;
        export_progress.set_progress(0U, 0U);
        set_export_mode(true);
        status.set_text("CONNECTING...");
        return CALC_OK;
    };

    if ((launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U) {
        if (!document.assign("Symbols:  in a note")) return CALC_ERROR_OUT_OF_MEMORY;
        const auto press = [](const CalcKey key) {
            return CalcInputEvent{sizeof(CalcInputEvent), CALC_INPUT_EVENT_KEY_DOWN,
                                  static_cast<std::uint32_t>(key), 0U, 0U, 0U};
        };
        for (std::size_t index = 0U; index < 10U; ++index)
            static_cast<void>(document.handle(press(CALC_KEY_LEFT)));
        choosing_symbol = true;
        if (picker_key(press(CALC_KEY_BACKSPACE)) || !choosing_symbol ||
            !picker_key(press(CALC_KEY_CONFIRM)) || choosing_symbol || !dirty)
            return CALC_ERROR_IO;
        choosing_symbol = true;
        if (!picker_key(press(CALC_KEY_DOWN)) || !picker_key(press(CALC_KEY_CONFIRM)) ||
            !filename.assign("notepad-smoke.txt"))
            return CALC_ERROR_IO;
        constexpr std::string_view preview = "Symbols: \xc2\xb1\xe2\x8c\x96 in a note";
        if (document.text() != preview) return CALC_ERROR_IO;
        CalcResult io_result = save_document(files, filename.text(), document);
        if (io_result != CALC_OK) return io_result;
        document.clear();
        io_result = load_document(files, filename.text(), document);
        if (io_result != CALC_OK || document.text() != preview) return CALC_ERROR_IO;

        if (exporter.valid()) {
            std::array<char, 64U> name_storage{};
            const auto export_name = automated_export_name(
                api->core->monotonic_microseconds(api->core->context), name_storage);
            CalcNetworkExportHandle handle{};
            io_result = exporter.request(filename.text(), export_name, handle);
            if (io_result != CALC_OK) return io_result;
            CalcNetworkExportStatus progress{};
            for (;;) {
                io_result = exporter.status(handle, progress);
                if (io_result != CALC_OK) return io_result;
                if (progress.state == CALC_NETWORK_EXPORT_COMPLETED ||
                    progress.state == CALC_NETWORK_EXPORT_FAILED ||
                    progress.state == CALC_NETWORK_EXPORT_CANCELLED)
                    break;
                api->core->sleep_milliseconds(api->core->context, 1U);
            }
            const CalcResult job_result = progress.result;
            io_result = exporter.release(handle);
            if (io_result != CALC_OK) return io_result;
            if (job_result != CALC_OK || progress.bytes_total != preview.size() ||
                progress.bytes_transferred != preview.size())
                return job_result == CALC_OK ? static_cast<CalcResult>(CALC_ERROR_IO)
                                             : job_result;
        }
        dirty = false;
        choosing_symbol = false;
        if (!document.assign("Symbols: \xc2\xb1\xe2\x8c\x96 in a note\n"
                             "Spaces stay spaces.\n"
                             "Only Enter starts a new line.\n"
                             "SMB export is ready."))
            return CALC_ERROR_OUT_OF_MEMORY;
        status.set_text(exporter.valid() ? "SAVE/LOAD/EXPORT OK" : "SAVE + LOAD VERIFIED");
        static_cast<void>(form.focus(document_id));
        return redraw();
    }

    const CalcResult load_result = load_document(files, filename.text(), document);
    if (load_result == CALC_OK) status.set_text("notes.txt LOADED");
    else if (load_result == CALC_ERROR_INVALID_ARGUMENT)
        status.set_text("NOT A UTF-8 TEXT FILE");
    else if (load_result != CALC_ERROR_NOT_FOUND)
        status.set_text(result_status(load_result));

    CalcResult result = redraw();
    if (result != CALC_OK) return finish_frame(result);

    auto request_destructive = [&](const PendingAction action, const char* warning) {
        if (!dirty || pending == action) return true;
        pending = action;
        status.set_text(warning);
        return false;
    };

    for (;;) {
        bool export_changed{};
        poll_export(export_changed);
        if (export_changed) {
            result = redraw();
            if (result != CALC_OK)
                return finish_frame(result);
        }

        CalcInputEvent event{sizeof(CalcInputEvent), CALC_INPUT_EVENT_NONE,
                             CALC_KEY_NONE, 0U, 0U, 0U};
        result = api->input->poll_event(api->input->context, &event);
        if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
        if (result == CALC_ERROR_WOULD_BLOCK) {
            api->core->sleep_milliseconds(api->core->context, 10U);
            continue;
        }
        if (result != CALC_OK) return result;

        if (export_handle != CALC_INVALID_NETWORK_EXPORT_HANDLE) {
            const auto ui_event = form.handle(event);
            if ((event.type == CALC_INPUT_EVENT_KEY_DOWN && event.key == CALC_KEY_BACK) ||
                (ui_event.action == calc::ui::Action::activated &&
                 ui_event.control_id == export_id))
                cancel_export();
            if (ui_event.action != calc::ui::Action::ignored ||
                (event.type == CALC_INPUT_EVENT_KEY_DOWN && event.key == CALC_KEY_BACK)) {
                result = redraw();
                if (result != CALC_OK)
                    return finish_frame(result);
            }
            continue;
        }

        if (choosing_symbol) {
            if (picker_key(event)) {
                result = redraw();
                if (result != CALC_OK)
                    return finish_frame(result);
            }
            continue;
        }

        const bool control_shortcut = event.type == CALC_INPUT_EVENT_TEXT &&
                                      (event.modifiers & CALC_INPUT_MODIFIER_CONTROL) != 0U;
        calc::ui::EventResult ui_event{};
        if (!control_shortcut || calc::ui::selection_shortcut(event)) ui_event = form.handle(event);
        if ((event.type == CALC_INPUT_EVENT_KEY_DOWN && event.key == CALC_KEY_FUNCTION_2) ||
            (ui_event.action == calc::ui::Action::activated &&
             ui_event.control_id == symbols_id)) {
            static_cast<void>(form.focus(document_id));
            choosing_symbol = true;
            result = redraw();
            if (result != CALC_OK)
                return finish_frame(result);
            continue;
        }
        if (ui_event.action == calc::ui::Action::cancelled) {
            if (request_destructive(PendingAction::exit, "UNSAVED - ESC AGAIN")) return CALC_OK;
            result = redraw();
            if (result != CALC_OK)
                return finish_frame(result);
            continue;
        }
        if (ui_event.action == calc::ui::Action::changed &&
            (ui_event.control_id == document_id || ui_event.control_id == filename_id)) {
            dirty = true;
            pending = PendingAction::none;
            status.set_text("UNSAVED CHANGES");
        }

        const std::uint32_t shortcut = control_shortcut ? event.codepoint | 0x20U : 0U;
        const bool activate_new = (ui_event.action == calc::ui::Action::activated &&
                                   ui_event.control_id == new_id) || shortcut == 'n';
        const bool activate_load = (ui_event.action == calc::ui::Action::activated &&
                                    ui_event.control_id == load_id) || shortcut == 'o';
        const bool activate_save = (ui_event.action == calc::ui::Action::activated &&
                                    ui_event.control_id == save_id) || shortcut == 's';
        const bool activate_export = ui_event.action == calc::ui::Action::activated &&
                                     ui_event.control_id == export_id;

        if (activate_new && request_destructive(PendingAction::new_document,
                                                "PRESS NEW AGAIN TO DISCARD")) {
            document.clear();
            dirty = false;
            pending = PendingAction::none;
            status.set_text("NEW DOCUMENT");
        } else if (activate_load && request_destructive(PendingAction::load,
                                                       "PRESS LOAD AGAIN TO DISCARD")) {
            pending = PendingAction::none;
            if (!valid_filename(filename.text())) {
                status.set_text("INVALID FILE NAME");
            } else {
                result = load_document(files, filename.text(), document);
                if (result == CALC_OK) {
                    dirty = false;
                    status.set_text("FILE LOADED");
                } else {
                    status.set_text(result == CALC_ERROR_INVALID_ARGUMENT
                                        ? "NOT A UTF-8 TEXT FILE" : result_status(result));
                }
            }
        } else if (activate_save) {
            pending = PendingAction::none;
            if (!valid_filename(filename.text())) {
                status.set_text("INVALID FILE NAME");
            } else {
                result = save_document(files, filename.text(), document);
                if (result == CALC_OK) {
                    dirty = false;
                    status.set_text("FILE SAVED");
                } else {
                    status.set_text(result_status(result));
                }
            }
        } else if (activate_export) {
            result = start_export();
            if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
            if (result != CALC_OK) return result;
        }

        if (ui_event.action != calc::ui::Action::ignored || control_shortcut) {
            result = redraw();
            if (result != CALC_OK)
                return finish_frame(result);
        }
    }
}
