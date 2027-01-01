/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2027 Fabrizio Di Vittorio.
  All rights reserved.


* Please contact fdivitto2013@gmail.com if you need a commercial license.


* This library and related software is available under GPL v3.

  FabGL is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  FabGL is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with FabGL.  If not, see <http://www.gnu.org/licenses/>.
 */


#pragma once


// The pages of this app: no hardware here, it is used also by tools/fabtouch/hosttest

#include <stdio.h>
#include <ctype.h>
#include <vector>

#include "touch/fabtouch.h"

#include "clock.h"
#include "sunset.h"


// The values shown on the page. Every task may read and write them: the controls follow
struct DemoValues {
  fabgl::touch::Value<int> heating    = 215;      // tenths of a degree
  fabgl::touch::Value<int> brightness = 64;
  fabgl::touch::Value<int> volume     = 72;
  fabgl::touch::Value<int> seconds    = 0;        // since the start
  fabgl::touch::Value<int> theme      = 0;
  fabgl::touch::Value<int> level      = 0;        // simulated sound, 0..100
  fabgl::touch::Value<int> alarm      = 7 * 60 + 30;
  fabgl::touch::Value<int> mode       = 1;
  fabgl::touch::Value<int> section    = 0;        // page shown
  fabgl::touch::Value<bool> wifi      = true;
  fabgl::touch::Value<uint32_t> lamp  = 0xff7a1a;
  fabgl::touch::Value<std::string> name;
  fabgl::touch::Value<fabgl::touch::Date> date;
};

inline DemoValues demoValues;


inline void buildHome(fabgl::touch::App & app, fabgl::touch::Page & page)
{
  using namespace fabgl::touch;

  auto & values = demoValues;

  auto & header = page.add<Row>();
  header.add<Label>("Living room", TextStyle::Title).setGrow(1);
  header.add<Label>("00:00", TextStyle::Strong, Align::Right).bindWith(values.seconds, [] (int v) {
    char s[16];
    snprintf(s, sizeof(s), "%02d:%02d", v / 60 % 100, v % 60);
    return std::string(s);
  });

  auto & home = page.add<Grid>(app.wide() ? 3 : 2);

  auto & heating = home.add<Card>();
  heating.setSpan(1, app.wide() ? 2 : 3);
  auto & arc = heating.add<ArcSlider>(100, 300);
  arc.bind(values.heating);
  arc.setFormat("%.1f°", .1f);
  arc.setCaption("Heating");
  arc.setGrow(1);

  struct { char const * name; Icon icon; bool on; } const DEVICES[] = {
    { "Lights", Icon::Lamp, true }, { "Fan", Icon::Fan, false }, { "Door", Icon::Lock, false }, { "Music", Icon::Music, true },
  };
  auto addDevices = [&] (Widget & parent, int first, int count) {
    for (int i = first; i < first + count; ++i) {
      auto & b = parent.add<Button>(DEVICES[i].name, ButtonStyle::Tonal, DEVICES[i].icon);
      b.setCheckable(true);
      b.setChecked(DEVICES[i].on);
      b.setGrow(1);
    }
  };
  if (app.wide())
    addDevices(home, 0, 4);
  else {
    addDevices(home.add<Row>(), 0, 2);
    addDevices(home.add<Row>(), 2, 2);
  }

  auto addSlider = [&] (Widget & parent, char const * name, Value<int> & value) -> Card & {
    auto & card = parent.add<Card>();
    auto & top  = card.add<Row>();
    top.add<Label>(name).setGrow(1);
    top.add<Label>("", TextStyle::Body, Align::Right).bind(value, "%d%%");
    card.add<Slider>(0, 100).bind(value);
    return card;
  };
  addSlider(home, "Brightness", values.brightness);
  if (app.wide())
    addSlider(home, "Volume", values.volume).setSpan(2);

  page.add<Label>("Actions", TextStyle::Title);
  auto & actions = page.add<Grid>(app.wide() ? 4 : 2);
  actions.add<Button>("Save", ButtonStyle::Filled, Icon::Check).onClick([] { printf("save\n"); });
  actions.add<Button>("Edit", ButtonStyle::Outline);
  actions.add<Button>("Cancel", ButtonStyle::Tonal).onClick([] { demoValues.heating = 215; });
  actions.add<Button>("Delete", ButtonStyle::Plain, Icon::Close);
  actions.add<Button>("Disabled").setEnabled(false);

  page.add<Label>("Themes", TextStyle::Title);
  auto & themes = page.add<Flow>();
  for (int i = 0; i < Themes::Count; ++i) {
    auto & b = themes.add<Button>(Themes::get(i).name, ButtonStyle::Tonal);
    b.setCheckable(true);
    b.setChecked(values.theme == i);
    b.onClick([&b, i] { demoValues.theme = i; b.setChecked(true); });
    values.theme.listen(&b, [&b, i] { b.setChecked(demoValues.theme == i); });
  }
  themes.add<Button>("Orange accent", ButtonStyle::Outline).onClick([&app] { app.setTheme(app.theme(), 0xff7a1a); });
  values.theme.onChange([&app] (int i) { app.setTheme(Themes::get(i)); });

  page.add<Label>("Gestures", TextStyle::Title);
  auto & pad = page.add<Card>();
  pad.setSize(0, 90);
  pad.setJustify(Justify::Between);
  pad.add<Label>("Tap, tap twice, hold or swipe here");
  auto & gesture = pad.add<Label>("-", TextStyle::Title, Align::Center);
  pad.onTap([&gesture]       { gesture.setText("Tap"); });
  pad.onDoubleTap([&gesture] { gesture.setText("Double tap"); });
  pad.onLongPress([&gesture] { gesture.setText("Long press"); });
  pad.onSwipe([&gesture] (Swipe s) {
    char const * const NAMES[] = { "Swipe left", "Swipe right", "Swipe up", "Swipe down" };
    gesture.setText(NAMES[(int) s]);
  });

  // a button that removes the card where it is
  page.add<Label>("Messages", TextStyle::Title);
  for (auto text : { "The washing machine has finished", "Window open in the kitchen", "Caffè ready" }) {
    auto & card = page.add<Card>();
    auto & row  = card.add<Row>();
    row.add<Label>(text).setGrow(1);
    row.add<Button>(Icon::Close, ButtonStyle::Plain).onClick([&card] { card.remove(); });
  }

  // all these sliders move the same value
  page.add<Label>("Volume in every room", TextStyle::Title);
  auto & rooms = page.add<Grid>(1);
  rooms.setAutoColumns(200);
  for (auto name : { "Kitchen", "Bedroom", "Bathroom", "Garden" })
    addSlider(rooms, name, values.volume);
}


