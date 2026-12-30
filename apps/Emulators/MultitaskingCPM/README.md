# MultitaskingCPM

A **multitasking, multi-session CP/M 3** compatible system. Up to 12 independent Z80 machines run at the same time,
each one with its own screen, and you switch between them with the function keys. Every session runs a CP/M 3
compatible BDOS and CCP reimplemented in C++, with files stored as normal files on the SD card or on the internal
flash (SPIFFS).

## Screenshots

| | |
|:---:|:---:|
| ![System information (info command) of the first session](screenshots/multitaskingcpm_1.webp)<br>System information (info command) of the first session | ![The built-in commands (help)](screenshots/multitaskingcpm_2.webp)<br>The built-in commands (help) |
| ![End of the command list and the directories of drive A](screenshots/multitaskingcpm_3.webp)<br>End of the command list and the directories of drive A | ![GORILLA.BAS, one of the included games](screenshots/multitaskingcpm_4.webp)<br>GORILLA.BAS, one of the included games |
| ![GORILLA.BAS: the game](screenshots/multitaskingcpm_5.webp)<br>GORILLA.BAS: the game |  |

## Getting started

At the first boot the system creates the drives and copies the included programs (this takes a while), then shows
the `A>` prompt. Type `HELP` for the list of the built-in commands.

```
A>HELP
A>LS BIN
A>CD DEMOS
A>MBASIC SOUND
```

At every boot each new session runs `PROFILE.SUB`, which sets the search path (`A:BIN;A:SDK`) and shows `INFO`.

## Sessions

| Key / command | Action |
|---|---|
| `F1` ... `F12` | Switch to session 1...12; a new session is created the first time its key is pressed |
| `TERM 0-11` | Switch to the specified session |
| `TERM AUX` | Start a new session connected to the serial port (TX = GPIO2, RX = GPIO34, 115200 8N1, XON/XOFF) |
| `TERM USB` | Start a new session connected to the USB serial port (use any terminal program on the PC) |
| `EXIT` | Close the current session (`EXIT n` closes session n) |

Each session needs about 20 KB of RAM: the number of sessions you can open depends on the free memory.

## Built-in commands

| Command | Description |
|---|---|
| `DIR` | Directory view |
| `LS` | Colored directory view |
| `CD` | Display or change the current directory (subdirectories are supported, e.g. `CD SDK`) |
| `ERA` (`ERASE`, `DELETE`, `DEL`, `RM`) | Remove one or more files |
| `REN` (`RENAME`) | Rename one or more files |
| `TYPE` (`CAT`) | Display a text file |
| `PATH` | Get or set the directories searched for programs |
| `MKDIR` (`MD`) / `RMDIR` | Create / remove a directory |
| `COPY` (`CP`) | Copy files |
| `INFO` / `DINFO` | System info / debug info (sessions, memory) |
| `EMU n` | Terminal emulation of the session (`EMU` alone lists them: ANSI, ADM 3A, ADM 31, Hazeltine 1500, Osborne, Kaypro, VT52, ANSI Legacy) |
| `KEYB xx` | Keyboard layout: `US`, `UK`, `DE`, `IT`, `ES`, `FR`, `BE`, `NO` |
| `WIFISCAN` | Scan the WiFi networks |
| `WIFI ssid password` | Connect to a WiFi network and save it. Example: `WIFI mynet mypass` |
| `WIFI` | Connect to the saved WiFi network, also when it was configured in another FabGL app |
| `PING host` | Ping a host. Example: `PING www.fabgl.com` |
| `TELNET host` | Telnet to a host. Example: `TELNET towel.blinkenlights.nl` |
| `FORMAT` | Erase the SPIFFS or SD card and restore the programs at the next boot |
| `REBOOT` | Restart the system |
| `HELP` (`?`) | Show the help |

`Ctrl+C` stops the running program (and `PING` / `TELNET`).

## Drives and included programs

| Drive | Location |
|---|---|
| A: | `driveA` directory on the SD card, or on SPIFFS if no SD card is present |
| B: | `driveB` directory (empty) |

Programs copied to drive A: at the first boot:

