Touch user interface: FabTouch {#guide_touch}
==============================

[TOC]

FabTouch (`touch/fabtouch.h`, namespace `fabgl::touch`) is a second user interface, separate from the windows of
fabgl::uiApp: pages that scroll under the finger, antialiased texts and controls, themes, animations. It is made for touch
screens and works with a mouse and a keyboard too. The same program runs on:

| Board | Display | Input |
|---|---|---|
| VGA boards (TTGO VGA32...) | 640x480, 16 colors with dithering | PS/2 mouse and keyboard, or Bluetooth LE |
| Freenove ESP32-S3 FNK0104S | 480x320 SPI, 65536 colors | touch screen, Bluetooth LE mouse and keyboard |
| Freenove ESP32-S3 FNK0115Q | 800x480 RGB panel, 65536 colors | touch screen, Bluetooth LE mouse and keyboard |

@image html touchui_1.webp "The app TouchUI on the 800x480 display"

Which one to choose:
- **FabTouch** for full screen applications used with the fingers: control panels, instruments, settings, remote controls;
- **fabgl::uiApp** (@ref guide_gui) for desktop applications: windows that overlap, code editor, menu bar, step grids,
  file dialogs, or boards without PSRAM.

They can't be on the screen together: choose one for each application. All the controls are in the app @ref app_TouchUI
"TouchUI"; @ref app_ChordFinder "ChordFinder", @ref app_SoundScope "SoundScope", @ref app_Synth "Synth", @ref app_DrumMachine "DrumMachine" and @ref app_SongPlayer "SongPlayer" are complete applications made with them. The <a href="FabGL2_Tutorial.pdf">Tutorial</a> has a chapter that builds a complete application;
the <a href="FabTouch_Reference.pdf">FabTouch Reference</a> (PDF) describes every class, with an example and its picture.


# First program {#touch_start}

```cpp
#include "touch/fabtouch.h"

using namespace fabgl::touch;

static App        app;
static Value<int> volume = 60;

extern "C" void app_main()
{
  if (!app.begin())
    return;

  auto & page = app.page();
  page.add<Label>("Volume", TextStyle::Title);
  page.add<Slider>(0, 100).bind(volume);
  page.add<Label>().bind(volume, "%d%%");
  page.add<Button>("Mute").onClick([] { volume = 0; });

  app.run();
}
```

- @ref fabgl::touch::App::begin "App::begin()" detects the board, starts the display, the touch screen, the mouse and the keyboard. It returns false when
  there isn't enough memory.
- `add<T>()` creates a control inside another one and returns a reference to it. The parent deletes it: there is nothing to
  free, and nothing to position by hand.
- @ref fabgl::touch::App::run "App::run()" never returns. It works in a task of its own: **every callback is called there**, so the application doesn't need
  locks for its controls.

The names of the controls are short (Button, Label, Page...): when `using namespace fabgl::touch` may cause conflicts, put it
inside the functions that build the pages.

`sdkconfig.defaults`: copy the three files of @ref app_TouchUI "TouchUI" (common, `.esp32`, `.esp32s3`). They enable the PSRAM
(the VGA frame buffer needs it to show all the lines and leave internal RAM to the application) and, on the ESP32-S3, the
Bluetooth keyboard and mouse.


# Layout {#touch_layout}

There are no coordinates. Containers place their children, and a page scrolls when its content is taller than the display:

| Container | Children |
|---|---|
| fabgl::touch::Page | one below the other, it scrolls |
| fabgl::touch::Row, fabgl::touch::Column | side by side, one below the other |
| fabgl::touch::Grid | in columns with the same width. `setAutoColumns(200)`: as many columns as they fit |
| fabgl::touch::Flow | side by side, on more rows when needed |
| fabgl::touch::Card | a Column on a raised background |
| fabgl::touch::Stack | one over the other |

```cpp
auto & row = page.add<Row>();
row.add<Label>("Living room", TextStyle::Title).setGrow(1);     // it takes the free space
row.add<Label>("21.5°");

auto & grid = page.add<Grid>(app.wide() ? 3 : 2);               // one more column on the larger displays
grid.add<Card>().add<Label>("First");
auto & large = grid.add<Card>();
large.setSpan(2);                                               // two columns
large.add<Label>("Second");
```

- @ref fabgl::touch::Widget "Widget::setGrow()" is the share of the free space, @ref fabgl::touch::Widget "Widget::setSize()" a fixed size, @ref fabgl::touch::Widget "Widget::setPlace()" the position inside
  the cell, @ref fabgl::touch::Box "Box::setGap()" and @ref fabgl::touch::Box "Box::setPadding()" the spaces.
- Sizes are in *units*: one pixel at 480x320, more on the larger displays, so that a control has about the same size under
  the finger. @ref fabgl::touch::App::dp "App::dp()" converts them to pixels.
- @ref fabgl::touch::App::wide "App::wide()" is true from 640 pixels up.
- @ref fabgl::touch::Widget "Widget::setVisible()", @ref fabgl::touch::Widget "Widget::setEnabled()", @ref fabgl::touch::Widget "Widget::remove()" and @ref fabgl::touch::Widget "Widget::clear()" work at any moment, also from a callback
  of the control removed.


# Controls {#touch_controls}

| | |
|---|---|
| Texts and pictures | @ref fabgl::touch::Label "Label", @ref fabgl::touch::Paragraph "Paragraph", @ref fabgl::touch::IconView "IconView", @ref fabgl::touch::Image "Image", @ref fabgl::touch::Divider "Divider", @ref fabgl::touch::Badge "Badge", @ref fabgl::touch::Led "Led", @ref fabgl::touch::Spinner "Spinner" |
| Buttons | @ref fabgl::touch::Button "Button" (filled, tonal, outline, plain; with icon; checkable), @ref fabgl::touch::Chip "Chip", @ref fabgl::touch::Tile "Tile" |
| Choices | @ref fabgl::touch::Switch "Switch", @ref fabgl::touch::Checkbox "Checkbox", @ref fabgl::touch::RadioGroup "RadioGroup", @ref fabgl::touch::Segmented "Segmented", @ref fabgl::touch::Dropdown "Dropdown" |
| Numbers | @ref fabgl::touch::Slider "Slider", @ref fabgl::touch::VSlider "VSlider", @ref fabgl::touch::RangeSlider "RangeSlider", @ref fabgl::touch::ArcSlider "ArcSlider", @ref fabgl::touch::Knob "Knob", @ref fabgl::touch::Stepper "Stepper" |
| Indicators | @ref fabgl::touch::Progress "Progress", @ref fabgl::touch::ProgressRing "ProgressRing", @ref fabgl::touch::Gauge "Gauge", @ref fabgl::touch::LevelMeter "LevelMeter" |
| Wheels and colors | @ref fabgl::touch::Roller "Roller", @ref fabgl::touch::TimePicker "TimePicker", @ref fabgl::touch::DatePicker "DatePicker", @ref fabgl::touch::ColorPicker "ColorPicker" |
| Text input | @ref fabgl::touch::TextField "TextField", @ref fabgl::touch::Keyboard "Keyboard" |
| Data | @ref fabgl::touch::ListView "ListView", @ref fabgl::touch::Chart "Chart", @ref fabgl::touch::Calendar "Calendar" |
| Music | @ref fabgl::touch::Piano "Piano", @ref fabgl::touch::Pads "Pads", @ref fabgl::touch::StepGrid "StepGrid" |
| Navigation | @ref fabgl::touch::NavView "NavView", @ref fabgl::touch::Tabs "Tabs", @ref fabgl::touch::Pager "Pager", @ref fabgl::touch::Expander "Expander", @ref fabgl::touch::Accordion "Accordion", @ref fabgl::touch::SettingsList "SettingsList" |
| Over the page | @ref fabgl::touch::Dialog "Dialog", @ref fabgl::touch::BottomSheet "BottomSheet", @ref fabgl::touch::Drawer "Drawer", @ref fabgl::touch::Menu "Menu", @ref fabgl::touch::Toast "Toast", @ref fabgl::touch::Tooltip "Tooltip" |

@image html touchui_2.webp "Controls for numbers, theme Porcelain"

Every control calls a function when the user changes it:

```cpp
page.add<Switch>(true).onChange([] (bool on) { printf("%d\n", on); });
page.add<Segmented>(std::initializer_list<char const *> { "Eco", "Comfort" }).onChange([] (int index) { printf("%d\n", index); });
page.add<Button>("Delete", ButtonStyle::Filled, Icon::Trash).setRole(Role::Danger);
```

Any control, a Card or a Label too, has @ref fabgl::touch::Widget "Widget::onTap()", @ref fabgl::touch::Widget "Widget::onDoubleTap()", @ref fabgl::touch::Widget "Widget::onLongPress()", @ref fabgl::touch::Widget "Widget::onSwipe()" and
@ref fabgl::touch::Widget "Widget::setTooltip()".

Included icons: fabgl::touch::Icon. Pictures: `python3 tools/fabtouch/make_picture.py` converts a PNG file (transparency
included) to a fabgl::touch::Picture for Image.


# Values shared with the controls and the tasks {#touch_values}

fabgl::touch::Value is a variable that the controls follow. It replaces most callbacks, and it is the simplest way to show what
another task does:

```cpp
static Value<int>  temperature = 215;      // tenths of a degree
static Value<bool> heater      = false;

// any task
void sensorTask(void *)
{
  while (true) {
    temperature = readSensor();            // no locks, no messages
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void buildPage(Page & page)
{
  page.add<Label>().bindWith(temperature, [] (int v) { return std::to_string(v / 10) + " degrees"; });
  page.add<Gauge>(0, 400).bind(temperature);
  page.add<Switch>().bind(heater);         // the control changes the value, and the value changes the control
  heater.onChange([] (bool on) { gpio_set_level(GPIO_NUM_12, on); });
}
```

- More controls can be bound to the same value, on different pages too.
- A task may write a value thousands of times per second: the controls are updated once per frame, with the last value.
- It can't be used by an interrupt. It must live as long as the controls bound to it: make it static or global.
- @ref fabgl::touch::Value::onChange "Value::onChange()" is called in the task of the user interface. @ref fabgl::touch::ValueBase::listen "ValueBase::listen()" does the same and forgets the function when
  a control is deleted.

For anything else another task calls @ref fabgl::touch::App::post "App::post()", which runs a function in the task of the user interface:

```cpp
app.post([] { app.toast("Download finished"); });
```

Timers and animations, from the task of the user interface: @ref fabgl::touch::App::every "App::every()", @ref fabgl::touch::App::after "App::after()", @ref fabgl::touch::App::animate "App::animate()", @ref fabgl::touch::App::stop "App::stop()".


# Themes {#touch_themes}

```cpp
app.setTheme(Themes::Porcelain);
app.setTheme(Themes::Midnight, 0xff7a1a);       // another accent color
```

Included: Midnight, Porcelain, Studio, Neon, Paper, Contrast (@ref fabgl::touch::Themes::get "Themes::get()" gives them by number). The theme can change while the
application runs: on the TFT displays the colors change gradually.

A fabgl::touch::Theme is a structure: colors for the TFT displays, colors for the VGA (only 00, 55, AA, FF for each channel: a monitor
shows 16 of these 64 colors), radius of the corners, borders, shadow or glow. To make a theme, copy an included one and change what
is needed:

```cpp
static Theme mine = Themes::Midnight;
mine.name   = "Mine";
mine.radius = 4;
mine.tft.colors[(int) Role::Accent] = 0x22cc88;
mine.vga.colors[(int) Role::Accent] = 0x00aa55;
app.setTheme(mine);
```

Controls don't have colors of their own but fabgl::touch::Role values (Accent, Danger, Dim...): they are right in every theme.


# Navigation and panels {#touch_panels}

fabgl::touch::NavView makes the sections of an application, with a bar at the bottom; the finger also moves the pages sideways:

```cpp
app.page().setPadding(0);
auto & view = app.page().add<NavView>();
auto & home = view.addPage("Home", Icon::Home);
auto & more = view.addPage("Settings", Icon::Gear);

auto & list = more.add<SettingsList>();
list.addSwitch(Icon::Wifi, "WiFi", "Connected").bind(wifi);
list.addRow(Icon::Sun, "Brightness").add<Slider>().bind(brightness);
list.addLink(Icon::Info, "About", "", [] { app.toast("Version 1.0"); });
```

What opens over the page is created by @ref fabgl::touch::App::show "App::show()" and deleted after it closes:

```cpp
auto & dialog = app.show<Dialog>("Delete the file?", "It can't be undone.");
dialog.addButton("Cancel", nullptr, ButtonStyle::Tonal);
dialog.addButton("Delete", [] { app.toast("Deleted", 4000, "Undo", [] { app.toast("Here it is again"); }); }).setRole(Role::Danger);

auto & sheet = app.show<BottomSheet>("Sound");      // any control can be added
sheet.add<Slider>().bind(volume);
```

@ref fabgl::touch::App::show "App::show()" doesn't wait for the answer: the functions of the buttons do the rest. A tap outside, ESC or the finger (for what comes
from a side) close a panel, unless @ref fabgl::touch::Layer::setDismissable "Layer::setDismissable()" says no.

