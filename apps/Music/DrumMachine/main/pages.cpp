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


#include <algorithm>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "pages.h"


using ft::Align;
using ft::ButtonStyle;
using ft::Icon;
using ft::Key;
using ft::Role;
using ft::TextStyle;
using fabgl::DrumMachine;
using fabgl::DrumPattern;


// black, red and orange
static ft::Theme const Theme = { "Drums",
  { { 0x0c0b0e, 0x1e1b20, 0x3a343c, 0xf8f4f0, 0xaaa2a6, 0xff5038, 0xff8c28, 0x180402, 0x3a343c, 0xf8f4f0, 0x46dc8c, 0xffc83c, 0xff3c50 } },
  { { 0x000000, 0x000000, 0x555555, 0xffffff, 0xaaaaaa, 0xff5500, 0xffaa00, 0x000000, 0x555555, 0xffffff, 0x55ff55, 0xffff00, 0xff0000 } },
  10, 0, 1, { 0, 0, 0, false, 0 } };


// second row of the pads
static constexpr char PadLetters[] = "qwertyui";

static constexpr int LightTime   = 120;      // ms
static constexpr int KnobsHeight = 78;       // with the name and the value


// -1 = not a pad
static int padOf(ft::KeyPress const & key)
{
  if (key.key != Key::Character || key.alt)
    return -1;
  if (key.digit > 0)
    return key.digit <= 8 ? key.digit - 1 : -1;
  auto p = key.text[1] || !key.text[0] ? nullptr : strchr(PadLetters, tolower(key.text[0]));
  return p ? 8 + (p - PadLetters) : -1;
}


template <typename... Args>
static std::string format(char const * text, Args... args)
{
  char buffer[64];
  snprintf(buffer, sizeof(buffer), text, args...);
  return buffer;
}


