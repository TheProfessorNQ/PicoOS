#include <calc/api.h>
#include <calc/cpp.hpp>
#include <calc/ui.hpp>

#include <array>
#include <cstdint>
#include <string_view>

namespace {

constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
constexpr std::string_view output_path = "reports/picoos-sample.pdf";
volatile std::uint32_t launch_marker = 0x50444631U;

void append_unsigned(std::array<char, 64U>& text, std::size_t& length,
                     std::uint64_t value) {
    std::array<char, 20U> reverse{};
    std::size_t digits{};
    do {
        reverse[digits++] = static_cast<char>('0' + value % 10U);
        value /= 10U;
    } while (value != 0U && digits < reverse.size());
    while (digits != 0U && length + 1U < text.size())
        text[length++] = reverse[--digits];
}

std::array<char, 64U> format_byte_progress(const std::uint64_t sent,
                                           const std::uint64_t total) {
    std::array<char, 64U> text{};
    std::size_t length{};
    append_unsigned(text, length, sent);
    constexpr std::string_view separator = " / ";
    for (const char character : separator) text[length++] = character;
    append_unsigned(text, length, total);
    constexpr std::string_view suffix = " BYTES";
    for (const char character : suffix) text[length++] = character;
    return text;
}

template <typename Output, typename Handle, typename Cancel>
CalcResult draw_report(Output& document, const Handle handle, Cancel&& cancel) {
    CalcResult result{};
    const auto cancel_on_error = [&](const CalcResult operation) {
        if (operation != CALC_OK) static_cast<void>(cancel());
        return operation;
    };

    result = document.begin_page(handle, 612U, 792U);
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.fill_rectangle(handle, 24, 24, 564U, 52U,
                                     CALC_COLOR_RGB(16, 108, 255));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 42, 39, "PicoOS Inspection Report", 3U,
                           CALC_COLOR_RGB(255, 255, 255));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 30, 102, "Feature: locator bore", 2U,
                           CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 30, 128, "Diameter ⌀ 25.000 ± 0.010 mm", 2U,
                           CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 30, 154, "Position ⌖ 0.025 | A | B | C", 2U,
                           CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.line(handle, 30, 190, 582, 190, 2U, CALC_COLOR_RGB(255, 112, 8));
    if (result != CALC_OK) return cancel_on_error(result);

