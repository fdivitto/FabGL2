# MacEmulator

**Apple Macintosh emulator**: Motorola 68000 CPU at 7.83 MHz, 512 KB, 1 MB or 2 MB of RAM, the 512x342
black and white display, sound, keyboard, mouse, real-time clock with parameter RAM, and two disk drives (internal
and external). Depending on the ROM image it behaves as a Macintosh 128K/512K (64 KB ROM, 400K floppies) or as a
Macintosh 512Ke/Plus (128 KB ROM, disk images of any size: 400K, 800K and 1.4 MB floppies, hard disks).
Disks can be inserted, ejected and swapped while the system runs.

The hardware is emulated at chip level, like on the real machine: the system software talks to the emulated chips.
The only exception is the disk driver with a 128 KB ROM (see Disks below).

| Chip | Emulation |
|---|---|
| MC68000 | `fabgl::MC68000`: complete instruction set, supervisor/user modes, exceptions, autovectored interrupts |
| VIA 6522 | timers, interrupts (vertical blanking, one second), shift register (keyboard), ports (RTC, sound, video page, mouse) |
| SCC 8530 | mouse quadrature inputs (DCD) and their interrupts; serial ports appear without devices (AppleTalk finds an empty network) |
| IWM + Sony drives | 64 KB ROM: GCR encoded tracks, 5 speed zones, 2:1 interleave, read and write, eject, disk change |
| Disk driver | 128 KB ROM: `fabgl::MacDiskDriver` replaces the ".Sony" driver of the ROM, the images are read and written by the emulator |
| RTC | seconds counter, 20 or 256 bytes of parameter RAM, write protect |
| Keyboard | Macintosh Plus keyboard protocol (Inquiry, Instant, Model, Test), keypad and arrow keys |
| NCR 5380 | present for the Plus ROM, without SCSI devices |
| Video and sound | main/alternate screen and sound buffers, 22255 Hz sound with volume, square wave generator (VIA timer 1) |

## Screenshots

| | |
|:---:|:---:|
| ![System 6.0.8 on the 30 MB hard disk, 2 MB of RAM](screenshots/macemulator_1.webp)<br>System 6.0.8 on the 30 MB hard disk, 2 MB of RAM | ![Microsoft BASIC 2: the Music sample program](screenshots/macemulator_2.webp)<br>Microsoft BASIC 2: the Music sample program |
| ![MacWrite 4.5](screenshots/macemulator_3.webp)<br>MacWrite 4.5 | ![MacPaint 2.0](screenshots/macemulator_4.webp)<br>MacPaint 2.0 |
| ![II in a Mac: an Apple II emulator running ProDOS inside the emulated Macintosh](screenshots/macemulator_5.webp)<br>II in a Mac: an Apple II emulator running ProDOS inside the emulated Macintosh | |

## Requirements

- An ESP32 board **with PSRAM** (the Macintosh RAM lives in PSRAM), for example TTGO VGA32 v1.4 or the Olimex
  ESP32-SBC-FabGL
- An **SD card** (FAT32) containing, in its root folder:
  - one or more **ROM images**: files with extension `.rom`. 64 KB for a Macintosh 128K/512K, 128 KB for a
    Macintosh 512Ke/Plus (a bigger file is accepted: its first 128 KB are used). The ROM is copyrighted by Apple and
    is not part of the app
  - **disk images**: raw images (`.dsk`, `.img`, `.image`) or Disk Copy 4.2 images: 400K floppies for the 128K/512K,
    any size for the 512Ke/Plus (400K, 800K, 1.4 MB floppies and hard disk volumes, like the `.dsk` hard disks of
    other emulators). The System must match the ROM (System 3.x-6.0.8 for the Plus ROM, System 1.x/2.x for the
    128K/512K ROM)

  ROM and disk images given as URLs in a configuration are downloaded to the SD card the first time the machine is
  started (see Downloads below): the predefined machines download a Plus ROM, System 3.2 or System 6.0.8 and the
  disks of MacWrite, MacPaint, Microsoft BASIC and II in a Mac from www.fabglib.org.
