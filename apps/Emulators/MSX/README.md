# MSX

Emulator of an **MSX1** computer: Z80 CPU at 3.58 MHz, TMS9918A video chip (all the modes, 32 sprites with the fifth
sprite and collision flags), AY-3-8910 sound chip with the key click, 64 KB of RAM, two cartridge slots, keyboard
matrix and joystick port. It runs cartridge images (`.rom`, `.mx1`, `.mx2`) from the SD card, plain ROMs up to 64 KB and
MegaROMs up to 2 MB with the ASCII 8, ASCII 16, Konami and Konami SCC mappers.

Seven free MSX1 games are included in the firmware, so the app is playable without an SD card: X-Spelunker,
Tales of Popolon, Transball, XRacing, The Menace from Triton and Westen House by Santi Ontañón, Edelweiss by Manuel
Martinez Torres (see *Included games* below).

The BIOS is [C-BIOS](https://cbios.sourceforge.net), a free MSX BIOS written for emulators (BSD license, included
in the firmware): no copyrighted MSX ROM is needed to play cartridges. C-BIOS has no MSX-BASIC; a 32 KB MSX1 BIOS
with BASIC (not included) can be loaded from the SD card, and then cassette images (`.cas`) can be loaded too.

The video chip is `fabgl::TMS9918` of the library (with `fabgl::GraphicsAdapter`), ready for other machines built
around it (ColecoVision, Sega SG-1000...).

## Screenshots

| | |
|:---:|:---:|
| ![X-Spelunker by Santi Ontañón (GPL 3.0)](screenshots/msx_1.webp)<br>X-Spelunker by Santi Ontañón (GPL 3.0) | ![Westen House by Santi Ontañón (Apache 2.0)](screenshots/msx_2.webp)<br>Westen House by Santi Ontañón (Apache 2.0) |
| ![Edelweiss by Manuel Martinez Torres (MIT), a 160 KB MegaROM](screenshots/msx_3.webp)<br>Edelweiss by Manuel Martinez Torres (MIT), a 160 KB MegaROM | ![The emulator menu (F12)](screenshots/msx_4.webp)<br>The emulator menu (F12) |

## Hardware

- ESP32 board with VGA output, PS/2 keyboard (a PS/2 mouse is optional: it drives the emulator menu), SD card and
  audio on GPIO 25 (TTGO VGA32 pins). With no PS/2 device a Bluetooth LE keyboard is used. The MSX RAM and video RAM
  are in the internal RAM; the cartridge images of the SD card go to the PSRAM (without PSRAM only images that fit in
  the internal RAM, about 64 KB, can be loaded). The included games are read from the flash and need neither PSRAM
  nor SD card.
- ESP32-S3 with a TFT display (480x320 or 800x480), I2S audio and a Bluetooth keyboard (see the ESP32-S3 section below).

Copy the cartridge images (`.rom`, `.mx1`, `.mx2`) to the SD card (FAT).

## Usage

At boot C-BIOS shows its logo and starts the cartridges inserted in the previous session (without cartridges it
shows "No cartridge found"). Press `F12` to open the **emulator menu** (keyboard or mouse):

| Item | Function |
|---|---|
| **Continue** | Back to the MSX (also `Esc`) |
| **Included Games** | One of the seven included games: inserted in slot 1, the MSX is reset (it is inserted again at the next boot) |
| **Slot 1** / **Slot 2** | Shows the cartridge of the slot (name, size, mapper); selects a cartridge image on the SD card, inserts it and resets the MSX. The cartridges are inserted again at the next boot |
| **Slot 1: Change Mapper** | Another memory mapper for the cartridge of slot 1, when the one guessed from the image is wrong (the choice is saved) |
| **Eject Cartridges** | Removes both cartridges and resets the MSX |
| **Cassette** | Shows the inserted cassette image and how much has been read; selects a `.cas` file on the SD card |
| **Cassette: Rewind** / **Eject** | Rewinds or removes the cassette |
| **BIOS** | *C-BIOS* (built in) or a 32 KB MSX1 BIOS file of the SD card (resets the MSX, saved in the flash) |
| **Frequency** | 60 Hz (default) or 50 Hz (European machines; with C-BIOS the European version is used). Resets the MSX |
| **Joystick on the Keyboard** | On: cursor keys, `Space` (trigger A) and left `Alt` (trigger B) also drive the joystick of port 1 |
| **Reset MSX** | Resets the MSX (the cartridges stay inserted) |
| **Restart Emulator** | Restarts the ESP32 |

### Cartridges

The mapper of a MegaROM (images larger than 64 KB) is guessed from the writes to the bank registers found in the
image; with an image of up to 64 KB the position in memory is taken from its header. If a game doesn't start, try
another mapper with **Slot 1: Change Mapper**. The SCC sound chip of the Konami SCC cartridges is not emulated (their
music is silent), only their mapper.

### Included games

