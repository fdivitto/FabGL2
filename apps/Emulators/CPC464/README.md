# CPC464

Emulator of the **Amstrad CPC 464** (1984), the 64 KB home computer with a built-in cassette recorder. It starts like
the real one: the blue screen with yellow text, the copyright messages and the `Ready` prompt of **Locomotive BASIC 1.0**.

The Gate Array and the CRTC are emulated microsecond by microsecond, so the programs that change colours and screen mode
in the middle of the picture, scroll by hardware or draw over the border are shown correctly. The cassette recorder
reads tape images (`.cdt`, `.tzx`) from the SD card, at once or with the real signal, and records the programs you save.

Seventeen free programs are included in the firmware, so the app can be used without an SD card: the games Red
Planet, Sorcerers, Red Sea and The Wrath of the MCPC, the Amstrad Diagnostics, and twelve demos and games in BASIC
written for this app (see *Included programs* below).

## Screenshots

| | |
|:---:|:---:|
| ![Locomotive BASIC](screenshots/cpc464_1.webp)<br>Locomotive BASIC | ![Red Planet by Salva Cantero (GPL 2.0)](screenshots/cpc464_2.webp)<br>Red Planet by Salva Cantero (GPL 2.0) |
| ![Sorcerers by Salva Cantero (GPL 3.0)](screenshots/cpc464_3.webp)<br>Sorcerers by Salva Cantero (GPL 3.0) | ![Red Sea by Gameroid (GPL 3.0)](screenshots/cpc464_4.webp)<br>Red Sea by Gameroid (GPL 3.0) |
| ![Sombrero, an included BASIC program](screenshots/cpc464_5.webp)<br>Sombrero, an included BASIC program | ![Kaleidoscope, an included BASIC program](screenshots/cpc464_6.webp)<br>Kaleidoscope, an included BASIC program |
| ![The emulator menu (F12)](screenshots/cpc464_7.webp)<br>The emulator menu (F12) | |

## Hardware

- ESP32 board with VGA output, PS/2 keyboard (a PS/2 mouse is optional: it drives the emulator menu) and audio on
  GPIO 25 (TTGO VGA32 pins). The SD card is optional. The memory of the CPC and its picture are in the internal
  RAM, the ROM goes to the PSRAM when there is one.
- ESP32-S3 with a TFT display, I2S audio and a Bluetooth keyboard (see the ESP32-S3 section below).

## The ROM

The emulator needs the 32 KB ROM of the CPC 464 (operating system and Locomotive BASIC). It is copyrighted by Amstrad
and Locomotive Software, so it is **not** part of this repository nor of the firmware. There are two ways to get it:

- **Download**: when no ROM is found the emulator asks if you want to download it. Nothing is
  downloaded without your confirmation. The WiFi network is asked the first time. The file is saved in the internal
  flash, so no SD card is needed, and the emulator restarts in BASIC.
- **SD card**: answer **No** and copy the file, named `cpc464.rom` (32768 bytes: 16 KB of operating system followed by
  16 KB of BASIC), to the root of the SD card (FAT). This file is used in place of the downloaded one.

## Usage

Type BASIC programs, or press `F12` to open the **emulator menu** (keyboard or mouse):

| Item | Function |
|---|---|
| **Continue** | Back to the CPC (also `Esc`) |
| **Included Programs** | Inserts the tape of one of the included programs, resets the CPC and types `RUN"` |
| **Load Program and Run** | The same with a tape image (`.cdt`, `.tzx`) of the SD card; or loads a snapshot (`.sna`) |
| **Tape: ... - Insert** | Shows the inserted tape and its position; inserts another one without resetting the CPC |
| **Tape: PLAY key** | Presses or releases the PLAY key of the recorder (pressed by default) |
| **Tape: Rewind** / **Eject** | Rewinds or removes the tape |
| **Save Snapshot** | Saves the state of the CPC in a `.sna` file on the SD card |
| **Monitor** (`F11`) | Colour monitor (CTM 644) or green monitor (GT 65) |
| **Scan Lines** | Darker lines between those of the picture |
| **Border** | *Full*: the whole border, in an 800x600 video mode. *Small*: larger picture, 640x480 |
| **Joystick on the Keyboard** | The cursor keys become the joystick, left `Alt` and right `Ctrl` the fire button |
| **Keyboard Layout** | Layout of the PC keyboard |
| **Instant Tape Loading** | On: the blocks read by the ROM are loaded at once. Off: the signal of the tape is always played |
| **Fast Tape Loading** | On: the CPC runs as fast as it can while a tape is being read. Off: the times of the real computer, with the sound of the tape |
| **CRTC** | Type 0 (HD6845S, in most CPC 464) or type 1 (UM6845R): a few demos need one of them |
| **Brand** | Company name shown at power on, chosen by jumpers on the real board: Amstrad, Schneider, Orion, Awa, Solavox, Saisho, Triumph, Isp |
| **Reset CPC 464** | Resets the CPC |
| **Restart Emulator** | Restarts the ESP32 |

