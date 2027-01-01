#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
namespace fabgl {
inline int imax(int a, int b)             { return a > b ? a : b; }
inline int imin(int a, int b)             { return a < b ? a : b; }
inline int iclamp(int v, int lo, int hi)  { return v < lo ? lo : (v > hi ? hi : v); }
struct CoreUsage { static int quietCore() { return 0; } };
}
