# ZXSpectrum

Emulator of the **Sinclair ZX Spectrum 48K and 128K**: Z80 CPU, ULA video with per-line border colors, beeper,
AY-3-8912 sound chip (128K), memory paging (128K), Kempston joystick. It loads tapes (`.TAP`, `.TZX`) and snapshots
(`.SNA`, `.Z80`) from the SD card, saves snapshots and BASIC programs. The Sinclair ROMs are included, and so are 19
original demos and games (graphics, sound, AY music, games), ready to run from the menu without an SD card.

## Screenshots

| | |
|:---:|:---:|
| ![The ZX Spectrum 128K start menu](screenshots/zxspectrum_1.webp)<br>The ZX Spectrum 128K start menu | ![A BASIC program typed in 128 BASIC](screenshots/zxspectrum_4.webp)<br>A BASIC program typed in 128 BASIC |
| ![A game loaded from a TAP file: title screen](screenshots/zxspectrum_2.webp)<br>A game loaded from a TAP file: title screen | ![A game loaded from a TAP file: playing](screenshots/zxspectrum_3.webp)<br>A game loaded from a TAP file: playing |

## Hardware

- ESP32 board with VGA output, PS/2 keyboard (a PS/2 mouse is optional: it drives the emulator menu), SD card and audio on GPIO 25 (TTGO VGA32 pins). PSRAM is not needed:
  the Spectrum memory (48 KB or 128 KB) is in the internal RAM and the ROMs are in flash.
- ESP32-S3 with a TFT display (480x320 or 800x480), I2S audio and a Bluetooth keyboard (see the ESP32-S3 section below).

Copy the programs (`.tap`, `.tzx`, `.sna`, `.z80`) to the SD card (FAT). Without an SD card the emulator still runs
BASIC.

## Usage

At boot the emulator starts the model selected in the menu (128K by default; the choice is saved in the flash). Press `F12` to open the **emulator
menu** (keyboard or mouse):

| Item | Function |
|---|---|
| **Continue** | Back to the Spectrum (also `Esc`) |
| **Included Programs** | The demos and games included in the app (see below): the chosen one loads and runs by itself. A 128K program switches a 48K to the 128K for that run |
| **Load Program** | Selects a file on the SD card. A tape (`.tap`, `.tzx`) is inserted, the Spectrum is reset and the tape loads by itself (48K: `LOAD ""` is typed; 128K: *Tape Loader* is chosen). A snapshot (`.sna`, `.z80`) is loaded and runs at once; it switches the model if needed |
| **Tape: ... Play/Stop** | Shows the inserted tape and the current block; starts or stops it by hand |
| **Tape: Rewind** / **Eject** | Rewinds or removes the tape |
| **Save Snapshot (SNA)** | Saves the whole machine to a `.SNA` file in the root of the SD card |
| **Model** | ZX Spectrum 48K or 128K (resets the Spectrum, saved in the flash) |
| **Joystick** | *None*, *Kempston* (default), *Sinclair* (keys 6-0) or *Cursor* (keys 5-8, 0): the PC cursor keys and left `Alt` (fire) drive it. With *Kempston* the cursor keys still work as Spectrum cursor keys too |
| **Instant Tape Loading** | On: standard blocks are loaded at once through the ROM loader. Off: every block is played in real time |
| **Fast Tape Loading** | On: the emulation runs as fast as possible while the tape plays (sound muted) |
| **Keyboard Layout** | Layout of the PC keyboard (US, UK, DE, IT, ...) |
| **Reset Spectrum** | Resets the Spectrum (the tape stays inserted) |
| **Restart Emulator** | Restarts the ESP32 |

The tape plays by itself when a program reads it (also for loaders that don't use the ROM, such as turbo loaders in
TZX files) and stops when the program doesn't read it any more. Turbo and custom blocks are always played in real
time; with **Fast Tape Loading** they take a few seconds.

`SAVE` in BASIC appends the saved blocks to `ZXSAVE.TAP` in the root of the SD card (load them back with **Load
Program**).

## Included programs

Original programs by Fabrizio Di Vittorio, written in Sinclair BASIC (some with a small machine code routine) for this
emulator. Each one shows its author and FabGL2 at the bottom of the screen. They are in the firmware: **F12 >
Included Programs**.