@image html touchui_6.webp "A dialog, theme Paper"


# Text fields and keyboard {#touch_text}

```cpp
static Value<std::string> name;

auto & field = page.add<TextField>("Your name");
field.bind(name);
field.setMaxLength(20);

auto & password = page.add<TextField>("Password", TextKind::Password);
password.onSubmit([&password] (std::string const & text) {
  if (text.size() < 8)
    password.setError("At least 8 characters");
});

page.add<TextField>("Age", TextKind::Integer);      // numeric keyboard
page.add<TextField>("Notes").setLines(3);

app.setKeyboards({ &KeyboardLayouts::Italian, &KeyboardLayouts::English });
```

Touching a field opens the keyboard, and the page scrolls so that the field stays visible. Holding a letter shows its accents,
sliding on the space bar moves the cursor, holding the field opens the menu with Cut, Copy and Paste. Texts are UTF-8.

With a PS/2 keyboard connected the one on the screen never opens; with a Bluetooth keyboard it closes at the first key. See
@ref fabgl::touch::App::setPhysicalKeyboard "App::setPhysicalKeyboard()". A fabgl::touch::KeyboardLayout is a text: special keyboards take a few lines, and fabgl::touch::Keyboard
can be part of a page (@ref fabgl::touch::Keyboard::onKey "Keyboard::onKey()").

