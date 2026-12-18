# Freedoom

The complete [Freedoom](https://freedoom.github.io) game (Phase 1, `freedoom1.wad`) on a VGA monitor, played with a
PS/2 keyboard and mouse, with sound effects and music. The engine is PrBoom (the `prboom-go` port of
[Retro-Go](https://github.com/ducalex/retro-go), GPL v2 or later) in `main/src`; `main/i_fabgl.c` and
`main/Freedoom.cpp` connect it to FabGL. Changes to the engine (marked "FabGL2"): the mouse code of `g_game.c` and `m_misc.c` is enabled again
(`HAVE_MOUSE` in `config.h`), `z_zone.c` lets the app choose the allocator of the zone blocks, `midifile.c` allocates in the
zone, the visplanes keep 16 bit rows (`r_defs.h`, `r_plane.c`), `w_wad.c` reads through the lump cache of the upper
PSRAM, `r_patch.c` frees a lump once converted to a patch, `d_main.c` starts without translucency and `lprintf.c`
shows fatal errors on the screen.

Needs an ESP32 with PSRAM (tested on the TTGO VGA32): the game data, the zone memory and the textures cache live
in PSRAM. It takes about 15 seconds from power on to the title screen and runs at 15-35 frames per second.

## Screenshots

| | |
|:---:|:---:|
| ![Title screen](screenshots/freedoom_1.webp)<br>Title screen | ![Main menu over the demo](screenshots/freedoom_2.webp)<br>Main menu over the demo |
| ![Playing the first level](screenshots/freedoom_3.webp)<br>Playing the first level | |

## Hardware

- ESP32 with PSRAM (TTGO VGA32 v1.4 or similar)
- VGA monitor
- PS/2 keyboard and (optional) PS/2 mouse
- SD card for the game data (`/SD/freedoom/freedoom1.wad`, 28 MB). When it is missing the app offers to download it
  from www.fabglib.org: press Download, choose the WiFi network (the credentials are saved) and wait a few minutes
  (about 100 KB/s). An interrupted download resumes from where it stopped; at the end the board restarts and the game
  begins. The file can also be copied by hand from the Freedoom release archive. The configuration (`prboom.cfg`)
  and the saved games are written in the same folder.

## Keys

| Key | Action |
|---|---|
| Arrows | Move and turn |
| CTRL | Fire |
| SPACE | Use (open doors, switches) |
| SHIFT | Run |
| ALT | Strafe (with left/right arrows) |
| `,` `.` | Strafe left / right |
| 1 - 7 | Select weapon |
| TAB | Map |
| ESC | Menu |
| F11 | Brightness (gamma) |

Mouse: moving left/right turns, moving forward/back walks, left button fires, right button strafes (with the
movement), middle button walks forward.

## Video

Doom draws 320x200 pixels with 256 colors. The VGA output of the TTGO has 64 colors (2 bits per channel): every Doom
pixel is drawn as two VGA pixels (640x240, 640x480 timing with each line shown twice) whose colors are the two nearest
levels when a Doom color falls between them.

## Sound

The sound effects (8 bit samples of the WAD) are mixed in the SoundGenerator interrupt. The music is played by the
OPL2 emulation of PrBoom (DOSBox OPL emulator, instruments from the `GENMIDI` lump of the WAD): a task on core 1
(core 0 runs the game, core 1 also has the VGA interrupt) renders it into a buffer read by the SoundGenerator. It uses
about 30% of core 1.

## Memory

Doom keeps the lumps of the WAD and the level data in the PSRAM (4 MB usable on the ESP32), as a cache that is freed
when it is full. The static blocks allocated while playing (visplanes, arrays that grow, the MIDI data of the music)
go to a separate 768 KB area: in the same heap they were scattered among the cached lumps and the large blocks of
the next level did not fit any more, even with megabytes free. With 8 MB of PSRAM the upper 4 MB (not mapped by the
ESP32) keep a copy of the lumps read from the SD card: on the largest levels, where the cache is short, they come
back from there. Some areas of the largest levels still run slowly (5-10 fps). Translucency (a Boom effect, not in
the original Doom) is off at startup to save 64 KB; it can be enabled from the options menu.

## Building

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#Freedoom).

## Licenses

- PrBoom: GPL v2 or later (see `main/src/COPYING` and `main/src/AUTHORS`).
- Freedoom: BSD-like license (see the `COPYING.txt` of the Freedoom release); the IWAD is not part of this repository.
