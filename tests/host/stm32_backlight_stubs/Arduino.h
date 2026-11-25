#pragma once
#include "HardwareTimer.h"
inline constexpr unsigned LOW = 0U;
inline constexpr unsigned STM_MODE_OUTPUT_PP = 1U;
inline constexpr unsigned GPIO_NOPULL = 0U;
inline void __HAL_RCC_GPIOA_CLK_ENABLE() { ++fake_writes; }
inline void __HAL_RCC_GPIOC_CLK_ENABLE() { ++fake_writes; }
inline void digitalWriteFast(PinName pin, unsigned value) {
    ++fake_writes;
    fake_pin_low[pin] = value == LOW;
}
inline unsigned digitalReadFast(PinName pin) { return fake_pin_low[pin] ? LOW : 1U; }
inline unsigned STM_PIN_DATA(unsigned mode, unsigned, unsigned) { return mode; }
inline void pin_function(PinName pin, unsigned) { ++fake_writes; fake_pin_af[pin] = false; }
