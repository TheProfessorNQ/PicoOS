#include "app/printing_validation.hpp"
#include <calc/cpp.hpp>
#include <hardware/watchdog.h>
#include <cstdio>

namespace calc::app {
CalcResult run_print_validation(const CalcApi* api, const bool cancel_immediately) {
    calc::sdk::Printer printer(api);
    if (!printer.valid() || api->core == nullptr || api->core->monotonic_microseconds == nullptr ||
        api->core->sleep_milliseconds == nullptr) return CALC_ERROR_UNSUPPORTED;
    CalcPrintHandle document{};
    auto result = printer.begin(document);
    if (result != CALC_OK) return result;
    result = printer.begin_page(document,612,792);
    if (result == CALC_OK) result = printer.fill_rectangle(document,30,30,552,56,CALC_COLOR_RGB(16,108,255));
    if (result == CALC_OK) result = printer.text(document,42,48,"PicoOS hardware print test",2,CALC_COLOR_RGB(255,255,255));
    if (result == CALC_OK) result = printer.text(document,36,110,"Integrated PicoCalc / SD / Wi-Fi / TCP 9100",1,CALC_COLOR_RGB(0,0,0));
    if (result == CALC_OK) result = printer.text(document,36,140,"Diameter ⌀ 25.000 ± 0.010 mm",2,CALC_COLOR_RGB(0,0,0));
    if (result == CALC_OK) result = printer.text(document,36,170,"Position ⌖ 0.025 | A | B | C",2,CALC_COLOR_RGB(0,0,0));
    if (result == CALC_OK) result = printer.text(document,36,220,"Please inspect this page when you return.",2,CALC_COLOR_RGB(16,58,126));
    if (result == CALC_OK) result = printer.end_page(document);
    if (result != CALC_OK) { static_cast<void>(printer.cancel_document(document)); return result; }
    CalcPrintJobHandle job{};
    result = printer.submit(document,job);
    if (result != CALC_OK) { static_cast<void>(printer.cancel_document(document)); return result; }
    if (cancel_immediately) {
        result = printer.cancel(job);
        if (result != CALC_OK) { static_cast<void>(printer.release(job)); return result; }
    }
    const auto started = api->core->monotonic_microseconds(api->core->context);
    std::uint32_t last_state{};
    for (;;) {
        CalcPrintJobStatus status{};
        result = printer.status(job,status);
        if (result != CALC_OK) break;
        if (status.state != last_state) {
            std::printf("print_test state=%lu result=%d sent=%llu total=%llu cancel=%u\n",
                static_cast<unsigned long>(status.state),static_cast<int>(status.result),
                static_cast<unsigned long long>(status.bytes_sent),
                static_cast<unsigned long long>(status.bytes_total),static_cast<unsigned>(cancel_immediately));
            last_state = status.state;
        }
        if (status.state == CALC_PRINT_JOB_COMPLETED || status.state == CALC_PRINT_JOB_CANCELLED ||
            status.state == CALC_PRINT_JOB_FAILED) {
            const bool passed = cancel_immediately ? status.state == CALC_PRINT_JOB_CANCELLED :
                status.state == CALC_PRINT_JOB_COMPLETED && status.result == CALC_OK &&
                status.bytes_total != 0 && status.bytes_sent == status.bytes_total;
            const auto released = printer.release(job);
            if (passed) return released;
            if (status.result == CALC_OK) return CALC_ERROR_IO;
            return status.result;
        }
        if (api->core->monotonic_microseconds(api->core->context)-started >= 30'000'000U) {
            result = CALC_ERROR_TIMEOUT; break;
        }
        // This restricted diagnostic has a finite 30-second deadline; unlike
        // an app event/present loop, sleeping alone does not refresh watchdog.
        watchdog_update();
        api->core->sleep_milliseconds(api->core->context,20);
    }
    static_cast<void>(printer.cancel(job));
    static_cast<void>(printer.release(job));
    return result;
}
}
