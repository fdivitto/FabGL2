# SpaceInvaders

A complete **arcade shoot-'em-up game** (320x200, 64 colors) with sprites, collision detection and sampled
sounds.

## Screenshots

| | |
|:---:|:---:|
| ![Title screen with the score advance table](screenshots/spaceinvaders_1.webp)<br>Title screen with the score advance table | ![Playing the first level](screenshots/spaceinvaders_2.webp)<br>Playing the first level |

## How to play

Destroy the waves of aliens before they reach the ground. Hide behind the four shields (they are damaged by both
your shots and the aliens' bombs). A mystery ship crosses the top of the screen from time to time.

| Target | Points |
|---|---|
| Mystery ship | ? (random bonus) |
| Top row aliens | 30 |
| Middle row aliens | 20 |
| Bottom row aliens | 10 |

You start with 3 lives. When a wave is destroyed the next level starts; the hi-score is kept until the board is
reset.

## Controls

On the intro screen press `Space` to play with the keyboard, or click to play with the mouse (only the available
device is proposed).

| Device | Move | Fire |
|---|---|---|
| Keyboard | `Left` / `Right` arrows | `Space` |
| Mouse | Move the mouse horizontally | Left button |

After *GAME OVER* press `Space` (or click) to return to the intro.

## What it demonstrates

- `fabgl::Scene` game loop, sprites with several frames, pixel-precise collision detection
- Drawing on the background bitmap (the shields are eroded pixel by pixel)
- `fabgl::SoundGenerator::playSamples()` for sampled sound effects
- Reading the keyboard state (`isVKDown()`) and the mouse (`getNextDelta()`, `updateAbsolutePosition()`) as game
  controllers

## Hardware

- VGA output (default pins)
- Audio output on GPIO25
- PS/2 keyboard on port 0 and/or PS/2 mouse on port 1

## ESP32-S3

The game also runs on ESP32-S3 boards with a TFT display. It is tested on the Freenove ESP32-S3 Display FNK0104S
(480x320); the Freenove FNK0115 (800x480) uses the same firmware, but it is not tested yet.

- The 320x200 picture is enlarged to fill the display: 480x300 on 480x320, 640x400 on 800x480
  (`fabgl::TFTBaseController::setAutoZoom()`).
- Keyboard and mouse are Bluetooth LE ones: put them in pairing mode the first time. The intro screen always proposes
  both.
- The sounds come from the speaker of the board.
- Select the target in the build command (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)).

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#SpaceInvaders).
