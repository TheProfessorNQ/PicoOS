#ifndef CALC_FIRMWARE_APP_DEVICE_PRINT_HPP
#define CALC_FIRMWARE_APP_DEVICE_PRINT_HPP

#include "app/network_worker.hpp"

#include <calc/print_service.hpp>
#include <pico/mutex.h>

namespace calc::app {

// The foreground builds the document. The worker owns the submitted spool
// until completion, with the mutex held only for one bounded pump step.
class DevicePrint final {
public:
    DevicePrint(print::Service& service, NetworkWorker& worker);
    [[nodiscard]] const CalcPrintApi* api() const { return service_.available() ? &api_ : nullptr; }
    void reclaim();

private:
    static CalcResult submit(void*, CalcPrintHandle, CalcPrintJobHandle*);
    static CalcResult status(void*, CalcPrintJobHandle, CalcPrintJobStatus*);
    static CalcResult cancel(void*, CalcPrintJobHandle);
    static CalcResult release(void*, CalcPrintJobHandle);
    static CalcResult pump(void*, const std::atomic_bool&);
    void collect();

    print::Service& service_;
    NetworkWorker& worker_;
    const CalcPrintApi* service_api_{};
    CalcPrintApi api_{};
    mutex_t mutex_{};
    CalcPrintJobHandle job_{};
    bool running_{};
};

}  // namespace calc::app

#endif
