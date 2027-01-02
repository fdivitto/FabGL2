Graphical user interface {#guide_gui}
========================

[TOC]

FabGL offers two levels of user interface:
- fabgl::InputBox: ready-made modal dialogs (messages, text input, lists, menus, progress, file selection),
  usable with a few lines of code and no event handling;
- fabgl::uiApp: a complete windowing system with overlapping frames, controls, keyboard focus, mouse and timers.

For full screen applications used with the fingers there is a separate user interface, FabTouch: see @ref guide_touch.


# Quick dialogs with InputBox {#gui_inputbox}

```cpp
fabgl::PS2Controller PS2Controller;
fabgl::InputBox      ib;

extern "C" void app_main()
{
  PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1, KbdMode::GenerateVirtualKeys);

  ib.begin(VGA_640x480_60Hz, 500, 400, 4);        // creates its own 4-color VGA controller

  char name[32] = "";
  if (ib.textInput("Setup", "Your name", name, sizeof(name) - 1) == InputResult::Enter) {
    int choice = ib.select("Setup", "Favorite color", "Red;Green;Blue");
    ib.messageFmt("Setup", nullptr, "OK", "Hello %s, you chose %d", name, choice);
  }

  ib.end();
}
```

InputBox can also use an existing display controller (`ib.begin(&DisplayController)`) or run inside a uiApp.
InputBox::onInitApp is called when InputBox creates the application of a dialog: set a style or a theme there
(`ib.onInitApp = [&](uiApp * app) { theme.apply(app); };`, see @ref gui_dark_theme and @ref app_PCEmulator).
`theme.apply(&ib, "Title", "subtitle")` does it for every dialog and also paints a header (title and accent line) on
the screen behind them (uiDarkTheme::paintHeader()).


# Structure of a uiApp application {#gui_structure}

An application derives from fabgl::uiApp, creates its windows and controls in init() and is started with run():

```cpp
fabgl::VGA16Controller DisplayController;
fabgl::PS2Controller   PS2Controller;

class MyApp : public uiApp {

  uiLabel * label;

  void init() override {
    rootWindow()->frameStyle().backgroundColor = RGB888(0, 0, 64);

    auto frame = new uiFrame(rootWindow(), "My window", Point(50, 50), Size(300, 150));

    label = new uiLabel(frame, "Press the button", Point(10, 30));

    auto button = new uiButton(frame, "Click me", Point(10, 60), Size(80, 22));
    button->onClick = [&]() {
      label->setText("Clicked!");
      label->update();
    };
  }

} app;

extern "C" void app_main()
{
  PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1, KbdMode::GenerateVirtualKeys);

  DisplayController.begin();
  DisplayController.setResolution(VGA_640x480_60Hz);

  app.run(&DisplayController);     // returns when quit() is called
}
```

Key points:
- **Windows and controls are created with `new` and owned by their parent.** They are destroyed automatically
  when the parent is destroyed or when the application ends: never `delete` them yourself (use
  uiApp::destroyWindow() to remove one at run time).
- Every window has a parent. The root window (rootWindow()) covers the whole screen; frames (fabgl::uiFrame)
  are movable, resizable windows with a title bar; controls (buttons, labels, ...) live inside frames.
- Positions are relative to the parent window.
- run() executes the event loop in the calling task. runAsync() runs it in a new task.


# Events {#gui_events}

Events are delivered through *delegates*: public members to which you assign a function or a lambda.

| Delegate | Available on | Called when |
|---|---|---|
| onClick | uiButton, uiCheckBox, uiLabel, uiListBox | the control is clicked (or activated with the keyboard) |
| onChange | uiTextEdit, uiCheckBox, uiSlider, uiComboBox, uiListBox, uiButton (switch kind), uiKnob, uiToggleSwitch, uiLevelBar, uiTileSelector | the value changes |
| onSelect | uiSimpleMenu, uiSplitButton | an item is chosen |
| onStep | uiStepper | an arrow button is pressed (-1 or +1) |
| onNoteOn, onNoteOff | uiPianoKeyboard | a key is pressed or released (MIDI note number) |
| onKeyDown, onKeyUp | uiFrame and derived windows | a key is pressed or released while the frame is active |
| onPaint | uiFrame (no parameters), uiPaintBox, uiGraph (receive an area) | the window must be repainted |
| onShow, onHide, onResize | uiFrame | the frame is shown, hidden or resized |
| onTimer | uiFrame, uiApp | a timer created with setTimer() expires |

```cpp
auto edit = new uiTextEdit(frame, "", Point(10, 30), Size(150, 20));
edit->onChange = [=]() { printf("text: %s\n", edit->text()); };

frame->onKeyUp = [&](uiKeyEventInfo const & key) {
  if (key.VK == fabgl::VK_ESCAPE)
    quit(0);
};
```

Event handlers run in the GUI task, so they can safely create, modify and destroy windows. From other tasks,
send an event with uiApp::postEvent() instead of touching windows directly. An application event has id
`UIEVT_USER` and two values in `params.user` (fabgl::uiUserEventInfo: `code` and `data`); the destination window
receives it in its processEvent():

```cpp
class MyFrame : public uiFrame {
  ...
  void processEvent(uiEvent * event) {
    if (event->id == UIEVT_USER && event->params.user.code == DATA_READY)
      readData();                       // GUI task
    else
      uiFrame::processEvent(event);
  }
};

// another task
uiEvent evt(frame, UIEVT_USER);
evt.params.user.code = DATA_READY;
app.postEvent(&evt);                    // false if the event queue is full
```


# Updating the screen {#gui_repaint}

Changing a property (text, color, items...) does not always repaint the control: call `repaint()` on the
control (or `update()` on labels, which also recalculates their size). Repainting is queued and performed by the
GUI task.

To draw custom content, use a fabgl::uiPaintBox or the onPaint delegate of a frame, and draw with the frame
canvas:

```cpp
frame->onPaint = [=]() {
  auto cv = frame->canvas();
  cv->setPenColor(Color::BrightRed);
  cv->drawLine(0, 0, 100, 100);
};
```

List boxes (fabgl::uiListBox, fabgl::uiFileBrowser...) paint their items with the onPaintItem delegate when it is
assigned: icons, columns, tags. The item background is already filled with the selection colors:

```cpp
fileBrowser->onPaintItem = [=](int index, Rect const & r, bool selected) {
  auto cv   = fileBrowser->canvas();
  auto item = fileBrowser->content().get(index);
  cv->drawText(&fabgl::FONT_std_12, r.X1 + 14, r.Y1 + 2, item->name);   // leaves room for an icon
};
```


# Timers and modal windows {#gui_timers}

```cpp
auto timer = setTimer(frame, 1000);                 // fires frame->onTimer every second
frame->onTimer = [&](uiTimerHandle t) { /* ... */ };
killTimer(timer);
```

A modal window blocks the rest of the interface until it is closed:

```cpp
auto dlg = new uiFrame(rootWindow(), "Question", UIWINDOW_PARENTCENTER, Size(200, 100), false);
auto ok  = new uiButton(dlg, "OK", Point(70, 60), Size(60, 20));
ok->onClick = [=]() { dlg->exitModal(1); };
int result = showModalWindow(dlg);                  // returns the value passed to exitModal()
destroyWindow(dlg);
```

For simple questions use uiApp::messageBox(), uiApp::inputBox() and uiApp::fileDialog() (its last parameter can limit the listed files to some extensions, e.g. `"bas"` or `"jpg;png"`).


# Styles {#gui_styles}

Every window and control has style structures (frameStyle(), windowStyle(), buttonStyle(), labelStyle(), ...)
that can be changed directly. To style many controls consistently, derive from fabgl::uiStyle, assign a style
class ID to each control (last constructor parameter) and install the style with uiApp::setStyle():

```cpp
enum { STYLE_NONE, STYLE_BUTTON };

struct MyStyle : uiStyle {
  void setStyle(uiObject * object, uint32_t styleClassID) override {
    if (styleClassID == STYLE_BUTTON)
      ((uiButton *) object)->buttonStyle().backgroundColor = RGB888(64, 64, 128);
  }
} myStyle;

// in init():
setStyle(&myStyle);
new uiButton(frame, "Styled", Point(10, 10), Size(80, 20), uiButtonKind::Button, true, STYLE_BUTTON);
```

The windows created by uiApp::messageBox() and uiApp::inputBox() get the style classes listed in
fabgl::uiDialogStyleClasses (uiAppProps::dialogStyleClasses), so they can match the application theme:

```cpp
appProps().dialogStyleClasses.frame  = STYLE_DIALOG;
appProps().dialogStyleClasses.label  = STYLE_DIALOG_LABEL;
appProps().dialogStyleClasses.button = STYLE_BUTTON;
```

The parts of combo boxes and split buttons are separate controls: style them from the combo box with
uiCustomComboBox::listBoxControl() (the drop-down list, its border and scroll bars) and uiCustomComboBox::editControl()
(the text edit of uiComboBox, the button of uiSplitButton).

A few style fields give a more modern look (all off by default):

- uiWindowStyle::cornerRadius: rounded corners for any window with a border of 0 or 1 pixel (buttons, check boxes,
  edits, panels, popup frames...). A radio button with a radius of half its size is round. The area outside the
  corners takes the background of the nearest frame or panel ancestor (uiWindow::parentBackgroundColor(), also
  useful to give labels and controls the background of their container)
- uiFrameStyle::titleSeparatorSize (with titleSeparatorColor / activeTitleSeparatorColor): a line below the title bar
- uiFrameProps::hasSizeGrip (with uiFrameStyle::sizeGripColor): diagonal lines in the bottom-right corner of a
  resizable frame. They are painted on the frame background: leave that corner free of child controls
- uiCheckBoxStyle::filledWhenChecked: a checked box is filled with checkedBackgroundColor (border included,
  mouseOverCheckedBackgroundColor under the mouse). uiCheckBoxStyle::boldMark: thicker check mark, bigger radio dot

On paletted displays (e.g. VGA16Controller) a theme can reprogram the palette with setPaletteItem(). Canvas colors
are mapped to a palette slot through a table built from the default palette, so a reprogrammed slot is selected
with the default color of that slot (`RGB888((Color) slot)`).

With uiStyle::applyToUnstyled set, setStyle() is called also for the elements created without style class
(styleClassID = 0), so a style can theme a whole interface by object type, controls created by the library included.

The @ref app_VIC20 app themes its whole interface with its own style (custom painted program list, tile
selectors, dialogs).


# Theme (dark, light, blue) {#gui_dark_theme}

fabgl::uiDarkTheme (`uitheme.h`) is a ready to use dark flat theme: near black surfaces, thin gray lines and an
accent color (fabgl::uiThemeAccent: orange, cyan, violet, green). It is made for 16 color displays
(VGA16Controller, CVBS16Controller): uiDarkTheme::setupPalette() reprograms the palette, keeping black, white and the
colors of the message box icons in their slots. The colors are on the grid of the VGA output (2 bits per channel:
0, 85, 170, 255). Without setupPalette() the palette keeps its colors and the theme colors are approximated by the
display (@ref app_HardwareTest keeps the 16 standard colors for its color test). On 4 color displays
(VGA4Controller) setupPalette() uses black, gray, the accent and white, on 2 color displays (VGA2Controller) the background and the text
color. Every control gets the theme by type, so an existing application
changes look with two calls:

```cpp
fabgl::uiDarkTheme theme;                    // or theme(fabgl::uiThemeAccent::Violet)

class MyApp : public uiApp {
  void init() {
    theme.apply(this);                       // application style, message boxes, desktop
    new uiButton(rootWindow(), "OK", Point(10, 10), Size(80, 24));   // themed by type
  }
} app;

DisplayController.setResolution(VGA_640x480_60Hz);
theme.setupPalette(&DisplayController);      // before the application creates its windows
app.run(&DisplayController);
```

The style classes of fabgl::uiThemeStyle select the variants: accent and flat buttons (`ButtonAccent`,
`ButtonFlat`), titles (`LabelTitle`, `LabelBig`), secondary text (`LabelDim`), cards (`Card`), dialogs, popups and
taskbars. Paint with the theme colors through uiDarkTheme::ink() (fabgl::uiThemeInk). The theme uses font sizes 12-24
and 1-3 pixel borders: layouts made for the default look may need more room (place controls relative to
uiWindow::clientPos()). A derived theme can add its classes (lower than `uiThemeStyle::First`) and call
uiDarkTheme::setStyle() for the others. See @ref app_GraphicalUserInterface, @ref app_Audio, @ref app_FileBrowser and @ref app_HardwareTest.

The theme has three variants (fabgl::uiThemeVariant): `Dark` (default), `Light` (white surfaces, black text, darker
accents) and `Blue` (blue surfaces, white text, bright accents). Choose it in the constructor
(`theme(fabgl::uiThemeAccent::Cyan, fabgl::uiThemeVariant::Light)`) or change variant and accent at run time: the
styles take their colors from the palette slots, so a new palette and a repaint are enough:

```cpp
theme.setVariant(fabgl::uiThemeVariant::Blue);
theme.setAccent(fabgl::uiThemeAccent::Green);
theme.setupPalette(&DisplayController);
app.rootWindow()->repaint();
```

The @ref app_FabBASIC IDE lets the user choose variant and accent in its Options.


# Emulator launcher {#gui_machine_launcher}

fabgl::MachineLauncher and fabgl::MachineConf (`emudevs/machinelauncher.h`, not included by `fabgl.h`) are the start
screen of an emulator: the machine configurations on the left (icon, description, state), the details of the
selected one on the right, the commands below (Run, Edit, New, Clone, Remove, Files, plus the ones added with
MachineLauncher::addCommand()). MachineLauncher::setAutoRun()
optionally starts the selected machine after some seconds, unless a key is pressed.
Edit, New and Clone (a copy of the selected machine) open a configuration editor built from the field descriptions, with an optional "Create Disk Image"
button (FAT12 floppies, blank images).

The configurations are a text file, one machine per line of `tag value` pairs
(`desc "My MS-DOS" hd0 HDD_10M.IMG chs0 306,4,17 boot hd0`). The application describes its tags with an array of
fabgl::MachineConfField (type, label, Choice options with aliases, default, hint, layout) and fills what the launcher
shows of each machine in MachineLauncher::onLoadItem:

```cpp
#include "emudevs/machinelauncher.h"

static const fabgl::MachineConfField Fields[] = {
  { "desc", "Description", fabgl::MachineConfFieldType::Text },
  { "fd0",  "Floppy A",    fabgl::MachineConfFieldType::File },
  { "cpu",  "CPU",         fabgl::MachineConfFieldType::Choice, "8086;286|80286=80286", "8086" },
};

fabgl::MachineConf mconf(Fields, 3, "/SD", "machines.txt", "desc \"FreeDOS\" fd0 freedos.img\r\n");
fabgl::MachineLauncher launcher(&ibox, &theme, &mconf, "My Emulator");
launcher.onLoadItem = [&](fabgl::MachineLauncherItem * item) {
  item->addField("CPU", item->conf->choice("cpu") ? "80286" : "8086");
  item->addImage("A:", true, item->conf->get("fd0"));   // state of the image: ready, to download, missing...
};
auto conf = launcher.run(preferences.getInt("machine", 0));   // returns when a machine is started
preferences.putInt("machine", launcher.selectedIndex());
```

Paths are relative to the base directory; `http://` and `https://` values are URLs (MachineConf::imageInfo() says
whether the image is on the SD card, partially downloaded or still to download). MachineLauncher::onEditorChange
makes a field depend on another (the RAM sizes of the selected model in @ref app_MacEmulator). See
@ref app_PCEmulator and @ref app_MacEmulator.

Configurations can also be part of the firmware: MachineConf::setBuiltIn() gives them in a packed form (zero
terminated tags and values, used in place from flash, not copied to RAM), listed before the file ones and never saved or
editable (MachineConfItem::isBuiltIn()): the user edits a copy of them, made with Clone (MachineConf::clone()). MachineLauncher::setGroupTag() groups
the list by the value of a tag, with a header row per group (for a Choice field the groups follow its options and
take their labels), MachineLauncher::setListTitle() renames the list and MachineLauncherItem::setNotes() adds a text
below the details. @ref app_CHIP8 lists its 104 included programs this way:

```cpp
static char const IncludedConfs[] =
  "desc\0" "Br8kout\0" "group\0" "arcade\0" "prog\0" "br8kout\0" "ipf\0" "7\0" "\0"
  "desc\0" "Octoma\0" "group\0" "action\0" "prog\0" "octoma\0" "ipf\0" "1000\0" "\0";

mconf.setBuiltIn(IncludedConfs);
launcher.setListTitle("Programs");
launcher.setGroupTag("group");
```


# Pages on small displays {#gui_pages}

When the controls of an application don't fit on one screen (a 480x320 TFT), fabgl::uiPageSet splits them into
pages: the windows created between beginPage() and endPage() belong to a page, and showPage() shows only the
windows of that page. Windows created outside the pages (a header, a piano keyboard at the bottom) stay visible.
A fabgl::uiTileSelector with one tile per page works as tab bar:

```cpp
auto tabs = new uiTileSelector(frame, Point(130, 4), Size(186, 18));
for (int i = 0; i < 3; ++i)
  tabs->items().append("");                // empty items: the names are painted in onPaintTile
tabs->onPaintTile = [&](int index, Rect const & r, bool selected) { /* paint the tab name */ };

auto pages = new uiPageSet(frame);
pages->beginPage();
createOscillatorControls();               // page 0
pages->endPage();
pages->beginPage();
createFilterControls();                   // page 1
pages->endPage();
pages->setSelector(tabs);
pages->onPageChange = [&](int page) { /* hide again the windows of a page that are not always visible */ };
pages->showPage(0);
```

The frame paints the background of the current page in its onPaint handler (currentPage()). See the
window Studio of @ref app_GraphicalUserInterface.


# Synth and instrument controls {#gui_synth_controls}

These controls are custom painted and fully styleable. They were designed for audio applications, but are
generic:

| Control | Description |
|---|---|
| fabgl::uiKnob | rotary knob with a ring of dots: drag up/down, mouse wheel, keyboard; double click restores the default value. The text below the knob is set with setValueText() / setValueTextFmt() inside onChange |
| fabgl::uiToggleSwitch | on/off switch with an optional "ON" / "OFF" text |
| fabgl::uiLevelBar | horizontal segmented bar (led meter look), read-only or editable with the mouse and the keyboard |
| fabgl::uiLedBar | row of leds, each with a state (off or one of three colors) |
| fabgl::uiStepper | a text between "previous" and "next" arrow buttons |
| fabgl::uiTileSelector | row of selectable tiles painted by the application (onPaintTile), with optional captions |
| fabgl::uiGraph | plots a sequence of values, optionally filling the area below the curve; onPaintBackground and onPaint add markers and labels |
| fabgl::uiPianoKeyboard | on-screen piano keyboard played with the mouse (with glissando) or by the application (press() / release()) |

```cpp
auto cutoff = new uiKnob(frame, "CUTOFF", Point(10, 30), Size(60, 76));
cutoff->onChange = [=]() {
  synth.filter().setCutoff(ResonantLowPassFilter::cutoffFromPosition(cutoff->position()));
  cutoff->setValueTextFmt("%d Hz", synth.filter().cutoff());
};
cutoff->setup(0, 100, 70);                 // range and default position (calls onChange)

auto piano = new uiPianoKeyboard(frame, Point(10, 120), Size(400, 120));
piano->onNoteOn  = [&](int note) { synth.noteOn(note); };
piano->onNoteOff = [&](int note) { synth.noteOff(note); };
```

The "New Controls" window of the @ref app_GraphicalUserInterface app shows them. An instrument played with the fingers is easier to make with
@ref guide_touch "FabTouch", as the @ref app_Synth app is.


# Drum machine controls {#gui_drum_controls}

Controls for step sequencers, mixers and hardware-like front panels:

| Control | Description |
|---|---|
| fabgl::uiFader | linear fader (vertical or horizontal) with scale ticks, like the level controls of a mixing console: drag the cap or click the slot, mouse wheel, keyboard; double click restores the default value |
| fabgl::uiPad | momentary pad: onPress is called when pressed (not on release like uiButton), onRelease when released. It can be lit by the application (activity) and have a led (top or left). Multi-line text, optional key label (setKeyLabel(): the keyboard shortcut, in a corner) |
| fabgl::uiSegmentDisplay | seven segment led display (digits, some letters, decimal point), optionally slanted, with the unlit segments shown |
| fabgl::uiStepGrid | grid of cells (rows = instruments, columns = steps) with 2..4 values per cell: click and drag to paint, right click / wheel for the value. Playhead column, active columns, row labels with selection, mute and activity marks; only the changed parts are repainted |

```cpp
auto grid = new uiStepGrid(frame, Point(10, 100), Size(600, 200), 16, 16);
grid->setRowLabel(0, "BASS");
grid->onCellChange = [&](int row, int column) { pattern.set(column, row, grid->cell(row, column)); };
grid->onLabelClick = [&](int row, int button) { if (button == 3) grid->setRowMuted(row, !grid->rowMuted(row)); };
// from a timer
grid->setPlayhead(drums.step());

auto fader = new uiFader(frame, Point(10, 30), Size(24, 80));
fader->onChange = [=]() { drums.setLevel(0, fader->position()); };
fader->setup(0, 100, 80);

auto pad = new uiPad(frame, "BASS", Point(40, 30), Size(40, 30));
pad->onPress = [&]() { drums.trigger(0); };
pad->setKeyLabel("1");   // the application handles the key

auto display = new uiSegmentDisplay(frame, Point(100, 30), Size(64, 32), 3);
display->setNumber(120);
```

uiDarkTheme styles them too. The window Studio of @ref app_GraphicalUserInterface shows them. The app
@ref app_DrumMachine uses the controls of FabTouch instead (see @ref guide_touch).


# Splitter {#gui_splitter}

fabgl::uiSplitter is a thin bar between two areas: dragging it with the mouse resizes them. Horizontal splitters move up
and down, vertical ones left and right. The splitter doesn't move anything itself: onMoveBegin, onMove (distance in
pixels from the start of the drag) and onMoveEnd let the application reshape its windows, the splitter included.
uiDarkTheme styles it (the grip lights up under the mouse).