    result = document.stroke_rectangle(handle, 30, 212, 552U, 188U, 1U,
                                       CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.line(handle, 30, 252, 582, 252, 1U, CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.line(handle, 30, 302, 582, 302, 1U, CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.line(handle, 30, 352, 582, 352, 1U, CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.line(handle, 204, 212, 204, 400, 1U, CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.line(handle, 390, 212, 390, 400, 1U, CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 46, 226, "Reading", 2U, CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 220, 226, "Deviation", 2U, CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 406, 226, "Result", 2U, CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 46, 270, "25.004", 2U, CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 220, 270, "+0.004", 2U, CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 406, 270, "PASS", 2U, CALC_COLOR_RGB(20, 140, 70));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 46, 320, "24.997", 2U, CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 220, 320, "−0.003", 2U, CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 406, 320, "PASS", 2U, CALC_COLOR_RGB(20, 140, 70));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 46, 370, "25.013", 2U, CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 220, 370, "+0.013", 2U, CALC_COLOR_RGB(0, 0, 0));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 406, 370, "FAIL", 2U, CALC_COLOR_RGB(210, 45, 45));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.text(handle, 30, 438,
                           "PicoOS vectors: α β Σ √ ∞ ° µ ℃", 2U,
                           CALC_COLOR_RGB(16, 58, 126));
    if (result != CALC_OK) return cancel_on_error(result);
    result = document.end_page(handle);
    if (result != CALC_OK) return cancel_on_error(result);
    return CALC_OK;
}

CalcResult create_report(const CalcApi* api) {
    CalcResult result = api->files->make_directory(api->files->context, "reports", 7U);
    if (result != CALC_OK && result != CALC_ERROR_ALREADY_EXISTS) return result;

    calc::sdk::Document document(api);
    CalcDocumentHandle handle{};
    result = document.begin_pdf(output_path, handle);
    if (result != CALC_OK) return result;
    result = draw_report(document, handle, [&]() { return document.cancel(handle); });
    return result == CALC_OK ? document.finish(handle) : result;
}

CalcResult submit_report(calc::sdk::Printer& printer, CalcPrintJobHandle& job) {
    CalcPrintHandle document{};
    CalcResult result = printer.begin(document);
    if (result != CALC_OK) return result;
    result = draw_report(printer, document,
                         [&]() { return printer.cancel_document(document); });
    if (result != CALC_OK) return result;
    return printer.submit(document, job);
}

CalcResult print_report(const CalcApi* api, const calc::sdk::Canvas& canvas) {
    calc::sdk::Printer printer(api);
    if (!printer.valid()) return CALC_ERROR_UNSUPPORTED;
    CalcPrintJobHandle job{};
    CalcResult result = submit_report(printer, job);
    if (result != CALC_OK) return result;

    for (;;) {
        CalcPrintJobStatus status{};
        result = printer.status(job, status);
        if (result != CALC_OK) {
            static_cast<void>(printer.release(job));
            return result;
        }
        const char* state = status.state == CALC_PRINT_JOB_CONNECTING ? "CONNECTING"
                          : status.state == CALC_PRINT_JOB_SENDING ? "SENDING"
                          : status.state == CALC_PRINT_JOB_COMPLETED ? "PRINT COMPLETE"
                          : status.state == CALC_PRINT_JOB_CANCELLED ? "PRINT CANCELLED"
                          : "PRINT FAILED";
        const std::uint32_t progress = status.bytes_total == 0U ? 0U
            : static_cast<std::uint32_t>((status.bytes_sent * 276U) / status.bytes_total);
        const std::array<char, 64U> byte_text =
            format_byte_progress(status.bytes_sent, status.bytes_total);
        result = canvas.clear(background);
        if (result == CALC_OK)
            result = canvas.text(22, 26, "PRINTING REPORT",
                                 CALC_COLOR_RGB(255, 112, 8), 2U);
        if (result == CALC_OK)
            result = canvas.text(22, 96, state, CALC_COLOR_RGB(235, 239, 247), 1U);
        if (result == CALC_OK)
            result = canvas.rectangle(22, 132, 276U, 24U, CALC_COLOR_RGB(47, 73, 105));
        if (result == CALC_OK && progress != 0U)
            result = canvas.rectangle(22, 132, progress, 24U, CALC_COLOR_RGB(16, 108, 255));
        if (result == CALC_OK)
            result = canvas.text(22, 174, byte_text.data(), CALC_COLOR_RGB(151, 163, 184));
        if (result == CALC_OK)
            result = canvas.text(22, 260, "ESC CANCELS  F10 EXITS",
                                 CALC_COLOR_RGB(151, 163, 184));
        if (result == CALC_OK) result = canvas.present();
        if (result != CALC_OK) {
            static_cast<void>(printer.cancel(job));
            static_cast<void>(printer.release(job));
            return result;
        }

        if (status.state == CALC_PRINT_JOB_COMPLETED ||
            status.state == CALC_PRINT_JOB_FAILED ||
            status.state == CALC_PRINT_JOB_CANCELLED) {
            CalcResult terminal = CALC_OK;
            if (status.state == CALC_PRINT_JOB_CANCELLED)
                terminal = static_cast<CalcResult>(CALC_ERROR_CANCELLED);
            else if (status.state == CALC_PRINT_JOB_FAILED)
                terminal = status.result == CALC_OK
                    ? static_cast<CalcResult>(CALC_ERROR_IO) : status.result;
            const CalcResult released = printer.release(job);
            return terminal == CALC_OK ? released : terminal;
        }

        CalcInputEvent event{sizeof(CalcInputEvent), CALC_INPUT_EVENT_NONE,
                             CALC_KEY_NONE, 0U, 0U, 0U};
        result = api->input->poll_event(api->input->context, &event);
        if (result == CALC_ERROR_EXIT_REQUESTED) {
            static_cast<void>(printer.cancel(job));
            static_cast<void>(printer.release(job));
            return result;
        }
        if (result == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN &&
            event.key == CALC_KEY_BACK) {
            const CalcResult cancelled = printer.cancel(job);
            if (cancelled != CALC_OK) {
                static_cast<void>(printer.release(job));
                return cancelled;
            }
        } else if (result != CALC_OK && result != CALC_ERROR_WOULD_BLOCK) {
            static_cast<void>(printer.cancel(job));
            static_cast<void>(printer.release(job));
            return result;
        }
        api->core->sleep_milliseconds(api->core->context, 20U);
    }
}

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                 const CalcLaunchInfo* launch) {
    constexpr CalcCapability required = CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
        CALC_CAPABILITY_INPUT | CALC_CAPABILITY_FILES | CALC_CAPABILITY_DOCUMENT;
    if (!calc::sdk::compatible(api, required, 16U) || launch == nullptr ||
        api->core == nullptr || api->input == nullptr || api->files == nullptr)
        return CALC_ERROR_INCOMPATIBLE_ABI;
    if (launch_marker < 0x50444631U) return CALC_ERROR_IO;
    launch_marker = launch_marker + 1U;

    const calc::sdk::Canvas canvas(api->display);
    calc::ui::Style heading_style = calc::ui::default_style;
    heading_style.foreground = CALC_COLOR_RGB(255, 112, 8);
    heading_style.text_scale = 2U;
    heading_style.padding = 0U;
    calc::ui::Style button_style = calc::ui::default_style;
    button_style.background = CALC_COLOR_RGB(16, 58, 126);
    button_style.focus = CALC_COLOR_RGB(255, 112, 8);

    calc::ui::Panel panel(1U, {10, 10, 300U, 274U});
    calc::ui::Label title(2U, {22, 20, 276U, 24U}, "PDF MAKER", heading_style);
    calc::ui::Label description(3U, {22, 62, 276U, 16U},
                                "STREAMED; NO FULL-PAGE RAM");
    calc::ui::Label symbols(4U, {22, 88, 276U, 16U}, "UTF-8 / GD&T / MATH GLYPHS");
    calc::ui::Button create(5U, {22, 114, 276U, 34U}, "CREATE SAMPLE PDF", button_style);
    calc::ui::Button print(6U, {22, 154, 276U, 34U}, "PRINT SAMPLE REPORT", button_style);
    calc::ui::Label status(7U, {22, 202, 276U, 18U}, "READY");
    calc::ui::Label location(8U, {22, 226, 276U, 16U}, "reports/picoos-sample.pdf");
    calc::ui::Label help(9U, {22, 258, 276U, 16U}, "ENTER SELECTS  ESC EXITS");
    calc::ui::Form<9U> form;
    if (!form.add(panel) || !form.add(title) || !form.add(description) ||
        !form.add(symbols) || !form.add(create) || !form.add(print) || !form.add(status) ||
        !form.add(location) || !form.add(help)) return CALC_ERROR_OUT_OF_MEMORY;

    const auto redraw = [&]() {
        CalcResult result = canvas.clear(background);
        if (result == CALC_OK) result = form.draw(canvas);
        if (result == CALC_OK) result = canvas.present();
        return result;
    };
    if ((launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U) {
        const CalcResult result = create_report(api);
        status.set_text(result == CALC_OK ? "PDF CREATED" : "PDF FAILED");
        const CalcResult drawn = redraw();
        return result == CALC_OK ? drawn : result;
    }

    CalcResult result = redraw();
    if (result != CALC_OK) return result;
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
        const calc::ui::EventResult action = form.handle(event);
        if (action.action == calc::ui::Action::cancelled) return CALC_OK;
        if (action.action == calc::ui::Action::activated && action.control_id == 5U) {
            result = create_report(api);
            status.set_text(result == CALC_OK ? "PDF CREATED" : "PDF FAILED");
            if (result != CALC_OK) return result;
        } else if (action.action == calc::ui::Action::activated && action.control_id == 6U) {
            result = print_report(api, canvas);
            if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
            status.set_text(result == CALC_OK ? "PRINT COMPLETE"
                            : result == CALC_ERROR_NOT_FOUND ? "NO DEFAULT PRINTER"
                            : result == CALC_ERROR_UNSUPPORTED ? "PRINTING UNAVAILABLE"
                            : result == CALC_ERROR_CANCELLED ? "PRINT CANCELLED"
                            : "PRINT FAILED");
        }
        if (action.action != calc::ui::Action::ignored) {
            result = redraw();
            if (result != CALC_OK) return result;
        }
    }
}