// switches, choices, pictures
inline void buildControls(fabgl::touch::App & app, fabgl::touch::Page & page)
{
  using namespace fabgl::touch;

  auto & values = demoValues;
  page.add<Label>("Controls", TextStyle::Title);

  auto & grid = page.add<Grid>(app.wide() ? 3 : 2);

  auto & switches = grid.add<Card>();
  auto addSwitch = [&] (char const * name, bool on) -> Switch & {
    auto & row = switches.add<Row>();
    row.add<Label>(name).setGrow(1);
    return row.add<Switch>(on);
  };
  addSwitch("WiFi", true).bind(values.wifi);
  addSwitch("Night mode", false);
  addSwitch("Locked", true).setEnabled(false);

  auto & boxes = grid.add<Card>();
  boxes.setGap(2);
  boxes.add<Checkbox>("Notifications", true);
  boxes.add<Checkbox>("Sounds");
  boxes.add<Checkbox>("Vibration", true).setEnabled(false);

  auto & options = grid.add<Card>();
  auto & group   = options.add<RadioGroup>();
  for (auto name : { "Eco", "Comfort", "Boost" })
    group.addOption(name);
  group.bind(values.mode);

  auto & lights = grid.add<Card>();
  lights.setSpan(app.wide() ? 3 : 1);
  auto & leds   = lights.add<Row>();
  leds.setJustify(Justify::Between);
  leds.add<Led>(Role::Ok).bind(values.wifi);
  leds.add<Led>(Role::Warning, true);
  leds.add<Led>(Role::Danger, true);
  leds.add<Led>(Role::Accent);
  leds.add<Badge>(3);
  leds.add<Spinner>(24);
  auto & icons = lights.add<Row>();
  icons.setJustify(Justify::Between);
  for (auto i : { Icon::Heart, Icon::Star, Icon::Bell, Icon::Moon, Icon::Drop })
    icons.add<IconView>(i, 24, Role::Accent);

  page.add<Segmented>(std::initializer_list<char const *> { "Eco", "Comfort", "Boost" }).bind(values.mode);

  auto & chips = page.add<Flow>();
  for (auto name : { "All", "Lights", "Music", "Climate", "Safety" }) {
    auto & c = chips.add<Chip>(name);
    c.setCheckable(true);
    c.setChecked(name[0] == 'A');
  }
  chips.add<Chip>("Add", Icon::Plus);

  auto & tiles = page.add<Grid>(1);
  tiles.setAutoColumns(104);
  struct { char const * name; Icon icon; char const * detail; bool on; } const TILES[] = {
    { "Living room", Icon::Lamp, "72%", true }, { "Heating", Icon::Sun, "21.5°", false }, { "Music", Icon::Music, "Playing", true }, { "Garden", Icon::Drop, "Off", false },
  };
  for (auto const & t : TILES) {
    auto & tile = tiles.add<Tile>(t.name, t.icon, t.detail);
    tile.setCheckable(true);
    tile.setChecked(t.on);
  }

  auto & text = page.add<Card>();
  auto & row  = text.add<Row>();
  row.add<Image>(Sunset).setPlace(Place::Fill, Place::Center);
  auto & words = row.add<Paragraph>("A long text goes on over more lines: it is divided between the words, and again when the width changes.\nA picture may have transparent parts.");
  words.setGrow(1);
  words.setPlace(Place::Fill, Place::Center);
  text.add<Divider>();
  text.add<Button>("Delete everything", ButtonStyle::Filled, Icon::Trash).setRole(Role::Danger);
}