Like the frames (uiAppProps::realtimeReshaping, false by default), while dragging the splitter shows an inverted guide
band and calls onMove once, when the button is released: repainting big windows at every mouse movement is too slow on
the ESP32 (a code editor repaint takes tens of milliseconds with the frame buffer in PSRAM). uiSplitter::setRealTime(true)
calls onMove at every movement. uiSplitter::setLimits(), called from onMoveBegin, keeps the movement inside the allowed
sizes.

```cpp
auto splitter = new uiSplitter(frame, uiOrientation::Horizontal, Point(0, 200), Size(400, 6));
splitter->onMoveBegin = [&]() {
  startHeight = bottomHeight;
  splitter->setLimits(startHeight - maxHeight, startHeight - minHeight);
};
splitter->onMove      = [&](int delta) { bottomHeight = startHeight - delta; layout(); };  // layout() reshapes the windows
splitter->onMoveEnd   = [&]() { preferences.putInt("height", bottomHeight); };
```

The @ref app_FabBASIC IDE uses one to resize its Immediate pane.


# Menu bar {#gui_menu_bar}

fabgl::uiMenuBar (`uimenubar.h`, included by fabgl.h) is a classic menu bar: titles at the top of a frame, each with a
drop-down menu of items, separators, check marks and shortcut texts shown on the right. A "&" in a title or item text
marks the mnemonic letter (shown underlined). A menu opens clicking its title (moving the mouse over the other titles
switches menu), with ALT + the letter of the title (also AltGr + the letter: see fabgl::uiIsAltShortcut(), for keyboards without a
left ALT) or with F10; in an open menu Up/Down move, Left/Right switch menu,
Enter or the letter of an item chooses it, ESC or a click elsewhere closes it and gives the focus back.

