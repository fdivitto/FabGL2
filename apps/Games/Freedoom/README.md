# Freedoom

The complete [Freedoom](https://freedoom.github.io) game (Phase 1, `freedoom1.wad`) on a VGA monitor, played with a
PS/2 keyboard and mouse, with sound effects and music. The engine is PrBoom (the `prboom-go` port of
[Retro-Go](https://github.com/ducalex/retro-go), GPL v2 or later) in `main/src`; `main/i_fabgl.c` and
`main/Freedoom.cpp` connect it to FabGL. Changes to the engine: the mouse code of `g_game.c` and `m_misc.c` is enabled again
(`HAVE_MOUSE` in `config.h`) and `z_zone.c` lets the app choose the allocator of the zone blocks (PSRAM only).

Needs an ESP32 with PSRAM (tested on the TTGO VGA32): the game data, the zone memory and the textures cache live
in PSRAM. It takes about 15 seconds from power on to the title screen and runs at 15-35 frames per second.

## Hardware

- ESP32 with PSRAM (TTGO VGA32 v1.4 or similar)
- VGA monitor
- PS/2 keyboard and (optional) PS/2 mouse
- SD card with the IWAD: copy `freedoom1.wad` (from the Freedoom release archive) into the folder `freedoom` of the
  card (`/SD/freedoom/freedoom1.wad`). The configuration (`prboom.cfg`) and the saved games are written there too.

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

## Building

See [Building the apps](../../../README.md#building-the-apps) in the main README.

## Licenses

- PrBoom: GPL v2 or later (see `main/src/COPYING` and `main/src/AUTHORS`).
- Freedoom: BSD-like license (see the `COPYING.txt` of the Freedoom release); the IWAD is not part of this repository.
