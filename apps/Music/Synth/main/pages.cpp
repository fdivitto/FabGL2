/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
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


#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "pages.h"


using ft::Align;
using ft::ButtonStyle;
using ft::Icon;
using ft::Key;
using ft::Place;
using ft::TextStyle;
using fabgl::SynthArpeggiator;
using fabgl::SynthLFO;
using fabgl::SynthVoice;


// black and amber
static ft::Theme const Theme = { "Synth",
  { { 0x100e11, 0x211e22, 0x383439, 0xf8f4ee, 0xb4aca4, 0xffac1c, 0xff7c2c, 0x160e02, 0x383439, 0xf8f4ee, 0x46dc8c, 0xffd23c, 0xff5a50 } },
  { { 0x000000, 0x000000, 0x555555, 0xffffff, 0xaaaaaa, 0xffaa00, 0xff5500, 0x000000, 0x555555, 0xffffff, 0x55ff55, 0xffff00, 0xff5555 } },
  10, 0, 1, { 0, 0, 0, false, 0 } };


static struct { int first; char const * name; } const Groups[] = {
  {  0, "Brass" },
  {  8, "Strings and pads" },
  { 18, "Leads" },
  { 28, "Bass" },
  { 38, "Keys and organs" },
  { 46, "Plucks and bells" },
  { 54, "Sequencer and effects" },
};

static constexpr int GroupsCount = sizeof(Groups) / sizeof(Groups[0]);


static constexpr int KnobsHeight = 76;       // with the name and the value


// keys of a real keyboard: the semitone they play, from the first key of the piano. The last ones are for the Italian layout
static struct { char const * text; int semitone; } const NoteKeys[] = {
  { "a", 0 }, { "w", 1 }, { "s", 2 }, { "e", 3 }, { "d", 4 }, { "f", 5 }, { "t", 6 }, { "g", 7 }, { "y", 8 }, { "h", 9 }, { "u", 10 }, { "j", 11 },
  { "k", 12 }, { "o", 13 }, { "l", 14 }, { "p", 15 }, { ";", 16 }, { "'", 17 }, { "]", 18 },
  { ":", 16 }, { "\"", 17 }, { "}", 18 },
  { "\u00f2", 16 }, { "\u00e7", 16 }, { "\u00e0", 17 }, { "\u00b0", 17 }, { "+", 18 }, { "*", 18 },
};

static constexpr int LabeledKeys = 19;       // the first ones are written on the piano


// -1 = not a note
static int semitoneOf(ft::KeyPress const & key)
{
  if (key.key != Key::Character)
    return -1;
  char c = key.text[1] ? 0 : tolower(key.text[0]);
  for (auto & k : NoteKeys)
    if (c ? k.text[0] == c && !k.text[1] : !strcmp(k.text, key.text))
      return k.semitone;
  return -1;
}


template <typename... Args>
static std::string format(char const * text, Args... args)
{
  char buffer[48];
  snprintf(buffer, sizeof(buffer), text, args...);
  return buffer;
}


static std::string formatTime(int ms)
{
  return ms < 1000 ? format("%d ms", ms) : format("%.2f s", ms / 1000.0);
}


// "SAWTOOTH" -> "Sawtooth"
static std::string capitalized(char const * text)
{
  std::string r = text;
  for (size_t i = 1; i < r.size(); ++i)
    r[i] = tolower(r[i]);
  return r;
}


static std::string formatPercent(int value)
{
  return format("%d %%", value);
}


static std::string formatCutoff(int position)
{
  int hz = fabgl::ResonantLowPassFilter::cutoffFromPosition(position);
  return hz < 1000 ? format("%d Hz", hz) : format("%.1f kHz", hz / 1000.0);
}


static int oscillatorShape(int wave, int phase)
{
  return SynthVoice::waveformShape((fabgl::SynthWaveform) wave, phase);
}


static int lfoShape(int wave, int phase)
{
  return SynthLFO::waveformShape((fabgl::LFOWaveform) wave, phase);
}


