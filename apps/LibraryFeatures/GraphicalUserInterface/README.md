# GraphicalUserInterface

Tour of the **FabGL GUI** (`fabui.h`): overlapping windows, mouse and keyboard input, every control of the
library (standard, instrument, drum machine and text editing controls), at 640x480 with 16 colors, with a modern dark flat theme (Metro like: near black surfaces,
thin gray lines, orange accent). The accent color can be changed in `main/Theme.h` (orange, cyan, violet, green).

The screen looks like a desktop: a wallpaper, a **taskbar** at the bottom and a **Start menu** with one tile per
test. The taskbar has the *Start* button (opens and closes the Start menu), buttons to open the main windows
directly, and the free memory on the right. At boot the app mounts the SD card, if there is one (file browser and
file dialogs).

| Start menu tile | What it shows |
|---|---|
| **Controls** | The standard controls: text edit, normal / accent / switch / split buttons, list box, normal and editable combo boxes, check box, radio buttons, horizontal and vertical sliders |
| **New Controls** | The newer controls, connected to each other: tile selector and knobs that change the waveform drawn by a graph, toggle switches, a stepper that changes the octave of a piano keyboard, a volume level bar that drives the activity leds, a progress bar |
| **Editor** | A small text editor: menu bar (File, Edit, View, Help; `ALT` + letter or `F10`), code editor with line numbers and C syntax coloring, a splitter that resizes the output pane below (a read-only code editor that logs the commands), status line. *File* opens and saves text files with the file dialog, *Edit* has clipboard, undo/redo and *Go to Line* (`uiApp::inputBox()`), *View* toggles line numbers, output pane and block cursor |
| **Studio** | Four pages selected by tabs (`uiPageSet` + `uiTileSelector`). *Mixer*: pads (click or keys `1`-`6`), vertical faders, a horizontal master fader, seven segment displays (level, hits). *Sequencer*: a step grid playing a drum pattern (playhead, activity marks; click/drag to edit, right click or wheel for the value, right click on a name mutes the row), play switch, tempo fader, BPM and step displays. *Colors*: color list box, color combo box and color box (the 16 palette slots), a simple menu that selects the picture of an image control. *Files*: file browser (the root lists the mounted drives) |
| **Paint Box** | A custom-painted chart with a horizontal scroll bar (`uiPaintBox`) |
| **Modal Dialog** | A modal window with a form (text edits in a card, buttons in the footer): the rest of the UI is blocked until *Close* is pressed |
| **Message Boxes** | A sequence of message boxes with 1-3 buttons and the different icons (info, question, error, warning, none) |
| **Input Box** | The `InputBox` dialogs (message, progress bar, menus) opened from inside a GUI application (they keep the default look) |
| **Text Input** | A text typed in a dialog (`uiApp::inputBox()`) |
| **Clock** | An analog clock window updated by a timer (time since boot: the board has no RTC) |
| **Create Frame** | Creates a new window at a random position (move, resize, minimize, maximize and close it) |
| **Destroy Frame** | Destroys the last created window |

## Screenshots

| | |
|:---:|:---:|
| ![Desktop with the wallpaper and the taskbar: Start menu, window buttons and free memory](screenshots/graphicaluserinterface_1.webp)<br>Desktop with the wallpaper and the taskbar: Start menu, window buttons and free memory | ![Controls window: buttons, text edit, list box, combo boxes, check box, radio buttons and sliders](screenshots/graphicaluserinterface_2.webp)<br>Controls window: buttons, text edit, list box, combo boxes, check box, radio buttons and sliders |
| ![New Controls window: tile selector, graph, knobs, toggle switches, stepper, led and level bars, progress bar and piano keyboard](screenshots/graphicaluserinterface_3.webp)<br>New Controls window: tile selector, graph, knobs, toggle switches, stepper, led and level bars, progress bar and piano keyboard | ![Paint Box and Clock windows](screenshots/graphicaluserinterface_4.webp)<br>Paint Box and Clock windows |
| ![Editor window: menu bar, code editor with syntax coloring, splitter and output pane](screenshots/graphicaluserinterface_5.webp)<br>Editor window: menu bar, code editor with syntax coloring, splitter and output pane | ![Studio window, Sequencer page: step grid with the playhead, play switch, tempo fader, segment displays](screenshots/graphicaluserinterface_6.webp)<br>Studio window, Sequencer page: step grid with the playhead, play switch, tempo fader, segment displays |

## Controls

- **Mouse**: click, drag window title bars to move them, drag window borders to resize, use the buttons in the
  title bar to minimize, maximize and close. Knobs: drag up/down or use the wheel. Piano: click the keys
- **Keyboard**: `Tab` / `Shift+Tab` move the focus, `Space` / `Enter` press the focused button, the arrow keys
  move in lists, combo boxes, sliders, knobs, steppers, tile selectors and level bars. Editor: `ALT` + the underlined
  letter or `F10` open the menus, `CTRL+O` opens a file, `CTRL+G` goes to a line, the usual editing keys
  (`CTRL+C/X/V/Z/Y/A`). Studio: keys `1`-`6` hit the pads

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
  `uiLedBar`, `uiPianoKeyboard`, `uiFader`, `uiPad`, `uiSegmentDisplay`, `uiStepGrid`, `uiColorListBox`,
  `uiColorComboBox`, `uiColorBox`, `uiImage` (RGBA2222 bitmaps), `uiSimpleMenu`, `uiFileBrowser`, `uiMenuBar`,
  `uiCodeEditor` (with a highlighter for C written in the app), `uiSplitter`, `uiPageSet`
- `uiApp::fileDialog()`, `uiApp::inputBox()`; windows created when opened the first time (Editor, Studio): creating
  many windows inside `init()` fills the event queue, which is processed only after `init()`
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

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#GraphicalUserInterface).

To build it for the ESP32-S3 board (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)), select the target in the build command; `sdkconfig.defaults.esp32s3` is then applied automatically:

```bash
idf.py set-target esp32s3 build flash
```

`idf.py set-target esp32 build flash` goes back to the classic ESP32 (VGA, PS/2 or Bluetooth).
