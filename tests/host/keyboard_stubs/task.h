#pragma once
#include <FreeRTOS.h>
using TaskHandle_t = void*;
int xTaskCreate(void (*)(void*), const char*, unsigned, void*, unsigned, TaskHandle_t*);
void vTaskDelay(unsigned);
std::size_t uxTaskGetStackHighWaterMark(TaskHandle_t);
