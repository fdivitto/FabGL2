# PCEmulator

**IBM PC/XT emulator**: Intel 8086/8088 CPU (or, as an option, an IBM PC/AT class 80286 with 1 MB of extended
memory), an optional 8087 or 80287 math coprocessor, 1 MB of RAM, CGA (text, 320x200 and 640x200 graphics) and Hercules
(720x348) video or, as an option, a VGA (up to 640x480 16 colors and 320x200 256 colors), PC speaker, PS/2 keyboard and mouse, two floppy drives, two hard disks and a serial port.
It runs MS-DOS, FreeDOS, CP/M-86, Linux ELKS, Windows 3.0, Windows 3.1 (VGA), GEM, GEOS and many DOS programs and games.

## Screenshots

| | |
|:---:|:---:|
| ![The launcher: predefined machines with the state of their disk images, details of the selected one](screenshots/pcemulator_1.webp)<br>The launcher: predefined machines with the state of their disk images, details of the selected one | ![Windows 3.0 Program Manager in Hercules graphics (720x348)](screenshots/pcemulator_4.webp)<br>Windows 3.0 Program Manager in Hercules graphics (720x348) |
| ![GEM/3 Desktop](screenshots/pcemulator_5.webp)<br>GEM/3 Desktop | ![GEOS 2.0 GeoManager](screenshots/pcemulator_6.webp)<br>GEOS 2.0 GeoManager |
| ![MS-DOS QBasic](screenshots/pcemulator_2.webp)<br>MS-DOS QBasic | ![QBasic editing a BASIC program](screenshots/pcemulator_3.webp)<br>QBasic editing a BASIC program |
| ![Microsoft Flight Simulator in CGA graphics](screenshots/pcemulator_7.webp)<br>Microsoft Flight Simulator in CGA graphics | ![A two-player racing game in CGA graphics](screenshots/pcemulator_9.webp)<br>A two-player racing game in CGA graphics |
| ![A system benchmark: the emulated PC is 4.7 times faster than an IBM PC/XT](screenshots/pcemulator_8.webp)<br>A system benchmark: the emulated PC is 4.7 times faster than an IBM PC/XT |  |

## Requirements

- An ESP32 board **with PSRAM** (the emulated RAM lives in PSRAM), for example TTGO VGA32 v1.4 or the Olimex
  ESP32-SBC-FabGL
- An **SD card** (FAT32): disk images and the machine configurations are stored on it
- WiFi, the first time, to download the disk images (or copy them to the SD card from a PC)
- VGA monitor, PS/2 keyboard, optional PS/2 mouse, audio on GPIO25 for the PC speaker
- Or an ESP32-S3 board with a TFT display, 8 MB PSRAM and an SD card (see ESP32-S3 below), with a Bluetooth
  LE keyboard and mouse

## Getting started

1. Insert the SD card and flash the app.
2. If the date and time are not known yet (cold boot) the emulator asks to configure the WiFi: choose a network and
   type the password. The time is taken from an NTP server (`pool.ntp.org`), then the WiFi is turned off
   (set `RESTART_AFTER_TIME_SET` to 1 in `main/PCEmulator.cpp` to restart the board instead, as older versions did).
   Without WiFi the date is set to 14 August 1984.
3. The **launcher** appears. Choose a machine and press **Run** (the last used machine is already
   selected).
4. If the disk images of the machine are not on the SD card yet, they are downloaded from www.fabglib.org (a
   progress bar shows the progress; big images take some minutes, dropped connections are resumed
   automatically). An image is downloaded as `<name>.part` and renamed only when complete: a download that
   fails, is aborted or is interrupted by a reset or a power loss is resumed from the `.part` file the next
   time the machine is selected. After the download the board restarts and boots the machine.

### Predefined machines