The keys reach the bar through uiMenuBar::processKey(), called from the onKeyDown of the frame (it gets the keys typed
in its controls while it is the active window). The shortcuts shown in the items ("Ctrl+S") are only texts: the
application handles them like any other key. onOpen is called before a menu opens, to update its items
(setItemEnabled(), setItemChecked()); onSelect gets the identifier of the chosen item, after the menu has been closed.

```cpp
enum { CMD_OPEN, CMD_SAVE, CMD_WRAP };
auto menuBar = new uiMenuBar(frame, frame->clientPos(), Size(frame->clientSize().width, 22));
int file = menuBar->addMenu("&File");
menuBar->addItem(file, CMD_OPEN, "&Open...", "Ctrl+O");
menuBar->addItem(file, CMD_SAVE, "&Save", "Ctrl+S");
int view = menuBar->addMenu("&View");
menuBar->addItem(view, CMD_WRAP, "&Word Wrap");
menuBar->onOpen   = [&](int menu) { menuBar->setItemChecked(CMD_WRAP, wordWrap); };
menuBar->onSelect = [&](int id) { command(id); };
frame->onKeyDown  = [&](uiKeyEventInfo const & key) {
  if (!menuBar->processKey(key))    // ALT + letter, F10
    shortcut(key);                  // CTRL+O, CTRL+S...
};
```

