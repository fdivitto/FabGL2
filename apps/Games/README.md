# Games

Complete games: sprites and collision detection, sampled sounds, joystick and mouse input, a game drawn line by line without a frame buffer, and Doom.

Every folder here is a standalone ESP-IDF project with its own README (usage, keys, required hardware).

| App | Description | Uses |
|---|---|---|
| [ClassicRacer](ClassicRacer) | Two-player retro racing game (keyboard, mouse or joystick) | - |
| [ElMuro](ElMuro) | Brick-breaker game rendered line by line with `VGADirectController` | - |
| [Freedoom](Freedoom) | Doom (PrBoom engine) with the Freedoom game data: VGA (65536 colors on the TFT displays), keyboard and mouse, sound effects and OPL2 music | PSRAM, SD card, WiFi (download) |
| [SpaceInvaders](SpaceInvaders) | Arcade shoot-'em-up game with sprites and sampled sounds | - |

The games show the tools of a game programmer: sprites over a frame buffer, pixel-precise collision detection
with `Scene` and `CollisionDetector`, sampled sounds and waveforms with `SoundGenerator`, input from the PS/2
keyboard and mouse or from a joystick wired to the GPIOs.

- SpaceInvaders is the reference: a complete game built on `Scene`, a good model for your own.
- ClassicRacer adds reusable controller classes (keyboard, mouse, GPIO joystick) and a hall of fame stored in a
  SPIFFS partition (`partitions.csv`).
- ElMuro draws the whole screen line by line with `VGADirectController`, without a frame buffer.
- Freedoom runs the complete Doom engine (PrBoom, GPL) on the ESP32 with PSRAM: the game data (`freedoom1.wad`)
  is read from the SD card (downloaded from www.fabglib.org when missing), the picture goes through `VGADirectController` (on ESP32-S3 a TFT display in 65536 colors), the music is an emulated OPL2 chip.

See [the list of all the apps](../README.md) and [Building the apps](../../README.md#building-the-apps) in the main README.