- VGA monitor, PS/2 keyboard, PS/2 mouse, audio on GPIO25
- WiFi, only to download images

## Getting started

1. Insert an SD card and flash the app. To use your own files, copy the ROM and a bootable disk image into the root
   folder of the SD card.
2. The **launcher** appears with the machine configurations. Choose one and press **Run** (the last used
   machine is already selected). The details panel shows the model, the RAM, the ROM that will be used
   and the state of the disk images (found with their size, missing, not valid, to download).
3. The first time, "Macintosh Plus - System 3.2" downloads its ROM and disk (the WiFi network is asked if not
   configured yet), then the board restarts and the machine boots.

### Machine configurations

The configurations are stored in `macconfs.txt` in the root of the SD card. The first time it is created with
these predefined machines (ROM and disks are given as URLs and downloaded at the first start):

| Machine | Model | RAM | Disks |
|---|---|---|---|
| Macintosh Plus - System 3.2 | Plus | 1 MB | `System 3.2.dsk` (800K) |
| Macintosh Plus 2 MB - System 6.0.8 | Plus | 2 MB | `System 6.0.8 HD.dsk` (30 MB hard disk, MultiFinder) |
| Macintosh Plus - MacWrite 4.5 | Plus | 1 MB | `MacWrite 4.5.dsk` (400K, boots with its own System) |
| Macintosh Plus - MacPaint | Plus | 1 MB | `System 3.2.dsk`, `MacPaint.img` (MacPaint 1.0, 1.3, 1.4, 1.5 and 2.0, one folder each) |
| Macintosh Plus - Microsoft BASIC 2 | Plus | 1 MB | `MSBASIC_2.dsk` (400K, boots with its own System; sample programs) |
| Macintosh Plus 2 MB - II in a Mac (Apple II) | Plus | 2 MB | `System 6.0.8 HD.dsk`, `IIinaMac.img` (1.4 MB, II in a Mac Apple II emulator and Apple II disk images) |
| Macintosh 512Ke - System 3.2 | 512Ke | 512 KB | `System 3.2.dsk` |

All of them use the Macintosh Plus ROM (`4D1F8172 - MacPlus v3.ROM`). The 128K and 512K need their own 64 KB ROM
(found by checksum when the `rom` tag is missing) and 400K disks: add a configuration for them.

Each line of the file is a machine, made of tags:

| Tag | Value |
|---|---|
| `desc` | Description shown in the launcher |
| `model` | `128k`, `512k` (64 KB ROM, 400K floppies), `512ke`, `plus` (128 KB ROM, disks of any size). Default `plus` |
| `rom` | ROM image. When missing, the `.rom` files of the root are checked: the first 4 bytes of a Macintosh ROM are its checksum, which identifies the model |
| `ram` | RAM in KB: 128 or 512 for the 128K/512K, 512, 1024 or 2048 for the 512Ke/Plus |
| `fd0` | Disk image of the internal drive |
| `fd1` | Disk image of the external drive |

File names are relative to the root of the SD card and may contain a folder. `rom`, `fd0` and `fd1` may also be
`http://` or `https://` URLs (see Downloads below). Examples:

```
desc "Macintosh 512K"  model 512k  rom "Mac512K.rom"  fd0 "System 2.0.dsk"  fd1 "MacWrite.dsk"
desc "Macintosh Plus"  model plus  rom https://www.fabglib.org/downloads/mac/4D1F8172%20-%20MacPlus%20v3.ROM
```

An SD card prepared by an older version keeps its `macconfs.txt`: delete it to get the predefined machines again.

### Launcher

| Button | Key | Action |
|---|---|---|
| Run | `Enter` | Switches on the selected machine |
| Edit | `F2` | Edits the configuration: description, model, RAM, ROM (empty = found by checksum), disk images of the two drives. **Create Disk Image** creates a blank 400K or 800K disk (the Macintosh asks to initialize it) |
| New | `Ins` | Adds a new configuration |
| Clone | `F5` | Edits a copy of the selected configuration, added after it |
| Remove | `Del` | Removes the selected configuration |
| Files | `F3` | Copies, renames and deletes files on the SD card |
| WiFi | `F4` | Selects the WiFi network used for the downloads and saves its password |

