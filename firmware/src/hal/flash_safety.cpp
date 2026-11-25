#include "hal/flash_lockout_state.hpp"

#include <FreeRTOS.h>
#include <task.h>
#include <hardware/sync.h>
#include <pico/error.h>
#include <pico/flash.h>
#include <pico/time.h>

namespace {

static_assert(configNUMBER_OF_CORES == 2 && configUSE_CORE_AFFINITY);
calc::hal::FlashLockoutState handshake;
StaticTask_t worker_tcb;
StackType_t worker_stack[configMINIMAL_STACK_SIZE];
TaskHandle_t worker;
std::atomic<bool> owner_busy{false};
std::uint32_t owner_irq_state;

// Only the instructions between READY and RELEASE must execute with XIP off.
// Keep this entire function in SRAM and audit its disassembly after building:
// the atomic load/CAS and event instructions must inline, with no flash calls
// inside the IRQ-disabled interval. Scheduler calls occur outside that interval.
void __not_in_flash_func(flash_safety_worker)(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        const auto irq = save_and_disable_interrupts();
        if (handshake.park()) {
            __sev();
            while (handshake.ready()) __wfe();
        }
        restore_interrupts_from_disabled(irq);
        handshake.finish();
        __sev();
    }
}

bool core_init_deinit(bool) { return true; }

int enter_safe_zone(const std::uint32_t timeout_ms) {
    // The resident shell is the sole flash writer. Reject ISR, migrating task,
    // pre-scheduler and core-1 callers rather than weakening multicore safety.
    if (xPortIsInsideInterrupt() || xTaskGetSchedulerState() != taskSCHEDULER_RUNNING ||
        get_core_num() != 0 || vTaskCoreAffinityGet(nullptr) != 1U) {
        return PICO_ERROR_NOT_PERMITTED;
    }
    if (owner_busy.exchange(true, std::memory_order_acquire)) return PICO_ERROR_NOT_PERMITTED;
    if (!handshake.done()) {
        owner_busy.store(false, std::memory_order_release);
        return PICO_ERROR_NOT_PERMITTED;
    }
    if (worker == nullptr) {
        worker = xTaskCreateStaticAffinitySet(flash_safety_worker, "flash safety",
            configMINIMAL_STACK_SIZE, nullptr, configMAX_PRIORITIES - 1,
            worker_stack, &worker_tcb, 2U);
        if (worker == nullptr) {
            owner_busy.store(false, std::memory_order_release);
            return PICO_ERROR_INSUFFICIENT_RESOURCES;
        }
    }
    if (!handshake.request()) {
        owner_busy.store(false, std::memory_order_release);
        return PICO_ERROR_NOT_PERMITTED;
    }
    const auto deadline = make_timeout_time_ms(timeout_ms);
    xTaskNotifyGive(worker);
    while (!handshake.ready()) {
        if (time_reached(deadline)) {
            handshake.release();  // CAS in worker prevents resurrection of a cancellation.
            __sev();
            owner_busy.store(false, std::memory_order_release);
            return PICO_ERROR_TIMEOUT;
        }
        tight_loop_contents();
    }
    owner_irq_state = save_and_disable_interrupts();
    return PICO_OK;
}

int exit_safe_zone(const std::uint32_t timeout_ms) {
    // The SDK calls this only after the mutation callback has restored XIP.
    handshake.release();
    __sev();
    restore_interrupts_from_disabled(owner_irq_state);
    const auto deadline = make_timeout_time_ms(timeout_ms);
    while (!handshake.done()) {
        if (time_reached(deadline)) {
            owner_busy.store(false, std::memory_order_release);
            return PICO_ERROR_TIMEOUT;
        }
        tight_loop_contents();
    }
    owner_busy.store(false, std::memory_order_release);
    return PICO_OK;
}

flash_safety_helper_t helper{core_init_deinit, enter_safe_zone, exit_safe_zone};

}  // namespace

// Supported Pico SDK hook. Do not patch the pinned SDK or allocate/delete a task
// for every 256-byte program operation: idle cleanup can lag and exhaust heap.
extern "C" flash_safety_helper_t* get_flash_safety_helper() { return &helper; }