// numbers, times, colors
inline void buildValues(fabgl::touch::App & app, fabgl::touch::Page & page)
{
  using namespace fabgl::touch;

  auto & values = demoValues;
  page.add<Label>("Values", TextStyle::Title);

  auto & grid = page.add<Grid>(app.wide() ? 3 : 2);

  auto & meter = grid.add<Card>();
  auto & gauge = meter.add<Gauge>(0, 100);
  gauge.addZone(60, Role::Ok);
  gauge.addZone(85, Role::Warning);
  gauge.addZone(100, Role::Danger);
  gauge.setCaption("km/h");
  gauge.bind(values.brightness);
  gauge.setGrow(1);

  auto & ring = grid.add<Card>();
  ring.add<ProgressRing>().bind(values.brightness);
  ring.add<Progress>().bind(values.brightness);
  ring.add<Progress>().setIndeterminate(true);

  auto & knobs = grid.add<Card>();
  auto & row   = knobs.add<Row>();
  row.setJustify(Justify::Between);
  row.add<Knob>().bind(values.brightness);
  row.add<Knob>(-50, 50);
  auto & stepper = knobs.add<Stepper>(0, 100, 64);
  stepper.bind(values.brightness);
  stepper.setFormat("%d%%");

  auto & sliders = grid.add<Card>();
  sliders.add<Slider>().bind(values.brightness);
  sliders.add<RangeSlider>();
  sliders.add<LevelMeter>().bind(values.level);

  auto & faders = grid.add<Card>();
  auto & strip  = faders.add<Row>();
  strip.setJustify(Justify::Between);
  for (int v : { 30, 60, 80 })
    strip.add<VSlider>(0, 100, v);
  strip.add<LevelMeter>(true).bind(values.level);

  auto & time = grid.add<Card>();
  time.add<Label>("Alarm", TextStyle::Strong);
  time.add<TimePicker>().bind(values.alarm);

  auto & date = grid.add<Card>();
  date.add<Label>("Date", TextStyle::Strong);
  date.add<DatePicker>(2027, 1, 1);

  // a control made by this app, see clock.h
  auto & clock = grid.add<Card>();
  clock.add<Clock>().bind(values.seconds);

  auto & color = grid.add<Card>();
  color.setSpan(app.wide() ? 2 : 1);
  color.add<ColorPicker>().bind(values.lamp);
}


