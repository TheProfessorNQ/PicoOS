#include "app/network_worker.hpp"
#include "hal/libc_memory.hpp"

#include <FreeRTOS.h>
#include <task.h>

namespace calc::app {

CalcResult NetworkWorker::start(const Operation operation, void* context) {
    if (state_.load(std::memory_order_acquire) != State::idle)
        return CALC_ERROR_RESOURCE_BUSY;
    if (task_ == nullptr) {
        TaskHandle_t task{};
        if (xTaskCreate(run, "net-job", 2'048U, this, tskIDLE_PRIORITY + 1U,
                        &task) != pdPASS)
            return CALC_ERROR_OUT_OF_MEMORY;
        task_ = task;
    }
    operation_ = operation;
    context_ = context;
    cancelled_.store(false, std::memory_order_relaxed);
    state_.store(State::running, std::memory_order_release);
    xTaskNotifyGive(static_cast<TaskHandle_t>(task_));
    return CALC_OK;
}

bool NetworkWorker::take_result(CalcResult& result) {
    if (state_.load(std::memory_order_acquire) != State::ready) return false;
    result = cancelled_.load(std::memory_order_acquire)
        ? static_cast<CalcResult>(CALC_ERROR_CANCELLED) : result_;
    state_.store(State::idle, std::memory_order_relaxed);
    return true;
}

std::size_t NetworkWorker::stack_free_bytes() const {
    return task_ == nullptr ? 0U :
        uxTaskGetStackHighWaterMark(static_cast<TaskHandle_t>(task_)) * sizeof(StackType_t);
}

void NetworkWorker::run(void* context) {
    auto& worker = *static_cast<NetworkWorker*>(context);
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (worker.state_.load(std::memory_order_acquire) != State::running) continue;
        worker.result_ = worker.operation_(worker.context_, worker.cancelled_);
        // Capture persistent connection allocations before foreground cleanup.
        // No USB logging from the worker and no claim of every transient peak.
        static_cast<void>(hal::libc_memory::snapshot());
        worker.state_.store(State::ready, std::memory_order_release);
    }
}

}  // namespace calc::app
