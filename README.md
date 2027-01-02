# FabGL2

**Graphics, audio, GUI and retro-computing library for the ESP32, as a native ESP-IDF component**

[![Component Registry](https://components.espressif.com/components/fdivitto/fabgl/badge.svg)](https://components.espressif.com/components/fdivitto/fabgl)
[![ESP-IDF](https://img.shields.io/badge/ESP--IDF-6.1%2B-E7352C)](https://github.com/espressif/esp-idf)
[![Target](https://img.shields.io/badge/target-ESP32%20%7C%20ESP32--S3-2E8B57)](#hardware)
[![License](https://img.shields.io/badge/license-GPL%20v3-1F6FEB)](#license)
[![Docs](https://img.shields.io/badge/docs-fabglib.org-F28C28)](https://www.fabglib.org)

**[Documentation](https://www.fabglib.org)** &nbsp;·&nbsp; **[Tutorial (PDF)](docs/tutorial/FabGL2_Tutorial.pdf)** &nbsp;·&nbsp; **[FabBASIC manual (PDF)](docs/fabbasic/FabBASIC_Manual.pdf)** ([Italiano](docs/fabbasic/FabBASIC_Manuale.pdf)) &nbsp;·&nbsp; **[CPU Simulator manual (PDF)](docs/cpusimulator/CPUSimulator_Manual.pdf)** ([Italiano](docs/cpusimulator/CPUSimulator_Manuale.pdf)) &nbsp;·&nbsp; **[SongPlayer tutorial (PDF)](docs/songplayer/SongPlayer_Tutorial.pdf)** ([Italiano](docs/songplayer/SongPlayer_Tutorial_it.pdf)) &nbsp;·&nbsp; **[FabTouch reference (PDF)](docs/fabtouch/FabTouch_Reference.pdf)** &nbsp;·&nbsp; **[Try it on your Mac](https://www.fabglib.org/FabGL_Emulator_macOS.zip)** &nbsp;·&nbsp; **[Web Flasher](https://www.fabglib.org/flasher/)** &nbsp;·&nbsp; **[Facebook group](https://www.facebook.com/groups/1140890122094049)** &nbsp;·&nbsp; **[Screenshots](#screenshots)** &nbsp;·&nbsp; **[Apps](#apps)** &nbsp;·&nbsp; **[Quick start](#using-fabgl2-in-your-project)** &nbsp;·&nbsp; **[Migrating from FabGL 1.x](docs/MIGRATION.md)**

FabGL2 turns an ESP32 into a complete retro-computing and embedded-UI platform: VGA and PAL/NTSC composite video output, PS/2 and Bluetooth (BLE) keyboard and mouse input, a multi-channel sound engine with a polyphonic synthesizer and a drum machine, a windowed graphical user interface, a touch user interface (FabTouch), a sprite and game engine, an ANSI/VT terminal, the FabBASIC scripting language and CPU emulators (8080, Z80, 6502, 65C02, 8086, 80286, 68000).

FabGL2 is the successor of FabGL 1.x. It is a pure [ESP-IDF](https://github.com/espressif/esp-idf) component, requires **ESP-IDF v6.1 or newer** and no longer depends on Arduino.

- **API documentation and user guide:** [www.fabglib.org](https://www.fabglib.org) (sources of the guide in [docs/guide](docs/guide))
- **Tutorial (PDF):** [FabGL2 Tutorial](docs/tutorial/FabGL2_Tutorial.pdf): installation on macOS, Windows and Linux, a tour of the library and of the apps, complete applications step by step (sources in [docs/tutorial](docs/tutorial), built by `tools/build_tutorial.py`)
- **FabBASIC manual (PDF):** [FabBASIC Manual](docs/fabbasic/FabBASIC_Manual.pdf) (Italian translation: [Manuale FabBASIC](docs/fabbasic/FabBASIC_Manuale.pdf)), for the [FabBASIC](apps/Developing/FabBASIC) IDE app: a tutorial (programming in BASIC on the board, from the first `print` to games, web servers and sensors) and the complete reference of the language and of every command, each with an example
- **CPU Simulator manual (PDF):** [CPU Simulator Manual](docs/cpusimulator/CPUSimulator_Manual.pdf) (Italian translation: [Manuale CPU Simulator](docs/cpusimulator/CPUSimulator_Manuale.pdf)), for the [CPUSimulator](apps/Developing/CPUSimulator) app: how to use it, an assembly course and the reference of the instructions of the 6502, 65C02, 8080, Z80, 8086, 80286 and 68000
- **SongPlayer tutorial (PDF):** [SongPlayer Tutorial](docs/songplayer/SongPlayer_Tutorial.pdf) (Italian translation: [Tutorial di SongPlayer](docs/songplayer/SongPlayer_Tutorial_it.pdf)), for the [SongPlayer](apps/Music/SongPlayer) app: practicing with a song, mixer, effects, playing live, and a MIDI player in your own program
- **FabTouch reference (PDF):** [FabTouch Reference](docs/fabtouch/FabTouch_Reference.pdf): every class of the touch user interface, with an example and its picture
- **Try it on your Mac:** [FabGL Emulator](https://www.fabglib.org/FabGL_Emulator_macOS.zip) (macOS 13 or newer, Apple silicon and Intel) runs the apps on the Mac, with no board: VGA monitor, sound, keyboard, mouse, SD card and network. See [Extras/FabGLEmulator](Extras/FabGLEmulator/README.md) (first launch, build from source)
- **Web Flasher:** [install the apps from the browser](https://www.fabglib.org/flasher/) (Chrome or Edge, Web Serial): connect an ESP32 or ESP32-S3 board with USB, pick an app, press Install. No ESP-IDF needed
- **Community:** [Facebook group](https://www.facebook.com/groups/1140890122094049): questions, news and projects made with FabGL2 (bugs: [GitHub issues](https://github.com/fdivitto/FabGL2/issues))
- **Migrating from FabGL 1.x:** [docs/MIGRATION.md](docs/MIGRATION.md)

If you find FabGL2 useful, you can support its development through [GitHub Sponsors](https://github.com/sponsors/fdivitto).


## Screenshots

All the pictures are taken from the apps included in this repository, running on a TTGO VGA32 board, on an ESP32-S3 board, in the FabGL Emulator, or drawn on a computer by the same code (click a picture to open its app).

| | |
|:---:|:---:|
| [![FabGL Synth: 8-voice polyphonic synthesizer with resonant filter, arpeggiator and BLE-MIDI](apps/Music/Synth/screenshots/synth_2.webp)](apps/Music/Synth)<br>**FabGL Synth**: 8-voice polyphonic synthesizer with resonant filter, arpeggiator and BLE-MIDI | [![FabGL Drum: drum machine with 32 step sequencer, song mode and 8 kits](apps/Music/DrumMachine/screenshots/drummachine_1.webp)](apps/Music/DrumMachine)<br>**FabGL Drum**: drum machine with 32 step sequencer, song mode and 8 kits |
| [![ChordFinder: chord recognition with the microphone, with chord charts](apps/Music/ChordFinder/screenshots/chordfinder_1.webp)](apps/Music/ChordFinder)<br>**ChordFinder**: chord recognition with the microphone, with chord charts (ESP32-S3) | [![SoundScope: spectrum analyzer, tuner and waveform display](apps/Music/SoundScope/screenshots/soundscope_1.webp)](apps/Music/SoundScope)<br>**SoundScope**: spectrum analyzer, tuner and waveform display (ESP32-S3) |
| [![SongPlayer: MIDI files and Amiga modules with a mixer](apps/Music/SongPlayer/screenshots/songplayer_2.webp)](apps/Music/SongPlayer)<br>**SongPlayer**: MIDI files and Amiga modules, with a mixer | [![SongPlayer: the page for live performances](apps/Music/SongPlayer/screenshots/songplayer_3.webp)](apps/Music/SongPlayer)<br>SongPlayer: the page for live performances |

| | |
|:---:|:---:|
| [![Freedoom: the Doom engine with the free game data](apps/Games/Freedoom/screenshots/freedoom_1.webp)](apps/Games/Freedoom)<br>**Freedoom**: the Doom engine with the free game data | [![Freedoom: playing the first level](apps/Games/Freedoom/screenshots/freedoom_3.webp)](apps/Games/Freedoom)<br>Freedoom: playing the first level |
| [![IBM PC/XT emulator: Windows 3.0](apps/Emulators/PCEmulator/screenshots/pcemulator_4.webp)](apps/Emulators/PCEmulator)<br>IBM PC/XT emulator: Windows 3.0 | [![IBM PC/XT emulator: the launcher](apps/Emulators/PCEmulator/screenshots/pcemulator_1.webp)](apps/Emulators/PCEmulator)<br>IBM PC/XT emulator: the launcher |
| [![IBM PC/XT emulator: GEOS 2.0](apps/Emulators/PCEmulator/screenshots/pcemulator_6.webp)](apps/Emulators/PCEmulator)<br>IBM PC/XT emulator: GEOS 2.0 | [![IBM PC/XT emulator: Flight Simulator in CGA](apps/Emulators/PCEmulator/screenshots/pcemulator_7.webp)](apps/Emulators/PCEmulator)<br>IBM PC/XT emulator: Flight Simulator in CGA |
| [![Macintosh emulator: System 6.0.8 on a 30 MB hard disk](apps/Emulators/MacEmulator/screenshots/macemulator_1.webp)](apps/Emulators/MacEmulator)<br>Macintosh emulator: System 6.0.8 on a 30 MB hard disk (FabGL Emulator) | [![Macintosh emulator: II in a Mac running ProDOS](apps/Emulators/MacEmulator/screenshots/macemulator_5.webp)](apps/Emulators/MacEmulator)<br>Macintosh emulator: II in a Mac (an Apple II emulator) running ProDOS (FabGL Emulator) |
| [![Atari ST emulator: ST BASIC](apps/Emulators/AtariST/screenshots/atarist_2.webp)](apps/Emulators/AtariST)<br>Atari ST emulator: ST BASIC (FabGL Emulator) | [![Atari ST emulator: MIDI Master Drummer](apps/Emulators/AtariST/screenshots/atarist_4.webp)](apps/Emulators/AtariST)<br>Atari ST emulator: MIDI Master Drummer by David Snow (FabGL Emulator) |
| [![ZX Spectrum emulator: a game loaded from tape](apps/Emulators/ZXSpectrum/screenshots/zxspectrum_3.webp)](apps/Emulators/ZXSpectrum)<br>ZX Spectrum emulator: a game loaded from tape | [![ZX Spectrum emulator: the 128K start menu](apps/Emulators/ZXSpectrum/screenshots/zxspectrum_1.webp)](apps/Emulators/ZXSpectrum)<br>ZX Spectrum emulator: the 128K start menu |
| [![Amstrad CPC 464 emulator: Locomotive BASIC](apps/Emulators/CPC464/screenshots/cpc464_1.webp)](apps/Emulators/CPC464)<br>Amstrad CPC 464 emulator: Locomotive BASIC (FabGL Emulator) | [![Amstrad CPC 464 emulator: Sorcerers](apps/Emulators/CPC464/screenshots/cpc464_3.webp)](apps/Emulators/CPC464)<br>Amstrad CPC 464 emulator: Sorcerers by Salva Cantero (GPL 3.0) |
| [![MSX emulator: X-Spelunker by Santi Ontañón](apps/Emulators/MSX/screenshots/msx_1.webp)](apps/Emulators/MSX)<br>MSX emulator: X-Spelunker by Santi Ontañón (GPL 3.0) | [![MSX emulator: Edelweiss, a MegaROM](apps/Emulators/MSX/screenshots/msx_3.webp)](apps/Emulators/MSX)<br>MSX emulator: Edelweiss by Manuel Martinez Torres (MIT), a MegaROM |
| [![Apple II emulator: Meteor Storm](apps/Emulators/AppleII/screenshots/appleii_1.webp)](apps/Emulators/AppleII)<br>Apple II emulator: Meteor Storm, an included game | [![Apple II emulator: 80 columns and MouseText](apps/Emulators/AppleII/screenshots/appleii_4.webp)](apps/Emulators/AppleII)<br>Apple II emulator: 80 columns and MouseText |
| [![CHIP-8 emulator: the program list](apps/Emulators/CHIP8/screenshots/chip8_1.webp)](apps/Emulators/CHIP8)<br>CHIP-8 emulator: 104 included programs, grouped by kind | [![CHIP-8 emulator: Octoma](apps/Emulators/CHIP8/screenshots/chip8_2.webp)](apps/Emulators/CHIP8)<br>CHIP-8 emulator: Octoma (XO-CHIP, 4 colors) |
| [![Commodore VIC-20 emulator: configuration screen](apps/Emulators/VIC20/screenshots/vic20_1.webp)](apps/Emulators/VIC20)<br>Commodore VIC-20 emulator: configuration screen | [![Commodore VIC-20 emulator: Popeye](apps/Emulators/VIC20/screenshots/vic20_2.webp)](apps/Emulators/VIC20)<br>Commodore VIC-20 emulator: Popeye |
| [![Graphical user interface with the dark theme](apps/LibraryFeatures/GraphicalUserInterface/screenshots/graphicaluserinterface_3.webp)](apps/LibraryFeatures/GraphicalUserInterface)<br>Graphical user interface with the dark theme | [![Standard GUI controls](apps/LibraryFeatures/GraphicalUserInterface/screenshots/graphicaluserinterface_2.webp)](apps/LibraryFeatures/GraphicalUserInterface)<br>Standard GUI controls |
| [![Touch user interface: FabTouch on an 800x480 display](apps/LibraryFeatures/TouchUI/screenshots/touchui_1.webp)](apps/LibraryFeatures/TouchUI)<br>**FabTouch**, the touch user interface, on an 800x480 display | [![FabTouch: controls for numbers, theme Porcelain](apps/LibraryFeatures/TouchUI/screenshots/touchui_2.webp)](apps/LibraryFeatures/TouchUI)<br>FabTouch: controls for numbers, theme Porcelain |
| [![FabBASIC: the IDE with menus, code editor and Immediate pane](apps/Developing/FabBASIC/screenshots/fabbasic_1.webp)](apps/Developing/FabBASIC)<br>FabBASIC: the IDE with menus, code editor and Immediate pane | [![FabBASIC: Mandelbrot set](apps/Developing/FabBASIC/screenshots/fabbasic_3.webp)](apps/Developing/FabBASIC)<br>FabBASIC: the Mandelbrot set example |
| [![CPU Simulator: a Z80 program step by step](apps/Developing/CPUSimulator/screenshots/cpusimulator_1.webp)](apps/Developing/CPUSimulator)<br>CPU Simulator: a Z80 program step by step | [![CPU Simulator: 68000, amber screen](apps/Developing/CPUSimulator/screenshots/cpusimulator_3.webp)](apps/Developing/CPUSimulator)<br>CPU Simulator: 68000, amber screen |
| [![Altair 8800 emulator running CP/M 2.2](apps/Emulators/Altair8800/screenshots/altair8800_3.webp)](apps/Emulators/Altair8800)<br>Altair 8800 emulator running CP/M 2.2 | [![Serial VT/ANSI terminal: configuration dialog](apps/InputOutput/AnsiTerminal/screenshots/ansiterminal_2.webp)](apps/InputOutput/AnsiTerminal)<br>Serial VT/ANSI terminal: configuration dialog |


## Features

- **Video output**
  - VGA, with 2, 4, 8, 16 or 64 colors and resolutions up to 1280x768, configurable through Linux-style modelines
  - VGA text-only mode (80 columns, 16 colors) with a very small memory footprint
  - Direct scanline rendering (VGADirectController) for demanding real-time graphics
  - PAL/NTSC color composite video, generated by the internal DAC
  - TFT displays (16 or 65536 colors, SPI ST7796 or 16 bit RGB panels) on ESP32-S3 boards (work in progress, tested on the Freenove ESP32-S3 Display FNK0104S and FNK0115Q)
- **Graphics**: lines, rectangles, ellipses, paths, bitmaps, fixed and variable-width fonts, scrolling, double buffering and an unlimited number of sprites with collision detection
- **Input**: PS/2 keyboard (with international layouts) and PS/2 mouse, handled by the ULP coprocessor, or Bluetooth LE keyboards, mice and touchpads with the same API (build option); FT6336 and GT911 capacitive touch screens (ESP32-S3 TFT boards)
- **Audio**: multi-channel sound engine with sine, square, triangle, sawtooth and noise generators and sampled sounds, mixed to a mono output through the DAC, sigma-delta modulation or I2S (ES8311 codec or I2S amplifier, ESP32-S3), plus a polyphonic synthesizer (ADSR envelope and resonant low-pass filter per voice), a drum machine engine, and players of MIDI files (SoundFont instruments) and Amiga modules
- **Graphical user interface**: overlapping windows, mouse support and a rich set of controls (buttons, text edits, check boxes, combo boxes, list boxes, sliders, progress bars, knobs, toggle switches, level and led bars, graphs, an on-screen piano keyboard, etc.), plus ready-made InputBox dialogs and a dark theme (`uiDarkTheme`)
- **Touch user interface**: FabTouch, a lightweight alternative to the windows for touch screens, which works with a mouse and a keyboard too: antialiased pages that scroll under the finger, six themes, gauges, wheels, dialogs, text fields with an on-screen keyboard, charts and long lists, on touch displays and on VGA monitors
- **Terminal**: ANSI/VT100 compatible terminal with VT52, ADM-3A, ADM-31, Hazeltine 1500, Osborne I and Kaypro emulations, plus FabGL-specific sequences for graphics, sound and GPIO
- **Scripting**: FabBASIC, a structured BASIC without line numbers (`sub`/`function` with local variables, structures, modern loops) with graphics, sprites, sound, files, network commands (web server, MQTT, language models on Ollama or any OpenAI compatible server), usable as the scripting language of an application, plus a code editor control with syntax coloring (`uiCodeEditor`) and an IDE app ([FabBASIC](apps/Developing/FabBASIC), manual: [FabBASIC Manual](docs/fabbasic/FabBASIC_Manual.pdf), [in Italian](docs/fabbasic/FabBASIC_Manuale.pdf))
- **Emulation**: Intel 8080, Zilog Z80, MOS 6502 and 65C02, Intel 8086/80286 (with the 8087/80287 math coprocessor) and Motorola 68000 CPU cores and several peripheral chips, used by the Altair 8800, Multitasking CP/M, Apple II, VIC-20, ZX Spectrum, Amstrad CPC 464, MSX, Atari ST, IBM PC and Macintosh apps, plus a CHIP-8, SUPER-CHIP and XO-CHIP interpreter (CHIP8 app)
- **Utilities**: serial port, UART stream, I2C, DS3231 real-time clock, MCP23S17 GPIO expander, file browser (SPIFFS and SD card), NVS preferences, WiFi, HTTP, TCP and ICMP helpers, web server, MQTT and LLM clients

Drawing primitives are queued and executed during the vertical retrace, so no flickering is visible (except when double buffering is used or background drawing is explicitly disabled). If the queue cannot be emptied within one retrace, processing continues at the next one.


## Hardware

FabGL2 runs on ESP32 revision 1 or later (target `esp32`, see [**Compatible Boards**][Boards]) and on ESP32-S3 boards with a TFT display (target `esp32s3`, see [ESP32 or ESP32-S3](#esp32-or-esp32-s3)). On the classic ESP32:

- **VGA** requires a simple resistor DAC: three 270 Ohm resistors for 8 colors, or six resistors for 64 colors.
- **Composite video** requires no external components (a 5 MHz low-pass filter may improve the picture).
- **PS/2** keyboard and mouse connect to the ESP32 GPIOs; see the schematics of the compatible boards for the interface circuit.

Default pins (as on the TTGO VGA32 board), used by all the apps:

| Signal | GPIO |
|---|---|
| VGA Red (MSB, LSB) | 22, 21 |
| VGA Green (MSB, LSB) | 19, 18 |
| VGA Blue (MSB, LSB) | 5, 4 |
| VGA HSync, VSync | 23, 15 |
| PS/2 port 0 (keyboard) CLK, DATA | 33, 32 |
| PS/2 port 1 (mouse) CLK, DATA | 26, 27 |
| Audio output (DAC) | 25 (23 with composite video, sigma-delta) |
| Composite video output | 25 |


## Requirements

- ESP-IDF **v6.1** or newer (tested with v6.1.1)
- ESP32 or ESP32-S3 target

FabGL2 uses only components included in ESP-IDF: no third-party library is required.


## Repository layout

```
components/fabgl/       the FabGL2 ESP-IDF component (CMakeLists.txt, Kconfig, idf_component.yml, README.md, src/)
apps/                   ESP-IDF projects of the apps: apps/<Category>/<Name> (Emulators, Games, Music, InputOutput, LibraryFeatures, Developing)
docs/                   Doxygen configuration, migration guide and generated documentation
tools/                  font, image and WAV converters, build_apps.sh, clean_apps.sh
Extras/                 BASIC programs for the terminal and PC emulator apps
```


## Using FabGL2 in your project

FabGL2 is published on the [ESP Component Registry](https://components.espressif.com/components/fdivitto/fabgl). Add it to your project with:

```
idf.py add-dependency "fdivitto/fabgl^2.0.0"
```

The command writes the dependency into `main/idf_component.yml`; the next build downloads the component into
`managed_components/`. Then require it in `main/CMakeLists.txt`:

```cmake
# main/CMakeLists.txt
idf_component_register(SRCS "main.cpp" REQUIRES fabgl)
```

To start from one of the apps instead of an empty project:

```
idf.py create-project-from-example "fdivitto/fabgl:SpaceInvaders"
```

To use a local copy of this repository (for example to modify the library), point the dependency to it with
`override_path` in `main/idf_component.yml`:

```yaml
dependencies:
  fdivitto/fabgl:
    version: "^2.0.0"
    override_path: "/path/to/FabGL2/components/fabgl"
```

A minimal program:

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

The PS/2 controller runs a program on the ULP FSM coprocessor, so `CONFIG_ULP_COPROC_RESERVE_MEM` must be at least 2112 bytes. The build stops with an explicit error message if it is smaller.

### Bluetooth keyboard and mouse

Bluetooth LE keyboards, mice and keyboards with touchpad can replace the PS/2 devices without changing the application: add `components/fabgl/sdkconfig.bluetooth` to the defaults (new sdkconfig) and put the device in pairing mode, it is paired and reconnected automatically. Bluetooth takes internal RAM that large VGA frame buffers need (640x480 16 colors gets about half of the screen). See "Keyboard and mouse" in the User Guide.

```sh
rm sdkconfig
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;<path to components/fabgl>/sdkconfig.bluetooth" build flash
```


## Building the apps

To try the apps without building them, install them from the browser with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/) (Chrome or Edge).

Every folder under `apps/` that contains an `sdkconfig.defaults` file is a standalone ESP-IDF project:

```
. $IDF_PATH/export.sh
cd apps/Games/SpaceInvaders
idf.py build flash monitor
```

Each app takes the library from its `main/idf_component.yml`: inside this repository `override_path` selects the
local `components/fabgl`. To build an app copied outside the repository, remove the `override_path` line (the
component is then downloaded from the registry) or change it to the path of your `components/fabgl`.

### ESP32 or ESP32-S3

The chip an app is built for is the ESP-IDF *target*; display, input and sound follow from it. The
`sdkconfig.defaults` of every app sets `CONFIG_IDF_TARGET="esp32"`, so a plain `idf.py build flash` builds for the
classic ESP32 (VGA, PS/2, DAC: TTGO VGA32, Olimex ESP32-SBC-FabGL...), as before.

The apps with a `sdkconfig.defaults.esp32s3` file also run on ESP32-S3 boards with a TFT, touch screen,
I2S audio, SD card and Bluetooth LE keyboard and mouse. They are tested on the Freenove ESP32-S3 Display FNK0104S (built-in 4"
480x320 touch display, ES8311 codec) and FNK0115Q (5" 800x480 RGB touch panel, NS4168 amplifier): the same build runs on
both, the board is detected at startup (`fabgl::Board`) and its pins are the defaults, as the TTGO VGA32 pins are the ESP32 defaults: TFTTest, ChordFinder and SoundScope (ESP32-S3 only), GraphicalUserInterface, TouchUI, FileBrowser, BTKeyboardScanCodes, MacEmulator, PCEmulator, ZXSpectrum, MSX, CHIP8, Synth, DrumMachine, SongPlayer and FabBASIC.
ChordFinder and SoundScope need a microphone: the FNK0104S has it, the FNK0115Q needs an external one (not tested).
AppleII, AtariST, CPC464, VIC20, Freedoom, FabBASICRunner, CPUSimulator, AnsiTerminal, NetworkTerminal, Altair8800, MultitaskingCPM and SpaceInvaders run on ESP32-S3 too: they are tested only on the FNK0104S.
With the `esp32s3` target ESP-IDF applies `sdkconfig.defaults` and then `sdkconfig.defaults.esp32s3`.
Select the target in the same command that builds and flashes, inside the app folder:

```
idf.py set-target esp32s3 build flash      # ESP32-S3 (TFT)
idf.py set-target esp32 build flash        # classic ESP32 (VGA, PS/2)
```

Changing the target recreates `build/` and `sdkconfig` from the defaults of the new target; after that a plain
`idf.py build flash` keeps the selected target. The other apps build only for the classic ESP32.

### Building several apps

To build several apps at once (each one for the target of its `sdkconfig.defaults`):

```
tools/build_apps.sh                # all apps
tools/build_apps.sh Emulators/     # the apps of one category
```

To remove all the files generated by the builds (`build/`, `sdkconfig`, ...), for example after changing an
`sdkconfig.defaults` file:

```
tools/clean_apps.sh                # all apps (-k keeps sdkconfig, -n shows what would be removed)
tools/clean_apps.sh Emulators/     # the apps of one category
```


## Apps

The [apps folder](apps/README.md) and each category folder have a README with an overview. Every app has its own
README with the purpose of the demo, what it demonstrates, the required hardware and
how to use it (commands, keys, disk images...):

### [Emulators](apps/Emulators)

Retro computers emulated on the ESP32 with the CPU cores and peripheral chips of the library: launchers, disk images on SD card, downloads from the Internet.

| App | Description |
|---|---|
| [Altair8800](apps/Emulators/Altair8800) | Altair 8800 emulator (i8080/Z80) running CP/M 1.4, 2.2, 3, Altair BASIC and DOS from the included disk images |
| [AppleII](apps/Emulators/AppleII) | Apple II Plus, IIe and IIe Enhanced emulator (6502/65C02, Disk II, 80 columns, up to 1 MB) with a free ROM and 12 free programs included; disk images (dsk, po, woz...) from the SD card or the Internet, your own ROMs |
| [AtariST](apps/Emulators/AtariST) | Atari ST emulator (68000 faster than the original, YM2149 sound, mouse, color or monochrome monitor) with the free EmuTOS included, original TOS downloaded on request; floppy and hard disk images, MIDI through USB or GPIO (prototype, requires PSRAM) |
| [CPC464](apps/Emulators/CPC464) | Amstrad CPC 464 emulator (Z80, Gate Array and CRTC emulated microsecond by microsecond, AY-3-8912 sound) starting in Locomotive BASIC, with 17 free games and programs included; CDT/TZX tapes and SNA snapshots from the SD card, the ROM is downloaded on request |
| [CHIP8](apps/Emulators/CHIP8) | CHIP-8, SUPER-CHIP and XO-CHIP emulator with the 104 public domain programs of the Chip8 Community Archive included, grouped by kind (games, stories, music, demos, tools); BLE gamepad |
| [MacEmulator](apps/Emulators/MacEmulator) | Apple Macintosh 128K/512K/Plus emulator (68000, floppy and hard disk images with disk swap, sound, mouse) running the original System software up to 6.0.8 (requires PSRAM, SD card and a Macintosh ROM image) |
| [MSX](apps/Emulators/MSX) | MSX1 emulator (Z80, TMS9918A video, AY-3-8910 sound) with the free C-BIOS and 7 free games included; cartridge images (plain and MegaROM) from the SD card, optional MSX-BASIC BIOS and cassettes |
| [MultitaskingCPM](apps/Emulators/MultitaskingCPM) | Up to 12 concurrent CP/M 3 compatible Z80 sessions, with WiFi, telnet and ping |
| [PCEmulator](apps/Emulators/PCEmulator) | IBM PC/XT emulator (8086 or 80286, optional 8087/80287 coprocessor, CGA/Hercules or VGA) running DOS, Windows 3.0 and 3.1 (Standard Mode on the 80286), ELKS, GEM... (requires PSRAM and SD card) |
| [VIC20](apps/Emulators/VIC20) | Commodore VIC-20 emulator with included games, cartridges and Internet downloads |
| [ZXSpectrum](apps/Emulators/ZXSpectrum) | Sinclair ZX Spectrum 48K/128K emulator (Z80, AY-3-8912 sound, Kempston joystick) loading TAP/TZX tapes and SNA/Z80 snapshots from the SD card, Sinclair ROMs and 19 original demos and games included |

### [Games](apps/Games)

Complete games: sprites and collision detection, sampled sounds, joystick and mouse input, a game drawn line by line without a frame buffer, and Doom.

| App | Description |
|---|---|
| [ClassicRacer](apps/Games/ClassicRacer) | Two-player retro racing game (keyboard, mouse or joystick) |
| [ElMuro](apps/Games/ElMuro) | Brick-breaker game rendered line by line with `VGADirectController` |
| [Freedoom](apps/Games/Freedoom) | Doom (PrBoom engine) with the Freedoom game data: VGA (65536 colors on the TFT displays), keyboard and mouse, sound effects and OPL2 music |
| [SpaceInvaders](apps/Games/SpaceInvaders) | Arcade shoot-'em-up game with sprites and sampled sounds |

### [Music](apps/Music)

Musical instruments and sound effects built on SoundGenerator: polyphonic synthesizer, drum machine, chord recognition, sound analysis, player of MIDI files and modules, songs and retro sound chip effects.

| App | Description |
|---|---|
| [ChordFinder](apps/Music/ChordFinder) | Real time chord recognition with the microphone: jazz chord symbols, metronome, chord charts exported to PDF, MusicXML and text, touch interface in four languages (ESP32-S3 only) |
| [DrumMachine](apps/Music/DrumMachine) | Sample based drum machine in the LinnDrum / LM Drum style: 16 instruments, faders, 32 step sequencer, song mode, 32 patterns, 8 kits (acoustic, TR-808, TR-909, CR-78, LM-1, LM-2, DMX style), user WAV sounds from SD card |
| [SongPlayer](apps/Music/SongPlayer) | Player of MIDI files (SoundFont instruments) and Amiga modules: mixer with volume, mute, solo, reverb, chorus and filter for every track, tempo and key, page for live performances with parts, lyrics and set list, touch interface |
| [Songs](apps/Music/Songs) | Songs written as text strings, played with a software ADSR sound chip |
| [SoundChipSimulator](apps/Music/SoundChipSimulator) | Catalog of retro sound effects (ADSR envelope + frequency sweep) |
| [SoundScope](apps/Music/SoundScope) | Spectrum analyzer (bars, line, sonogram, cascade, harmonics), tuner for synthesizers, guitar and bass, and waveform display (scope, envelope, phase) with the microphone, touch interface in four languages (ESP32-S3 only) |
| [Synth](apps/Music/Synth) | 8-voice polyphonic synthesizer with ADSR, resonant ladder filter (with envelope), LFO, arpeggiator with latch and 64 presets, played from the PS/2 keyboard or a Bluetooth MIDI keyboard |

### [Input/Output](apps/InputOutput)

Terminals, files and network: serial and telnet terminals, a file manager for SD card and SPIFFS, WiFi and HTTP/HTTPS downloads.

| App | Description |
|---|---|
| [AnsiTerminal](apps/InputOutput/AnsiTerminal) | Serial VT/ANSI terminal with on-screen configuration (emulations, fonts, resolutions, serial parameters) |
| [FileBrowser](apps/InputOutput/FileBrowser) | File manager for SPIFFS and SD card (dark theme), with WiFi setup and HTTP/HTTPS downloads |
| [NetworkTerminal](apps/InputOutput/NetworkTerminal) | WiFi command shell with SSH and telnet clients, ping and network scan |

### [Library features](apps/LibraryFeatures)

Small programs focused on one part of the library (display controllers, graphics, sprites, GUI, terminal, keyboard and mouse, sound, video modes, board test): good starting points for your own code.

| App | Description |
|---|---|
| [Audio](apps/LibraryFeatures/Audio) | Multi-channel sound mixer GUI (dark theme): waveform generators and sampled sounds |
| [BTKeyboardScanCodes](apps/LibraryFeatures/BTKeyboardScanCodes) | Shows the raw scancodes of a Bluetooth LE keyboard (PS/2 keyboard emulation) |
| [BTMouseStudio](apps/LibraryFeatures/BTMouseStudio) | Bluetooth LE mouse and touchpad diagnostics on the serial console |
| [CollisionDetection](apps/LibraryFeatures/CollisionDetection) | Sprites and pixel-precise collision detection with `Scene` |
| [CompositeBaseExample](apps/LibraryFeatures/CompositeBaseExample) | PAL/NTSC composite video test screen with mode selection |
| [DirectVGA](apps/LibraryFeatures/DirectVGA) | Minimal direct scanline rendering with `VGADirectController` |
| [DoubleBuffer](apps/LibraryFeatures/DoubleBuffer) | Double-buffered animation benchmark (balls, polygons, sprites, FPS) |
| [GraphicalUserInterface](apps/LibraryFeatures/GraphicalUserInterface) | Tour of the GUI with a modern dark flat theme: windows, all the controls (knobs, faders, pads, step grid, code editor, menu bar...), dialogs, timers |
| [HardwareTest](apps/LibraryFeatures/HardwareTest) | Board test (dark theme): colors, keyboard, sound, SD card, GPIOs, MCP23S17, WiFi |
| [InputBox](apps/LibraryFeatures/InputBox) | Ready-made dialogs: messages, menus, text input, progress bars, file selector, WiFi wizard |
| [KeyboardScanCodes](apps/LibraryFeatures/KeyboardScanCodes) | Shows the raw PS/2 keyboard scancodes |
| [KeyboardVirtualKeys](apps/LibraryFeatures/KeyboardVirtualKeys) | Shows the virtual keys and ASCII codes generated by the keyboard, for each layout |
| [LoopbackTerminal](apps/LibraryFeatures/LoopbackTerminal) | Terminal connected to itself, to try the escape sequences from the keyboard |
| [ModelineStudio](apps/LibraryFeatures/ModelineStudio) | Find and tune VGA modelines from the serial console |
| [MouseOnScreen](apps/LibraryFeatures/MouseOnScreen) | Mouse pointer, cursor shapes and drawing with the mouse |
| [MouseStudio](apps/LibraryFeatures/MouseStudio) | PS/2 mouse diagnostics on the serial console |
| [SimpleTerminalOut](apps/LibraryFeatures/SimpleTerminalOut) | Terminal output showcase: colors, styles, graphics, animations |
| [SimpleTextTerminalOut](apps/LibraryFeatures/SimpleTextTerminalOut) | The same showcase with the text-only VGA controller |
| [Sprites](apps/LibraryFeatures/Sprites) | The simplest sprite example, with the supported bitmap formats |
| [TerminalCharSet](apps/LibraryFeatures/TerminalCharSet) | Shows the terminal character set with codes |
| [TFTTest](apps/LibraryFeatures/TFTTest) | ESP32-S3 TFT display test: controller speed, colors, orientation, touch screen and BLE mouse pointer |
| [TouchUI](apps/LibraryFeatures/TouchUI) | Tour of FabTouch, the touch user interface: seven pages with all its controls (buttons, gauges, wheels, dialogs, text fields with on-screen keyboard, charts, lists) and six themes, on VGA and touch displays |

### [Developing](apps/Developing)

Programming on the board: a CPU simulator to learn assembly, FabBASIC, a structured BASIC with its IDE (code editor, Immediate pane, help, examples), and a runner that starts a BASIC program at power on.

| App | Description |
|---|---|
| [CPUSimulator](apps/Developing/CPUSimulator) | CPU simulator to learn assembly: 6502, 65C02, 8080, Z80, 8086, 80286 and 68000 programs assembled while you type, run step by step (also backwards) or at any speed, with registers, flags, stack and memory always on the screen |
| [FabBASIC](apps/Developing/FabBASIC) | IDE with a code editor with syntax coloring and a structured BASIC (no line numbers): graphics, sprites, sound, SD card, network |
| [FabBASICRunner](apps/Developing/FabBASICRunner) | Runs a FabBASIC program at power on, without the editor (Snaker, the snake game); shows how to load it from the SD card and give the program the SD card and WiFi |


## Building the documentation

The documentation (API reference, User Guide and one page per app) is generated with
[Doxygen](https://www.doxygen.nl), Graphviz and Python 3 (on macOS: `brew install doxygen graphviz`):

```
tools/build_docs.sh          # regenerate docs/html (fails on Doxygen warnings)
tools/build_docs.sh -z       # also create build_docs/fabgl-docs-<version>.zip
tools/build_docs.sh -s       # then preview it on http://localhost:8000
```

The content of `docs/html` is the www.fabglib.org site. On macOS the script also builds the FabGL Emulator app (universal) and
puts it into the site as `FabGL_Emulator_macOS.zip` (`-n` skips it).

The tutorial PDF (`docs/tutorial/FabGL2_Tutorial.pdf`, copied into the site by Doxygen) is generated from the HTML
chapters in `docs/tutorial/src` with Google Chrome and poppler (on macOS: `brew install poppler imagemagick`):

```
tools/build_tutorial.py      # run it before tools/build_docs.sh
```

The FabBASIC manual (`docs/fabbasic/FabBASIC_Manual.pdf`) is generated the same way, from the tutorial chapters in
`docs/fabbasic/tutorial` and the reference sources in `docs/fabbasic/reference`, together with its Italian translation
(`docs/fabbasic/FabBASIC_Manuale.pdf`, sources in `docs/fabbasic/it`, same files and names). The script compiles every program
of the manual and of the app examples with the interpreter (and runs the ones with a printed output, comparing it),
and fails when a command of the interpreter has no entry in the reference or is missing from the help of the IDE
app. `tools/build_docs.sh` refuses to run when the manual is older than the FabBASIC sources:

```
tools/build_basic_docs.py           # after every change of FabBASIC, before tools/build_docs.sh
tools/build_basic_docs.py --check   # only check the programs, the reference and the help
```

The Italian manual must follow the English one: when an English chapter or reference file changes, the build fails
until the same change is made in `docs/fabbasic/it`; then `tools/build_basic_docs.py --translated` records the English
sources the translation corresponds to.

The manuals of the CPU Simulator (`docs/cpusimulator/CPUSimulator_Manual.pdf` and, in Italian, `CPUSimulator_Manuale.pdf`) work in
the same way, with the sources in `docs/cpusimulator` and `docs/cpusimulator/it`. The script assembles the programs of
the manual with the assembler of the app and executes them with the CPU cores of the library:

```
tools/build_cpusim_docs.py           # after every change of the CPU Simulator, before tools/build_docs.sh
tools/build_cpusim_docs.py --check   # only check the programs and the instructions
```

The tutorials of SongPlayer (`docs/songplayer/SongPlayer_Tutorial.pdf` and, in Italian, `SongPlayer_Tutorial_it.pdf`) are built from
`docs/songplayer` and `docs/songplayer/it` by `tools/build_songplayer_docs.py`, with the same rule for the translation.

The FabTouch reference (`docs/fabtouch/FabTouch_Reference.pdf`) is made by `tools/build_touch_docs.py` from the comments in
`components/fabgl/src/touch` and the texts in `docs/fabtouch/reference`. It needs a C++ compiler: the examples are compiled for the
computer, and draw their own pictures. Run it after every change of FabTouch.


## License

Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>

Copyright (c) 2019-2027 Fabrizio Di Vittorio. All rights reserved.

FabGL2 is released under the GNU General Public License v3 (GPL v3). For a commercial license, please contact fdivitto2013@gmail.com.

**Please do not remove the copyright notice or the name of the original author from the FabGL apps (e.g. from screens and dialogs), including in derived works based on the apps.**


[Donations]: https://github.com/fdivitto/FabGL/wiki/Donations
[Boards]: https://github.com/fdivitto/FabGL/wiki/Boards