// what opens over the page, tabs, settings
inline void buildPanels(fabgl::touch::App & app, fabgl::touch::Page & page)
{
  using namespace fabgl::touch;

  auto & values = demoValues;
  page.add<Label>("Panels", TextStyle::Title);

  auto & open = page.add<Grid>(app.wide() ? 4 : 2);
  open.add<Button>("Dialog", ButtonStyle::Tonal).onClick([&app] {
    auto & d = app.show<Dialog>("Delete the file?", "The file \"holiday.txt\" will be deleted from the memory card. It can't be undone.");
    d.addButton("Cancel", nullptr, ButtonStyle::Tonal);
    d.addButton("Delete", [&app] { app.toast("File deleted", 4000, "Undo", [&app] { app.toast("Here it is again"); }); }).setRole(Role::Danger);
  });
  open.add<Button>("Bottom sheet", ButtonStyle::Tonal).onClick([&app] {
    auto & s = app.show<BottomSheet>("Sound");
    s.add<Slider>().bind(demoValues.volume);
    s.add<Segmented>(std::initializer_list<char const *> { "Flat", "Rock", "Voice" });
    auto & row = s.add<Row>();
    row.add<Label>("Loud").setGrow(1);
    row.add<Switch>();
  });
  open.add<Button>("Drawer", ButtonStyle::Tonal, Icon::Menu).onClick([&app] {
    auto & d = app.show<Drawer>("FabTouch");
    struct { char const * name; Icon icon; } const ITEMS[] = { { "Home", Icon::Home }, { "Controls", Icon::Check }, { "Values", Icon::Sliders }, { "Panels", Icon::Menu } };
    for (int i = 0; i < 4; ++i)
      d.addItem(ITEMS[i].name, ITEMS[i].icon, [i] { demoValues.section = i; }, demoValues.section == i);
  });
  auto & menu = open.add<Button>("Menu", ButtonStyle::Tonal);
  menu.setTooltip("Opens a list of commands");
  menu.onClick([&app, &menu] {
    auto & m = app.show<Menu>(menu);
    m.addItem("Copy", [&app] { app.toast("Copied"); });
    m.addItem("Rename", [&app] { app.toast("Renamed"); }, Icon::Edit);
    m.addItem("Delete", [&app] { app.toast("Deleted"); }, Icon::Trash);
  });

  auto & list = page.add<SettingsList>();
  list.addSwitch(Icon::Wifi, "WiFi", "Home network").bind(values.wifi);
  auto & bright = list.addRow(Icon::Sun, "Brightness").add<Slider>();
  bright.bind(values.brightness);
  auto & language = list.addRow(Icon::Edit, "Keyboard", "Try it in the page Text").add<Dropdown>(std::vector<std::string> { "English", "Italiano", "Français", "Español", "Deutsch" });
  language.setPlace(Place::Fill, Place::Center);
  language.onSelect([&app] (int i) {
    static KeyboardLayout const * const LAYOUTS[] = { &KeyboardLayouts::English, &KeyboardLayouts::Italian, &KeyboardLayouts::French, &KeyboardLayouts::Spanish, &KeyboardLayouts::German };
    app.setKeyboards({ LAYOUTS[i] });
  });
  list.addLink(Icon::Gear, "Advanced", "Memory, updates", [&app] { app.toast("Nothing here yet"); });

  auto & sections = page.add<Accordion>();
  auto & first = sections.addSection("What is FabTouch?");
  first.add<Paragraph>("A touch interface for ESP32 boards, drawn without a frame buffer when the display doesn't need one.");
  first.setOpen(true, false);
  sections.addSection("Where does it run?").add<Paragraph>("On VGA monitors, SPI displays and RGB panels.");
  auto & more = sections.addSection("Anything else?");
  more.add<Checkbox>("A control may be here too", true);

  page.add<Label>("Swipe these", TextStyle::Title);
  auto & cards = page.add<Pager>();
  cards.setDots(true);
  cards.setSize(0, 120);
  for (auto text : { "First card", "Second card", "Third card" }) {
    auto & c = cards.add<Card>();
    c.add<Label>(text, TextStyle::Title, Align::Center);
    c.add<Button>("Button", ButtonStyle::Tonal).onClick([&app, text] { app.toast(text); });
  }

  auto & tabs = page.add<Tabs>();
  tabs.setSize(0, 170);
  tabs.addTab("Sound", Icon::Music).add<Slider>().bind(values.volume);
  tabs.addTab("Display", Icon::Sun).add<Slider>().bind(values.brightness);
  tabs.addTab("About", Icon::Info).add<Paragraph>("Tabs are pages side by side, too: the finger moves them.");
}


