# Sprites

The simplest **sprite** example: three sprites move along sine waves over a grid background at 320x200.

Each sprite uses a different bitmap pixel format:

| Sprite | Format |
|---|---|
| 1 | `PixelFormat::Mask` (1 bit per pixel, single color) |
| 2 | `PixelFormat::RGBA2222` (64 colors + 2 alpha bits) |
| 3 | `PixelFormat::RGBA8888` (true color + alpha, converted to the display format) |

The demo runs on its own and speeds up over time: there are no controls.

## Screenshots

| |
|:---:|
| ![A sprite moving over the grid background](screenshots/sprites_1.webp)<br>A sprite moving over the grid background |

## What it demonstrates

- Creating `fabgl::Bitmap` objects from arrays in the supported pixel formats
- `fabgl::Sprite`, `VGAController::setSprites()` and `refreshSprites()`
- Sprites move without damaging the background (the controller saves and restores it)

## Hardware

- VGA output (default pins)

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#Sprites).
