# VIC20

Emulator of the **Commodore VIC-20** home computer: MOS 6502 CPU, VIC 6561 video and sound chip (PAL), two VIA
6522, memory expansions up to 35 KB, cartridges, joystick and an emulated disk drive. It includes 17 programs
and can download many more from the Internet.

## Screenshots

| | |
|:---:|:---:|
| ![Configuration screen: program list, RAM expansion, joystick, keyboard layout and downloads](screenshots/vic20_1.webp)<br>Configuration screen: program list, RAM expansion, joystick, keyboard layout and downloads | ![Popeye, one of the included games](screenshots/vic20_2.webp)<br>Popeye, one of the included games |
| ![A shoot'em up from the included programs](screenshots/vic20_3.webp)<br>A shoot'em up from the included programs | ![Tetris Plus](screenshots/vic20_4.webp)<br>Tetris Plus |

## Getting started

At boot the emulator copies the included programs into the `VIC20Store` directory (on the SD card if present,
otherwise on the internal SPIFFS partition) and shows the **configuration screen** (from top
to bottom; on TFT displays the program list is on the left and the rest on the right):

- **PROGRAMS**: the program list (the `VIC20Store` directory). Each program shows an icon (cassette = `.PRG`,
  cartridge = `.CRT`, folder), its name without the tags and, on the right, the RAM expansion it needs and the
  cartridge load address. Below the list, the storage in use (SD card or flash) and the free space
- **MACHINE**: RAM expansion, joystick emulation and keyboard layout
- the **RUN**, **LOAD**, **RESET** and **HARD RESET** buttons
- **DOWNLOAD**: the **AUTO** and **URL...** buttons

Select a program and press `Enter` (or double-click it, or press **LOAD**): the emulator sets the needed RAM
expansion, loads the program and runs it. Press `F12` to go back to the configuration screen at any time, and `F12`
(or `Esc`) again to return to the VIC-20. `Tab` moves the keyboard focus between the controls (cyan border); the tile
selectors and the keyboard layout change with the `Left` / `Right` keys.

## Configuration screen

| Control | Function |
|---|---|
| **HELP** (`F1`) | Shows the keyboard shortcuts |
| **RAM EXPANSION** | Unexpanded (`--`), 3K, 8K, 16K, 24K, 27K (24K+3K), 32K, 35K (32K+3K). Set automatically from the file name when a program is selected |
| **JOYSTICK** | *None*, *Cursor Keys* or *Mouse* (see below). Saved in the flash |
| **KEYBOARD** | Layout of the PS/2 keyboard (US, UK, DE, IT, ...). Saved in the flash |
| **RUN** (`F12`) | Runs (or resumes) the VIC-20 |
| **LOAD** | Loads and runs the selected program |
| **RESET** | Resets the VIC-20 (the cartridge stays inserted) |
| **HARD RESET** | Removes the cartridge and resets the VIC-20 |
| **AUTO** | Downloads from the Internet all the games listed in `main/progs/weblist.h` (about 90 games and cartridges from zimmers.net), with a progress bar. Asks for the WiFi network (list of the networks found) and password the first time |
| **URL...** | Downloads a single program: type the URL, the file name follows the last part of the URL and can be changed (see the naming rules below) |

In the program list, `Del` deletes the selected file or directory (asks a confirmation).

## Program files and naming rules

Programs are `.PRG` files (loaded in RAM and started with `RUN`) or `.CRT` files (cartridge images, inserted and
started with a reset). The **file name tells the emulator how to load the program**:

```
PROGNAME [EXP] [ADDRESS].EXT
```

| Part | Meaning |
|---|---|
| `PROGNAME` | Program name |
| `EXP` | RAM expansion needed: `3K`, `8K`, `16K`, `24K`, `27K`, `32K`, `35K`. Omit it for unexpanded programs |
| `ADDRESS` | Cartridges only: load address `20` (2000h), `40` (4000h), `60` (6000h) or `A0` (A000h, default) |
| `EXT` | `PRG` or `CRT` |

Examples: `Popeye 32K.PRG`, `Quikman 8K.PRG`, `Aggressor.CRT`.

Cartridges made of several ROM files: give all the parts the same name with a different address, for example
`Battlezone 60.CRT` and `Battlezone A0.CRT`; loading one of them loads all the parts.

You can also copy `.PRG` and `.CRT` files to the `VIC20Store` directory of the SD card from a PC.

Included programs: Arukanoido, Astro Panic, Blue Star, Dragonwing, Frogger07, Kweepout, Nibbler,
Omega Fury, Pooyan, Popeye, Pulse, Quikman, Spikes, Splatform, Tammerfors, Tank Battalion, Tetris+.

## Emulated disk drive

The VIC-20 sees the `VIC20Store` directory as disk drive **8**:

```
LOAD "$",8          (directory)
LIST
LOAD "NAME",8
SAVE "NAME",8
```

## Keys while the VIC-20 runs

| PC key | VIC-20 key / action |
|---|---|
| `F12` | Back to the configuration screen |
| `Esc` | RUN/STOP |
| `Home` | CLR/HOME |
| `Backspace` | INST/DEL |
| `Delete` | RESTORE |
| Left `Win` | CBM (Commodore key) |
| `F1` ... `F8` | F1 ... F8 |
| `^` | Up arrow |
| `_` | Left arrow |
| `~` | Pi |
| `Left Alt` + `A` / `S` / `W` / `Z` | Move the screen left / right / up / down (to center it on the monitor) |

### Joystick

| Joystick mode | Move | Fire |
|---|---|---|
| None | `Right Alt` + cursor keys | `Right Alt` + `Space`, right `Ctrl` or `Menu` |
| Cursor Keys | Cursor keys | `Space`, right `Ctrl` or `Menu` |
| Mouse | Move the mouse | Any mouse button |

Many games wait for the fire button on their title screen: with *Cursor Keys* press `Space`. `Space` works as the fire
button and as the VIC-20 space bar at the same time, right `Ctrl` and `Menu` only as the fire button. Games played with
the VIC-20 cursor keys need the joystick set to *None*.

## What it demonstrates

- The emulated chips of the library: `fabgl::MOS6502` CPU, `fabgl::MOS6561` VIC (video and audio), `fabgl::VIA6522`
  and `fabgl::IECDrive` (IEC serial bus drive on the SD card folder); the app wires them in `main/src/machine.cpp`
- Rendering an emulated video chip on a `fabgl::VGAController` frame buffer or, on ESP32-S3, on a TFT display shared with
  the user interface (`fabgl::ScanlineView`, see `fabgl::MOS6561::show()`)
- A themed GUI (`uiApp`, `uiStyle`): a `uiFileBrowser` with custom painted items (`onPaintItem`), `uiTileSelector`,
  `uiStepper`, `uiProgressBar`, styled dialogs and message boxes (`uiAppProps::dialogStyleClasses`); settings saved
  with `fabgl::Preferences`
- HTTP and HTTPS downloads with `fabgl::Downloader` and the WiFi setup dialog of `fabgl::WiFiManager` (see the TLS
  memory settings in `sdkconfig.defaults`)

## Hardware

ESP32:

- VGA output (default pins)
- Audio output on GPIO25
- PS/2 keyboard on port 0, optional PS/2 mouse on port 1
- Optional SD card (TTGO VGA32 slot)

ESP32-S3 with PSRAM, a TFT display (480x320 or 800x480), I2S audio and a Bluetooth keyboard: see below.

## ESP32-S3

The same app runs on an ESP32-S3 with a TFT display, I2S audio and a Bluetooth (BLE) keyboard and mouse: select the target
in the build command (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)); `sdkconfig.defaults.esp32s3` is
then applied automatically. Tested on the Freenove ESP32-S3 Display FNK0104S (480x320, ES8311 codec, SD card on SDMMC).
The build supports the FNK0115Q (800x480) too, not tested yet.

- The VIC-20 pixels are twice as wide as high: on 480x320 the picture is 440x284, exactly two display pixels for each VIC-20
  pixel. On 800x480 it is enlarged to the height of the display
- The configuration screen uses the whole display, with the program list on the left and the main keys on the right
- An SD card that can't be mounted is not formatted: the programs go to the internal flash
- The touch screen is not used

## Build

The app ships a `partitions.csv` (3 MB application + SPIFFS).
See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#VIC20).
