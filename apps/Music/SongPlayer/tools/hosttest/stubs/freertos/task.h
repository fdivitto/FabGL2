#pragma once
#include "freertos/FreeRTOS.h"
typedef void * TaskHandle_t;
// no sound task: the test calls the synthesizer
inline int  xTaskCreatePinnedToCore(void (*)(void *), char const *, int, void *, int, TaskHandle_t *, int) { return pdPASS; }
inline void vTaskDelay(TickType_t) { }
inline void vTaskDelete(TaskHandle_t) { }