| Program | Model | What it shows |
|---|---|---|
| Welcome | 48K | The FabGL2 logo, the character set, the colours |
| Colours | 48K | INK, PAPER, BRIGHT, FLASH, INVERSE, OVER, BORDER |
| Spirograph | 48K | Curves with PLOT, DRAW, SIN, COS |
| Mandelbrot | 48K | The Mandelbrot set in colour attributes |
| Beeper Melody | 48K | An original tune with BEEP and a note display |
| Sound Effects | 48K | Beeper effects (keys 1-6), a machine code noise routine |
| UDG Sprites | 48K | User defined graphics animated with PRINT AT |
| Snake | 48K | Game: eat the apples and grow (Q A O P or cursor keys) |
| Star Catcher | 48K | Game: catch the falling stars (O P or cursor keys) |
| Simon | 48K | Game: repeat the sequence of colours and tones (keys 1-4) |
| Breakout | 48K | Game: break every brick (O P or cursor keys) |
| Clock | 48K | Analogue clock timed by the FRAMES system variable (H M set the time) |
| Border Effects | 48K | Machine code that changes the border colour on every scan line (`Space` stops it) |
| 3D Cube | 48K | A rotating wireframe cube drawn with OVER 1 |
| PLAY Music | 128K | An original three-channel tune with PLAY |
| AY Sound Effects | 128K | The AY registers written by a machine code routine, shown live (keys 0-6) |
| AY Piano | 128K | A piano on the PC keyboard (A-K white keys, W E T Y U black keys, Z X octave) |
| RAM Disk | 128K | SAVE !, CAT !, LOAD !, ERASE ! on the 128K RAM disk |
| Rock Dodge | 128K | Game: dodge the falling rocks, AY effects and PLAY jingles (O P or cursor keys) |

The 48K programs run on the 128K too. The 128K programs write the AY registers through an 18 byte machine code
routine (`DI`, select, write, `EI`): about once a second the 128K ROM looks for the numeric keypad on the AY port
(register 14) during the frame interrupt and leaves register 14 selected, so `OUT 65533,reg: OUT 49149,value` in
BASIC may write the wrong register (also on a real 128K). The sources are in `programs/*.bas` (plain text, keywords in uppercase);
`tools/make_programs.py` tokenizes them into `main/programs.h` (`--taps <dir>` also writes `.tap` files, to load them
on other emulators or a real Spectrum):

```
python3 tools/make_programs.py --taps taps
```

## Keyboard

The PC keys type what they show: letters, digits and symbols are translated to the Spectrum keys, with SYMBOL SHIFT
or CAPS SHIFT when needed (`"` = SYMBOL SHIFT + P, `<` = SYMBOL SHIFT + R...). The Spectrum shift keys are on these
PC keys:

| PC key | Spectrum |
|---|---|
| `Shift` | CAPS SHIFT |
| `Ctrl`, right `Alt` | SYMBOL SHIFT |
| left `Alt` | SYMBOL SHIFT (joystick fire when a joystick is selected) |
| `Backspace`, `Del` | DELETE (CAPS SHIFT + 0) |
| `Esc` | BREAK (CAPS SHIFT + SPACE) |
| `Caps Lock` | CAPS LOCK (CAPS SHIFT + 2) |
| `Tab` | EXTEND MODE (CAPS SHIFT + SYMBOL SHIFT) |
| Cursor keys | Cursor keys (CAPS SHIFT + 5-8); also the joystick when one is selected (with *Sinclair* or *Cursor* only the joystick) |
| `F12` | Emulator menu |

On the 48K the BASIC keywords are typed with a single key, as on the real machine (`J` = `LOAD`, `P` = `PRINT`...):
see the keyword printed above each key in a picture of the Spectrum keyboard. The 128K BASIC editor accepts the
keywords typed letter by letter. On the 128K the start menu is driven with the cursor keys (up/down) and `Enter`.

## Notes

- Emulated: the Z80 (with the undocumented flags of the library core), the interrupt timing, the 48K and 128K
  memory maps, the screen with the border color changes of each line, FLASH, the beeper (EAR and MIC), the
  AY-3-8912 (128K, three tone channels, noise, envelope), the Kempston joystick, the tape signal (EAR input).
- Not emulated: memory contention, the floating bus, the +2A/+3 models (a `.Z80` snapshot of these runs as a 128K),
  the timing of the border inside a line (the border color changes once per line).
- The screen is shown in a 640x480 VGA mode: 320x240 Spectrum pixels (the 256x192 screen with a border of 32x24
  pixels) doubled.
- The ROMs (`main/roms.h`) are the 48K and 128K ROMs of the FUSE emulator distribution. Amstrad, owner of the
  Spectrum ROM copyrights, allows their distribution with emulators, but not their sale.

## ESP32-S3

The same app runs on an ESP32-S3 with a TFT display, I2S audio and a Bluetooth (BLE) keyboard (tested on the Freenove
ESP32-S3 Display FNK0104S, 480x320 with ES8311 codec, and FNK0115Q, 800x480 with NS4168 amplifier; same build): select
the target in the build command (see
[ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)); `sdkconfig.defaults.esp32s3` is then applied
automatically. The Spectrum screen is shown enlarged (2 times with the full border on the FNK0115Q, 1.5 times with
part of the border on the FNK0104S) or 1:1 with the full border: `F11` (or the **Display** menu item) switches between
the two. A BLE gamepad drives the joystick (D-pad or left stick, buttons A/B = fire).

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#ZXSpectrum).