uiDarkTheme styles the bar and its menus. The @ref app_FabBASIC IDE uses one (File, Edit, View, Run, Tools, Help).


# Code editor {#gui_code_editor}

fabgl::uiCodeEditor (`uicodeeditor.h`, included by fabgl.h) is a multi-line text editor for source code: line
numbers, syntax coloring supplied by the application, selection with keyboard and mouse, clipboard, undo/redo,
auto-indent, block indent, find, go to line, a marked line (errors), a margin painted by the application. The
@ref app_FabBASIC IDE and the @ref app_CPUSimulator are built on it.

```cpp
auto editor = new uiCodeEditor(frame, "PRINT \"Hello\"\n", Point(4, 30), Size(500, 300));
editor->codeEditorStyle().textFont = &FONT_std_14;        // fixed or variable width font
editor->codeEditorProps().indentSize = 2;
// syntax coloring: one class (0..7, index of codeEditorStyle().colors) per character
editor->onHighlight  = [&](char const * line, int length, uint8_t * classes) { basic.highlight(line, length, classes); };
editor->onCursorMove = [&]() { status->setTextFmt("Ln %d", editor->cursorLine() + 1); status->update(); };

char * text = editor->getText();    // malloc'ed copy, free() it
editor->setMarkedLine(9);           // shows line 10 with markedLineColor
editor->gotoLine(9);

// changed the font or the props after the editor was shown
editor->codeEditorStyle().textFont = &FONT_9x15;
editor->codeEditorProps().showLineNumbers = false;
editor->codeEditorProps().caretShape = uiCaretShape::Block;   // or VerticalBar (default), Underscore (uiTextEditProps too)
editor->styleChanged();

// as an output pane: read only, no horizontal scroll bar, text added at the end (keeps the last 200 lines)
output->codeEditorProps().readOnly       = true;
output->codeEditorProps().showHScrollBar = false;
output->appendText("1024\n", 200);
```

