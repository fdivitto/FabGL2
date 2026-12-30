# FabGL Emulator

A macOS app that runs FabGL and its apps on the Mac, without an ESP32 board: for debugging, and to try the
library and the apps before building the hardware.

The app opens with a list of the apps (with their README and a screenshot): choose one and press **Run**. The
app runs in a window that acts as its VGA monitor, with sound, PS/2 keyboard and mouse, SD card, WiFi and serial
console.

The library and the apps are compiled from their original sources (`components/fabgl/src`,
`apps/<Category>/<Name>/main`): nothing is copied or changed for the emulator.

## Download

[FabGL_Emulator_macOS.zip](https://www.fabglib.org/FabGL_Emulator_macOS.zip) (macOS 13 or newer, Apple silicon and Intel), also linked from the
[documentation](https://www.fabglib.org). Unzip it and move "FabGL Emulator" to Applications.

The app is signed ad hoc, not notarized: the first time macOS refuses to open it. Right-click it and choose **Open**,
or open System Settings ▸ Privacy & Security and press **Open Anyway** (or run
`xattr -dr com.apple.quarantine "/Applications/FabGL Emulator.app"`).

## Build

Requirements: macOS 13 or newer, Xcode command line tools, CMake 3.24+ (Ninja optional). No other libraries.

```sh
Extras/FabGLEmulator/build.sh        # output: build_emulator/FabGL Emulator.app
Extras/FabGLEmulator/build.sh -r     # build and run
Extras/FabGLEmulator/build.sh -p FabGL_Emulator_macOS.zip   # universal build (build_emulator_dist), packed for distribution
```

or with CMake directly:

```sh
cmake -S Extras/FabGLEmulator -B build_emulator -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build_emulator
open "build_emulator/FabGL Emulator.app"
```

`tools/build_docs.sh` runs the `-p` build and puts the zip into the documentation site (`docs/html`), next to the
tutorial PDF.

All the apps are included, grouped by category as in the `apps/` folder, except the composite video ones (they need a composite video monitor: not emulated). The apps driven from the serial console (keyboard and mouse diagnostics) open it when they start.

## Using it

| Key / menu | Action |
|---|---|
| Keyboard | PS/2 keyboard (Option = Alt, right Option = AltGr; F13 = Print Screen, F14 = Scroll Lock, F15 = Pause, Help = Insert) |
| Click on the screen | captures the mouse (when the app enabled a PS/2 mouse) |
| ⌘ (Command) | releases the mouse; ⌘ shortcuts are never sent to the board |
| Board ▸ Reset (⇧⌘R) | restarts the board |
| Board ▸ Power Off (⌘.) | stops the board and goes back to the apps |
| Board ▸ Save Screenshot (⌘S) | saves the picture as PNG (4:3) |
| View ▸ Serial Console (⌘K) | UART0: `printf` output, and input for the apps driven from the serial port |
| View ▸ 640 x 480 / 960 x 720, Sharp Pixels, Full Screen | monitor size and scaling |

- **SD card**: a folder of the Mac (default `~/Documents/FabGLEmulator/SD`, change it from the apps window).
  Put there the files the apps expect (e.g. the disk images of PCEmulator, the programs of VIC20). Formatting
  the SD card from an app does nothing.
- **NVS and SPIFFS**: `~/Library/Application Support/FabGLEmulator/<App>/` (`nvs.bin`, `spiffs/`). Delete the
  folder to reset the settings of an app. The WiFi network is shared by all the apps, as on a real board:
  `~/Library/Application Support/FabGLEmulator/wifi.bin`.
- **WiFi**: a scan finds one access point ("FabGL Emulator"); any SSID and password connect at once, with the IP
  address of the Mac. Sockets, HTTP/HTTPS downloads (libcurl, certificates of the system) and ping use the network
  of the Mac. SNTP does nothing: the clock of the Mac is already right.
- **Serial ports**: UART0 is the serial console. Other serial ports (e.g. the one of AnsiTerminal) are connected to a
  login shell of the Mac (`FABGL_EMU_SERIAL=console` sends them to the console instead).
- `esp_restart()` restarts the board.

## How it works

Every app is built as its own executable (the "board", in `FabGL Emulator.app/Contents/MacOS/boards`), linked
with the FabGL library and a host implementation of the parts of ESP-IDF that FabGL uses (`hal/`):

- **FreeRTOS** on threads: tasks, queues, semaphores, notifications, timers, critical sections shared with the
  emulated interrupts; a new task with a higher priority runs before its creator continues, like on the ESP32.
- **I2S + DMA**: the library builds its DMA descriptor chains as on the ESP32; a device thread walks them at the
  pixel clock programmed in the I2S/APLL registers. I2S1 (VGA) goes to the monitor, which decodes the sync signals
  through the GPIO matrix (TTGO VGA32 wiring) and shows the visible area; I2S0 (DAC) goes to the speaker, mixed with the values written directly to the DAC. The
  `out_eof` interrupts run the handlers of the library, so direct scanline drawing and frame timing behave like on
  the board.
- **PS/2**: the `PS2Controller` (a ULP program on the ESP32) is replaced by emulated keyboard and mouse devices that
  answer the commands of the drivers; `Keyboard` and `Mouse` run unchanged.
- **Storage**: `/SD` and `/spiffs` paths are translated to the host folders; NVS is a file.
- **Network**: WiFi events are simulated, `esp_http_client` uses libcurl, ping uses an ICMP socket.

The app and the board share memory (`common/emulink.h`: frames, audio, input events) and the board's stdin/stdout
are the serial console. A board that crashes doesn't take the app down: the monitor shows why it stopped.

### Headless runs (tests)

A board runs without the app too, for automated tests:

```sh
FABGL_EMU_SCREENSHOT=/tmp/shot.png FABGL_EMU_EXIT_AFTER=5000 FABGL_EMU_KEYS=$'hello\n' \
  "build_emulator/FabGL Emulator.app/Contents/MacOS/boards/GraphicalUserInterface"
```

| Variable | Meaning |
|---|---|
| `FABGL_EMU_SCREENSHOT` | file where the picture is saved (PNG) at exit |
| `FABGL_EMU_EXIT_AFTER` | exit after these milliseconds |
| `FABGL_EMU_KEYS` | keys typed 1.5 s after boot (newline = Enter, ESC, TAB, backspace, `~U ~D ~L ~R` arrows, `~1`..`~=` F1..F12, `~Ac` key c with left ALT, `~W` wait 1 s) |
| `FABGL_EMU_SD` | SD card folder |
| `FABGL_EMU_DATA` | NVS/SPIFFS folder (the WiFi network is saved there too, not shared) |
| `FABGL_EMU_SERIAL` | `shell` (default) or `console` for the serial ports other than UART0 |
| `FABGL_EMU_MIC` | audio file (WAV, AIFF, M4A...) heard by the microphone instead of the one of the Mac |
| `FABGL_EMU_WAIT_DEBUGGER` | wait for a debugger to attach before starting |

### Debugging an app

Open the board executable in Xcode or lldb (`lldb build_emulator/boards/<Name>`); the `build_emulator/boards`
folder holds the same executables with symbols. Breakpoints work in the library and in the app code.

## Limits

- Timing is not cycle accurate: the code runs at the speed of the Mac, much faster than on the ESP32.
- Memory is not limited like on the ESP32 (out-of-memory paths are not exercised).
- No Bluetooth (BLE-MIDI is disabled), no composite video, no I2C/SPI devices (DS3231, MCP23S17, touch screens).
