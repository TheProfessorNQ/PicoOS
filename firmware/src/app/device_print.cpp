#include "app/device_print.hpp"

#include <hardware/watchdog.h>
#include <pico/stdlib.h>

namespace calc::app {
namespace {

class PrintLock {
public:
    explicit PrintLock(mutex_t& mutex) : mutex_(mutex) { mutex_enter_blocking(&mutex_); }
    ~PrintLock() { mutex_exit(&mutex_); }
private:
    mutex_t& mutex_;
};

}  // namespace

DevicePrint::DevicePrint(print::Service& service, NetworkWorker& worker)
    : service_(service), worker_(worker), service_api_(service.api()) {
    mutex_init(&mutex_);
    if (service_api_ == nullptr) return;
    service_.set_background_pump(true);
    api_ = CalcPrintApi{
        sizeof(CalcPrintApi), this,
        [](void* ctx, const CalcPrintRequest* request, CalcPrintHandle* handle) {
            auto& self = *static_cast<DevicePrint*>(ctx);
            const PrintLock lock(self.mutex_);
            return self.service_api_->begin_default(self.service_api_->context, request, handle);
        },
        [](void* ctx, CalcPrintHandle handle, const CalcDocumentPage* page) {
            auto& self = *static_cast<DevicePrint*>(ctx);
            const PrintLock lock(self.mutex_);
            return self.service_api_->begin_page(self.service_api_->context, handle, page);
        },
        [](void* ctx, CalcPrintHandle handle, int32_t x, int32_t y, uint32_t w, uint32_t h, CalcColor c) {
            auto& self = *static_cast<DevicePrint*>(ctx);
            const PrintLock lock(self.mutex_);
            return self.service_api_->fill_rectangle(self.service_api_->context, handle, x, y, w, h, c);
        },
        [](void* ctx, CalcPrintHandle handle, int32_t x, int32_t y, uint32_t w, uint32_t h,
           uint32_t line, CalcColor c) {
            auto& self = *static_cast<DevicePrint*>(ctx);
            const PrintLock lock(self.mutex_);
            return self.service_api_->stroke_rectangle(self.service_api_->context, handle, x, y, w, h, line, c);
        },
        [](void* ctx, CalcPrintHandle handle, int32_t x, int32_t y, int32_t x2, int32_t y2,
           uint32_t line, CalcColor c) {
            auto& self = *static_cast<DevicePrint*>(ctx);
            const PrintLock lock(self.mutex_);
            return self.service_api_->draw_line(self.service_api_->context, handle, x, y, x2, y2, line, c);
        },
        [](void* ctx, CalcPrintHandle handle, int32_t x, int32_t y, const char* utf8,
           std::size_t length, uint32_t scale, CalcColor c) {
            auto& self = *static_cast<DevicePrint*>(ctx);
            const PrintLock lock(self.mutex_);
            return self.service_api_->draw_text(self.service_api_->context, handle, x, y, utf8, length, scale, c);
        },
        [](void* ctx, CalcPrintHandle handle) {
            auto& self = *static_cast<DevicePrint*>(ctx);
            const PrintLock lock(self.mutex_);
            return self.service_api_->end_page(self.service_api_->context, handle);
        },
        submit,
        [](void* ctx, CalcPrintHandle handle) {
            auto& self = *static_cast<DevicePrint*>(ctx);
            const PrintLock lock(self.mutex_);
            return self.service_api_->cancel_document(self.service_api_->context, handle);
        },
        status, cancel, release,
    };
}

CalcResult DevicePrint::submit(void* context, CalcPrintHandle document, CalcPrintJobHandle* job) {
    auto& self = *static_cast<DevicePrint*>(context);
    const PrintLock lock(self.mutex_);
    self.collect();
    if (self.worker_.busy()) {
        if (job != nullptr) *job = CALC_INVALID_PRINT_JOB_HANDLE;
        return CALC_ERROR_RESOURCE_BUSY;
    }
    auto result = self.service_api_->submit(self.service_api_->context, document, job);
    if (result != CALC_OK) return result;
    self.job_ = *job;
    result = self.worker_.start(pump, &self);
    if (result == CALC_OK) {
        self.running_ = true;
    } else {
        self.service_.restore_after_application();
        *job = CALC_INVALID_PRINT_JOB_HANDLE;
    }
    return result;
}

CalcResult DevicePrint::pump(void* context, const std::atomic_bool& cancelled) {
    auto& self = *static_cast<DevicePrint*>(context);
    for (;;) {
        {
            const PrintLock lock(self.mutex_);
            if (!self.service_.needs_pump()) return CALC_OK;
            if (cancelled.load(std::memory_order_acquire))
                return self.service_api_->cancel_job(self.service_api_->context, self.job_);
            static_cast<void>(self.service_.pump());
        }
        sleep_ms(2U);
    }
}

void DevicePrint::collect() {
    CalcResult result{};
    if (running_ && worker_.take_result(result)) running_ = false;
}

CalcResult DevicePrint::status(void* context, CalcPrintJobHandle job, CalcPrintJobStatus* status) {
    auto& self = *static_cast<DevicePrint*>(context);
    const PrintLock lock(self.mutex_);
    self.collect();
    if (self.running_ && !self.service_.needs_pump() &&
        self.service_.job_matches(job) && status != nullptr && status->struct_size >= sizeof(*status)) {
        // Let the worker publish completion before the caller can release.
        const auto result = self.service_api_->status(self.service_api_->context, job, status);
        if (result == CALC_OK) {
            status->state = CALC_PRINT_JOB_SENDING;
            status->result = CALC_ERROR_WOULD_BLOCK;
        }
        return result;
    }
    return self.service_api_->status(self.service_api_->context, job, status);
}

CalcResult DevicePrint::cancel(void* context, CalcPrintJobHandle job) {
    auto& self = *static_cast<DevicePrint*>(context);
    const PrintLock lock(self.mutex_);
    self.collect();
    if (!self.running_ || !self.service_.job_matches(job) || !self.service_.needs_pump())
        return CALC_ERROR_INVALID_ARGUMENT;
    self.worker_.cancel();
    return CALC_OK;
}

CalcResult DevicePrint::release(void* context, CalcPrintJobHandle job) {
    auto& self = *static_cast<DevicePrint*>(context);
    const PrintLock lock(self.mutex_);
    self.collect();
    if (self.running_) return CALC_ERROR_RESOURCE_BUSY;
    return self.service_api_->release_job(self.service_api_->context, job);
}

void DevicePrint::reclaim() {
    if (running_) worker_.cancel();
    const auto deadline = make_timeout_time_ms(30'000U);
    while (running_) {
        collect();
        if (!running_) break;
        if (!time_reached(deadline)) watchdog_update();
        sleep_ms(2U);
    }
    service_.restore_after_application();
}

}  // namespace calc::app
