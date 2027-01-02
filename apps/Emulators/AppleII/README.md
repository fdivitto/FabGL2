# Apple II

Emulator of the **Apple II** family: Apple IIe Enhanced (65C02), Apple IIe and Apple II Plus (6502), with the cards of the
auxiliary slot (80 columns, 128 KB, memory expansions up to 1 MB), two Disk II drives that read and write disk images,
speaker, keyboard, joystick. The disks, the ROM images and the machine configurations are on the SD card; a launcher
lists the machines and creates, edits and downloads them.

A free ROM and twelve free programs are included in the firmware: the app works, with BASIC and games, without an SD
card.

The CPU and the disk drives are classes of the library (`fabgl::MOS65C02`, `fabgl::DiskII`), the video output is
`fabgl::GraphicsAdapter`.

## Screenshots

| | |
|:---:|:---:|
| ![Meteor Storm, an included game in hi-res](screenshots/appleii_1.webp)<br>Meteor Storm, an included game in hi-res | ![Honey Run by Kenneth Ban (MIT)](screenshots/appleii_2.webp)<br>Honey Run by Kenneth Ban (MIT) |
| ![The launcher: included programs and machines](screenshots/appleii_3.webp)<br>The launcher: included programs and machines | ![80 columns and MouseText with the card of the auxiliary slot](screenshots/appleii_4.webp)<br>80 columns and MouseText with the card of the auxiliary slot |
| ![Double hi-res graphics, 16 colors](screenshots/appleii_5.webp)<br>Double hi-res graphics, 16 colors | ![The vintage monitor look with green phosphors](screenshots/appleii_6.webp)<br>The vintage monitor look with green phosphors |

## Hardware

- ESP32 board with VGA output, PS/2 keyboard (a mouse is optional), audio on GPIO 25 (TTGO VGA32 pins). With PSRAM every
  memory configuration is available. The SD card is needed only for your own disks, ROMs and configurations.
- ESP32-S3 with a TFT display (480x320 or 800x480), I2S audio and a Bluetooth keyboard (see the ESP32-S3 section below).

## The machines

At boot the launcher shows the included programs and your machines (`/SD/a2confs.txt`, created at the first start with
some examples). The last machine used is already selected: press Enter to start it.

| Key | Function |
|---|---|
| `Enter` | Run the selected machine or program |
| `F2` | Edit. The items included in the firmware can't be changed: the app proposes to edit a copy |
| `Ins` | New machine |
| `F5` | Clone: edit a copy of the selected machine or program. The copy goes in **Machines**; the one of an included program keeps it in drive 1, unless you choose another disk |
| `Del` | Remove |
| `F3` | Files (SD card) |
| `F4` | WiFi (only to download disk or ROM images) |

Each configuration has:

| Setting | Values |
|---|---|
| **Model** | Apple IIe Enhanced, Apple IIe, Apple II Plus |
| **RAM** | 48 or 64 KB (language card) for the Apple II Plus. The Apple IIe has 64 KB on the board |
| **Auxiliary slot** (Apple IIe) | *none*: 40 columns only. *80-Column Text Card* (1 KB): 80 columns. *Extended 80-Column Text Card* (64 KB): 80 columns, 128 KB in all, double hi-res graphics. *RamWorks compatible* cards of 256, 512 or 1024 KB |
| **Monitor**, **Screen** | Type of monitor and look of the screen of this machine (see the emulator menu). *Last used*: the ones selected the last time with `F11` and `Shift` + `F11`, or in the menu |
| **ROM** | Empty = the included free ROM (Apple IIe Enhanced), or the ROM found on the SD card for the other models. Otherwise a file |
| **Drive 1**, **Drive 2** | Disk images: files of the SD card, or `http://`, `https://` addresses. An image given as an address is downloaded once, when the machine starts, and saved on the SD card |

The format of the file is described at the top of `main/mconf.h`.

### ROM