void Pages::setTheme(ft::App & app)
{
  app.setTheme(Theme);
  app.setExtraColors(vgaInks());
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Parts


ft::Card & Pages::addCard(ft::Grid & parent, int columns)
{
  auto & card = parent.add<ft::Card>();
  card.setSpan(columns);
  card.setPadding(6);
  card.setGap(4);
  return card;
}


ft::Row & Pages::addTitle(ft::Card & card, char const * text)
{
  auto & row = card.add<ft::Row>();
  row.add<ft::Label>(text, TextStyle::Strong);
  row.add<ft::Spacer>();
  return row;
}


ft::Row & Pages::addKnobs(ft::Card & card)
{
  auto & row = card.add<ft::Row>();
  row.setGap(4);
  row.setSize(0, KnobsHeight);
  return row;
}


template <typename F>
WheelKnob & Pages::addKnob(ft::Box & row, char const * name, int min, int max, int initial, F field, std::function<std::string(int)> text)
{
  auto & k = row.add<WheelKnob>(min, max, initial);
  k.setGrow(1);
  k.setCaption(name);
  k.onText(std::move(text));
  k.onChange([this, field] (int value) { field(m_sound) = value; changed(); });
  m_controls.push_back([this, field, &k] { k.setValue(field(m_sound), false); });
  return k;
}


void Pages::addOscillator(ft::Grid & parent, int columns)
{
  auto & card  = addCard(parent, columns);
  auto & name  = addTitle(card, "Oscillator").add<ft::Label>("", TextStyle::Small);
  name.setVisible(!m_app->wide());       // no room
  auto & graph = card.add<WaveGraph>(oscillatorShape);
  graph.setGrow(1);
  auto & waves = card.add<WaveChoice>(oscillatorShape, SAW + 1);
  waves.onChange([this] (int i) { m_sound.wave = i; changed(); });
  m_controls.push_back([this, &waves] { waves.setIndex(m_sound.wave, false); });
  m_graphs.push_back([this, &graph, &name] {
    graph.setWave(m_sound.wave);
    name.setText(capitalized(SynthVoice::waveformName((fabgl::SynthWaveform) m_sound.wave)).c_str());
  });
}


void Pages::addLFO(ft::Grid & parent, int columns)
{
  auto & card  = addCard(parent, columns);
  auto & name  = addTitle(card, "LFO").add<ft::Label>("", TextStyle::Small);
  auto & waves = card.add<WaveChoice>(lfoShape, L_RND + 1);
  waves.onChange([this] (int i) { m_sound.lfoWave = i; changed(); });
  m_controls.push_back([this, &waves] { waves.setIndex(m_sound.lfoWave, false); });
  // where there is room
  name.setVisible(!m_app->wide());
  auto graph = m_app->wide() ? &card.add<WaveGraph>(lfoShape) : nullptr;
  if (graph)
    graph->setGrow(1);
  m_graphs.push_back([this, &name, graph] {
    if (graph)
      graph->setWave(m_sound.lfoWave);
    name.setText(capitalized(SynthLFO::waveformName((fabgl::LFOWaveform) m_sound.lfoWave)).c_str());
  });
  auto & knobs = addKnobs(card);
  if (!graph)
    knobs.setGrow(1);
  addKnob(knobs, "Rate", 0, 100, 60, [] (Preset & p) -> auto & { return p.lfoRate; },
          [] (int v) { return format("%.1f Hz", SynthLFO::rateFromPosition(v)); });
  addKnob(knobs, "Filter", 0, 100, 0, [] (Preset & p) -> auto & { return p.lfoCutoff; }, formatPercent);
  addKnob(knobs, "Amp", 0, 100, 0, [] (Preset & p) -> auto & { return p.lfoAmp; }, formatPercent);
}


void Pages::addEnvelope(ft::Grid & parent, int columns, bool filter)
{
  auto & card  = addCard(parent, columns);
  addTitle(card, filter ? "Filter envelope" : "Amp envelope");
  auto & graph = card.add<EnvelopeGraph>();
  graph.setGrow(1);
  auto & knobs = addKnobs(card);
  addKnob(knobs, "Attack", 0, EnvelopeGraph::MaxAttack, 10, [=] (Preset & p) -> auto & { return filter ? p.fAttack : p.attack; }, formatTime);
  addKnob(knobs, "Decay", 0, EnvelopeGraph::MaxDecay, 200, [=] (Preset & p) -> auto & { return filter ? p.fDecay : p.decay; }, formatTime);
  addKnob(knobs, "Sustain", 0, 100, 70, [=] (Preset & p) -> auto & { return filter ? p.fSustain : p.sustain; }, formatPercent);
  addKnob(knobs, "Release", 0, EnvelopeGraph::MaxRelease, 300, [=] (Preset & p) -> auto & { return filter ? p.fRelease : p.release; }, formatTime);
  size_t last = m_controls.size(), first = last - 4;
  graph.onChange = [this, filter, first, last] (EnvelopeGraph::Times const & t) {
    auto & p = m_sound;
    (filter ? p.fAttack  : p.attack)  = t.attack;
    (filter ? p.fDecay   : p.decay)   = t.decay;
    (filter ? p.fSustain : p.sustain) = t.sustain;
    (filter ? p.fRelease : p.release) = t.release;
    for (size_t i = first; i < last; ++i)
      m_controls[i]();
    changed();
  };
  m_graphs.push_back([this, filter, &graph] {
    auto & p = m_sound;
    graph.setTimes(filter ? EnvelopeGraph::Times { p.fAttack, p.fDecay, p.fSustain, p.fRelease }
                          : EnvelopeGraph::Times { p.attack, p.decay, p.sustain, p.release });
  });
}


void Pages::addFilter(ft::Grid & parent, int columns)
{
  auto & card = addCard(parent, columns);
  auto & on   = addTitle(card, "Low-pass filter").add<ft::Switch>();
  on.onChange([this] (bool value) { m_sound.filterOn = value; changed(); });
  m_controls.push_back([this, &on] { on.setChecked(m_sound.filterOn); });

  // on the smallest screen the knobs are beside the graph, that is as high as the page
  bool wide    = m_app->wide();
  auto & row   = card.add<ft::Row>();
  auto & graph = wide ? card.add<FilterGraph>(m_player) : row.add<FilterGraph>(m_player);
  (wide ? (ft::Widget &) graph : row).setGrow(1);
  graph.setGrow(1);
  auto & knobs = wide ? addKnobs(card) : row.add<ft::Row>();
  if (!wide)
    knobs.setSize(190, 0);
  row.setVisible(!wide);
  size_t first = m_controls.size();
  addKnob(knobs, "Cutoff", 0, 100, 70, [] (Preset & p) -> auto & { return p.cutoff; }, formatCutoff);
  addKnob(knobs, "Resonance", 0, 100, 50, [] (Preset & p) -> auto & { return p.resonance; }, formatPercent);
  addKnob(knobs, "Envelope", -100, 100, 40, [] (Preset & p) -> auto & { return p.envAmount; }, [] (int v) { return format("%+d %%", v); });
  graph.onChange = [this, first] (int cutoff, int resonance) {
    m_sound.cutoff    = cutoff;
    m_sound.resonance = resonance;
    m_controls[first]();
    m_controls[first + 1]();
    changed();
  };
  m_graphs.push_back([this, &graph] { graph.update(m_sound.filterOn, m_sound.cutoff, m_sound.resonance); });
}


void Pages::addArpeggiator(ft::Grid & parent, int columns)
{
  auto & card = addCard(parent, columns);
  auto & top  = card.add<ft::Row>();
  auto toggle = [&] (char const * text, uint8_t PresetArp::* field) {
    auto & b = top.add<ft::Button>(text, ButtonStyle::Tonal);
    b.setGrow(1);
    b.setSize(0, 34);
    b.setCheckable(true);
    b.onChange([this, field] (bool on) { m_sound.arp.*field = on; changed(); });
    m_controls.push_back([this, field, &b] { b.setChecked(m_sound.arp.*field); });
  };
  toggle("Arpeggiator", &PresetArp::on);
  toggle("Latch", &PresetArp::latch);

  static char const * const Modes[] = { "Up", "Down", "Up / down", "Random", "As played" };
  auto setMode = [this] (int i) { m_sound.arp.mode = i; changed(); };
  if (m_app->wide()) {
    // the card is narrow
    auto & mode = card.add<ft::Stepper>(0, A_PLAYED, 0);
    mode.onText([] (int i) { return std::string(Modes[i]); });
    mode.onChange(setMode);
    m_controls.push_back([this, &mode] { mode.setValue(m_sound.arp.mode, false); });
  } else {
    auto & mode = card.add<ft::Segmented>();
    for (auto name : Modes)
      mode.addItem(name);
    mode.onChange(setMode);
    m_controls.push_back([this, &mode] { mode.setIndex(m_sound.arp.mode); });
  }

  auto & knobs = addKnobs(card);
  knobs.setGrow(1);
  addKnob(knobs, "Tempo", SynthArpeggiator::MIN_TEMPO, SynthArpeggiator::MAX_TEMPO, 120, [] (Preset & p) -> auto & { return p.arp.tempo; },
          [] (int v) { return format("%d BPM", v); });
  addKnob(knobs, "Step", 0, D_32, D_16, [] (Preset & p) -> auto & { return p.arp.division; },
          [] (int v) { return std::string(SynthArpeggiator::divisionName((fabgl::ArpDivision) v)); });
  addKnob(knobs, "Gate", SynthArpeggiator::MIN_GATE, 100, 50, [] (Preset & p) -> auto & { return p.arp.gate; }, formatPercent);
  addKnob(knobs, "Octave", 1, SynthArpeggiator::MAX_OCTAVES, 1, [] (Preset & p) -> auto & { return p.arp.octaves; },
          [] (int v) { return format("%d", v); });
}


void Pages::addSetup(ft::Grid & parent)
{
  auto & card = addCard(parent, 8);
  card.setGap(10);
  auto & volume = card.add<ft::Row>();
  volume.add<ft::Label>("Volume").setSize(70, 0);
  auto & slider = volume.add<ft::Slider>(0, 127, m_volume);
  slider.setGrow(1);
  slider.onChange([this] (int value) {
    m_volume = value;
    if (onVolume)
      onVolume(value);
  });

  auto & buttons = card.add<ft::Row>();
  auto & save = buttons.add<ft::Button>("Save preset", ButtonStyle::Filled, Icon::Edit);
  save.setGrow(1);
  save.onClick([this] { showSave(); });
  auto & reset = buttons.add<ft::Button>("Factory sound", ButtonStyle::Tonal, Icon::Back);
  reset.setGrow(1);
  reset.onClick([this] {
    setSound(FactoryPresets[m_index]);
    m_app->toast("Factory sound loaded");
  });

  m_midi = &card.add<ft::Label>("", TextStyle::Small);
  card.add<ft::Spacer>();
  card.add<ft::Label>("FabGL Synth \u00b7 \u00a9 2026 Fabrizio Di Vittorio \u00b7 www.fabglib.org", TextStyle::Small, Align::Center);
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
  m_graphs.clear();

  // the smallest screen shows one part at a time, the others two or three
  bool wide = app.wide();

  auto & top = page.add<ft::Row>();
  top.setPadding(4);
  top.setGap(4);
  auto arrow = [&] (Icon icon, int delta) {
    auto & b = top.add<ft::Button>(icon, ButtonStyle::Tonal);
    b.setSize(32, 32);
    b.onPress([this, delta] { selectPreset(m_index + delta); });
  };
  arrow(Icon::Back, -1);
  m_name = &top.add<PresetName>();
  m_name->setSize(wide ? 176 : 160, 32);
  m_name->onTap([this] { showPresets(); });
  arrow(Icon::Forward, 1);
  auto & tabs = top.add<ft::Segmented>();
  tabs.setSize(0, 32);
  tabs.setGrow(1);

  auto & pager = page.add<ft::Pager>();
  auto addPage = [&] (char const * name) -> ft::Grid & {
    tabs.addItem(name);
    auto & p = pager.addPage();
    p.setPadding(4);
    auto & cards = p.add<ft::Grid>(8);
    cards.setGap(5);
    cards.setGrow(1);
    return cards;
  };
  if (wide) {
    auto & sound = addPage("Sound");
    addOscillator(sound, 2);
    addEnvelope(sound, 3, false);
    addFilter(sound, 3);
    auto & modulation = addPage("Modulation");
    addLFO(modulation, 2);
    addEnvelope(modulation, 3, true);
    addArpeggiator(modulation, 3);
  } else {
    auto & waves = addPage("Osc");
    addOscillator(waves, 4);
    addLFO(waves, 4);
    auto & envelopes = addPage("Env");
    addEnvelope(envelopes, 4, false);
    addEnvelope(envelopes, 4, true);
    addFilter(addPage("Filter"), 8);
    addArpeggiator(addPage("Arp"), 8);
  }
  addSetup(addPage("Setup"));
  m_page = 0;
  tabs.bind(m_page);
  pager.bind(m_page);

  m_status = &page.add<StatusStrip>(m_player.voices());

  // the octave is changed beside the keys
  auto & bottom = page.add<ft::Row>();
  bottom.setGap(4);
  bottom.setSize(0, app.isVGA() && wide ? 100 : 82);
  auto & octave = bottom.add<ft::Column>();
  octave.setGap(4);
  octave.setSize(34, 0);
  for (int delta : { 1, -1 }) {
    auto & b = octave.add<ft::Button>(delta > 0 ? Icon::Up : Icon::Down, ButtonStyle::Tonal);
    b.setGrow(1);
    b.setTooltip(delta > 0 ? "Octave up" : "Octave down");
    b.onPress([this, delta] { changeOctave(delta); });
  }
  m_piano = &bottom.add<ft::Piano>(PianoKeys, 60);
  m_piano->setGrow(1);
  if (app.isVGA()) {
    std::vector<std::string> labels;
    for (int i = 0; i < LabeledKeys; ++i)
      labels.push_back(std::string(1, toupper(NoteKeys[i].text[0])));
    m_piano->setLabels(labels);
  }
  m_piano->onNote([this] (int note, bool on) { m_player.play(note, on); });

  app.onKey([this] (ft::KeyPress const & key) { return keyDown(key); });
  app.onKeyUp([this] (ft::KeyPress const & key) {
    int s = semitoneOf(key);
    if (s >= 0)
      m_piano->release(m_piano->note() + s, 1);
  });

  m_connected = true;
  update(false);
  selectPreset(0);
}


void Pages::update(bool connected)
{
  for (int i = 0; i < m_player.voices(); ++i)
    m_status->setVoice(i, m_player.voiceState(i));
  if (connected != m_connected) {
    m_connected = connected;
    m_status->setConnected(connected);
    m_midi->setText(connected ? "MIDI: connected by Bluetooth" : "MIDI: connect your keyboard or app to the Bluetooth device \"FabGL Synth\"");
  }
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Sound


void Pages::changed()
{
  m_player.setSound(m_sound);
  for (auto & g : m_graphs)
    g();
  updateName();
}


void Pages::updateName()
{
  auto & p = m_bank.items[m_index];
  m_name->set(m_index, p.name, !m_sound.sameSound(p));
}


void Pages::setSound(Preset const & value)
{
  m_player.allNotesOff();
  m_sound = value;
  for (auto & c : m_controls)
    c();
  changed();
}


void Pages::selectPreset(int index)
{
  m_index = (index + PRESETS_COUNT) % PRESETS_COUNT;
  setSound(m_bank.items[m_index]);
}


void Pages::showPresets()
{
  auto & dialog = m_app->show<ft::Dialog>("Presets");
  auto & list   = dialog.add<ft::ListView>(34);
  list.setBackground(ft::Role::Card);
  list.setVisibleRows(m_app->height() / m_app->dp(34) - 4);
  // a row for each group before its presets
  auto presetOf = [] (int row) {
    for (int g = 0; g < GroupsCount; ++g)
      if (row == Groups[g].first + g)
        return -1 - g;
    int g = 0;
    while (g + 1 < GroupsCount && row > Groups[g + 1].first + g + 1)
      ++g;
    return row - g - 1;
  };
  list.setRows(PRESETS_COUNT + GroupsCount, [this, presetOf] (int i, ft::ListRow & row) {
    int p = presetOf(i);
    if (p < 0) {
      row.header = true;
      row.text   = Groups[-1 - p].name;
    } else {
      row.text  = format("%02d  %s", p + 1, m_bank.items[p].name);
      row.value = m_bank.items[p].sameSound(FactoryPresets[p]) ? "" : "saved";
    }
  });
  list.setSelectable(true);
  for (int i = 0; i < PRESETS_COUNT + GroupsCount; ++i)
    if (presetOf(i) == m_index) {
      list.setSelection(i);
      list.showRow(i, false);
    }
  // the sound changes at once: it can be tried on a MIDI keyboard
  list.onSelect([this, presetOf] (int i) { selectPreset(presetOf(i)); });
  dialog.addButton("Close");
}


void Pages::showSave()
{
  auto & dialog = m_app->show<ft::Dialog>("Save preset");
  auto & slot   = dialog.add<ft::Stepper>(0, PRESETS_COUNT - 1, m_index);
  slot.onText([this] (int i) { return format("%02d  %s", i + 1, m_bank.items[i].name); });
  auto & name   = dialog.add<ft::TextField>("Name");
  name.setMaxLength(PRESET_NAME_SIZE - 1);
  name.setText(m_bank.items[m_index].name);
  auto save = [this, &dialog, &slot, &name] {
    // upper case, no spaces at the end
    Preset p = m_sound;
    memset(p.name, 0, sizeof(p.name));
    int length = 0;
    for (char c : name.text())
      if (length < PRESET_NAME_SIZE - 1 && c >= ' ')
        p.name[length++] = toupper(c);
    while (length > 0 && p.name[length - 1] == ' ')
      p.name[--length] = 0;
    if (!length)
      strcpy(p.name, "NONAME");
    int index = slot.value();
    m_bank.items[index] = p;
    bool saved = m_bank.save(index);
    selectPreset(index);
    dialog.close();
    m_app->toast(saved ? "Saved" : "It can't be saved: no space in the flash memory");
  };
  name.onSubmit([save] (std::string const &) { save(); });
  dialog.addButton("Cancel", nullptr, ButtonStyle::Plain);
  dialog.addButton("Save", save);
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Notes


void Pages::changeOctave(int delta)
{
  int note = m_piano->note() + delta * 12;
  if (note < LowestNote || note > HighestNote)
    return;
  m_piano->setNote(note);
  for (int i = 0; i < 128; ++i)
    if (m_player.isMIDIDown(i))
      m_piano->setLit(i, true);
}


void Pages::midiNote(int note, bool on)
{
  m_player.playMIDI(note, on);
  m_piano->setLit(note, on);
}


void Pages::midiAllOff()
{
  m_player.allMIDIOff();
  for (int i = 0; i < 128; ++i)
    m_piano->setLit(i, false);
}


bool Pages::keyDown(ft::KeyPress const & key)
{
  if (key.ctrl || key.alt)
    return false;
  int s = semitoneOf(key);
  if (s >= 0) {
    if (!key.repeated)
      m_piano->press(m_piano->note() + s, 1);
    return true;
  }
  char c = key.key == Key::Character ? tolower(key.text[0]) : 0;
  if (c == 'z' || c == 'x') {
    if (!key.repeated)
      changeOctave(c == 'z' ? -1 : 1);
  } else if (c >= '1' && c <= '1' + SAW) {
    m_sound.wave = c - '1';
    for (auto & f : m_controls)
      f();
    changed();
  } else if (key.key == Key::PageUp || key.key == Key::PageDown) {
    selectPreset(m_index + (key.key == Key::PageUp ? -1 : 1));
  } else if (key.key == Key::F1 || key.key == Key::F2) {
    auto & value = key.key == Key::F1 ? m_sound.arp.on : m_sound.arp.latch;
    value = !value;
    for (auto & f : m_controls)
      f();
    changed();
  } else
    return false;
  return true;
}