void Pages::setTheme(ft::App & app)
{
  app.setTheme(Theme);
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Parts


ft::Card & Pages::addCard(ft::Box & parent)
{
  auto & card = parent.add<ft::Card>();
  card.setGrow(1);
  card.setPadding(8);
  card.setGap(6);
  return card;
}


ft::Button & Pages::addButton(ft::Box & row, char const * text, std::function<void()> action, ButtonStyle style)
{
  auto & b = row.add<ft::Button>(text, style);
  b.setGrow(1);
  b.setSize(0, 36);
  b.onClick([this, action] { action(); refresh(); });
  return b;
}


ft::Button & Pages::addToggle(ft::Box & row, char const * text, std::function<void(bool)> action, std::function<bool()> state)
{
  auto & b = row.add<ft::Button>(text, ButtonStyle::Tonal);
  b.setGrow(1);
  b.setSize(0, 36);
  b.setCheckable(true);
  b.onChange([this, action] (bool on) { action(on); refresh(); });
  m_controls.push_back([&b, state] { b.setChecked(state()); });
  return b;
}


ft::Knob & Pages::addKnob(ft::Box & row, char const * name, int min, int max, int initial, std::function<void(int)> action, std::function<int()> state,
                          std::function<std::string(int)> text)
{
  auto & k = row.add<ft::Knob>(min, max, initial);
  k.setGrow(1);
  k.setCaption(name);
  k.onText(std::move(text));
  k.onChange([this, action] (int value) { action(value); refresh(); });
  m_controls.push_back([&k, state] { k.setValue(state(), false); });
  return k;
}


void Pages::addPads(ft::Box & parent, int columns, int rows)
{
  m_pads = &parent.add<ft::Pads>(columns, rows);
  for (int i = 0; i < Instruments; ++i) {
    m_pads->setText(i, rows > 1 ? InstrumentList[i].padText : InstrumentList[i].shortName);
    if (m_app->isVGA())
      m_pads->setLabel(i, std::string(1, i < 8 ? '1' + i : toupper(PadLetters[i - 8])).c_str());
  }
  m_pads->onPress([this] (int i) {
    // the keys have their own velocity
    if (!(m_keys & (1u << i)))
      hit(i, 2);
  });
  m_controls.push_back([this] {
    m_pads->setSelection(m_studio.selected());
    for (int i = 0; i < Instruments; ++i)
      m_pads->setMuted(i, m_studio.drums().mute(i));
  });
}


void Pages::addMixer(ft::Box & parent)
{
  m_mixer = &parent.add<Mixer>();
  m_mixer->setGrow(1);
  m_mixer->onLevel = [this] (int i, int level) {
    m_studio.drums().setLevel(i, level);
    refresh();
  };
  m_mixer->onName = [this] (int i) {
    m_studio.drums().setMute(i, !m_studio.drums().mute(i));
    refresh();
  };
  m_controls.push_back([this] {
    m_mixer->setSelection(m_studio.selected());
    for (int i = 0; i < Instruments; ++i) {
      m_mixer->setLevel(i, m_studio.drums().level(i));
      m_mixer->setMuted(i, m_studio.drums().mute(i));
    }
  });
}


void Pages::addGrid(ft::Box & parent)
{
  auto & row = parent.add<ft::Row>();
  row.setGrow(1);
  row.setGap(4);
  m_grid = &row.add<ft::StepGrid>(Instruments, StepsPerPage);
  m_grid->setGrow(1);
  for (int i = 0; i < Instruments; ++i)
    m_grid->setLabel(i, InstrumentList[i].name);
  // larger cells for the fingers
  if (!m_app->isVGA() || !m_app->wide())
    m_grid->setVisibleRows(0, 8);
  m_grid->onChange([this] (int i, int column, int value) {
    m_studio.setStep(m_stepsPage * StepsPerPage + column, i, value);
    refresh();
  });
  m_grid->onLabel([this] (int i) {
    m_studio.select(i);
    m_studio.drums().trigger(i);
    refresh();
  });
  m_grid->onLabelHold([this] (int i) {
    m_studio.drums().setMute(i, !m_studio.drums().mute(i));
    refresh();
  });
  m_controls.push_back([this] {
    m_grid->setSelection(m_studio.selected());
    for (int i = 0; i < Instruments; ++i)
      m_grid->setMuted(i, m_studio.drums().mute(i));
  });

  // what the grid shows
  auto & side = row.add<ft::Column>();
  side.setSize(52, 0);
  side.setGap(3);
  auto part = [&] (char const * name, std::function<void()> action) -> ft::Button & {
    side.add<ft::Label>(name, TextStyle::Small, Align::Center);
    auto & b = side.add<ft::Button>("", ButtonStyle::Tonal);
    b.setSize(0, 36);
    b.onClick(action);
    return b;
  };
  m_steps = &part("Steps", [this] { setStepsPage(1 - m_stepsPage); });
  m_rows  = &part("Drums", [this] { nextRows(); });
}


void Pages::addSound(ft::Box & parent)
{
  auto & drums = m_studio.drums();
  auto & card  = addCard(parent);
  auto & top   = card.add<ft::Row>();
  auto & name  = top.add<ft::Stepper>(0, Instruments - 1, 0);
  name.setGrow(1);
  name.setSize(0, 36);
  name.onText([] (int i) { return std::string(InstrumentList[i].name); });
  name.onChange([this] (int i) {
    m_studio.select(i);
    m_studio.drums().trigger(i);
    refresh();
  });
  m_controls.push_back([this, &name] { name.setValue(m_studio.selected(), false); });
  auto & kit = top.add<ft::Stepper>(0, Studio::kits() - 1, 0);
  kit.setGrow(1);
  kit.setSize(0, 36);
  kit.setTooltip("Kit");
  kit.onText([] (int i) { return std::string(Studio::kitName(i)); });
  kit.onChange([this] (int i) { m_studio.selectKit(i); refresh(); });
  m_controls.push_back([this, &kit] { kit.setValue(m_studio.kit(), false); });

  auto & info = card.add<ft::Label>("", TextStyle::Small, Align::Center);
  m_controls.push_back([this, &info] { info.setText(m_studio.soundName(m_studio.selected()).c_str()); });

  auto & buttons = card.add<ft::Row>();
  addButton(buttons, "Load WAV", [this] { showSounds(); });
  auto & back = addButton(buttons, "Kit sound", [this] {
    m_studio.restoreKitSound(m_studio.selected());
    m_studio.saveKit();
    m_studio.drums().trigger(m_studio.selected());
  });
  m_controls.push_back([this, &back] { back.setEnabled(m_studio.isUserSound(m_studio.selected())); });
  addToggle(buttons, "Mute", [this] (bool on) { m_studio.drums().setMute(m_studio.selected(), on); },
            [this] { return m_studio.drums().mute(m_studio.selected()); });

  auto & knobs = card.add<ft::Row>();
  knobs.setGrow(1);
  knobs.setSize(0, KnobsHeight);
  addKnob(knobs, "Level", 0, 100, 75, [this, &drums] (int v) { drums.setLevel(m_studio.selected(), v); }, [this, &drums] { return drums.level(m_studio.selected()); },
          [] (int v) { return format("%d", v); });
  addKnob(knobs, "Tune", -12, 12, 0, [this, &drums] (int v) { drums.setTune(m_studio.selected(), v * 100); },
          [this, &drums] { return drums.tune(m_studio.selected()) / 100; }, [] (int v) { return format("%+d st", v); });
  addKnob(knobs, "Decay", 0, 100, 100, [this, &drums] (int v) { drums.setDecay(m_studio.selected(), v); }, [this, &drums] { return drums.decay(m_studio.selected()); },
          [] (int v) { return v >= 100 ? std::string("Full") : format("%d", v); });
}


void Pages::addPattern(ft::Box & parent)
{
  auto & card = addCard(parent);
  auto & buttons = card.add<ft::Row>();
  addButton(buttons, "Save", [this] { showSave(); }, ButtonStyle::Filled);
  addButton(buttons, "Clear", [this] {
    int  index = m_studio.index();
    auto copy  = m_studio.pattern();
    m_studio.clearPattern();
    m_app->toast("Pattern cleared", 4000, "Undo", [this, index, copy] {
      m_studio.patterns[index] = copy;
      refresh();
    });
  });
  auto & modes = card.add<ft::Row>();
  addToggle(modes, "Metronome", [this] (bool on) { m_studio.setMetronome(on); }, [this] { return m_studio.metronome(); });
  addToggle(modes, "Song mode", [this] (bool on) { m_studio.setSongMode(on); }, [this] { return m_studio.songMode(); });

  auto & knobs = card.add<ft::Row>();
  knobs.setGrow(1);
  knobs.setSize(0, KnobsHeight);
  addKnob(knobs, "Tempo", DrumMachine::MIN_TEMPO, DrumMachine::MAX_TEMPO, 120, [this] (int v) { m_studio.setTempo(v); }, [this] { return m_studio.pattern().tempo; },
          [] (int v) { return format("%d bpm", v); });
  addKnob(knobs, "Swing", 50, 75, 50, [this] (int v) { m_studio.setSwing(v); }, [this] { return m_studio.pattern().swing; },
          [] (int v) { return format("%d %%", v); });
  addKnob(knobs, "Steps", 1, DrumPattern::MAX_STEPS, 16, [this] (int v) { m_studio.setLength(v); }, [this] { return m_studio.pattern().length; },
          [] (int v) { return format("%d", v); });
}


void Pages::addSong(ft::Box & parent)
{
  auto & row = parent.add<ft::Row>();
  row.setGrow(1);
  m_song = &row.add<ft::ListView>(34);
  m_song->setGrow(1);
  m_song->setSelectable(true);
  m_song->setSelection(0);

  auto & side = row.add<ft::Column>();
  side.setSize(208, 0);
  m_songPattern = &side.add<ft::Stepper>(0, Patterns - 1, 0);
  m_songPattern->setSize(0, 38);
  m_songPattern->onText([this] (int i) { return format("%02d %s", i + 1, m_studio.patterns[i].name); });
  auto position = [this] { return std::max(m_song->selection(), 0); };
  auto & first = side.add<ft::Row>();
  addButton(first, "Insert", [this, position] {
    int p = position(), length = m_studio.song().length;
    m_studio.insertInSong(p, m_songPattern->value());
    if (m_studio.song().length == length)
      m_app->toast("The song is full");
    else
      songChanged(p + 1);
  }, ButtonStyle::Filled);
  addButton(first, "Replace", [this, position] { m_studio.replaceInSong(position(), m_songPattern->value()); songChanged(position()); });
  auto & second = side.add<ft::Row>();
  addButton(second, "Delete", [this, position] { m_studio.removeFromSong(position()); songChanged(position()); });
  addButton(second, "Clear", [this] {
    if (m_studio.song().length)
      ask("Clear the song?", "All its patterns are removed from the list.", "Clear", [this] { m_studio.clearSong(); songChanged(0); });
  });
  addToggle(side, "Song mode", [this] (bool on) { m_studio.setSongMode(on); }, [this] { return m_studio.songMode(); }).setGrow(0);

  m_song->setRows(0, [this] (int i, ft::ListRow & row) {
    auto & song = m_studio.song();
    if (i >= song.length) {
      row.text = "End";
      return;
    }
    int p = song.steps[i] % Patterns;
    row.text = format("%02d   %02d  %s", i + 1, p + 1, m_studio.patterns[p].name);
    if (m_studio.drums().songPosition() == i)
      row.end = Icon::Play;
  });
  m_songPattern->setValue(m_studio.index(), false);
}


void Pages::addSetup(ft::Box & parent)
{
  auto & card = addCard(parent);
  card.setGap(10);
  auto & volume = card.add<ft::Row>();
  volume.add<ft::Label>("Volume").setSize(66, 0);
  auto & slider = volume.add<ft::Slider>(0, 100, m_studio.volume());
  slider.setGrow(1);
  slider.onChange([this] (int value) { m_studio.setVolume(value); });
  m_controls.push_back([this, &slider] { slider.setValue(m_studio.volume(), false); });
  auto & buttons = card.add<ft::Row>();
  addButton(buttons, "Save kit", [this] { m_app->toast(m_studio.saveKit() ? "Kit, levels and volume saved" : "It can't be saved: no space in the flash memory"); },
            ButtonStyle::Filled);
  addButton(buttons, "Factory reset", [this] { showReset(); });
  card.add<ft::Spacer>();
  card.add<ft::Label>("FabGL Drum \u00b7 \u00a9 2026 Fabrizio Di Vittorio \u00b7 www.fabglib.org", TextStyle::Small, Align::Center);
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Screen


void Pages::build(ft::App & app)
{
  m_app = &app;
  auto & page = app.page();
  page.clear();
  page.setPadding(0);
  page.setGap(2);
  m_controls.clear();

  auto & top = page.add<ft::Row>();
  top.setPadding(4);
  top.setGap(4);
  m_play = &top.add<ft::Button>(Icon::Play, ButtonStyle::Tonal);
  m_play->setSize(44, 32);
  m_play->onPress([this] { togglePlay(); });
  m_rec = &top.add<ft::Button>(Icon::Record, ButtonStyle::Tonal);
  m_rec->setSize(40, 32);
  m_rec->setRole(Role::Danger);
  m_rec->setCheckable(true);
  m_rec->onChange([this] (bool on) { m_studio.setRecord(on); refresh(); });
  auto arrow = [&] (Icon icon, int delta) {
    auto & b = top.add<ft::Button>(icon, ButtonStyle::Tonal);
    b.setSize(32, 32);
    b.onPress([this, delta] { m_studio.selectPattern(m_studio.index() + delta); refresh(); });
  };
  arrow(Icon::Back, -1);
  m_name = &top.add<PatternName>();
  m_name->setSize(0, 32);
  m_name->setGrow(1);
  m_name->onTap([this] { showPatterns(); });
  arrow(Icon::Forward, 1);
  m_tempo = &top.add<ft::Stepper>(DrumMachine::MIN_TEMPO, DrumMachine::MAX_TEMPO, 120);
  m_tempo->setSize(120, 32);
  m_tempo->setTooltip("Tempo");
  m_tempo->onChange([this] (int value) { m_studio.setTempo(value); refresh(); });
  m_controls.push_back([this] {
    m_tempo->setValue(m_studio.pattern().tempo, false);
    m_rec->setChecked(m_studio.record());
    m_name->set(m_studio.index(), m_studio.pattern().name, m_studio.modified(m_studio.index()));
  });

  m_status = &page.add<StatusStrip>();

  auto & pager = page.add<ft::Pager>();
  auto & tabs  = page.add<ft::Segmented>();
  tabs.setSize(0, 32);
  auto addPage = [&] (char const * name) -> ft::Page & {
    tabs.addItem(name);
    auto & p = pager.addPage();
    p.setPadding(4);
    p.setGap(4);
    return p;
  };
  // the smallest screen shows one part at a time
  if (app.wide()) {
    auto & drums = addPage("Drums");
    addPads(drums, Instruments, 1);
    m_pads->setSize(0, 40);
    addGrid(drums);
    addMixer(addPage("Mixer"));
    auto & edit = addPage("Edit").add<ft::Row>();
    edit.setGrow(1);
    addSound(edit);
    addPattern(edit);
  } else {
    addPads(addPage("Pads"), 8, 2);
    m_pads->setGrow(1);
    addGrid(addPage("Grid"));
    addMixer(addPage("Mixer"));
    addSound(addPage("Sound"));
    addPattern(addPage("Pattern"));
  }
  addSong(addPage("Song"));
  addSetup(addPage("Setup"));
  m_pages = tabs.count();
  m_page = 0;
  tabs.bind(m_page);
  pager.bind(m_page);

  app.onKey([this] (ft::KeyPress const & key) { return keyDown(key); });
  app.onKeyUp([this] (ft::KeyPress const & key) { keyUp(key); });

  for (int i = 0; i < Instruments; ++i)
    m_hits[i] = m_studio.drums().hitCount(i);
  refresh();
  refreshSong();
}


void Pages::refresh()
{
  for (auto & c : m_controls)
    c();
  refreshGrid();
}


void Pages::refreshGrid()
{
  auto & p = m_studio.pattern();
  if (m_stepsPage * StepsPerPage >= p.length)
    m_stepsPage = 0;
  int first = m_stepsPage * StepsPerPage;
  m_grid->setFirstNumber(first + 1);
  m_grid->setActiveColumns(p.length - first);
  for (int i = 0; i < Instruments; ++i)
    for (int c = 0; c < StepsPerPage; ++c)
      m_grid->setValue(i, c, p.get(first + c, i));
  m_steps->setText(m_stepsPage ? "17-32" : "1-16");
  m_steps->setEnabled(p.length > StepsPerPage);
  int rows = m_grid->visibleRows();
  m_rows->setText(rows == Instruments ? "All" : m_grid->firstRow() ? "9-16" : "1-8");
}


void Pages::setStepsPage(int page)
{
  m_stepsPage = page;
  refreshGrid();
}


// 1-8, 9-16, all
void Pages::nextRows()
{
  if (m_grid->visibleRows() == Instruments)
    m_grid->setVisibleRows(0, 8);
  else if (m_grid->firstRow() == 0)
    m_grid->setVisibleRows(8, 8);
  else
    m_grid->setVisibleRows(0, Instruments);
  refreshGrid();
}


// the list shows the names of the patterns too: they change when a pattern is saved
void Pages::refreshSong()
{
  auto & song = m_studio.song();
  if (m_song->count() != song.length + 1)
    m_song->setCount(song.length + 1);
  m_song->refresh();
}


// the flash memory is written when the user stops: meanwhile the sound could be interrupted
void Pages::songChanged(int selection)
{
  refreshSong();
  m_song->setSelection(std::min(selection, (int) m_studio.song().length));
  m_song->showRow(m_song->selection());
  if (m_songSave)
    m_app->stop(m_songSave);
  m_songSave = m_app->after(2000, [this] {
    m_songSave = 0;
    if (!m_studio.saveSong())
      m_app->toast("The song can't be saved: no space in the flash memory");
  });
}


void Pages::update()
{
  auto & drums = m_studio.drums();
  int index = m_studio.index();
  m_studio.update();
  if (index != m_studio.index())
    refresh();
  else if (m_studio.record() && drums.playing())
    refreshGrid();           // the sequencer writes the hits, and erases them

  bool playing = drums.playing();
  m_play->setIcon(playing ? Icon::Stop : Icon::Play);
  m_play->setChecked(playing);

  int step = drums.step();
  m_status->setStep(step);
  m_status->setText(m_studio.status());
  bool here = step >= 0 && drums.pattern() == &m_studio.pattern() && step / StepsPerPage == m_stepsPage;
  m_grid->setPlayhead(here ? step % StepsPerPage : -1);

  uint32_t now = m_app->time();
  for (int i = 0; i < Instruments; ++i) {
    uint8_t n = drums.hitCount(i);
    if (n != m_hits[i]) {
      m_hits[i]   = n;
      m_litEnd[i] = (now + LightTime) | 1;
    } else if (m_litEnd[i] && (int32_t) (now - m_litEnd[i]) >= 0)
      m_litEnd[i] = 0;
    bool lit = m_litEnd[i];
    m_pads->setLit(i, lit);
    m_mixer->setLit(i, lit);
    m_grid->setLit(i, lit);
  }

  // the song: where it is
  int position = drums.songPosition();
  if (position != m_songShown) {
    for (int p : { m_songShown, position })
      if (p >= 0 && p < m_song->count())
        m_song->refresh(p);
    m_songShown = position;
  }
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Dialogs


void Pages::ask(char const * title, char const * text, char const * button, std::function<void()> action)
{
  auto & dialog = m_app->show<ft::Dialog>(title, text);
  dialog.addButton("Cancel", nullptr, ButtonStyle::Plain);
  dialog.addButton(button, [this, action] { action(); refresh(); }).setRole(Role::Danger);
}


void Pages::showPatterns()
{
  auto & dialog = m_app->show<ft::Dialog>("Patterns");
  auto & list   = dialog.add<ft::ListView>(34);
  list.setBackground(Role::Card);
  list.setVisibleRows(m_app->height() / m_app->dp(34) - 4);
  list.setRows(Patterns, [this] (int i, ft::ListRow & row) {
    auto & p  = m_studio.patterns[i];
    row.text  = format("%02d  %s", i + 1, p.name);
    row.value = m_studio.modified(i) ? "not saved" : p.empty() ? "" : format("%d bpm", p.tempo);
  });
  list.setSelectable(true);
  list.setSelection(m_studio.index());
  list.showRow(m_studio.index(), false);
  list.onSelect([this] (int i) {
    m_studio.selectPattern(i);
    refresh();
  });
  dialog.addButton("Close");
}


void Pages::showSave()
{
  auto & dialog = m_app->show<ft::Dialog>("Save pattern and kit");
  auto & place  = dialog.add<ft::Stepper>(0, Patterns - 1, m_studio.index());
  place.onText([this] (int i) { return format("%02d  %s", i + 1, m_studio.patterns[i].name); });
  auto & name   = dialog.add<ft::TextField>("Name");
  name.setMaxLength(DrumPattern::NAME_LENGTH);
  name.setText(m_studio.pattern().name);
  auto save = [this, &dialog, &place, &name] {
    bool saved = m_studio.savePattern(place.value(), name.text());
    refresh();
    refreshSong();
    dialog.close();
    m_app->toast(saved ? "Saved" : "It can't be saved: no space in the flash memory");
  };
  name.onSubmit([save] (std::string const &) { save(); });
  dialog.addButton("Cancel", nullptr, ButtonStyle::Plain);
  dialog.addButton("Save", save);
}


void Pages::showReset()
{
  ask("Factory reset?", "Patterns, song and kit go back to the factory ones. Your data is erased.", "Erase", [this] {
    m_studio.factoryReset();
    refreshSong();
  });
}


void Pages::readFolder()
{
  m_entries.clear();
  if (m_folder != CardPath)
    m_entries.push_back({ "..", true });
  for (auto & e : onFolder(m_folder))
    m_entries.push_back(e);
}


// a touched file is loaded and played: the sounds can be tried one after the other
void Pages::showSounds()
{
  if (!onCard || !onFolder || !onCard()) {
    m_app->toast("SD card not found");
    return;
  }
  readFolder();
  if (m_entries.size() < 2)
    m_folder = CardPath, readFolder();       // the folder may no longer be there
  auto & dialog = m_app->show<ft::Dialog>(format("Sound of %s", InstrumentList[m_studio.selected()].name).c_str());
  auto & list   = dialog.add<ft::ListView>(34);
  list.setBackground(Role::Card);
  list.setVisibleRows(m_app->height() / m_app->dp(34) - 4);
  list.setSelectable(true);
  list.setRows(m_entries.size(), [this] (int i, ft::ListRow & row) {
    row.text = m_entries[i].name == ".." ? "Up" : m_entries[i].name;
    row.icon = m_entries[i].name == ".." ? Icon::Up : m_entries[i].folder ? Icon::Folder : Icon::Wave;
  });
  list.onSelect([this, &list] (int i) {
    auto entry = m_entries[i];
    if (entry.folder) {
      if (entry.name == "..")
        m_folder.resize(m_folder.rfind('/'));
      else
        m_folder += "/" + entry.name;
      readFolder();
      list.setSelection(-1);
      list.setCount(m_entries.size());
      list.scrollTo(0, false);
      return;
    }
    auto error = m_studio.loadSound(m_studio.selected(), m_folder + "/" + entry.name);
    if (error.empty())
      m_studio.drums().trigger(m_studio.selected());
    else
      m_app->toast((entry.name + ": " + error).c_str());
    refresh();
  });
  dialog.addButton("Folder as kit", [this] {
    m_app->toast(m_studio.loadKitFolder(m_folder).c_str(), 5000);
    refresh();
  }, ButtonStyle::Tonal);
  dialog.addButton("Close");
  dialog.onClose([this] { m_studio.saveKit(); });
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Playing


void Pages::hit(int instrument, int velocity)
{
  m_studio.select(instrument);
  m_studio.hit(instrument, velocity);
  refresh();
}


void Pages::togglePlay()
{
  if (m_studio.playing())
    m_studio.stop();
  else
    m_studio.play();
  m_eraseKeys = 0;
  update();
}


bool Pages::keyDown(ft::KeyPress const & key)
{
  int pad = padOf(key);
  if (pad >= 0) {
    uint32_t bit = 1u << pad;
    if (m_keys & bit)
      return true;           // it repeats
    m_keys |= bit;
    if (m_eraseKey && m_studio.record() && m_studio.playing()) {
      m_eraseKeys |= bit;
      m_studio.setErase(m_eraseKeys);
    } else
      hit(pad, key.shift ? 3 : key.ctrl ? 1 : 2);
    m_pads->press(pad);
    return true;
  }
  if (key.ctrl || key.alt)
    return false;
  int tempo = key.is('+') ? 1 : key.is('-') ? -1 : 0;
  if (tempo)
    m_studio.setTempo(m_studio.pattern().tempo + tempo);
  else
    switch (key.key) {
      case Key::Space:
        if (!key.repeated)
          togglePlay();
        return true;
      case Key::Backspace:
        m_eraseKey = true;
        return true;
      case Key::F1:       m_studio.setRecord(!m_studio.record());       break;
      case Key::F2:       m_studio.setSongMode(!m_studio.songMode());   break;
      case Key::F3:       m_studio.setMetronome(!m_studio.metronome()); break;
      case Key::F4:       m_studio.selectKit(m_studio.kit() + 1);       break;
      case Key::PageUp:   m_studio.selectPattern(m_studio.index() - 1); break;
      case Key::PageDown: m_studio.selectPattern(m_studio.index() + 1); break;
      case Key::Left:     m_stepsPage = 0;                              break;
      case Key::Right:    m_stepsPage = 1;                              break;
      default: {
        int p = (int) key.key - (int) Key::F5;
        if (p < 0 || p >= m_pages)
          return false;
        m_page = p;
        return true;
      }
    }
  refresh();
  return true;
}


void Pages::keyUp(ft::KeyPress const & key)
{
  int pad = padOf(key);
  if (pad >= 0) {
    uint32_t bit = 1u << pad;
    m_keys &= ~bit;
    m_pads->release(pad);
    if (m_eraseKeys & bit) {
      m_eraseKeys &= ~bit;
      m_studio.setErase(m_eraseKeys);
    }
  } else if (key.key == Key::Backspace) {
    m_eraseKey  = false;
    m_eraseKeys = 0;
    m_studio.setErase(0);
  }
}
