# CHIP8

Emulator of **CHIP-8**, **SUPER-CHIP 1.1** and **XO-CHIP**, the small virtual machines of the late 1970s (COSMAC VIP)
and of the HP-48 calculators, still used today for homebrew games. The 104 programs of the
[Chip8 Community Archive](https://github.com/JohnEarnest/chip8Archive) (all released under Creative Commons 0) are
included in the firmware, grouped by kind and ready to run: no SD card is needed. More programs can be added from the
SD card. It is a good starting point to learn how an emulator works: the whole interpreter (`fabgl::CHIP8`, in the
library) is under 800 lines.

## Screenshots

| | |
|:---:|:---:|
| ![The program list, grouped by kind](screenshots/chip8_1.webp)<br>The program list, grouped by kind | ![Octoma (XO-CHIP, 4 colors)](screenshots/chip8_2.webp)<br>Octoma (XO-CHIP, 4 colors) |
| ![Piper (CHIP-8)](screenshots/chip8_3.webp)<br>Piper (CHIP-8) | ![The Binding of COSMAC (XO-CHIP)](screenshots/chip8_4.webp)<br>The Binding of COSMAC (XO-CHIP) |

## Hardware

- ESP32 board with VGA output, PS/2 keyboard (a PS/2 mouse is optional: it drives the menus) and audio on GPIO 25
  (TTGO VGA32 pins). PSRAM is not needed. When no PS/2 device answers at boot, a Bluetooth (BLE) keyboard and mouse
  are used instead.
- ESP32-S3 with a TFT display (480x320 or 800x480), I2S audio and a Bluetooth keyboard (see the ESP32-S3 section below).
- Optional: a Bluetooth LE gamepad (D-pad or left stick, buttons A, B, X, Y).
- Optional: an SD card (FAT) with more programs (`.ch8`, `.sc8`, `.xo8`...).

## Usage

At boot the app shows the program list, grouped by kind (the programs added on the SD card are in **My Programs**).
The details panel shows the platform, author, year, speed and the keys used by the program, with a short description
and instructions. Choose a program with the cursor keys or the mouse and press `Enter` (or **Run**).

| Key | Command |
|---|---|
| `Enter` | Run the selected program |
| `F2` | Edit the selected program. An included program can't be changed: the app proposes to edit a copy of it |
| `Ins` | New: add a program of the SD card |
| `F5` | Clone: edit a copy of the selected program, included or not |
| `Del` | Remove the selected program (SD card programs only) |
| `F3` | Files: browse the SD card (copy, rename, delete...) |
| `F4` | Keys: the keyboard and gamepad mapping |

While a program runs, `F12` or `Esc` opens the **menu**:

| Item | Function |
|---|---|
| **Continue** | Back to the program |
| **Restart Program** | Restarts the program (also `F11`) |
| **Speed** | Instructions executed per frame (60 frames per second): raise it if the program is too slow, lower it if it is too fast. Not saved |
| **Keys** | The keyboard and gamepad mapping |
| **Back to the Programs** | Back to the program list |
| **Restart Emulator** | Restarts the ESP32 |

When a program stops (an invalid instruction, or SUPER-CHIP `00FD` exit) the menu opens by itself and says why.
The screen border shows the buzzer: it changes color while the program sounds (like the Octo IDE).

## Keyboard and gamepad

The 16 keys of the CHIP-8 hex keypad are mapped by position on the left of the PC keyboard:

| CHIP-8 keypad | PC keys |
|---|---|
| `1 2 3 C` | `1 2 3 4` |
| `4 5 6 D` | `Q W E R` |
| `7 8 9 E` | `A S D F` |
| `A 0 B F` | `Z X C V` |

Most programs move with the keypad keys `5`, `8`, `7`, `9` (up, down, left, right: `W`, `S`, `A`, `D` on the PC
keyboard) and act with `6` and `4`. You don't need them: the cursor keys and the gamepad are translated to the keypad keys of
each program, shown in the details (**Move**: the keypad keys of the cursor keys, **Buttons**: the keypad keys of
`Space` and `Ctrl`). Cursor keys or D-pad / left stick = move, `Space` or gamepad A = button A, `Ctrl` or `Alt` or
gamepad B = button B, `Enter` or gamepad X = button X, gamepad Y = button Y. A few programs also use other keypad keys
(numbered menus, text games): press them on the keypad keys above. The positions are the same on every keyboard
layout.

## Included programs

All the programs of the Chip8 Community Archive (Creative Commons 0, mostly written for the Octojam game jams with
the Octo language), by many authors: each one shows its author, year and event in the details.

| Group | Programs |
|---|---|
| Arcade | Bad Kaiju Ju, Black Rainbow, Br8kout, Chicken Scratch, Danm8ku, Dino Run, Dodge, down8, Flight Runner, Flutter By, Ghost Escape, Horsey Jump, Mato8, Mr Worm, Octo Party Mix!, Octopeg, Octovore, Outlaw, Piper, Sens8tion, SK8 H8 1988, Slippery Slope, Snake, Snek, Space Racer, Spacejam!, Sub-Terr8nia, Super Octogon, Super Pong, Super Square, Sw8 Copter, Turnover '77, Wonky Pong |
| Action & Adventure | Carbon8, Cave Explorer, DVN8, Eaty The Alien, Glitch Ghost, Into The GarlicScape, Kesha Was Niiinja, Knight, Octoma, Rockto, Skyward, Super NeatBoy, The Binding of COSMAC |
| Puzzles & Strategy | Chipcross, ChipWar, Civiliz8n, Fuse, Horse World Online, Knumber Knower, Masquer8, Mastermind, Mini Lights Out, Octo Rancher, Ordinary Idle Garden, RPS, Spock Paper Scissors, T8NKS, Tank!, TOMB STON TIPP, Ultimate Tic-tac-toe, WDL |
| Stories & RPG | 8CE Attourny (discs 1, 2, 3), An Evening to Die For, Business Is Contagious, Expedition., Grad School Simulator 2014, Kesha Was Biird, Kesha Was Bird, Octo: a Chip 8 Story, Pet Dog, Red October V |
| Music & Rhythm | jub8 (songs 1 to 6), Super Octo Track XO, Tick |
| Demos & Toys | 1D Cellular Automata, Chipquarium, Mondri8, Nokia 3310 Template, Octojam 1 to 10 Title, Pumpkin 'Dreess' Up, Truck Simul8or |
| Tools & Languages | Applejak, Bulb, Octo paint, Squad |

Each program runs with the speed, colors and interpreter behaviors ("quirks") given in the archive. The programs are
in `main/programs/` (one header per program) and `main/programs.h` (list and settings), generated by
`tools/make_programs.py` from a copy of the archive:

```
git clone https://github.com/JohnEarnest/chip8Archive
python3 tools/make_programs.py chip8Archive
```

## Programs on the SD card

**New** (`Ins`) adds a program: choose the file on the SD card, its platform, speed and keys. **Clone** (`F5`) makes a
copy of the selected program, for example to change the speed, the keys or the colors of an included one: the copy goes in
**My Programs** and uses the included program as long as its **Program** field is empty. The programs added are
saved in `/SD/chip8confs.txt`, one program per line with `tag value` pairs (values with spaces between double quotes):

| Tag | Meaning |
|---|---|
| `desc` | Title shown in the list |
| `rom` | Program file, relative to the SD card root |
| `plat` | `chip8` (default), `schip` or `xochip` |
| `ipf` | Speed: instructions per frame (default 15 for CHIP-8, 30 for SUPER-CHIP, 1000 for XO-CHIP) |
| `quirks` | Interpreter behaviors that are on (default: the ones of the platform, `-` = none): `v` VF reset by 8XY1/2/3, `s` shifts on VX, `l` FX55/FX65 leave I, `j` BXNN jump, `c` clip sprites, `w` wait for the vertical blank after DXYN |
| `colors` | Six hex RGB colors: background, plane 1, plane 2, both planes, border, border while the buzzer sounds |
| `pad` | Hex keypad keys of up, down, left, right, A, B, X, Y (default `5,8,7,9,6,4,1,C`) |
| `group` | Group in the list (default `user` = My Programs) |
| `author`, `year`, `event`, `info`, `howto` | Shown in the details |

Example:

```
desc "My Game" rom games/mygame.ch8 plat schip ipf 30 pad 5,8,7,9,6,4,1,C
```

The included programs can't be edited or removed.

## Notes

- Emulated: the CHIP-8 instruction set, SUPER-CHIP 1.1 (128x64 high resolution, scrolling, big font, 16x16 sprites,
  persistent flags), XO-CHIP (64 KB of memory, two bit planes with 4 colors, audio patterns with pitch, long `I`
  load, register ranges), the delay and sound timers, the quirks of the different interpreters.
- The screen is 128x64 pixels (64x32 in low resolution, each pixel doubled): on VGA (640x480) each pixel is 5x5 VGA
  pixels, with a border around it.
- The sound is a 1 bit pattern played at the XO-CHIP pitch (a square wave for CHIP-8 and SUPER-CHIP programs).

## ESP32-S3

The same app runs on an ESP32-S3 with a TFT display, I2S audio and a Bluetooth (BLE) keyboard and gamepad (for example
the Freenove ESP32-S3 Display FNK0104S, 480x320, and FNK0115Q, 800x480; same build): select the target in the build
command (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)); `sdkconfig.defaults.esp32s3` is then applied
automatically. The CHIP-8 screen is enlarged by the largest integer factor that fits the display (3 on 480x320, 6 on
800x480).

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#CHIP8).