// fields and keyboard
inline void buildText(fabgl::touch::App & app, fabgl::touch::Page & page)
{
  using namespace fabgl::touch;

  auto & header = page.add<Row>();
  header.add<Label>("New account", TextStyle::Title).setGrow(1);
  header.add<Label>("", TextStyle::Strong, Align::Right).bindWith(demoValues.name, [] (std::string v) { return v.empty() ? v : "Hello, " + v; });

  auto & grid = page.add<Grid>(app.wide() ? 2 : 1);
  auto & name = grid.add<TextField>("Your name");
  name.setIcon(Icon::User);
  name.setMaxLength(20);
  name.bind(demoValues.name);
  auto & password = grid.add<TextField>("Password", TextKind::Password);
  password.setIcon(Icon::Lock);
  auto & age = grid.add<TextField>("Age", TextKind::Integer);
  age.setIcon(Icon::Calendar);
  age.setMaxLength(3);
  auto & height = grid.add<TextField>("Height (m)", TextKind::Decimal);
  height.setIcon(Icon::Up);
  auto & notes = page.add<TextField>("Notes");
  notes.setLines(3);

  auto & buttons = page.add<Row>();
  buttons.add<Button>("Save").onClick([&app, &name, &password] {
    bool complete = true;
    if (name.text().empty()) {
      name.setError("Write your name");
      complete = false;
    }
    if (password.text().size() < 4) {
      password.setError("At least 4 characters");
      complete = false;
    }
    if (complete)
      app.toast("Saved");
  });
  buttons.add<Button>("Rename...", ButtonStyle::Tonal).onClick([&app] {
    auto & d = app.show<Dialog>("New name");
    auto & field = d.add<TextField>("Name");
    field.setText(demoValues.name);
    d.addButton("Cancel", nullptr, ButtonStyle::Tonal);
    d.addButton("OK", [&field] { demoValues.name = field.text(); });
  });
}


// charts and calendar
inline void buildData(fabgl::touch::App & app, fabgl::touch::Page & page)
{
  using namespace fabgl::touch;

  auto & values = demoValues;
  page.add<Label>("Data", TextStyle::Title);
  auto & grid = page.add<Grid>(app.wide() ? 2 : 1);

  auto & live = grid.add<Card>();
  live.add<Label>("Sound", TextStyle::Strong);
  auto & sound = live.add<Chart>(60);
  sound.setGrow(1);
  sound.setRange(0, 100);
  auto & wave = sound.addSeries("Level", Role::Accent, ChartStyle::Area);
  values.level.listen(&sound, [&wave] { wave.push(demoValues.level); });

  auto & week = grid.add<Card>();
  auto & title = week.add<Row>();
  title.add<Label>("Energy, kWh", TextStyle::Strong).setGrow(1);
  auto & bars = week.add<Chart>();
  bars.setGrow(1);
  bars.setLabels({ "Mo", "Tu", "We", "Th", "Fr", "Sa", "Su" });
  auto & used = bars.addSeries("Used", Role::Accent, ChartStyle::Bars);
  auto & made = bars.addSeries("Made", Role::Accent2, ChartStyle::Bars);
  used.set({ 8.2f, 7.5f, 9.1f, 6.8f, 7.9f, 11.4f, 12.3f });
  made.set({ 4.1f, 6.3f, 5.2f, 7.7f, 2.4f, 6.9f, 7.2f });
  title.add<Button>("Next", ButtonStyle::Tonal).onClick([&used, &made] {
    static int week = 0;
    ++week;
    std::vector<float> a, b;
    for (int i = 0; i < 7; ++i) {
      a.push_back(5 + (week * 37 + i * 53) % 80 * .1f);
      b.push_back(2 + (week * 29 + i * 31) % 70 * .1f);
    }
    used.set(a);
    made.set(b);
  });

  auto & weather = grid.add<Card>();
  weather.add<Label>("Temperature, °C", TextStyle::Strong);
  auto & lines = weather.add<Chart>();
  lines.setGrow(1);
  lines.setLabels({ "0", "3", "6", "9", "12", "15", "18", "21" });
  lines.addSeries("Today").set({ 11.5f, 10.2f, 9.8f, 13.1f, 17.6f, 19.2f, 16.4f, 13.0f });
  lines.addSeries("Yesterday", Role::Accent2).set({ 9.1f, 8.4f, 8.0f, 10.9f, 14.2f, 15.7f, 13.3f, 10.8f });

  auto & month = grid.add<Card>();
  auto & calendar = month.add<Calendar>();
  calendar.bind(values.date);
  calendar.setToday({ 2027, 1, 14 });
  calendar.setMarks([] (Date const & d) { return d.day % 9 == 4 ? Role::Danger : d.weekday() == 2 ? Role::Ok : Role::Count; });
}


