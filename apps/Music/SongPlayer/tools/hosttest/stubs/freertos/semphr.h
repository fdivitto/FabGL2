#pragma once
#include <mutex>
#include "freertos/FreeRTOS.h"
typedef std::recursive_mutex * SemaphoreHandle_t;
inline SemaphoreHandle_t xSemaphoreCreateRecursiveMutex()            { return new std::recursive_mutex; }
inline void xSemaphoreTakeRecursive(SemaphoreHandle_t m, TickType_t) { m->lock(); }
inline void xSemaphoreGiveRecursive(SemaphoreHandle_t m)             { m->unlock(); }
