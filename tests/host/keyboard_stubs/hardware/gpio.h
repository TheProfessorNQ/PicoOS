#pragma once
inline bool gpio_get(unsigned) { return true; }
constexpr unsigned GPIO_FUNC_I2C = 3;
inline void gpio_set_function(unsigned, unsigned) {}
inline void gpio_pull_up(unsigned) {}