The settings are saved in the flash.

### Cassettes

**Load Program and Run** does everything. By hand, as on the real computer: insert the tape, type `RUN"` and press
`Enter`, then any key at *Press PLAY then any key*. `CAT` lists the files of the tape (`Esc` stops it).

Many games load their data with their own turbo loader: with **Instant Tape Loading** on, the parts read by the ROM
are immediate, the others use the real signal, with the emulation running as fast as it can: an ESP32 loads
more than twice as fast as the real computer (Red Planet takes less than a minute, Sorcerers about a minute and a half).
Meanwhile there is no sound and the picture is updated a few times per second.

`SAVE"name"` (press any key at *Press REC and PLAY*) appends the program to `CPCSAVE.CDT` in the root of the SD card. To
load it, insert that file as a tape.

### Printer

What the CPC prints (`PRINT #8,"text"`, `LIST #8`) is appended to `CPCPRINT.TXT` in the root of the SD card.

### Included programs

| Program | Author | License | Kind | Keys |
|---|---|---|---|---|
| Red Planet | Salva Cantero | GPL 2.0 | Arcade adventure in a space base | `O` `P` move, `Q` jump, `A` action, `Space` shoot |
| Sorcerers | Salva Cantero | GPL 3.0 | Duel of potions, one or two players | `W` `A` `S` `D`; second player `5` `1` `2` `3`; `H` pause |
| Red Sea | Gameroid | GPL 3.0 | Shooter | `O` `P` move, `Q` `A` gun, `Space` shoot |
| The Wrath of the MCPC | LambdaMikel | GPL 3.0 | Light cycles against the computer | Cursor keys (joystick) steer, `Space` teleport |
| Amstrad Diagnostics | Noel Llopis | MIT | Tests of RAM, ROM, keyboard and joystick | Shown on the screen |
| Colours, Sombrero, Kaleidoscope, Mandelbrot, Tunnel | Fabrizio Di Vittorio | GPL 3.0 | Graphics | |
| Sound Effects, Music Box, Piano | Fabrizio Di Vittorio | GPL 3.0 | Sound chip | Piano: shown on the screen |
| Clock | Fabrizio Di Vittorio | GPL 3.0 | Analogue clock with `EVERY` | |
| Snake, Breakout, Moon Landing | Fabrizio Di Vittorio | GPL 3.0 | Games | Cursor keys or joystick, `Space` |

The BASIC ones can be stopped with `Esc` twice and listed with `LIST`. [programs/README.md](programs/README.md) has the
repositories of the authors, the licenses and how to add a program.

## Keyboard

The symbols are typed as on the PC keyboard, whatever its layout: the emulator presses or releases the SHIFT of the CPC
when needed. The other keys:

| PC key | CPC |
|---|---|
| `Backspace` | DEL |
| `Delete` | CLR |
| `End`, `Insert`, left `Alt` | COPY (left `Alt` only when the joystick is off) |
| `Enter` | RETURN |
| `F1`..`F9`, `F10` | f1..f9, f0 |
| numeric keypad | f0..f9, f., small ENTER |
| `Esc` | ESC (twice to stop a BASIC program) |
| `F11` | Colour or green monitor |
| `F12` | Emulator menu |

`Ctrl` + `Shift` + `Esc` resets the CPC, `Ctrl` + keypad `Enter` types `RUN"`, as on the real computer.

## What is emulated

- Z80A at 4 MHz with the timing of the CPC: the Gate Array gives the memory to the CPU once every microsecond, so every
  instruction takes a whole number of microseconds.
- Gate Array: 27 colours, modes 0, 1, 2 and the undocumented mode 3, changes in the middle of a line, interrupts every 52
  lines synchronized with the vertical sync.
- CRTC 6845 type 0 and type 1: hardware scroll, overscan, split screens.
- AY-3-8912 sound chip (played in mono), PPI 8255, keyboard matrix, joystick, cassette motor and signal, printer port.
- Not emulated: disk drives, memory expansions and expansion ROMs, the light pen, the second joystick, the stereo output,
  the half character shifts made with the width of the horizontal sync.

On the VGA output the colours are approximated with the 64 colours of the board.

## ESP32-S3

The same app is built for an ESP32-S3 with a TFT display, I2S audio and a Bluetooth (BLE) keyboard: select the target in the
build command (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)); `sdkconfig.defaults.esp32s3` is then applied
automatically. The screen is shown by `fabgl::ScanlineView`, reduced when the panel is smaller than the picture. A BLE
gamepad drives the joystick (D-pad or left stick, buttons A and B = fire).

Tested on the Freenove ESP32-S3 Display FNK0104S (480x320): the included programs run at full speed. The picture is reduced to
480x288, or 480x318 with the small border (`F12` menu). Not tried on the FNK0115Q (800x480) yet.

## Building

```bash
idf.py -p <port> build flash
```

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#CPC464).
