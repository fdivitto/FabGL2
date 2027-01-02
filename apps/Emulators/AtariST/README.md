# AtariST

**Prototype** of an Atari ST emulator: 68000 at 8 MHz or faster, 512 KB to 2 MB of RAM (4 MB on ESP32-S3), color or
monochrome monitor, floppy and hard disks. It starts [EmuTOS](https://emutos.sourceforge.io), the free operating system for the Atari ST
(GPL v2 or later), which is in the firmware; the original TOS can be downloaded, or loaded from the SD card.

## Status

Working: 68000, MFP 68901 (timers, interrupts), YM2149 sound, keyboard, mouse, joystick, MIDI, video captured line by line (palette and timer B changes
between two lines), floppy disk images `.st` (read and write) and `.msa` (read only: the ST sees them as write protected), hard disk images.

On the TFT displays the 512 colors are reduced. On a 480x320 display the picture (640x400) is reduced to 480x300: the text in monochrome is small but readable.

Tried on the TTGO VGA32 and on the Freenove FNK0104; not yet on the FNK0115.

## Screenshots

| | |
|:---:|:---:|
| ![EmuTOS with a hard disk](screenshots/atarist_1.webp)<br>EmuTOS with a hard disk | ![ST BASIC](screenshots/atarist_2.webp)<br>ST BASIC |
| ![Logo](screenshots/atarist_3.webp)<br>Logo | ![MIDI Master Drummer by David Snow, monochrome](screenshots/atarist_4.webp)<br>MIDI Master Drummer by David Snow, monochrome |
| ![The machines](screenshots/atarist_5.webp)<br>The machines | ![A minuet played by ST BASIC](screenshots/atarist_6.webp)<br>A minuet played by ST BASIC |

## Hardware

- ESP32 with PSRAM (TTGO VGA32 v1.4...): VGA, PS/2 keyboard and mouse
- ESP32-S3 with display (Freenove FNK0104, FNK0115): Bluetooth LE keyboard and mouse
- sound: DAC (ESP32), codec or amplifier of the board (ESP32-S3)
- optional: Bluetooth LE gamepad as joystick (ESP32-S3)
- SD card with the machine configurations and the disk images. Without it only some included configurations are available
- optional: WiFi, to download an original TOS

## Machines

The launcher shows the machine configurations. Enter starts the selected one, F2 edits it, Ins creates a new one, F5
clones it (edits a copy), Del removes it, F3 browses the files of the SD card, F4 configures the WiFi. Without SD card the
configurations can't be changed nor cloned. A configuration has:

| Field | Values |
|---|---|
| System | *EmuTOS* (included), *TOS 1.04 US*, *TOS 2.06 US*, *ROM file* |
| ROM File | with *System = ROM file*: the plain contents of the ROM, 192 KB (TOS 1.0, 1.02, 1.04) or 256 KB (TOS 2.06). The versions for STE, TT and Falcon are refused |
| RAM | 512 KB, 1 MB, 2 MB, on ESP32-S3 also 4 MB |
| Monitor | color, or monochrome (640x400) |
| CPU | *Fastest*: the 68000 has all the time available, while video, timers and clock keep their speed. *8 MHz*: like a real ST, for the games that would run too fast |
| Joystick | on the keyboard (cursor keys, fire = right CTRL or right ALT) or not |
| MIDI | *Off*, *USB*, *GPIO*, with the GPIOs of OUT and IN: see *MIDI* below |
| Floppy A, B | disk images `.st`, `.msa` |
| Hard Disk 1, 2 | hard disk images |

Files may also be `http://` or `https://` addresses: they are downloaded the first time.

The two original TOS aren't free software, so they aren't included: they are downloaded the first time a machine that uses them
starts (WiFi) and kept in the internal flash. TOS 1.04 is the one to try first with the games that don't run with EmuTOS.
After a download the board restarts, then the machine starts by itself.

**Atari ST Language Disk (Logo)** is the *Atari ST Language Disk* of 1985 (CA026062-001), downloaded the first time, with TOS 1.04. Open the
disk A with a double click, then `LOGO.PRG`. An example (Logo shows everything in capitals):

```
to sq :n
repeat 4 [fd :n rt 90]
end
repeat 15 [sq 45 rt 24]
```

`save "test` writes the procedures on the disk, `load "test` reads them. With EmuTOS this Logo loses some characters when a line reaches the border
of its window: use an original TOS.

**Atari ST U.K. Language Disk (BASIC)** is the language disk of 1987 with ST BASIC, downloaded the first time, with TOS 1.04. Open the disk A,
then `BASIC.PRG`, and type in the *COMMAND* window:

```
10 clearw 2
20 for i=0 to 280 step 14
30 linef 0,0,i,80
40 next i
run
```

`save test` writes the program on the disk, `new` erases it from the memory, `load test` reads it. The menu *Desk* also has the control panel and a VT52
terminal. This disk doesn't start with EmuTOS, because of a bug of its control panel (`CONTROL.ACC`): use an original TOS.

The configurations are in the text file `stconfs.txt` of the SD card (its format is described in `main/mconf.h`).

## Hard disks

An image contains all the sectors of a disk. To have a new one write the name of a file that doesn't exist in *Hard Disk 1*: it
is created when the machine starts, after asking the size (5 to 128 MB). It can also be made with *Create Disk Image* in the
editor of the configurations. New disks are already formatted, with a partition every 32 MB.

These images have MS-DOS partitions, so they can be mounted on a computer to copy files. On macOS:

```bash
diskutil image attach atarist_hd.img
```

Images made by others work too: MS-DOS (FAT16) or Atari (GEM, BGM, XGM) partitions, or no partitions at all.

EmuTOS finds the disks by itself. The original TOS has no hard disk driver: when the disk doesn't contain one, the
emulator provides it. With a disk that has its own driver (AHDI, HDDRIVER...) that one is used, instead. The programs of the
folder `AUTO` of the first partition are executed at the start. The desktop of the original TOS shows only the icon of C:, for the
other partitions use *Options, Install Disk Drive*.

TOS 1.0 and 1.02 can't use partitions bigger than 16 MB: create a disk up to 16 MB for them.

The ST writes on the disk when it closes a file: wait until it has finished before turning off the board.

## MIDI

The MIDI IN and MIDI OUT ports of the ST can be connected with the field *MIDI* of the configuration:

| MIDI | Connection |
|---|---|
| *USB* | the USB connector of the board, 115200 baud, 8N1. A program of the computer makes a MIDI port of it, for example [Hairless MIDI to Serial Bridge](https://projectgus.github.io/hairless-midiserial/) |
| *GPIO* | the GPIOs chosen with *OUT* and *IN*, 31250 baud (the speed of MIDI). *None* = that port is not connected |

Only the GPIOs that are free on the board can be chosen (the first one is the default):

| Board | OUT | IN |
|---|---|---|
| TTGO VGA32 | 1 | 34, 35, 36, 39 |
| other ESP32 boards | 1, 2 | 34, 36, 39, 2 |
| FNK0104 | 2, 3, 14, 21 | 3, 2, 14, 21 |
| FNK0115 | no free GPIO: only *USB*, through its USB-UART chip | |

Check on the schematic of your board that the GPIO is on a connector and that nothing else uses it.

- the GPIOs can't be connected directly to a MIDI cable: they need the usual interface at 3.3 V (optocoupler for the input, resistors or a buffer for the
  output)
- with *USB* the board is a serial port, not a USB MIDI device. Opening the port resets many boards: start the program of the computer first, then
  the machine. While the ST is running nothing else is printed on the port
- on ESP32 GPIO1 is also the output of the serial console: some characters are sent while the board starts
- choose *None* for IN when nothing is connected: GPIO 34-39 of the ESP32 have no pull-up resistor (the others use the internal one) and the ST could receive random bytes
- the bytes are sent with the same intervals they have on the ST, a few hundredths of a second later

**MIDI Master Drummer** is a machine ready to use, with the MIDI on the USB connector. Its disk, downloaded the first time, contains *MIDI Master Drummer* (drum
machine and sequencer) and *MIDI Square*, by David Snow, [freeware since 2000](https://www.exxosforum.co.uk/atari/mirror/tamw/snow.htm). Open the disk A, then
`MMD_2_5.PRG`: click on the grid to put the notes, the space bar starts and stops. They need the monochrome monitor or the medium resolution.

Any other program that uses the MIDI ports of the ST can be tried. In ST BASIC
`out 3,144: out 3,60: out 3,100` plays a note.

## Keys

| Key | Function |
|---|---|
| F12 | emulator menu: insert or eject floppy disks, monitor, CPU speed, joystick, reset, choose another machine, speed test |
| F11 | joystick on the keyboard on / off |
| Page Up | Help |
| End | Undo |
| ALT | Alternate |

What is changed with F11 and F12 lasts until another machine is chosen: the configuration doesn't change.

**Joystick**: it is in port 1, the one used by the games. When it is on the keyboard the desktop and the programs don't receive the
cursor keys. A gamepad works at any time. As on a real ST, the fire button is also the right button of the mouse while a program
uses the mouse.

**Speed Test** (F12) executes five small 68000 programs without waiting and shows their speed, 100% = a real ST. The
serial console prints the time taken by a frame every 5 seconds (a frame of the ST lasts 20 ms).

## Building

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#AtariST).

The ROM image `main/emutos.h` is written by `tools/make_rom.py`.