A margin on the left of the lines can show what the application knows about them, like the breakpoints, the addresses
and the machine code of the @ref app_CPUSimulator. Every line has a tag, a number that moves with the line when the text
above it changes (a new line has 0):

```cpp
editor->codeEditorProps().marginWidth = 16;                       // before showing it, or call styleChanged()
editor->onPaintMargin = [&](int line, Rect const & rect) {        // rect is in canvas coordinates
  if (line < editor->lineCount() && editor->lineTag(line)) {
    editor->canvas()->setBrushColor(Color::BrightRed);
    editor->canvas()->fillEllipse(rect.X1 + 7, (rect.Y1 + rect.Y2) / 2, 7, 7);
  }
};
editor->onMarginClick = [&](int line) {
  editor->setLineTag(line, !editor->lineTag(line));
  editor->repaintMargin(line, line);
};
```

| Keys | Action |
|---|---|
| arrows, Home/End, PgUp/PgDn, CTRL+arrows, CTRL+Home/End | move (with SHIFT: select); Home goes to the first non-blank character, then to column 0 |
| CTRL+Up/Down | scroll without moving the cursor |
| CTRL+A, CTRL+C/X/V, CTRL+Ins, SHIFT+Ins, SHIFT+Del | select all, clipboard (shared by all the editors) |
| CTRL+Z, CTRL+Y | undo, redo (typing is grouped) |
| CTRL+D, CTRL+L | duplicate line, delete line |
| Tab, SHIFT+Tab | indent; with a selection indent/unindent the lines |
| Enter, Backspace | new line with the indentation of the current one; Backspace in the indentation goes back to the previous stop |

Mouse: click and drag to select, SHIFT+click extends, double click selects a word, a click on the line numbers
selects the line, wheel scrolls. Tabs in the text are expanded to spaces (indentSize). The class fabgl::FabBasic
returns from highlight() (fabgl::BasicHighlight) match the colors set by uiDarkTheme (keywords in the accent color,
built-in commands, numbers, strings, comments): any other language can provide its own highlighter.
