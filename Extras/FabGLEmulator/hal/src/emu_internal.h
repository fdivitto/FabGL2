// FabGL Emulator - internal interfaces between the parts of the emulated board
#pragma once

#include <stdint.h>
#include <string>

#include "emulink.h"


// interrupts (freertos.cpp, board.cpp)
void emu_runISR(void (*handler)(void *), void * arg, int core);
void emu_setThreadCore(int core);
void emu_raiseInterrupt(int source);                   // runs the handlers registered with esp_intr_alloc()

// link with the frontend (board.cpp)
emulink::Shared * emu_link();
void              emu_setStatus(uint32_t bits, bool value);

// configuration (board.cpp): folders and options taken from the environment
struct EmuConfig {
  std::string exampleName;     // FABGL_EMU_EXAMPLE
  std::string sharedFolder;    // data shared by the examples (WiFi network)
  std::string dataFolder;      // FABGL_EMU_DATA: NVS and SPIFFS of this example
  std::string sdFolder;        // FABGL_EMU_SD: the SD card
  std::string serialMode;      // FABGL_EMU_SERIAL: "shell" (default) or "console"
  std::string screenshot;      // FABGL_EMU_SCREENSHOT: write the picture to this .ppm file and exit...
  int         exitAfterMS = 0; //   ...after FABGL_EMU_EXIT_AFTER milliseconds (headless tests)
  std::string keys;            // FABGL_EMU_KEYS: keys typed at boot (tests), see ps2.cpp
};
EmuConfig const & emu_config();

// GPIO matrix (board.cpp): output signal connected to each GPIO (-1 = none)
int  emu_gpioOutSignal(int gpio);
int  emu_gpioMatrixVersion();                         // incremented whenever the routing changes

// clocks (board.cpp)
double emu_apllFrequency();                            // Hz, 0 if disabled
bool   emu_i2sModuleEnabled(int i2s);                  // clock enabled and not in reset
int    emu_i2sModuleGeneration(int i2s);               // incremented at every reset / disable

// peripherals
void emu_dacWrite(uint8_t value);                      // i2s.cpp: direct (oneshot) output of the DAC
void emu_i2sInit();                                    // i2s.cpp: starts the I2S0/I2S1 devices
void emu_i2sModuleChanged(int i2s);                    // i2s.cpp: called when the module is disabled/reset (stops DMA synchronously)
void emu_ps2Init();                                    // ps2.cpp
void emu_ps2Input(emulink::InputEvent const & ev);     // ps2.cpp: event from the frontend
void emu_ps2TypeKeys(char const * keys);               // ps2.cpp: test helper
void emu_writeScreenshot(char const * path);           // i2s.cpp