| Directory | Programs |
|---|---|
| `\` | `PROFILE.SUB` (startup script of each session) |
| `BIN` | CP/M 3 utilities: DATE, GET, PUT, SETDEF, SUBMIT, SHOW, PIP, ERASE, ED, DIR, DEVICE, TYPE, SAVE, RENAME, DUMP |
| `SDK` | MBASIC, MAC, RMAC, LINK, LIB, HEXCOM, GENCOM, ZSID, VDE (text editor) |
| `GAMES` | CATCHUM, GORILLA |
| `DEMOS` | BASIC programs that use the FabGL terminal sequences: BLINK, GPIOREAD, ADC, ADCVOLTS, SOUND, MOUSE, GRAPH, SPRITE (`CD DEMOS`, then `MBASIC SOUND`); `SAY.COM` text-to-speech with the sample texts `SPEECH1.TXT`...`SPEECH4.TXT` |

`SAY` speaks English text, phonemes in brackets, or a text file:

```
A>SAY Hello world
A>CD DEMOS
A>SAY SPEECH1.TXT
```

More programs (Turbo Pascal 3, SBASIC, LADDER, ZEXALL/ZEXDOC, GREP, DIFF, ...) are available in
`main/src/programs.h` but excluded when WiFi is enabled, to save flash space: comment out `#define HAS_WIFI` in
`main/src/defs.h` to include them (then run `FORMAT` so they are copied again).

To add your own programs, convert them with `xxd -i` and add them to the `programs[]` table in
`main/src/programs.h` (see the instructions at the top of that file), or copy them to the SD card directly from a
PC: the `driveA` and `driveB` directories are normal FAT directories.

## What it demonstrates

- The `fabgl::Z80` CPU core, running several virtual machines in separate FreeRTOS tasks
- A CP/M 3 compatible BDOS, BIOS and CCP implemented in C++ on top of the ESP-IDF file system
  (`fabgl::FileBrowser`, SD card or SPIFFS)
- Several `fabgl::Terminal` instances sharing one display, each with its own emulation, and terminals connected to
  the UART (`fabgl::SerialPort`)
- WiFi, ping and telnet from inside an emulated machine
- Reducing the default queue and stack sizes of the library to save RAM

## Hardware

- VGA output (default pins)
- PS/2 keyboard on port 0, optional PS/2 mouse on port 1 (used by `MOUSE.BAS`)
- Optional SD card (TTGO VGA32 slot: MISO = GPIO16 (2 on PICO-D4), MOSI = GPIO17 (12 on PICO-D4), CLK = GPIO14,
  CS = GPIO13)
- Optional audio on GPIO25 (`SOUND.BAS`, `SAY.COM`)

## ESP32-S3

The app also runs on ESP32-S3 boards with a TFT display. It is tested on the Freenove ESP32-S3 Display FNK0104S
(480x320); the Freenove FNK0115 (800x480) uses the same firmware, but it is not tested yet.

- Each session has 80x26 characters on 480x320 (font 6x12), and the largest font with at least 80x25 characters on
  bigger displays. The graphics commands of the terminal have 65536 colors, `TELNET` announces `xterm-256color`.
- The keyboard (and the mouse) are Bluetooth LE ones: put them in pairing mode the first time.
- The RAM of the sessions that doesn't fit in the internal memory goes to PSRAM (slower). About five or six sessions
  can be open.
- The sounds and the voice of `SAY.COM` come from the speaker of the board.
- `TERM USB` uses the USB port of the board, `TERM AUX` the UART connector (TX = GPIO43, RX = GPIO44). The log messages
  are turned off from that moment. On the FNK0115 both are the USB serial port.
- The BASIC demos are adapted to the size of the screen and to the pins of the board (output GPIO2, input GPIO3) when
  they are copied to drive A:. An SD card already used with an ESP32 board keeps the old ones: rename its `driveA`
  directory to have them copied again.
- An SD card that can't be read is not formatted: the drives are created in SPIFFS.
- Select the target in the build command (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)).

## Build

The app ships a `partitions.csv` (2 MB application + SPIFFS).
See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#MultitaskingCPM).
