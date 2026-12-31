# Emulators

Retro computers emulated on the ESP32 with the CPU cores and peripheral chips of the library: launchers, disk images on SD card, downloads from the Internet.

Every folder here is a standalone ESP-IDF project with its own README (usage, keys, required hardware).

| App | Description | Uses |
|---|---|---|
| [Altair8800](Altair8800) | Altair 8800 emulator (i8080/Z80) running CP/M 1.4, 2.2, 3, Altair BASIC and DOS from the included disk images | SD card (optional) |
| [AppleII](AppleII) | Apple II Plus, IIe and IIe Enhanced emulator (6502/65C02, Disk II, 80 columns, up to 1 MB) with a free ROM and 12 free programs included; disk images (dsk, po, woz...) from the SD card or the Internet, your own ROMs | SD card (optional), PSRAM (more than 64 KB + 80 columns), WiFi (optional) |
| [AtariST](AtariST) | Atari ST emulator (68000 faster than the original, YM2149 sound, mouse, color or monochrome monitor) with the free EmuTOS included, original TOS downloaded on request; floppy and hard disk images, MIDI through USB or GPIO (prototype, requires PSRAM) | PSRAM, SD card (optional), WiFi (optional, to download the original TOS and disks) |
| [CPC464](CPC464) | Amstrad CPC 464 emulator (Z80, Gate Array and CRTC emulated microsecond by microsecond, AY-3-8912 sound) starting in Locomotive BASIC, with 17 free games and programs included; CDT/TZX tapes and SNA snapshots from the SD card, the ROM is downloaded on request | SD card (optional), WiFi (optional, to download the ROM) |
| [CHIP8](CHIP8) | CHIP-8, SUPER-CHIP and XO-CHIP emulator with the 104 public domain programs of the Chip8 Community Archive included, grouped by kind (games, stories, music, demos, tools); BLE gamepad | SD card (optional) |
| [MacEmulator](MacEmulator) | Apple Macintosh 128K/512K/Plus emulator (68000, floppy and hard disk images with disk swap, sound, mouse) running the original System software up to 6.0.8 (requires PSRAM, SD card and a Macintosh ROM image) | PSRAM, SD card |
| [MSX](MSX) | MSX1 emulator (Z80, TMS9918A video, AY-3-8910 sound) with the free C-BIOS and 7 free games included; cartridge images (plain and MegaROM) from the SD card, optional MSX-BASIC BIOS and cassettes | SD card (optional), PSRAM (big cartridges from the SD card) |
| [MultitaskingCPM](MultitaskingCPM) | Up to 12 concurrent CP/M 3 compatible Z80 sessions, with WiFi, telnet and ping | SD card (optional), WiFi |
| [PCEmulator](PCEmulator) | IBM PC/XT emulator (8086 or 80286, optional 8087/80287 coprocessor, CGA/Hercules or VGA) running DOS, Windows 3.0 and 3.1 (Standard Mode on the 80286), ELKS, GEM... (requires PSRAM and SD card) | PSRAM, SD card, WiFi |
| [VIC20](VIC20) | Commodore VIC-20 emulator with included games, cartridges and Internet downloads | SD card (optional), WiFi |
| [ZXSpectrum](ZXSpectrum) | Sinclair ZX Spectrum 48K/128K emulator (Z80, AY-3-8912 sound, Kempston joystick) loading TAP/TZX tapes and SNA/Z80 snapshots from the SD card, Sinclair ROMs and 19 original demos and games included | SD card (optional) |

Each emulator runs a CPU core of the library (`fabgl::i8080`, `Z80`, `MOS6502`, `MOS65C02`, `i8086`, `i80286`, `i8087`,
`MC68000`, the `CHIP8` interpreter, the `TMS9918` and `AY38910` chips, see `components/fabgl/src/emudevs`) together with emulated peripheral chips, and shows the emulated
video through a VGA display controller or the `Terminal`.

Things to know before flashing them:

- The PC and Macintosh emulators need a board **with PSRAM** (the emulated RAM lives there) and an **SD card** with
  the disk images (and, for the Macintosh, a ROM image of a machine you own). They have a launcher that lists the
  machine configurations stored on the SD card.
- ZXSpectrum needs no PSRAM (the 128 KB of the 128K are in the internal RAM) and includes the Sinclair ROMs; the
  programs (tapes and snapshots) are files on the SD card.
- MSX includes the free C-BIOS (it starts cartridges, it has no BASIC) and seven free games in flash; more cartridge
  images are files on the SD card, loaded into the PSRAM (without PSRAM only images up to about 64 KB). A 32 KB MSX1 BIOS with MSX-BASIC can be loaded
  from the SD card.
- AppleII includes a free ROM (OpenII, for the Apple IIe Enhanced) and twelve programs: it needs neither SD card nor ROM
  images. The original Apple ROMs, DOS and ProDOS are not included (copyright of Apple). Disks and machine configurations are on the
  SD card. Memory beyond 64 KB needs the PSRAM.
- AtariST needs the PSRAM. It includes EmuTOS, a free operating system; the original TOS (copyright of Atari) is downloaded over WiFi
  when a machine that uses it starts, or read from the SD card. The disks and the machine configurations are on the SD card. It is a
  prototype: some programs may not run.
- CPC464 needs the 32 KB ROM of the CPC 464, which is not included (copyright of Amstrad and Locomotive Software): at the
  first start it asks to download it over WiFi, or it reads `cpc464.rom` from the SD card. No PSRAM is needed.
- CHIP8 includes all its programs in flash and needs no PSRAM; more programs (`.ch8` files) can be added from the SD
  card.
- VIC20 ships games and cartridges in flash and downloads more from the Internet over WiFi (HTTPS).
- Altair8800 and MultitaskingCPM include their disks and programs in flash: the writable disks are files on the SD
  card when present, otherwise on the internal SPIFFS partition.
- They use large partitions (`partitions.csv`) and memory settings in `sdkconfig.defaults` (TLS and WiFi buffers,
  PSRAM, IRAM placement): start from these files when you change them.
- Each emulator has a menu or a configuration screen (`F12` in most of them, `Alt` + `SysReq` in the PC emulator):
  see its README for the keys.

See [the list of all the apps](../README.md) and [Building the apps](../../README.md#building-the-apps) in the main README.