| Machine | Disk image |
|---|---|
| FreeDOS (floppy 1.44 MB) | `floppy_FREEDOS.img` |
| MS-DOS 3.31 (floppy 1.44 MB) | `floppy_MSDOS331.img` |
| CP/M 86 + Turbo Pascal 3 (floppy 1.44 MB) | `floppy_CPM86.img` |
| Linux ELKS 0.4.0 (floppy 1.44 MB) | `floppy_ELK040.img` |
| FreeDOS (HDD 8 MB) | `hd8_FREEDOS.img` |
| DOS Programs and Games (HDD 20 MB) | `hd20_DOSPROG.img` |
| DOS Programming Tools (HDD 20 MB) | `hd20_DOSDEV.img` |
| Windows 3.0 (HDD 20 MB) | `hd20_WINHERC.img` |
| Windows 3.0 Standard Mode (286, HDD 20 MB) | `hd20_WIN286.img` (CPU 80286) |
| GEM 3.13 (HDD 8 MB) | `hd8_GEM31.img` |
| GEOS 2.0 (HDD 20 MB) | `hd20_GEOS20.img` |
| MS-DOS 5.00 (HDD 8 MB) | `hd8_MSDOS500.img` |
| MS-DOS 6.22 (HDD 8 MB) | `hd8_MSDOS622.img` |
| SvarDOS (HDD 10 MB) | `hd10_SVARDOS.img` |

All the images are downloaded from the `downloads` folder of www.fabglib.org into the root of the SD card.
An SD card prepared by an older version keeps its `mconfs.txt`: delete it to get the new predefined machines.
You can also download them with a PC and copy them to the SD card.

## Launcher

The start screen (dark theme of the library, `fabgl::uiDarkTheme`, at 512x384 with 16 colors) lists the machine
configurations on the left. Each one shows the boot drive (floppy or hard disk icon) and the state of its disk
images: **Ready** (all on the SD card), **Download needed**, **Download incomplete** (a `.part` file is resumed) or
**Disk image missing** (a local file that is not on the SD card). On the right the details of the selected machine:
boot drive, CPU (with its coprocessor) and, for each drive, the image, where it is (size on the SD card, or downloaded at start) and the hard disk
geometry.

When the board is switched on the last used machine is already selected: press Enter to start it.

| Button | Key | Action |
|---|---|---|
| **Run** | `Enter`, double click | Starts the selected machine (downloading its missing disk images) |
| **Edit** | `F2` | Edits the selected configuration |
| **New** | `Ins` | Creates a new configuration |
| **Clone** | `F5` | Edits a copy of the selected configuration, added after it |
| **Remove** | `Del` | Removes the selected configuration |
| **Files** | `F3` | Browses the files and directories on the SD card |
| **WiFi** | `F4` | Selects the WiFi network and saves its password (used when an image must be downloaded) |

The configuration editor has these fields:

| Field | Meaning |
|---|---|
| Description | Name shown in the list |
| Floppy A / Floppy B | Image of drive A: / B: (a file on the SD card, or an HTTP / HTTPS URL to download it) |
| Hard Disk C / Hard Disk D | Image of the first / second hard disk, with its geometry (Cylinders, Heads, Sectors; leave 0 to compute it from the file size) |
| Boot from | Floppy A, Floppy B, Hard Disk C or Hard Disk D |
| CPU | 8086 (PC/XT) or 80286 (PC/AT with extended memory, see *80286 mode* below) |
| Coprocessor | None or 8087 / 80287 (see *Math coprocessor* below) |
| Video | CGA (CGA + Hercules) or VGA (see *VGA mode* below) |
| **...** | Selects an image file from the SD card |
| **Create Disk Image** | Creates a new empty disk image: formatted floppy (320K, 360K, 720K, 1.2M, 1.44M, 2.88M, FAT12) or unformatted hard disk of the given size in MB (partition and format it from DOS with `FDISK` and `FORMAT`) |

`Enter` saves, `Esc` cancels. All the dialogs (WiFi, downloads, file browser, messages) use the same theme
(`uiDarkTheme::apply(InputBox *)`). The launcher and the editor are `fabgl::MachineLauncher` (library, see the
User Guide); the app only describes its tags and machines (`main/mconf.h`).

