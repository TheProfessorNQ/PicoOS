#include "app/trampoline.h"

#include <FreeRTOS.h>
#include <task.h>

#include <cstdint>

namespace {

// Index zero is used by Pico SDK code. The foreground handoff reserves one.
constexpr UBaseType_t app_completion_notification = 1U;
constexpr UBaseType_t shell_core_mask = 1U;

struct Invocation {
    CalcResult (*run)(void*);
    void* context;
    TaskHandle_t caller;
    CalcResult result;
};

void run_foreground(void* parameter) {
    auto& invocation = *static_cast<Invocation*>(parameter);
    invocation.result = invocation.run(invocation.context);
    xTaskNotifyGiveIndexed(invocation.caller, app_completion_notification);
    // The caller deletes the task on this same core before reclaiming the arena.
    for (;;) vTaskSuspend(nullptr);
}

}  // namespace

extern "C" CalcResult picoos_run_with_stack(const char* task_name, uint32_t bottom, uint32_t top,
                                            CalcResult (*run)(void*), void* context) {
    const auto caller = xTaskGetCurrentTaskHandle();
    // Both production shell and bare-Pico diagnostic task have this affinity.
    // Keeping the two tasks on one core makes task deletion synchronous.
    if (vTaskCoreAffinityGet(caller) != shell_core_mask) return CALC_ERROR_INVALID_STATE;
    if (top <= bottom ||
        ((bottom | top) & 7U) != 0U ||
        top - bottom < configMINIMAL_STACK_SIZE * sizeof(StackType_t))
        return CALC_ERROR_INVALID_ARGUMENT;

    StaticTask_t task_storage{};
    Invocation invocation{run, context, caller, CALC_ERROR_INVALID_STATE};
    auto* stack = reinterpret_cast<StackType_t*>(static_cast<std::uintptr_t>(bottom));
    const auto words = (top - bottom) / sizeof(StackType_t);
    ulTaskNotifyTakeIndexed(app_completion_notification, pdTRUE, 0U);
    const auto task = xTaskCreateStaticAffinitySet(
        run_foreground, task_name, words, &invocation, uxTaskPriorityGet(caller),
        stack, &task_storage, shell_core_mask);
    if (task == nullptr) return CALC_ERROR_OUT_OF_MEMORY;
    ulTaskNotifyTakeIndexed(app_completion_notification, pdTRUE, portMAX_DELAY);
    vTaskDelete(task);
    return invocation.result;
}

extern "C" CalcResult picoos_call_with_stack(const PicoOsAppCall* call) {
    auto invoke = [](void* context) -> CalcResult {
        const auto& app = *static_cast<const PicoOsAppCall*>(context);
        const auto entry = reinterpret_cast<CalcResult (*)(const CalcApi*, const CalcLaunchInfo*)>(
            static_cast<std::uintptr_t>(app.entry_address));
        return entry(app.api, app.launch_info);
    };
    return picoos_run_with_stack("calc-app", call->stack_bottom, call->stack_top, invoke,
                                 const_cast<PicoOsAppCall*>(call));
}
