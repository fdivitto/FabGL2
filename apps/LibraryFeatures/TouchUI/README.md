# TouchUI

Tour of **FabTouch** (`touch/fabtouch.h`), the touch user interface of FabGL: all its controls and its six themes, in seven pages that
adapt to the display. FabTouch is separate from the windows of `fabui.h` (see the app
[GraphicalUserInterface](../GraphicalUserInterface)): pages scroll under the finger, texts and controls are antialiased, and the same
program runs on a VGA monitor with a mouse and on touch displays.

| Page | What it shows |
|---|---|
| **Home** | Buttons, sliders and an arc slider; the themes, chosen while the app runs (the choice is kept in the flash memory); gestures; controls that show the same value |
| **Controls** | Switches, check boxes, options, chips, tiles, lights, icons, a picture, texts on more lines |
| **Values** | Gauge, progress, knobs, stepper, faders, sound level, wheels for time and date, color picker, a clock drawn by the app |
| **Panels** | Dialog, bottom sheet, drawer, menu, drop-down list, messages, list of settings, sections that open, cards and tabs |
| **Text** | Fields for texts, passwords, numbers and notes, on-screen keyboard (its language is in the page Panels), a field in a dialog |
| **Data** | Charts (area, bars, lines: touch them to read the values) and calendar |
| **List** | 1056 rows with a field that searches them; slide a row to the left to delete it, drag the scroll bar to go far quickly |

## Screenshots

| | |
|:---:|:---:|
| ![Home, theme Midnight, 800x480](screenshots/touchui_1.webp)<br>Home, theme Midnight, 800x480 | ![Values, theme Porcelain](screenshots/touchui_2.webp)<br>Values, theme Porcelain |
| ![Data, theme Neon](screenshots/touchui_3.webp)<br>Data, theme Neon | ![Text, with the keyboard on the screen](screenshots/touchui_4.webp)<br>Text, with the keyboard on the screen |
| ![Controls, theme Studio](screenshots/touchui_5.webp)<br>Controls, theme Studio | ![A dialog, theme Paper](screenshots/touchui_6.webp)<br>A dialog, theme Paper |
| ![VGA, 640x480 with 16 colors](screenshots/touchui_7.webp)<br>VGA, 640x480 with 16 colors | ![480x320, theme Porcelain](screenshots/touchui_8.webp)<br>480x320, theme Porcelain |

The pictures are the frames made by the library for the three displays.

## Hardware

- ESP32 with PSRAM (TTGO VGA32 and similar boards): VGA 640x480 with 16 colors, PS/2 mouse and keyboard
- ESP32-S3: Freenove FNK0104S (480x320) and FNK0115Q (800x480), touch screen, or Bluetooth LE mouse and keyboard. The board is detected at startup

## Usage

- Finger: drag the page to scroll it, sideways to go to the next one. In "Gestures" try a tap, two taps, a long press and a swipe
- On-screen keyboard: hold a letter for its accents, slide on the space bar to move the cursor, hold a field for the menu with
  Cut, Copy, Paste. It isn't shown when a real keyboard is used
- Mouse: wheel to scroll, right button = long press
- Keyboard: TAB / SHIFT+TAB and the arrows move among the controls, left and right change a slider, ENTER or SPACE press a
  button, PAGE UP / PAGE DOWN / HOME / END scroll, ESC closes what is open over the page, or hides the line around the control. In a
  field: CTRL + A, C, X, V, and SHIFT + arrows select the text

Every 5 seconds the serial port shows the frames drawn, the time needed to draw and send them, the delay from the touch to the
picture and the free internal RAM.

## Source files

- `main/TouchUI.cpp`: start, saved theme, a task that changes the values shown on the pages
- `main/demopage.h`: the seven pages
- `main/clock.h`: a control made by the app, a good start for your own ones
- `main/sunset.h`: a picture converted from PNG by `tools/fabtouch/make_picture.py`

The pages have no hardware dependency: `tools/fabtouch/hosttest/run.sh` draws them on a computer and checks the library.

All the controls are described in the [FabTouch Reference](../../../docs/fabtouch/FabTouch_Reference.pdf) (PDF).

## Build

See [Building the apps](../../../README.md#building-the-apps).