The configurations are saved in `mconfs.txt` in the root of the SD card. It is a text file, one machine per line,
that can also be edited on a PC:

```
desc "FreeDOS (A:) + DOS Programming Tools (C:)"  fd0 https://www.fabglib.org/downloads/floppy_FREEDOS.img  hd0 https://www.fabglib.org/downloads/hd20_DOSDEV.img
desc "My Own MSDOS" hd0 HDD_10M.IMG chs0 306,4,17 boot hd0
desc "Machine1" fd0 msdos3/disk1.img
desc "Windows 3.0 (286)" hd0 hd20_WINHERC.img boot hd0 cpu 286
desc "Windows 3.1 (VGA)" hd0 windows31-vga.img boot hd0 cpu 286 video vga
desc "Turbo Pascal with the 8087" hd0 hd20_DOSDEV.img boot hd0 fpu yes
```

Tags: `desc` (description), `fd0` / `fd1` (floppy A / B), `hd0` / `hd1` (hard disks), `chs0` / `chs1` (hard disk
geometry: cylinders,heads,sectors), `boot` (`fd0`, `fd1`, `hd0`, `hd1`; default `fd0`), `cpu` (`8086` or `286`; default `8086`), `fpu` (math coprocessor, `no` or `yes`; default `no`), `video` (`cga` or `vga`; default `cga`). File names are relative to
the SD card root. Delete `mconfs.txt` to restore the predefined list.

## 80286 mode

With CPU **80286** the emulated machine becomes a PC/AT class computer: an 80286 (`fabgl::i80286`, real and protected
mode) with 1 MB of extended memory above the first megabyte (2 MB of PSRAM in all), the A20 gate (keyboard controller
and port `92h`) and the PC/AT way back to real mode (CPU reset through the keyboard controller, port `92h` or a
triple fault, then the BIOS resumes the program according to the CMOS shutdown code).

It runs programs that need a 286: XMS drivers (`HIMEM.SYS`, `DOS=HIGH`), extended memory (`INT 15h` functions
`87h` and `88h`), DOS extenders and **Windows 3.0 in Standard Mode** (`WIN /S`, with `HIMEM.SYS` loaded from
`CONFIG.SYS`): the predefined machine *Windows 3.0 Standard Mode (286)* boots an image already set up this way
(`HIMEM.SYS` 2.77 and `DOS=HIGH`, Windows started with `WIN /S`). Programs written for the 8086 run as on a real
286 (for example `PUSH SP` and the shift counts follow the 286). The emulation is instruction accurate, not cycle accurate. The 386 instructions are not available:
programs that need a 386 (Windows 3.0 Enhanced Mode, EMM386) don't run.

## Math coprocessor

With Coprocessor **8087 / 80287** (`fpu yes`) the machine has a math coprocessor: an 8087 next to the 8086, an 80287 next
to the 80286 (`fabgl::i8087`). The predefined machines don't have it: enable it in the configuration editor.

- Everything is calculated with integers on the 80 bit format of the real chip: 64 bit mantissa, the three precisions,
  the four rounding modes, denormals, packed BCD. The transcendental functions (`FPTAN`, `FPATAN`, `F2XM1`, `FYL2X`,
  `FYL2XP1`) are accurate to the last bit in the ranges allowed by the 8087.
- The two models differ as the real ones do: control word after `FINIT` (`03FFh` or `037Fh`), `FENI` / `FDISI` only on
  the 8087, `FSETPM` and `FSTSW AX` only on the 80287. After a reset the infinity is projective (+infinity = -infinity).
  The instructions added by the 387 (`FSIN`, `FCOS`, `FPREM1`, `FUCOM`...) are not available, so programs that need a 387
  don't run.
- Programs find it as on a PC: `FNINIT` / `FNSTSW`, equipment word (`INT 11h`), CMOS byte `14h`.
- An exception not masked by the program raises IRQ 13 (`INT 75h`), and the BIOS calls `INT 2`. It works in the same way
  with the 8086, where the real PC/XT used the NMI, that is `INT 2` too.