@image html touchui_4.webp "The keyboard on the screen"


# Lists, charts, calendar {#touch_data}

```cpp
auto & list = page.add<ListView>();
list.setGrow(1);
list.setRows(100000, [] (int i, ListRow & row) {         // called only for the rows on the screen
  row.text   = "Row " + std::to_string(i);
  row.detail = "Second line";
  row.icon   = Icon::Music;
});
list.onSelect([] (int i) { printf("%d\n", i); });
list.onSwipeRow(Icon::Trash, Role::Danger, [] (int i) { printf("delete %d\n", i); });

auto & chart = page.add<Chart>(60);                      // 60 points: the oldest leave
auto & level = chart.addSeries("Level", Role::Accent, ChartStyle::Area);
app.every(1000, [&level] { level.push(readSensor()); });

page.add<Calendar>(Date { 2027, 1, 14 }).onSelect([] (Date const & d) { printf("%d-%d-%d\n", d.year, d.month, d.day); });
```

After changing the data of a list call @ref fabgl::touch::ListView::refresh "ListView::refresh()", or @ref fabgl::touch::ListView::setCount "ListView::setCount()" when the number of rows changes.

@image html touchui_3.webp "Charts, theme Neon"


# Mouse and keyboard {#touch_input}

| Finger | Mouse | Keyboard |
|---|---|---|
| tap | left button | TAB and the arrows choose the control, ENTER or SPACE press it |
| drag a slider, a knob, a wheel | the same | LEFT, RIGHT |
| drag the page | wheel | PAGE UP, PAGE DOWN, HOME, END |
| long press | right button | |
| tap outside a panel | the same | ESC |