| Game | Author | Year | License | Kind |
|---|---|---|---|---|
| X-Spelunker | Santi Ontañón | 2017 | GPL 3.0 | Cave exploration, new levels every game |
| Tales of Popolon | Santi Ontañón | 2017 | GPL 3.0 | First person action adventure |
| Transball | Santi Ontañón | 2016 | GPL 3.0 | Gravity ship: carry the sphere out of the caves |
| XRacing | Santi Ontañón | 2019 | GPL 3.0 | Top view car racing |
| The Menace from Triton | Santi Ontañón | 2020 | Apache 2.0 | Shoot'em up with ship upgrades |
| Westen House | Santi Ontañón | 2021 | Apache 2.0 | Isometric horror adventure |
| Edelweiss | Manuel Martinez Torres | 2020 | MIT | Action adventure (160 KB MegaROM) |

They are the unchanged ROM images released by their authors, who publish the source code in their GitHub
repositories. `programs/README.md` lists the repositories and releases and holds the license texts;
`tools/make_programs.py` downloads the images, checks them and generates `main/programs.h` and `main/programs/*.h`.
Each game shows its controls on its title screen: most use the cursor keys and `Space` (or the joystick).

### BIOS with MSX-BASIC and cassettes

C-BIOS starts cartridges only. With an MSX1 BIOS file (the 32 KB main ROM of an MSX1 computer, with MSX-BASIC) selected
in **BIOS**, the MSX starts in BASIC and cassette images work: insert a `.cas` file, then type `RUN"CAS:"` (BASIC
programs saved as text), `BLOAD"CAS:",R` (machine code) or `CLOAD` + `RUN` (tokenized BASIC). The BIOS cassette routines
are emulated, so loading is instant. Saving to cassette is not supported.

## Keyboard

The keyboard is positional: each PC key is the MSX key in the same place of a US keyboard (international MSX layout),
so every MSX key works, also in games that read several keys at once. With a non-US PC keyboard the symbols are those
printed on a US keyboard. The keys without a PC counterpart:

| PC key | MSX |
|---|---|
| left `Alt` | GRAPH (joystick trigger B when **Joystick on the Keyboard** is on) |
| right `Alt` | CODE |
| `End` | STOP (`Ctrl` + `End` = CTRL + STOP) |
| `Page Down` | SELECT |
| `Home`, `Insert`, `Delete` | HOME, INS, DEL |
| `F1`..`F5` | F1..F5 (`Shift` + F1..F5 = F6..F10) |
| numeric keypad | MSX numeric keypad |
| `F12` | Emulator menu |

## Notes

- Emulated: the Z80, the TMS9918A (Graphics I, Graphics II, Multicolor, Text, sprites 8x8/16x16 and magnified, at most
  four on a line, fifth sprite and collision flags, the frame interrupt), the AY-3-8910 (three tone channels, noise,
  envelope, joystick port), the PPI (slot selection, keyboard rows, key click), the primary slots, the cartridge
  mappers.
- Not emulated: the VDP access timing (programs that write the video RAM too fast on a real MSX1 work here), the
  changes of the VDP registers in the middle of a frame (they are shown at the line drawn at that moment), expanded
  slots, the SCC and MSX-MUSIC sound chips, disk drives, saving to cassette, MSX2.
- The picture is shown in a 640x480 VGA mode: 320x240 MSX pixels (256x192 with a border of 32x24 pixels in the backdrop
  color) doubled, drawn line by line from the video RAM by the video interrupt (no frame buffer).
- The 16 TMS9918 colors are approximated with the 64 colors of the VGA output of the board.

## ESP32-S3

The same app runs on an ESP32-S3 with a TFT display, I2S audio and a Bluetooth (BLE) keyboard (Freenove ESP32-S3
Display FNK0104S, 480x320 with ES8311 codec, and FNK0115Q, 800x480 with NS4168 amplifier; same build): select the target
in the build command (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)); `sdkconfig.defaults.esp32s3` is
then applied automatically. The MSX screen is shown by `fabgl::ScanlineView` (reduced to 427x320 on the FNK0104S, 640x480
centered on the FNK0115Q). A BLE gamepad drives the joystick of port 1 (D-pad or left stick, buttons A and B = triggers).

## C-BIOS license

`main/roms.h` contains the C-BIOS 0.29a ROMs (`cbios_main_msx1.rom`, `cbios_main_msx1_eu.rom`, `cbios_logo_msx1.rom`),
generated by `tools/make_roms.py` from the C-BIOS release. Their license:

```
Copyright (c) 2002-2005 BouKiCHi.  All rights reserved.
Copyright (c) 2003 Reikan.  All rights reserved.
Copyright (c) 2004-2006,2008-2010 Maarten ter Huurne.  All rights reserved.
Copyright (c) 2004-2006,2008-2011 Albert Beevendorp.  All rights reserved.
Copyright (c) 2004-2005 Patrick van Arkel.  All rights reserved.
Copyright (c) 2004,2010-2011 Manuel Bilderbeek.  All rights reserved.
Copyright (c) 2004-2006 Joost Yervante Damad.  All rights reserved.
Copyright (c) 2004-2006 Jussi Pitkänen.  All rights reserved.
Copyright (c) 2004-2007 Eric Boon.  All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:
1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#MSX).
