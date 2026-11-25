#pragma once
#include <cstddef>
#include <cstdint>
using StackType_t = std::uint32_t;
using BaseType_t = int;
constexpr unsigned portMAX_DELAY = 0xffffffffU;
constexpr unsigned tskIDLE_PRIORITY = 0;
constexpr int pdPASS = 1;
#define pdMS_TO_TICKS(value) (value)
void* pvPortMalloc(std::size_t);