Two fingers work two controls at the same time (on the FNK0104S not when they are one above the other: see @ref input_touch_gui).
@ref fabgl::touch::Widget "Widget::setTooltip()" shows a text when the mouse stays over a control, or with a long press. @ref fabgl::touch::App::onBack "App::onBack()" is called by ESC
when there is nothing to close.

@ref fabgl::touch::App::onKey "App::onKey()" gives every key to the application before the controls: letters, digits, F1...F12, and the pedals for
page turning, which send PAGE UP and PAGE DOWN. It is the place for the shortcuts:

```cpp
app.onKey([] (KeyPress const & k) {
  if (k.key == Key::Space && !k.repeated)
    play();
  else if (k.key == Key::F1)
    showHelp();
  else
    return false;       // not a shortcut: it goes to the controls
  return true;
});
```

@ref fabgl::touch::App::onKeyUp "App::onKeyUp()" tells when a key is released, for the ones that do something as long as they are held: the notes of the
app @ref app_Synth "Synth", the erase key of @ref app_DrumMachine "DrumMachine". `KeyPress::digit` tells which digit key it is also when SHIFT is pressed.

A button calls @ref fabgl::touch::Button::onClick "onClick()" when the finger leaves it. For a command that must be in time, such as play or stop, use
@ref fabgl::touch::Button::onPress "onPress()".


# New controls {#touch_custom}

Derive a class from fabgl::touch::Widget and write `measure()` (natural size) and `draw()`:

```cpp
class Signal : public Widget {

public:

  void setBars(int value)        { m_bars = value; invalidate(); }      // drawn again at the next frame

protected:

  Size measure(int) override     { return { dp(28), dp(20) }; }

  void draw(Painter & painter) override
  {
    for (int i = 0; i < 4; ++i) {
      int h = m_area.h * (i + 1) / 4;
      painter.fillRound(Area(dp(7) * i, m_area.h - h, dp(5), h), dp(1), app().color(i < m_bars ? Role::Accent : Role::Raised));
    }
  }

private:

  int m_bars = 0;
};
```

- Coordinates start from the corner of the control. `draw()` may be called more than once for a frame, for a part of the control each
  time: it must only draw, without changing anything.
- fabgl::touch::Painter has antialiased rounded rectangles, circles, arcs, lines, gradients, shadows, texts, icons and pictures. `curve()`, `fillBelow()` and `columns()` draw
  graphs with a value for each column, `pixels()` gives the single pixels to the application.
- To receive the finger redefine `touchDistance()`, `dragKind()`, `pressed()`, `moved()`, `released()`; for animations call
  `startAnimation()` and redefine `animate()`. The sources of the included controls (`ftcontrols.cpp`, `ftbasic.cpp`) are good examples.

`clock.h` in the app @ref app_TouchUI "TouchUI" is a complete one, which follows a Value. `views.h` in the app @ref app_ChordFinder
"ChordFinder" has bigger ones: a chord chart that grows while it is written, made from fabgl::touch::ListView, and texts in fonts of its own. The ones of
@ref app_SongPlayer "SongPlayer" are mixer strips moved with more fingers, and notes that scroll with the music, the ones of
@ref app_SoundScope "SoundScope" spectrum, sonogram, tuner and oscilloscope, calculated when the data arrive and drawn 25 times per second, the ones of
@ref app_Synth "Synth" graphs whose points are moved by the finger.


# How it draws, memory and speed {#touch_speed}

At every frame only the areas that changed are drawn, in strips of a few lines kept in internal RAM, and a strip goes to the display when it
is finished: half drawn controls are never shown.

- **SPI display**: no frame buffer. A code for each block of 16x4 pixels tells which ones are different from what is on the screen:
  only those are sent.
- **RGB panel**: two frame buffers in PSRAM, exchanged during the refresh. The panel has no memory: an interrupt copies 10 rows
  from the PSRAM every 0.6 ms, and if it is late the picture flickers. Keep `CONFIG_ESP32S3_DATA_CACHE_LINE_64B=y` (it is in the
  files of TouchUI), and don't let other tasks write large blocks in PSRAM continuously.
- **VGA**: two frame buffers with 16 colors in PSRAM (300 KB), exchanged at the start of a picture. Gradients and edges are dithered; the 16 colors are chosen by the theme.

On the last two, scrolling a page moves the pointers of the rows instead of the pixels: only the rows that appear are drawn.

Measured with the app TouchUI and simulated fingers:

| | TTGO VGA32 | FNK0104S | FNK0115Q |
|---|---|---|---|
| Page moved by the finger | 58 frames/s | 25 | 30 |
| List of 1056 rows | 58 frames/s | 47 | 29 |
| Chart that moves | 17 frames/s | 40 | 28 |
| From a key of the keyboard to the picture, average | 20 ms | 6 ms | 13 ms |
| Internal RAM free with the seven pages | 170 KB | 135 KB | 125 KB |

When nothing moves nothing is drawn and the CPU is free. On the VGA pages and panels appear at once, without sliding.

@ref fabgl::touch::App "App::stats()" gives frames, times and delay from the touch to the picture: TouchUI prints them on the serial port.

On an ESP32 board without PSRAM the frame buffer goes in internal RAM: there is only one, of 480x320 pixels (77 KB) in the middle of a
512x384 video mode, and scrolling may flicker. The program sees a display like the smallest touch one: App::wide() is false.


# Without a board {#touch_test}

The FabGL Emulator runs FabTouch applications like the others (as on a VGA board). The library can also be compiled for a computer, without
ESP-IDF, except `ftdevice.cpp`: @ref fabgl::touch::App::setOutput "App::setOutput()" takes a class derived from fabgl::touch::Output, which receives the strips, and @ref fabgl::touch::App::touch "App::touch()" and
@ref fabgl::touch::App::frame "App::frame()" replace @ref fabgl::touch::App::run "App::run()". `tools/fabtouch/hosttest/run.sh` uses this to draw the pages of TouchUI for the three displays and to check
that the screen updated in pieces is identical to one drawn all at once.
