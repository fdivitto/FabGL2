# GraphicalUserInterface

Tour of the **FabGL GUI** (`fabui.h`): overlapping windows, mouse and keyboard input, all the standard controls
and the newer ones, at 640x480 with 16 colors, with a modern dark flat theme (Metro like: near black surfaces,
thin gray lines, orange accent). The accent color can be changed in `main/Theme.h` (orange, cyan, violet, green).

The screen looks like a desktop: a wallpaper, a **taskbar** at the bottom and a **Start menu** with one tile per
test. The taskbar has the *Start* button (opens and closes the Start menu), buttons to open the main windows
directly, and the free memory on the right.

| Start menu tile | What it shows |
|---|---|
| **Controls** | The standard controls: text edit, normal / accent / switch / split buttons, list box, normal and editable combo boxes, check box, radio buttons, horizontal and vertical sliders |
| **New Controls** | The newer controls, connected to each other: tile selector and knobs that change the waveform drawn by a graph, toggle switches, a stepper that changes the octave of a piano keyboard, a volume level bar that drives the activity leds, a progress bar |
| **Paint Box** | A custom-painted chart with a horizontal scroll bar (`uiPaintBox`) |
| **Modal Dialog** | A modal window with a form (text edits in a card, buttons in the footer): the rest of the UI is blocked until *Close* is pressed |
| **Message Boxes** | A sequence of message boxes with 1-3 buttons and the different icons (info, question, error, warning, none) |
| **Input Box** | The `InputBox` dialogs (message, progress bar, menus) opened from inside a GUI application (they keep the default look) |
| **Clock** | An analog clock window updated by a timer (time since boot: the board has no RTC) |
| **Create Frame** | Creates a new window at a random position (move, resize, minimize, maximize and close it) |
| **Destroy Frame** | Destroys the last created window |

## Screenshots

| | |
|:---:|:---:|
| ![Desktop with the wallpaper and the taskbar: Start menu, window buttons and free memory](screenshots/graphicaluserinterface_1.webp)<br>Desktop with the wallpaper and the taskbar: Start menu, window buttons and free memory | ![Controls window: buttons, text edit, list box, combo boxes, check box, radio buttons and sliders](screenshots/graphicaluserinterface_2.webp)<br>Controls window: buttons, text edit, list box, combo boxes, check box, radio buttons and sliders |
| ![New Controls window: tile selector, graph, knobs, toggle switches, stepper, led and level bars, progress bar and piano keyboard](screenshots/graphicaluserinterface_3.webp)<br>New Controls window: tile selector, graph, knobs, toggle switches, stepper, led and level bars, progress bar and piano keyboard | ![Paint Box and Clock windows](screenshots/graphicaluserinterface_4.webp)<br>Paint Box and Clock windows |

## Controls

- **Mouse**: click, drag window title bars to move them, drag window borders to resize, use the buttons in the
  title bar to minimize, maximize and close. Knobs: drag up/down or use the wheel. Piano: click the keys
- **Keyboard**: `Tab` / `Shift+Tab` move the focus, `Space` / `Enter` press the focused button, the arrow keys
  move in lists, combo boxes, sliders, knobs, steppers, tile selectors and level bars

## What it demonstrates

- The dark theme of the library (`fabgl::uiDarkTheme`, `main/Theme.h` selects the accent): it reprograms the 16
  color palette and styles every window and control, message boxes included. Style classes (`fabgl::uiThemeStyle`)
  select the variants: accent and flat buttons, titles, cards, dialog footer, popup, taskbar. Custom painting uses
  the theme colors through `theme.ink()`
- Styling options used by the theme: round radio buttons (`uiWindowStyle::cornerRadius`), a line below the title bar
  (`uiFrameStyle::titleSeparatorSize`), the size grip of resizable windows (`uiFrameProps::hasSizeGrip`), thicker
  check marks (`uiCheckBoxStyle::boldMark`)
- `uiApp`, `uiFrame`, modal windows (`showModalWindow()`), `messageBox()`, timers (`setTimer()` / `onTimer`),
  windows without title used as taskbar and popup menu, painting on the root window (wallpaper)
- Controls: `uiLabel`, `uiStaticLabel`, `uiTextEdit`, `uiButton`, `uiSplitButton`, `uiListBox`, `uiComboBox`,
  `uiCheckBox` (check box and radio button), `uiSlider`, `uiPanel`, `uiPaintBox`, `uiProgressBar`, `uiKnob`,
  `uiToggleSwitch`, `uiStepper`, `uiTileSelector` (tiles painted with `onPaintTile`), `uiGraph`, `uiLevelBar`,
  `uiLedBar`, `uiPianoKeyboard`
- Anchors (controls that follow the window size), event handlers as lambdas
- `uiApp::runAsync()` to run the application in its own task

## Hardware

- VGA output (default pins)
- PS/2 keyboard on port 0 and PS/2 mouse on port 1, or a Bluetooth LE keyboard and mouse: at boot the app looks
  for the PS/2 devices and, when none answers, uses Bluetooth (`PS2Controller::setBluetoothFallback()`, NimBLE
  settings in `sdkconfig.defaults.esp32`). To pair a Bluetooth device, boot without PS/2 devices and put it in
  pairing mode. Without PS/2 devices the app starts after about 2.5 seconds (PS/2 detection timeouts).
- PSRAM (optional): on boards that have it the 640x480 frame buffer goes to PSRAM
  (`VGA16Controller::setFrameBufferCaps()`, PSRAM at 80 MHz in `sdkconfig.defaults.esp32`), leaving the internal
  RAM to Bluetooth. Without PSRAM and with Bluetooth the screen gets fewer lines.

### ESP32-S3

On ESP32-S3 (tested on the Freenove ESP32-S3 Display FNK0104S and FNK0115Q, same build) the app uses the whole TFT
display (480x320 or 800x480)
(`fabgl::TFT16Controller`: the app declares a `fabgl::Display16Controller` and starts it with
`fabgl::beginDisplay16()`, the same source builds for VGA and TFT) and a Bluetooth LE keyboard and mouse (settings in `sdkconfig.defaults.esp32s3`). The
windows are sized for 640x480: some of them don't fit the 480x320 screen. To build it see the Build section below.

## Build

See [Building the apps](../../../README.md#building-the-apps) in the main README.

To build it for the ESP32-S3 board (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)), select the target in the build command; `sdkconfig.defaults.esp32s3` is then applied automatically:

```bash
idf.py set-target esp32s3 build flash
```

`idf.py set-target esp32 build flash` goes back to the classic ESP32 (VGA, PS/2 or Bluetooth).