// a list with many rows, and the field that looks for them
inline void buildList(fabgl::touch::App & app, fabgl::touch::Page & page)
{
  using namespace fabgl::touch;

  static std::vector<int> found;
  struct Songs {
    static std::string title(int i)
    {
      static char const * const FIRST[]  = { "Amber", "Blue", "Copper", "Distant", "Electric", "Frozen", "Golden", "Hidden", "Iron", "Jade", "Little", "Midnight", "Northern",
                                             "Orange", "Paper", "Quiet", "Red", "Silver", "Turquoise", "Velvet", "Wild", "Yellow" };
      static char const * const SECOND[] = { "Arrow", "Bridge", "City", "Dream", "Engine", "Forest", "Garden", "Harbor", "Island", "Lights", "Mirror", "Ocean", "Road", "River", "Sky", "Train" };
      return std::string(FIRST[i / 48 % 22]) + " " + SECOND[i / 3 % 16] + (i % 3 ? i % 3 == 1 ? " II" : " III" : "");
    }
    static void find(std::string const & text)
    {
      auto lower = [] (std::string s) { for (auto & c : s) c = tolower((unsigned char) c); return s; };
      auto wanted = lower(text);
      found.clear();
      for (int i = 0; i < 22 * 48; ++i)
        if (wanted.empty() || lower(title(i)).find(wanted) != std::string::npos)
          found.push_back(i);
    }
  };
  Songs::find("");

  page.setPadding(0);
  page.setGap(0);
  auto & top = page.add<Card>();
  auto & search = top.add<TextField>("Search among 1056 songs");
  search.setIcon(Icon::Search);
  auto & list = page.add<ListView>();
  list.setGrow(1);
  list.setVisibleRows(3);
  list.setSelectable(true);
  list.setRows(found.size(), [] (int i, ListRow & row) {
    int song = found[i];
    row.text   = Songs::title(song);
    row.detail = "Album " + std::to_string(song / 12 + 1) + ", track " + std::to_string(song % 12 + 1);
    row.icon   = Icon::Music;
    char time[8];
    snprintf(time, sizeof(time), "%d:%02d", 2 + song % 4, song * 7 % 60);
    row.value  = time;
  });
  list.onSwipeRow(Icon::Trash, Role::Danger, [&app, &list] (int i) {
    app.toast((Songs::title(found[i]) + " removed").c_str());
    found.erase(found.begin() + i);
    list.setCount(found.size());
  });
  list.onHold([&app] (int i) { app.toast(Songs::title(found[i]).c_str()); });
  search.onChange([&list] (std::string const & text) {
    Songs::find(text);
    list.setSelection(-1);
    list.setCount(found.size());
    list.scrollTo(0, false);
  });
}


// Returns the page Home
inline fabgl::touch::Page & buildDemoPage(fabgl::touch::App & app)
{
  using namespace fabgl::touch;

  app.page().setPadding(0);
  auto & view = app.page().add<NavView>();
  auto & home = view.addPage("Home", Icon::Home);
  buildHome(app, home);
  buildControls(app, view.addPage("Controls", Icon::Check));
  buildValues(app, view.addPage("Values", Icon::Sliders));
  buildPanels(app, view.addPage("Panels", Icon::Menu));
  buildText(app, view.addPage("Text", Icon::Edit));
  buildData(app, view.addPage("Data", Icon::Calendar));
  buildList(app, view.addPage("List", Icon::Music));
  view.bar().setBadge(3, 2);
  view.bar().bind(demoValues.section);
  view.pager().bind(demoValues.section);
  return home;
}
