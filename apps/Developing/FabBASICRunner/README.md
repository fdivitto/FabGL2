# FabBASICRunner

Runs a **FabBASIC program at power on**, without the editor of the [FabBASIC](../FabBASIC) app: the board boots
straight into the program. Use it as a template to ship a BASIC program as a standalone application.

The program is written in the C++ source as a string (`Program`, at the top of `main/FabBASICRunner.cpp`): here it is
**Snaker**, the snake game. The snake eats the apples and grows longer; hitting a wall or its own tail ends the game.
Every 5 apples the level goes up and the snake gets faster.

## Screenshots

| | |
|:---:|:---:|
| ![Title screen](screenshots/fabbasicrunner_1.webp)<br>Title screen | ![Playing](screenshots/fabbasicrunner_2.webp)<br>Playing |

## Usage

| Key | Action |
|---|---|
| `ENTER` or `SPACE` | start a game (title screen), play again (game over) |
| Arrow keys or `W` `A` `S` `D` | turn the snake (two turns can be typed ahead) |
| `P` | pause / continue |
| `ESC` | back to the title screen |
| `CTRL+C` | stops the program: it starts again |

The program runs again whenever it ends. A compile or runtime error is shown on the screen and on the serial
console (with the line number, counted from the first line of `Program`); a key restarts the program.

## Running your own program

- **Another program in the source:** replace the text between `R"BASIC(` and `)BASIC"` with your program. Write and
  try it first in the [FabBASIC](../FabBASIC) IDE, then paste it here.
- **A program on the SD card:** the comments in `app_main()` show how to mount the SD card and load the program from
  a file (for example `/SD/snaker.bas`) instead of the string.
- **SD card for the program** (`open`, `dirlist`, `chdir`, `download`...): uncomment `FileBrowser::mountSDCard()`
  and `runtime.setBasePath("/SD")` in `app_main()`. The card is mounted before the display: on ESP32 the VGA frame
  buffer in PSRAM can't be read while the SD card is mounted.
- **WiFi for the program** (`httpget`, `download`, `webstart`, `mqttconnect`, `llmask`...): uncomment the include of
  `network/downloader.h`, the `preferences` and `wifi` globals, the WiFi block of `app_main()` (set the network name
  and the password) and `runtime.setWiFiManager(&wifi)`.

The language, its commands and many examples are in the
[FabBASIC Manual](../../../docs/fabbasic/FabBASIC_Manual.pdf) (PDF; in Italian:
[Manuale FabBASIC](../../../docs/fabbasic/FabBASIC_Manuale.pdf)).

## What it demonstrates

- `fabgl::BasicRuntime`: display, keyboard, mouse and sound given to the interpreter, `compile()`, `begin()` /
  `end()` around `FabBasic::restart()` and `run()`, error line and message
- A BASIC program embedded in the firmware as a C++ raw string literal
- Loading the program from the SD card, the SD card and the WiFi network for the program (as comments)
- FabBASIC: subs and functions with local variables, typed arrays (`int8`), a ring buffer, keyboard input with
  `inkey` / `getkey`, graphics, fonts and centered text, sound effects and `play`

## Hardware

- VGA output (default pins), PS/2 keyboard on port 0, audio on GPIO 25
- Optional PSRAM (TTGO VGA32 v1.4, ESP32-SBC-FabGL...): the frame buffer goes there and the screen is 640x480
  (`sdkconfig.defaults.esp32`); without PSRAM the screen is 400x300 in internal RAM, leaving memory for WiFi and HTTPS.
  The game adapts the field to the screen size.
- SD card: only if enabled in the source. Default connections (TTGO VGA32 slot): MISO = GPIO16 (2 on PICO-D4 boards),
  MOSI = GPIO17 (12 on PICO-D4), CLK = GPIO14, CS = GPIO13.

### ESP32-S3

On ESP32-S3 (tested on the Freenove ESP32-S3 Display FNK0104S, 480x320; same build for the FNK0115Q, 800x480) the app
uses the whole TFT display (frame buffer in PSRAM), I2S audio and a Bluetooth LE keyboard. Select the target in the build command (see
[ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)); `sdkconfig.defaults.esp32s3` is then applied
automatically:

```bash
idf.py set-target esp32s3 build flash
```

## Build

The app ships a `partitions.csv` (one 4 MB flash application partition: the interpreter links the network code).
See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#FabBASICRunner).
