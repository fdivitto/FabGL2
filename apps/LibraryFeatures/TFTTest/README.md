# TFTTest

Test of the **TFT display controller** (`fabgl::TFT16Controller`) on an ESP32-S3 board with an SPI TFT display.
It is tested on the **Freenove ESP32-S3 Display FNK0104S** (built-in 4" 320x480 ST7796 panel), whose pins are the
defaults. It draws a test screen, measures the display update
speed and moves a mouse pointer with a Bluetooth LE mouse. Commands come from the serial console (USB).

This app builds only for ESP32-S3 (`CONFIG_IDF_TARGET="esp32s3"` in `sdkconfig.defaults`).

## What it demonstrates

- `fabgl::TFT16Controller`: 16 color frame buffer (4 bits per pixel, 75 KB at 480x320) sent to the panel with DMA,
  only the changed rows and columns
- The usual `fabgl::Canvas` drawing on a TFT: text, rectangles, lines, ellipses, scrolling, palette changes
- Mouse pointer (sprite) moved by a Bluetooth LE mouse through `fabgl::PS2Controller` / `fabgl::Mouse`, or by the
  touch screen (`fabgl::FT6336` attached to the mouse)
- `TFTBaseController::stats()` and `waitUpdate()` to measure the display speed, `setUpsideDown()`, `setBacklight()`

## Hardware

- An ESP32-S3 board with an ST7796 SPI panel; tested on the Freenove ESP32-S3 Display FNK0104S (default pins: MOSI 11, SCLK 12, CS 10, DC 46, backlight 45). Other panels
  and pins: change `begin()` (see `fabgl::TFTBusConfig` and `fabgl::TFTPanelInfo`).
- FT6336U touch controller (FNK0104S pins: I2C SDA 16, SCL 15, RST 18, INT 17)
- Optional: a Bluetooth LE mouse, or a Bluetooth LE keyboard with touchpad (put it in pairing mode)
- USB connection to the USB-C port of the board (USB-Serial/JTAG console)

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
| `u` | Upside down on/off |
| `b` | Backlight 255, 128, 32, 0 (cyclic) |
| `o` | Touch test for 30 seconds: draws a dot where the screen is touched, prints raw and screen coordinates |

Measured on the FNK0104S (SPI at 80 MHz): full screen 31 fps, 8 bouncing balls 71 fps, text 23800 characters/s.

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README. The target is already
ESP32-S3 (set by `sdkconfig.defaults`): `idf.py build flash` is enough.
