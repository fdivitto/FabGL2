# FileBrowser

A small **file manager** with a graphical user interface. It browses the internal flash (SPIFFS) and the SD card,
manages files and directories and **downloads files from the Internet** (HTTP and HTTPS).

The window (640x480 with PSRAM, 400x300 without; 16 colors, dark theme) contains the file browser on the left, the command buttons on the
right and, at the bottom, the used/free space of the current drive and the WiFi status.

## Screenshots

| | |
|:---:|:---:|
| ![Root folder: the internal flash (SPIFFS) and the SD card](screenshots/filebrowser_1.webp)<br>Root folder: the internal flash (SPIFFS) and the SD card | ![Files on the SD card, with used and free space and the WiFi state](screenshots/filebrowser_2.webp)<br>Files on the SD card, with used and free space and the WiFi state |

## Usage

The file browser root shows the available drives: `flash` (SPIFFS) and `SD` (SD card, if inserted). Double-click
(or press `Enter` on) a directory to enter it, `..` to go up.

| Button | Action |
|---|---|
| **Create Dir** | Creates a directory in the current folder |
| **Create Empty File** | Creates an empty file in the current folder |
| **Rename** | Renames the selected file or directory |
| **Delete** | Deletes the selected file or directory (asks a confirmation) |
| **Format** | Formats the current drive, or the drive selected in the root (asks a confirmation; all data is lost) |
| **Setup WiFi** | Shows the WiFi networks found (the name can also be typed) and asks the password, saves them in NVS (shared by all the FabGL apps) and connects. At the next boot the app connects automatically |
| **Download** | Asks a URL (HTTP or HTTPS) and downloads the file into the current folder; the file name is the last part of the URL. A window shows the progress (Abort button); an interrupted download is resumed the next time. Asks to set up the WiFi when not connected |

Both drives are formatted automatically if they cannot be mounted.

## What it demonstrates

- `uiFileBrowser` control, `uiApp::inputBox()` and `messageBox()`
- `fabgl::FileBrowser`: SPIFFS and SD card mount, directory operations, `format()`, `getFSInfo()`
- `fabgl::WiFiManager` (network list and password dialog, credentials in NVS, shared by the FabGL apps) and
  `fabgl::Downloader` (HTTPS with the certificate bundle, redirects, progress window, resume)
- Memory tuning to run VGA, WiFi, TLS and the SD card together (see `sdkconfig.defaults`)
- The dark theme of the library (`fabgl::uiDarkTheme`) on a `VGA16Controller`: `setupPalette()` after
  `setResolution()` and `apply()` in `init()`. Every control, message box and input box gets the theme by type.
  16 colors also halve the frame buffer (60 KB instead of 120 KB with `VGAController`)

## Hardware

- VGA output (default pins)
- PS/2 keyboard on port 0 and PS/2 mouse on port 1
- Optional SD card. Default connections (TTGO VGA32 slot): MISO = GPIO16 (2 on PICO-D4 boards),
  MOSI = GPIO17 (12 on PICO-D4), CLK = GPIO14, CS = GPIO13
- Optional PSRAM (TTGO VGA32 v1.4, ESP32-SBC-FabGL...): the frame buffer goes there and the screen is 640x480
  (`sdkconfig.defaults.esp32`, see the User Guide section "Frame buffer in PSRAM"); without PSRAM it stays in internal
  RAM at 400x300, leaving enough memory for WiFi and HTTPS. With PSRAM the SD card and SPIFFS are mounted before the
  video starts (the PSRAM can't be read during the many flash accesses of the SPIFFS mount); formatting SPIFFS makes
  the screen flicker until it ends.

### ESP32-S3

On ESP32-S3 (tested on the Freenove ESP32-S3 Display FNK0104S and FNK0115Q, same build) the app uses the whole TFT
display (480x320, or 800x480 on the FNK0115Q with the larger 640x480 layout)
(`fabgl::TFT16Controller`: the app declares a `fabgl::Display16Controller` and starts it with
`fabgl::beginDisplay16()`, the same source builds for VGA and TFT), Bluetooth LE keyboard and mouse, SD card of the
board: FNK0104S on the SDMMC peripheral with a 4 bit bus (CLK 38, CMD 40, D0 39, D1 41, D2 48, D3 47), FNK0115Q on SPI
(MISO 13, MOSI 11, CLK 12, CS 10), the defaults of `FileBrowser::mountSDCard()` on ESP32-S3. The SD card
is not formatted when it can't be mounted (use the Format button). TLS and WiFi buffers go to PSRAM
(`sdkconfig.defaults.esp32s3`). To build it see the Build section below.

## Build

The app ships a `partitions.csv` (2 MB application + SPIFFS).
See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#FileBrowser).

To build it for the ESP32-S3 board (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)), select the target in the build command; `sdkconfig.defaults.esp32s3` is then applied automatically:

```bash
idf.py set-target esp32s3 build flash
```

`idf.py set-target esp32 build flash` goes back to the classic ESP32 (VGA, PS/2).
