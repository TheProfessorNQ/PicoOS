#include "app/trampoline.h"

#include <FreeRTOS.h>
#include <task.h>

#include <cstdint>

namespace {

// Index zero is used by Pico SDK code. The foreground handoff reserves one.
constexpr UBaseType_t app_completion_notification = 1U;
constexpr UBaseType_t shell_core_mask = 1U;

struct Invocation {
    const PicoOsAppCall& call;
    TaskHandle_t caller;
    CalcResult result;
};

void run_app(void* parameter) {
    auto& invocation = *static_cast<Invocation*>(parameter);
    const auto entry = reinterpret_cast<CalcResult (*)(const CalcApi*, const CalcLaunchInfo*)>(
        static_cast<std::uintptr_t>(invocation.call.entry_address));
    invocation.result = entry(invocation.call.api, invocation.call.launch_info);
    xTaskNotifyGiveIndexed(invocation.caller, app_completion_notification);
    // The caller deletes the task on this same core before reclaiming the arena.
    for (;;) vTaskSuspend(nullptr);
}

}  // namespace

extern "C" CalcResult picoos_call_with_stack(const PicoOsAppCall* call) {
    const auto caller = xTaskGetCurrentTaskHandle();
    // Both production shell and bare-Pico diagnostic task have this affinity.
    // Keeping the two tasks on one core makes task deletion synchronous.
    if (vTaskCoreAffinityGet(caller) != shell_core_mask) return CALC_ERROR_INVALID_STATE;
    if (call->stack_top <= call->stack_bottom ||
        ((call->stack_bottom | call->stack_top) & 7U) != 0U ||
        call->stack_top - call->stack_bottom < configMINIMAL_STACK_SIZE * sizeof(StackType_t))
        return CALC_ERROR_INVALID_ARGUMENT;

    StaticTask_t task_storage{};
    Invocation invocation{*call, caller, CALC_ERROR_INVALID_STATE};
    auto* stack = reinterpret_cast<StackType_t*>(static_cast<std::uintptr_t>(call->stack_bottom));
    const auto words = (call->stack_top - call->stack_bottom) / sizeof(StackType_t);
    ulTaskNotifyTakeIndexed(app_completion_notification, pdTRUE, 0U);
    const auto task = xTaskCreateStaticAffinitySet(
        run_app, "calc-app", words, &invocation, uxTaskPriorityGet(caller),
        stack, &task_storage, shell_core_mask);
    if (task == nullptr) return CALC_ERROR_OUT_OF_MEMORY;
    ulTaskNotifyTakeIndexed(app_completion_notification, pdTRUE, portMAX_DELAY);
    vTaskDelete(task);
    return invocation.result;
}
