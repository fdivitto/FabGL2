# InputBox

Guided tour of **`fabgl::InputBox`**: ready-made modal dialogs (messages, menus, text input, selections, progress
bars, file and folder browsers) that need just one function call each, without writing a GUI.

The demo shows the dialogs one after the other (640x350 window on a 640x480 screen), then restarts:

1. **Welcome message**, closed automatically after 10 seconds (`setAutoOK()`): the countdown is shown in the button
2. **Progress bar** with an *Abort* button
3. **Simple menu** built from a `;`-separated string, and a second menu built from a `StringList`
4. **Items selection** with extra buttons: *Add* (asks a value with a text input), *Remove* (asks a
   confirmation) and *Options*, a button with a drop-down of sub-items (*Edit*, *Restore*, *Advanced*)
5. **Quiz**: a single-choice selection with a *Submit* button
6. **Text input**: asks your name and greets you
7. **Folder browser** and **file selector** on the SD card (`/SD`) or, if no SD card is present, on the internal
   SPIFFS partition (`/Flash`, formatted on first use)
8. **WiFi configuration wizard**: proposes the saved network, if any (the same for all the FabGL apps), or scans the networks (progress box), lets you pick one from a menu, asks the
   password (masked text input) and connects, showing the result; a network that works is saved
9. **Restart** message

## Screenshots

| | |
|:---:|:---:|
| ![Simple menu: click on one item](screenshots/inputbox_2.webp)<br>Simple menu: click on one item | ![Item selection with extra buttons (Add, Remove and the Options split button)](screenshots/inputbox_3.webp)<br>Item selection with extra buttons (Add, Remove and the Options split button) |
| ![Folder browser on the SD card](screenshots/inputbox_4.webp)<br>Folder browser on the SD card | ![Progress bar with the Abort button](screenshots/inputbox_1.webp)<br>Progress bar with the Abort button |

## Controls

Every dialog can be used with the mouse or the keyboard:

| Key | Action |
|---|---|
| `Enter` | Default button (OK / Submit) |
| `Esc` | Cancel |
| `Up` / `Down` | Move the selection in menus and lists |
| `Tab` | Move the focus to the next control |

## What it demonstrates

- `InputBox::message()`, `messageFmt()`, `menu()`, `select()`, `textInput()`, `progressBox()`,
  `folderBrowser()`, `fileSelector()`, `setupButton()` (extra and drop-down buttons), `setAutoOK()`
- `fabgl::StringList`, `fabgl::WiFiScanner`, `fabgl::WiFiManager`, `FileBrowser::mountSDCard()` /
  `mountSPIFFS()`
- Custom painting of the background (`InputBox::onPaint`)

## Hardware

- VGA output (default pins)
- PS/2 keyboard on port 0 and/or PS/2 mouse on port 1
- Optional SD card

## Build

The app ships a `partitions.csv` with a SPIFFS partition.
See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#InputBox).
