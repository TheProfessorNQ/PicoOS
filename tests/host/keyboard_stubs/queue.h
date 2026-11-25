#pragma once
#include <FreeRTOS.h>
using QueueHandle_t = void*;
QueueHandle_t xQueueCreate(std::size_t, std::size_t);
void vQueueDelete(QueueHandle_t);
void xQueueReset(QueueHandle_t);
std::size_t uxQueueSpacesAvailable(QueueHandle_t);
int xQueueSend(QueueHandle_t, const void*, unsigned);
int xQueueReceive(QueueHandle_t, void*, unsigned);
