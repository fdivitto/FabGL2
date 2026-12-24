// FabGL Emulator - forced include (-include emu_compat.h) for every source of the library and of the examples.
// Declares the few non standard libc functions of newlib used by the sources.
#pragma once

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

char * itoa(int value, char * str, int base);
char * utoa(unsigned value, char * str, int base);
char * ltoa(long value, char * str, int base);
char * ultoa(unsigned long value, char * str, int base);

#ifdef __cplusplus
}
#endif

// CPU cycles executed by the emulated Z80 of the current thread (added by Z80::step()): gives the timing of the
// programs that write the DAC directly with software delays (see i2s.cpp)
#ifdef __cplusplus
extern __thread uint64_t emu_cpuCycles;
#endif

// newlib + the ESP-IDF headers include <algorithm> transitively (std::min/std::max used without it)
#ifdef __cplusplus
#include <algorithm>
#endif