Compilers and programs that choose by themselves between the coprocessor and their own emulation (Turbo Pascal `{$E+}`,
Turbo C `-f`, QBasic, Windows) use it when it is there. A program compiled only for the coprocessor needs it: without
it, it stops with a message, hangs or gives wrong results, as on a real PC.

Speed on the TTGO VGA32 with the 80286 (microseconds for one operation of a Turbo Pascal 7 loop, `{$N+,E+}`):

| | Add | Multiply | Divide | Square root | Sine | Arctangent | Exponential | Logarithm |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| With the coprocessor | 27 | 27 | 30 | 47 | 360 | 173 | 209 | 127 |
| Without (emulated by the program) | 366 | 428 | 456 | 523 | 1476 | 1621 | 2354 | 1336 |

CheckIt 3.0 measures 448K Whetstones with the 80287 and 32K without it.

## VGA mode

With video **VGA** the machine has an IBM VGA instead of the CGA + Hercules pair (`GraphicsAdapter::Emulation::PC_VGA`):
256 KB of video memory in four planes, sequencer, CRT controller, graphics controller (write modes 0-3, read modes
0-1, latches, logical operations, bit mask), attribute controller and 256 color DAC, with its own BIOS (`INT 10h`,
video ROM at `C000:0000`, written in C++ in `vgabios.cpp`). Supported:

- text modes 40x25 and 80x25 (also mode 7), with fonts loaded in plane 2: code page fonts (`DISPLAY.SYS`,
  `MODE CON CODEPAGE`), 8, 14 and 16 line fonts
- CGA graphics (modes 4, 5, 6), EGA graphics (modes `0Dh`, `0Eh`, `0Fh`, `10h`), VGA modes `11h` and `12h`
  (640x480, 2 and 16 colors), `13h` (320x200, 256 colors) and the unchained 256 color modes ("mode X")
- `INT 10h` functions `00h`-`13h`, `1Ah`, `1Bh`, `1Ch` (palette, DAC, fonts, alternate select, state save/restore)

The ESP32 always outputs 640x480 at 60 Hz: 200 and 350 line modes are centered (200 line modes double scanned),
the 9 dot text characters are shown 8 dots wide. The video memory lives in PSRAM; at start up the most of it is
moved to internal RAM (16 KB pages) while it doesn't take the memory needed by WiFi and the SysReq menu.

SVGA cards and VESA modes are not emulated: a Windows 3.1 installed for an SVGA card (for example a Tseng ET4000
1024x768 256 color driver) must use the standard **VGA** driver. Select it with Windows Setup, or change the
`[boot]` line of `WINDOWS\SYSTEM.INI` to `display.drv=vga.drv` (`VGA.DRV` is in `WINDOWS\SYSTEM`; the fonts
`vgasys.fon`, `vgafix.fon`, `vgaoem.fon` and the grabber `VGACOLOR.2GR` fit it). Windows 3.1 needs the 80286 too
(`cpu 286`, Standard Mode).

## Using images

- **Floppy images** must be raw sector images (`.img`, `.ima`) of 160K, 180K, 320K, 360K, 720K, 1.2M, 1.44M or
  2.88M.
- **Hard disk images** are raw images (no VHD header). When no geometry is given, it is computed from the file
  size (63 sectors per track, up to 16 heads). If the image was partitioned with a different geometry, specify it
  with `chs0` / `chs1` (or in the Cyls / Head / Sect fields).
- To exchange files with a PC, create a floppy image (*Create Disk*), mount it on the PC (e.g. with a disk image
  tool or `mtools`), copy the files, put it back on the SD card and mount it in the emulator (see *Mount Disk*
  below).

## Keys while the emulator runs

| Keys | Action |
|---|---|
| `Alt` + `PrtScr` (SysReq: press both, then release `PrtScr` and `Alt`) | Opens the emulator menu |

