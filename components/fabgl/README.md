# FabGL2

**Graphics, audio, GUI and retro-computing library for the ESP32, as a native ESP-IDF component**

FabGL2 turns an ESP32 into a complete retro-computing and embedded-UI platform: VGA and PAL/NTSC composite video
output, PS/2 and Bluetooth (BLE) keyboard and mouse input, a multi-channel sound engine with a polyphonic synthesizer and a drum machine,
a windowed graphical user interface, a touch user interface (FabTouch), a sprite and game engine, an ANSI/VT terminal, the FabBASIC scripting language
with a code editor, and CPU emulators (8080, Z80, 6502, 65C02, 8086, 80286, 68000). On ESP32-S3 boards (work in progress) it drives TFT displays (SPI ST7796 and
16 bit RGB panels), capacitive touch screens and I2S audio.

- Documentation and user guide: https://www.fabglib.org
- Source code, apps and screenshots: https://github.com/fdivitto/FabGL2
- Tutorial (PDF): https://github.com/fdivitto/FabGL2/blob/main/docs/tutorial/FabGL2_Tutorial.pdf
- FabBASIC manual (PDF, tutorial + reference): https://github.com/fdivitto/FabGL2/blob/main/docs/fabbasic/FabBASIC_Manual.pdf
  (Italian: https://github.com/fdivitto/FabGL2/blob/main/docs/fabbasic/FabBASIC_Manuale.pdf)
- CPU Simulator manual (PDF, assembly course + instruction reference): https://github.com/fdivitto/FabGL2/blob/main/docs/cpusimulator/CPUSimulator_Manual.pdf
  (Italian: https://github.com/fdivitto/FabGL2/blob/main/docs/cpusimulator/CPUSimulator_Manuale.pdf)
- SongPlayer tutorial (PDF): https://github.com/fdivitto/FabGL2/blob/main/docs/songplayer/SongPlayer_Tutorial.pdf
  (Italian: https://github.com/fdivitto/FabGL2/blob/main/docs/songplayer/SongPlayer_Tutorial_it.pdf)
- FabTouch reference (PDF): https://github.com/fdivitto/FabGL2/blob/main/docs/fabtouch/FabTouch_Reference.pdf
- Community (Facebook group): https://www.facebook.com/groups/1140890122094049

Requires **ESP-IDF v6.1** or newer. Targets: classic **ESP32** (VGA, composite, PS/2, DAC) and **ESP32-S3** (TFT,
touch, I2S audio, Bluetooth input; tested on the Freenove ESP32-S3 Display FNK0104S and FNK0115Q). Only components
shipped with ESP-IDF are used.


## Installation

```
idf.py add-dependency "fdivitto/fabgl^2.0.0"
```

The command adds the dependency to `main/idf_component.yml`; the next build downloads the component into
`managed_components/`. Then require it in `main/CMakeLists.txt`:

```cmake
idf_component_register(SRCS "main.cpp" REQUIRES fabgl)
```

Or start from one of the apps (the registry publishes them as examples):

```
idf.py create-project-from-example "fdivitto/fabgl:SpaceInvaders"
```


## Hello world

```cpp
// main/main.cpp
#include "fabgl.h"

fabgl::VGA16Controller DisplayController;   // 16 colors, about 153 KB of frame buffer at 640x480

extern "C" void app_main()
{
  DisplayController.begin();
  DisplayController.setResolution(VGA_640x480_60Hz);

  fabgl::Canvas cv(&DisplayController);
  cv.clear();
  cv.drawText(10, 10, "Hello from FabGL2!");
}
```

Recommended `sdkconfig.defaults` (every app includes one):

```
CONFIG_IDF_TARGET="esp32"
CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240=y
CONFIG_COMPILER_OPTIMIZATION_PERF=y
CONFIG_FREERTOS_HZ=1000
CONFIG_ESP_MAIN_TASK_STACK_SIZE=8192
CONFIG_ESP_MAIN_TASK_AFFINITY_CPU1=y
CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1=n
# required by the PS/2 controller (ULP FSM program)
CONFIG_ULP_COPROC_ENABLED=y
CONFIG_ULP_COPROC_TYPE_FSM=y
CONFIG_ULP_COPROC_RESERVE_MEM=4096
```

The PS/2 controller runs a program on the ULP FSM coprocessor, so `CONFIG_ULP_COPROC_RESERVE_MEM` must be at least
2112 bytes. The build stops with an explicit error message if it is smaller.

Bluetooth LE keyboards and mice can replace the PS/2 devices with the same API: add the `sdkconfig.bluetooth` file of
this component to `SDKCONFIG_DEFAULTS` (NimBLE central with bonding, `CONFIG_FABGL_BLUETOOTH_INPUT=y`).

The apps with a `sdkconfig.defaults.esp32s3` file also build for ESP32-S3 (`idf.py set-target esp32s3 build flash`):
TFTTest, ChordFinder, SoundScope, GraphicalUserInterface, TouchUI, FileBrowser, BTKeyboardScanCodes, MacEmulator, PCEmulator, ZXSpectrum, MSX, CHIP8, Synth,
DrumMachine, FabBASIC, FabBASICRunner, CPUSimulator, AppleII, AtariST, CPC464, SongPlayer, VIC20, Freedoom, AnsiTerminal, NetworkTerminal,
Altair8800, MultitaskingCPM and SpaceInvaders.


## License

Copyright (c) 2019-2027 Fabrizio Di Vittorio. All rights reserved.

FabGL2 is released under the GNU General Public License v3 (GPL v3), see `LICENSE`. For a commercial license,
please contact fdivitto2013@gmail.com.
