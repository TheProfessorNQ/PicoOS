#ifndef CALC_FIRMWARE_APP_TRAMPOLINE_H
#define CALC_FIRMWARE_APP_TRAMPOLINE_H

#include <calc/api.h>

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PicoOsAppCall {
    uint32_t entry_address;
    uint32_t stack_bottom;
    uint32_t stack_top;
    const CalcApi* api;
    const CalcLaunchInfo* launch_info;
} PicoOsAppCall;

CalcResult picoos_run_with_stack(const char* task_name, uint32_t bottom, uint32_t top,
                                 CalcResult (*run)(void*), void* context);

CalcResult picoos_call_with_stack(const PicoOsAppCall* call);

#ifdef __cplusplus
}
#endif

#endif
