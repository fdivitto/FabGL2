# TFTTest

Test of the **TFT display controller** (`fabgl::TFT16Controller`) on an ESP32-S3 board with a TFT display.
It is tested on the **Freenove ESP32-S3 Display FNK0104S** (built-in 4" 320x480 ST7796 SPI panel) and **FNK0115Q**
(5" 800x480 16 bit RGB panel): the same build runs on both, the board is detected at startup (`fabgl::Board`).
It draws a test screen, measures the display update speed, moves a mouse pointer with a Bluetooth LE mouse or the
touch screen, and tests the sound output and the SD card of the board. Commands come from the serial console (USB).

This app builds only for ESP32-S3 (`CONFIG_IDF_TARGET="esp32s3"` in `sdkconfig.defaults`).

## What it demonstrates

- `fabgl::TFT16Controller`: 16 color frame buffer (4 bits per pixel, 75 KB at 480x320) sent to an SPI panel with DMA,
  only the changed areas; on an RGB panel (800x480, frame buffer in PSRAM) converted line by line during the refresh
- The usual `fabgl::Canvas` drawing on a TFT: text, rectangles, lines, ellipses, scrolling, palette changes
- Mouse pointer (sprite) moved by a Bluetooth LE mouse through `fabgl::PS2Controller` / `fabgl::Mouse`, or by the
  touch screen (`fabgl::FT6336` or `fabgl::GT911`, started by `fabgl::beginTouchScreen()`)
- `fabgl::SoundGenerator` on the I2S output of the board, `fabgl::FileBrowser::mountSDCard()` with the pins of the board
- `TFTBaseController::stats()` and `waitUpdate()` to measure the display speed, `setUpsideDown()`, `setBacklight()`

## Hardware

- Freenove ESP32-S3 Display FNK0104S: ST7796 SPI panel (MOSI 11, SCLK 12, CS 10, DC 46, backlight 45), FT6336U touch
  (I2C SDA 16, SCL 15, RST 18, INT 17), ES8311 codec, SD card on SDMMC; console on the USB-C port (USB-Serial/JTAG)
- Freenove ESP32-S3 Display FNK0115Q: 800x480 RGB panel (DE 40, VSYNC 41, HSYNC 39, PCLK 42, backlight 2), GT911
  touch (I2C SDA 19, SCL 20), NS4168 amplifier (BCLK 0, WS 18, DOUT 17), SD card on SPI (MISO 13, MOSI 11, CLK 12,
  CS 10); console on the USB-C port (CH340 USB-UART)
- Other panels and pins: change `begin()` (see `fabgl::TFTBusConfig`, `fabgl::TFTRGBPanelConfig` and
  `fabgl::TFTPanelInfo`).
- Optional: a Bluetooth LE mouse, or a Bluetooth LE keyboard with touchpad (put it in pairing mode)

## Usage

At startup the test screen shows the name of each corner (`TOP-LEFT`, `TOP-RIGHT`, ...), the 16 palette colors
with their names, three pure RED, GREEN and BLUE squares, lines and circles: a wrong orientation or swapped colors
are visible at once.

Open a serial monitor on the board port (for example `idf.py -p PORT monitor`) and type a command:

| Key | Command |
|---|---|
| `h` | Help |
| `t` | Draw the test screen |
| `i` | Screen size, update counters, free memory |
| `f` | Full screen fill speed (60 clears, frames per second) |
| `r` | 3000 random small rectangles: drawing speed and number of display updates |
| `x` | Text speed (characters per second) |
| `a` | 8 bouncing balls for 5 seconds (frames per second) |
| `p` | Palette rotation for 5 seconds (each change resends the whole screen) |
| `s` | Vertical scroll of 100 text lines |
| `u` | Upside down on/off (SPI panels) |
| `b` | Backlight 255, 128, 32, 0 (cyclic) |
| `o` | Touch test for 30 seconds: draws a dot where the screen is touched, prints raw and screen coordinates |
| `m` | Sound test: a scale on the I2S output of the board |
| `d` | SD card test: mounts the card, prints its size and the files of the root folder |

Measured on the FNK0104S (SPI at 80 MHz): full screen 31 fps, 8 bouncing balls 255 fps, text 41000 characters/s.
On the FNK0115Q (RGB panel, 800x480): 60 clears in 371 ms, 3000 rectangles in 85 ms, text 59000 characters/s.

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README. The target is already
ESP32-S3 (set by `sdkconfig.defaults`): `idf.py build flash` is enough.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#TFTTest).