### Downloads

When the selected machine has a ROM or a disk image given as URL and the file is not on the SD card yet, **Run**
downloads it to the root of the SD card, then restarts the board (the WiFi memory goes back to the emulator) and the
launcher starts the machine. The file name is the last part of the URL, decoded (`System%203.2.dsk` ->
`System 3.2.dsk`); from then on the local file is used. The launcher shows "Download needed" for such a machine. If
the WiFi network is not configured yet it is asked before the first download (or use **WiFi**, `F4`).

A download in progress can be aborted; an interrupted download (abort, error, reset) is kept as `<name>.part` and
resumed at the next Run.

### Disks

With a 128 KB ROM (512Ke/Plus) the ".Sony" floppy driver of the ROM is replaced, in the emulator memory, by a small
driver that passes every read and write to the emulator (`fabgl::MacDiskDriver`): the image file is read and written
directly, without the floppy controller. The two drives accept images of any size: 400K and 800K floppies, 1.4 MB
floppies (which a real Plus can't read) and hard disk volumes (tested with 30 MB). A hard disk image is a
plain HFS volume (no partition map), like the `.dsk` hard disks made for other Macintosh emulators; the Finder
shows it with a hard disk icon. Disks are ejected from the Finder (drag to the Trash, Eject) or from the emulator
menu, and a disk inserted from the menu appears on the desktop.
With a 64 KB ROM (128K/512K) the disks go through the emulated IWM floppy controller: 400K floppies only.

The system writes to its startup disk while it runs (System 6 updates its System file, the Finder its Desktop file):
choose Special -> Shut Down before switching the board off or resetting it, like on a real Macintosh. Turning it off
in the middle of a write can damage the disk ("The Finder file on this startup disk is missing or damaged"): copy or
download the image again.

## Keys

The PS/2 keyboard is mapped by position on the Macintosh Plus keyboard (US layout):

| PS/2 key | Macintosh key |
|---|---|
| `Ctrl`, `Win` | Command (⌘) |
| `Alt` | Option |
| `Caps Lock` | Caps Lock (locking key, like the original) |
| `Esc`, `` ` `` | `` ` `` |
| Arrows, numeric keypad | Arrows and keypad of the Macintosh Plus (`Num Lock` = Clear) |
| `F12` | Emulator menu |
| `F11` | ESP32-S3 TFT only: switches between the "fit" and "1:1" display modes |

Both mouse buttons are the Macintosh mouse button.

## Emulator menu (F12)

| Command | Action |
|---|---|
| Continue | Returns to the Macintosh |
| Insert Disk (Internal / External) | Inserts a disk image into an empty drive. A drive that holds a disk is refused: eject the disk from the Macintosh first (drag it to the Trash), otherwise the Macintosh would write the data of the old disk into the new image |
| Eject Disk (Internal / External) | Pulls the disk out of the drive |
| Interrupt Switch | Presses the interrupt switch of the programmer's key (a debugger must be installed) |
| Restart Macintosh | Resets the Macintosh (like the reset switch) |
| Restart Emulator | Restarts the board and shows the launcher again |
| Display | ESP32-S3 TFT only: switches between the "fit" and "1:1" display modes (like `F11`) |

Disks inserted or ejected from this menu or by the Macintosh change only the running machine, not its
configuration.

## Notes

- The parameter RAM (control panel settings) and the clock are saved in `macpram.bin` (root of the SD card) every
  few seconds.
  The ESP32 has no battery backed clock: the time continues from the last saved value.
- Disk images are written directly: keep a copy of the original images.
- With a 64 KB ROM (128K/512K) the floppies go through the emulated IWM and its single sided drives: only 400K disks
  (the launcher says so for the others).
- The emulation runs at the speed of a real Macintosh when the ESP32 is fast enough, otherwise as fast as it can
  (the speed is printed on the serial console every 5 seconds). On a TTGO VGA32 the desktop runs at full speed;
  while booting it is slower (60-85%).

### ESP32-S3

On ESP32-S3 (tested on the Freenove ESP32-S3 Display FNK0104S and FNK0115Q, same build) the app uses the TFT display of
the board (`fabgl::TFT16Controller`), Bluetooth LE keyboard and mouse, the SD card of the board (SDMMC on the FNK0104S,
SPI on the FNK0115Q), 8 MB octal PSRAM. Sound goes to the I2S output of the board (ES8311 codec or NS4168 amplifier,
the default of `fabgl::SoundGenerator` on ESP32-S3). On the 800x480 panel of the FNK0115Q the 512x342 Macintosh
screen is shown 1:1, centered. On the 480x320 display of the FNK0104S it is shown in one of two modes, selected with
`F11` or from the emulator menu and saved in NVS:

- **fit**: the whole screen scaled to 480x320 with 16 gray levels (each display pixel is the average of the
  Macintosh pixels it covers): everything is visible, small text is a bit blurred
- **1:1**: sharp pixels in a 480x320 window that follows the mouse pointer when it gets near the window borders

The emulation task runs alone on core 1; the conversion of the changed lines and the TFT updates run on core 0.
The Macintosh RAM is allocated from the PSRAM heap (`CONFIG_SPIRAM_USE_MALLOC`, `sdkconfig.defaults.esp32s3`).
Measured on the FNK0104S (Plus, 1 MB, System 3.2): 80-100% of a real Macintosh while booting from the floppy.
To build it see the Build section below.

## What it demonstrates

- The `fabgl::MC68000` CPU core and a complete machine built around it (`main/machine.h`, independent of the display
  and of the input devices) with the emulated chips of the library: `fabgl::Z8530` (SCC, mouse), `fabgl::MacIWM`
  (floppy controller and Sony drives), `fabgl::MacDiskDriver` (disk driver for images of any size),
  `fabgl::MacRTC` (clock and parameter RAM), `fabgl::MacKeyboard`; the VIA that wires them is in the app
- `fabgl::GraphicsAdapter` with the `Mac_512x342` emulation (512x384 VGA mode, the Macintosh screen in the middle)
- PSRAM mapped and accessed directly as emulated RAM (`CONFIG_SPIRAM_USE_MEMMAP`)
- A custom `WaveformGenerator` playing the sound buffer of the emulated machine through `SoundGenerator`
- PS/2 scancodes translated to the keys of another keyboard
- The launcher and the configuration editor of the library (`fabgl::MachineLauncher`, `fabgl::MachineConf`): the app
  describes its tags (`main/mconf.cpp`), the state of each machine (ROM, disks) and the RAM sizes of each model
- The emulator menu built with `fabgl::InputBox` and the `uiDarkTheme`
- Running the emulation on the core not used by the VGA interrupt (`CoreUsage::quietCore()`)
- ESP32-S3: `fabgl::MonoFrameView` shows the Macintosh screen on the `TFT16Controller` (only the changed lines
  converted, a scaled grayscale view and a 1:1 view that follows the pointer)

## Build

The app ships a `partitions.csv` with a 3 MB application partition, and an `sdkconfig.defaults` that enables
PSRAM and runs flash (QIO) and PSRAM at 80 MHz. `main/linker.lf` puts the 68000 core in IRAM: from flash it is about 30% slower.
On ESP32 the IRAM is then full: `sdkconfig.defaults.esp32` keeps the WiFi receive path in IRAM (downloads about 2.5
times faster) and moves to flash what the app doesn't need there (WiFi transmit path, heap functions, SPI and I2C
interrupts). See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#MacEmulator).

To build it for the ESP32-S3 board (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)), select the target in the build command; `sdkconfig.defaults.esp32s3` is then applied automatically:

```bash
idf.py set-target esp32s3 build flash
```

`idf.py set-target esp32 build flash` goes back to the classic ESP32 (VGA, PS/2).