The ROMs of the Apple II (Applesoft BASIC by Microsoft, the monitor and the firmware by Apple) are still under
copyright, and no license to distribute them is known: they are **not** included. The Apple IIe Enhanced uses
[OpenII](https://github.com/cshepherd/openii) instead, a free replacement (MIT license) with a compatible BASIC, monitor
and 80 column firmware; the boot ROM of the disk controller was written for FabGL. DOS 3.3, ProDOS and most of the
programs work with them. Known gaps of OpenII: no cassette commands (`LOAD`, `SAVE`, `STORE`, `RECALL`, `SHLOAD` without
a disk operating system) and no mini-assembler.

If you have the ROM of your own Apple II, copy it to the SD card with the extension `.rom`: 12 KB (`$D000`-`$FFFF`) or
20 KB for the Apple II Plus, 16 or 32 KB for the Apple IIe. The Apple IIe and Apple II Plus models need it. The
characters shown on the screen are always those of the included character set.

### Disks

`.dsk` and `.do` (DOS order), `.po` (ProDOS order), `.2mg`, `.nib`, `.woz` (versions 1 and 2) images of 5.25" disks. The
drives are emulated at the level of the disk surface (quarter tracks, disk rotation, bits), so many copy protected disks in
`.woz` format can work too. Writes go to the image on the SD card (not to the images marked as write protected, nor to
the included programs): eject the disk, open the menu or wait about a second before switching the board off.

*Create Disk Image* in the editor makes an empty disk, to be formatted from the Apple II (`INIT HELLO` with DOS 3.3).
Without a disk in drive 1 the computer goes straight to BASIC.

### Programming in BASIC

Select **BASIC (Apple IIe Enhanced, 128K)**, the first item of the launcher: the computer starts without disks and shows the
`]` prompt. Lines with a number are stored in the program, the others are executed at once:

```
10 FOR I = 1 TO 10
20 PRINT "HELLO ";I
30 NEXT
RUN
```

`LIST` shows the program, `NEW` clears it, `Ctrl` + `C` stops it. `SAVE` and `LOAD` need a disk with DOS 3.3 or ProDOS, which
are not included.

## Keyboard

| PC key | Apple II |
|---|---|
| `Ctrl`, `Shift`, `Tab`, `Esc`, arrows, `Backspace` (= left arrow), `Delete` | the same keys |
| `Caps Lock` | Caps Lock: it is on at start, as many programs expect upper case |
| left `Alt` | Open Apple, button 0 of the joystick |
| right `Alt` | Solid Apple, button 1 of the joystick |
| `Ctrl` + `F12` | Control-Reset. With left `Alt` too: restarts from the disk |
| `F11` | Next type of monitor |
| `Shift` + `F11` | Next look of the screen: clean, scan lines, vintage monitor |
| `F12` | Emulator menu |

With the Apple II Plus the letters are always upper case, as on the real keyboard.

## Emulator menu (F12)

| Item | Function |
|---|---|
| **Continue** | Back to the Apple II (also `Esc`) |
| **Drive 1**, **Drive 2** | The disk in the drive: select another image. The computer goes on, as when changing a real disk |
| **Eject Disk 1**, **Eject Disk 2** | Empties a drive |
| **Swap Disks** | Exchanges the disks of the two drives |
| **Included Programs** | Puts one of the included programs in drive 1 and restarts |
| **Monitor** | *Color* (NTSC: the colors come from the dots, with their fringes), *RGB* (clean colors, white text), *White*, *Green*, *Amber* phosphor |
| **Screen** | *Clean* (default), *Scan lines* (dark lines, like a cathode ray tube), *Vintage monitor* (scan lines and the curved frame of an old monitor around the picture). It works with every type of monitor. On the small 480x320 displays the picture is reduced: no scan lines, only the frame |
| **Joystick** | *Keypad* (default: 8, 2, 4, 6 and the diagonals, 0 and `.` = buttons), *Cursor keys*, *Mouse*, *None* |
| **Disk Speed** | *Fast* (default): the computer runs as fast as possible while a drive is turning. *Original*: a disk loads in the time it took |
| **Control-Reset** | The reset key |
| **Power Off and On** | Restarts from the disk |
| **Back to the Machines** | Returns to the launcher |

The changes of disk don't modify the configuration of the machine; monitor, screen, joystick and
disk speed are remembered. When the configuration of the machine has its own monitor or screen (BASIC starts with the green
vintage monitor), the changes last until the machine is restarted.

## Included programs

| Program | Author | Kind | Description |
|---|---|---|---|
| Meteor Storm | Fabrizio Di Vittorio | Game, hi-res | Defend the base from the meteors: every one that lands or hits the ship costs a shield. Arrow keys move, Space fires; or the joystick with its button (left ALT). ESC ends the game. |
| Lo-Res Colors | Fabrizio Di Vittorio | Demo, lo-res | The 16 colors of the lo-res mode, with a moving rainbow. Any key ends the program and goes back to BASIC. |
| Kaleidoscope | Fabrizio Di Vittorio | Demo, lo-res | Endless symmetric patterns in the 40 x 48 lo-res mode. Any key ends the program. |
| Sombrero | Fabrizio Di Vittorio | Demo, hi-res | A mathematical surface drawn in hi-res with the hidden lines removed. It takes a few minutes on a computer at 1 MHz, as it did in 1979. |
| Mandelbrot | Fabrizio Di Vittorio | Demo, lo-res | The Mandelbrot set in 16 colors, computed in floating point by Applesoft. Be patient: it is a computer at 1 MHz. |
| 80 Columns | Fabrizio Di Vittorio | Demo, text | What the card in the auxiliary slot adds: 80 columns, lower case, the MouseText symbols, and a table of the prime numbers. |
| Music Box | Fabrizio Di Vittorio | Sound | Three classical tunes on the one bit speaker, with a colored note for each key of the piano. Keys 1, 2, 3 choose the tune, ESC ends. |
| Snake | Fabrizio Di Vittorio | Game, lo-res | Eat the apples without hitting the walls or yourself. Arrow keys (or I J K M) turn the snake, ESC ends the game. |
| Brick Wall | Fabrizio Di Vittorio | Game, lo-res | Bring down the wall with three balls. The paddle follows the joystick, or the left and right arrows. Space serves the ball, ESC ends. |
| Moon Lander | Fabrizio Di Vittorio | Game, hi-res | Land softly on the flat ground: vertical speed under 8, horizontal under 4. Space or up arrow fires the engine, left and right arrows push sideways. |
| Plasma | Fabrizio Di Vittorio | Demo, double hi-res | Double hi-res graphics: 16 colors, 140 dots on a line. It needs an Apple IIe with 128 KB (Extended 80-Column Text Card). Space changes the pattern, ESC ends. |
| Honey Run | Kenneth Ban | Game, hi-res | You are a bee: fly across the meadow, gather nectar from the flowers and carry it home before the sun goes down. Title: 1 2 3 skill, K keyboard, J joystick. Arrows fly left and right, A and Z up and down, Space hovers, S sound. |

The programs by Fabrizio Di Vittorio were written for this app: their sources are in `programs/` (Applesoft BASIC and
6502 assembly), and `ESC` or the end of a BASIC program leaves you at the BASIC prompt, where `LIST` shows it and `RUN`
starts it again. `tools/make_programs.py` turns the sources into self-booting disks (with a small loader, no DOS) and
`main/programs/*.h`; `--disks <folder>` also writes the `.dsk` images, for another emulator or a real Apple II. Honey Run is
the unchanged disk image released by its author.

The first example of `a2confs.txt` downloads another free game, [LoRes Rescue](https://github.com/pmwasson/LoResRescue)
by Paul Wasson (MIT license), from its repository.

## Notes

- Emulated: 65C02 and 6502 (undocumented instructions included) with the exact number of cycles and bus accesses of each
  instruction, the memory soft switches of the three models, the language card, the auxiliary memory cards, text in
  40 and 80 columns with MouseText, lo-res, hi-res, their double versions, mixed modes and both pages, drawn line by line
  while the CPU runs (programs that change mode in the middle of the picture work), vertical blanking, floating bus,
  the speaker with the time of each click, the paddles, the Disk II controller with its state machine.
- Not emulated: hard disks and 3.5" drives, Mockingboard and other cards, 13 sector disks, cassette, printer, the
  European models (50 Hz).
- Without PSRAM the machine must fit in the internal RAM: the Apple II Plus and the Apple IIe with the 80 column card.
- The 16 colors are approximated with the 64 colors of the VGA output of the board.

## ESP32-S3

The app also runs on an ESP32-S3 with a TFT display, I2S audio and Bluetooth (BLE) keyboard, mouse and gamepad (tested on the
Freenove ESP32-S3 Display FNK0104S; same build for the FNK0115Q): select the target in the build command (see
[ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)). A BLE gamepad works as the joystick with its two buttons.

## Licenses

- `main/roms.h` contains the OpenII ROM 1.0.5, MIT license: the texts are in `programs/LICENSE-OpenII.txt`.
- Honey Run: MIT license, `programs/LICENSE-HoneyRun.txt`.

Apple, Apple II and ProDOS are trademarks of Apple Inc. This project is not related to Apple.

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#AppleII).