Emulator menu:

| Command | Action |
|---|---|
| Restart Emulator | Restarts the board and shows the machine list again |
| Restart Machine | Resets the emulated PC (like the reset button) |
| Mount Disk | Changes the image of Floppy A (fd0) or Floppy B (fd1) without restarting: useful for programs on several disks |
| Continue | Returns to the emulated PC |

The PS/2 mouse is seen by the PC as a PS/2 mouse: load a DOS mouse driver that supports PS/2 mice (for example
`CTMOUSE`) to use it in DOS programs.

## Serial port and I/O expander

- **COM1** is connected to the USB serial port (TX = GPIO1, RX = GPIO3): use a terminal program on the PC to talk
  with DOS programs (for example `CTTY COM1`, or a communication program).
- If a **MCP23S17** GPIO expander is connected, its pins are available on the I/O ports `E0h`...`E9h`. See the
  GW-BASIC and QBasic examples in [Extras/PC Emulator BASIC Programs](../../../Extras/PC%20Emulator%20BASIC%20Programs).

## ESP32-S3

On ESP32-S3 (tested on the Freenove ESP32-S3 Display FNK0104S, same build for the FNK0115Q) the app uses the TFT display of the
board for the launcher, the menu and the PC screen, Bluetooth LE keyboard and mouse (no PS/2 ports), the SD card of
the board (SDMMC on the FNK0104S, SPI on the FNK0115Q) and the 8 MB octal PSRAM for the emulated RAM and video
memory. The PC speaker goes to the I2S output of the board (ES8311 codec or NS4168 amplifier).

The PC screen is drawn by the same graphics adapter as on VGA and shown by `fabgl::ScanlineView` at up to 30 frames
per second, using the whole panel:

| Mode | FNK0104S (480x320) | FNK0115Q (800x480) |
|---|---|---|
| Text 80x25 and 40x25, CGA 320x200 and 640x200 (shown as 640x400) | reduced to 480x300 | 640x400 |
| Hercules 720x348 | reduced to 427x320 (4:3) | 720x348 |
| VGA 640x480 (Windows 3.1) | reduced to 427x320 | 640x480 |

On the 480x320 display the picture is reduced with a box filter (each pixel is the average of the PC pixels it
covers), so 80 column text stays readable. Not available on ESP32-S3: COM1 (the console pins are not free) and the
MCP23S17 I/O expander.

To build it for ESP32-S3 (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)):

```bash
idf.py set-target esp32s3 build flash
```

## What it demonstrates

- The `fabgl::i8086` and `fabgl::i80286` CPU cores, the `fabgl::i8087` math coprocessor and the emulated chips of the library: `PIC8259`, `PIT8253`, `i8237` (DMA
  controller: registers and memory refresh, no transfers), `i8042` (keyboard and mouse controller), `PC8250` (UART), `MC146818` (RTC), and the CGA/Hercules/VGA `GraphicsAdapter` rendered with
  `VGADirectController`
- PSRAM mapped and accessed directly as emulated RAM (`CONFIG_SPIRAM_USE_MEMMAP`)
- The launcher and the configuration editor of the library (`fabgl::MachineLauncher`, `fabgl::MachineConf`, with
  disk image creation): the app only describes its tags and machines (`main/mconf.h`)
- `fabgl::InputBox` for the setup UI, `fabgl::Downloader` for HTTPS downloads with resume (HTTP Range) and
  `fabgl::WiFiManager` for the WiFi setup, WiFi + SNTP for the real-time clock
- Running network and SD card work on the core not used by the VGA interrupt (`CoreUsage::quietCore()`)
- ESP32-S3: `fabgl::ScanlineView` shows the scanlines of the `GraphicsAdapter` on the `TFT16Controller` used by the
  user interface (`TFTBaseController::setExternalFrame()`)

## Build

The app ships a `partitions.csv` with a 3 MB application partition, and an `sdkconfig.defaults` that enables
PSRAM. See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#PCEmulator).
