#pragma once
#include <stdint.h>
#include <stddef.h>
typedef uint32_t TickType_t;
#define portMAX_DELAY 0xffffffffu
#define pdMS_TO_TICKS(ms) (ms)
#define pdPASS 1
#define IRAM_ATTR
