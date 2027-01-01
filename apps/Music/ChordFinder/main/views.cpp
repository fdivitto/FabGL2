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


#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "views.h"


using fabgl::Chord;
using fabgl::ChordRecognizer;
using ft::Align;
using ft::Area;
using ft::Painter;
using ft::Role;
using ft::TextStyle;


static constexpr ft::RGB565 Violet = ft::rgb(0x9e80ff);


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// StatusBar


Area StatusBar::barsArea() const
{
  return Area(dp(30), m_area.h / 2 - dp(6), dp(6) * BARS, dp(12));
}


void StatusBar::update(bool ready, int level, bool active, float tuning)
{
  if (ready != m_ready) {
    m_ready = ready;
    invalidate();
  }
  // the level falls slowly
  level = level > m_level - 4 ? level : m_level - 4;
  if (level * BARS / 100 != m_level * BARS / 100)
    invalidate(barsArea());
  m_level = level;
  int cents = lroundf(tuning);
  if (active && abs(cents - m_cents) > 1) {
    m_cents = cents;
    invalidate(Area(m_area.w - dp(112), 0, dp(112), m_area.h));
  }
}


void StatusBar::draw(Painter & painter)
{
  auto & a = app();
  int size = dp(20);
  painter.icon(dp(2), (m_area.h - size) / 2, ft::Icon::Microphone, size, a.color(m_ready ? Role::Accent : Role::Danger));
  int left = barsArea().right() + dp(4), right = dp(112);
  painter.textIn(Area(left, 0, m_area.w - left - right, m_area.h), "FabGL ChordFinder", a.font(TextStyle::Title), a.color(Role::Accent), Align::Center);
  if (!m_ready) {
    painter.textIn(Area(barsArea().x, 0, left - barsArea().x, m_area.h), tr(T::NoMicrophone), a.font(TextStyle::Body), a.color(Role::Danger));
    return;
  }
  auto bars = barsArea();
  int  on   = m_level * BARS / 100;
  for (int i = 0; i < BARS; ++i) {
    auto role = i >= on ? Role::Raised : i >= BARS - 3 ? Role::Danger : i >= BARS - 7 ? Role::Accent : Role::Ok;
    painter.fill(Area(bars.x + i * dp(6), bars.y, dp(4), bars.h), a.color(role));
  }
  char txt[32];
  snprintf(txt, sizeof(txt), "%s = %.1f Hz", options.italian ? "La" : "A", 440.0 * exp2(m_cents / 1200.0));
  painter.textIn(Area(m_area.w - right, 0, right - dp(2), m_area.h), txt, a.font(TextStyle::Body), a.color(Role::Dim), Align::Right);
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ChordCard


// name of a note of a chord, written on its degree: the b9 of A is Bb, the #9 of C is D#
static void spell(Chord const & chord, int interval, char * buffer, size_t size)
{
  static uint8_t const Natural[7] = { 0, 2, 4, 5, 7, 9, 11 };                        // C D E F G A B
  int has    = ChordRecognizer::intervals(chord.type);
  int degree = 0;                                                                    // 0 = root ... 6 = seventh
  switch (interval % 12) {
    case 0:           degree = 0;                                       break;
    case 1: case 2:   degree = 1;                                       break;
    case 3:           degree = has & (1 << 4) ? 1 : 2;                  break;       // #9 or minor third
    case 4:           degree = 2;                                       break;
    case 5:           degree = 3;                                       break;
    case 6:           degree = has & (1 << 7) ? 3 : 4;                  break;       // #11 or b5
    case 7:           degree = 4;                                       break;
    case 8:           degree = has & (1 << 1) ? 5 : 4;                  break;       // b13 or #5
    case 9:           degree = 5;                                       break;
    case 10: case 11: degree = 6;                                       break;
  }
  bool flats = ChordRecognizer::usesFlats(chord);
  int  root  = 0;
  char const * rootName = ChordRecognizer::noteName(chord.root, false, flats);
  while ("CDEFGAB"[root] != rootName[0])
    ++root;
  int letter = (root + degree) % 7;
  int pc     = (chord.root + interval) % 12;
  int sign   = (pc - Natural[letter] + 18) % 12 - 6;
  if (sign < -1 || sign > 1)
    // double sharps and flats: the simple name is easier to read
    snprintf(buffer, size, "%s", ChordRecognizer::noteName(pc, options.italian, flats));
  else
    snprintf(buffer, size, "%s%s", ChordRecognizer::noteName(Natural[letter], options.italian, flats), sign < 0 ? "b" : (sign > 0 ? "#" : ""));
}


void ChordCard::set(Chord const & chord, bool sounding)
{
  if (chord == m_chord && sounding == m_sounding)
    return;
  bool different = !(chord == m_chord);
  m_chord    = chord;
  m_sounding = sounding;
  if (different)
    arrange();
  invalidate();
}


void ChordCard::update()
{
  arrange();
  invalidate();
}


void ChordCard::arrange()
{
  m_notes.clear();
  m_text = ChordText();
  if (!m_chord.valid() || m_area.empty())
    return;
  m_text = ChordText::fit(m_chord, naming(), ChordText::S128, m_area.w - dp(32), (m_area.h - notesHeight()) * 3 / 4);
  if (m_recording)
    return;
  m_noteSize = app().wide() ? ChordText::S28 : ChordText::S22;
  int const gap  = dp(22);
  int       mask = ChordRecognizer::intervals(m_chord.type), x = 0;
  for (int i = 0; i < 24; ++i)
    if ((mask >> i) & 1) {
      Note note;
      spell(m_chord, i, note.name, sizeof(note.name));
      note.x = x;
      m_notes.push_back(note);
      x += ChordText::noteWidth(note.name, m_noteSize) + gap;
    }
  for (auto & n : m_notes)
    n.x += (m_area.w - (x - gap)) / 2;
}


void ChordCard::draw(Painter & painter)
{
  auto & a    = app();
  int const w = m_area.w, h = m_area.h;
  painter.fillRound(Area(0, 0, w, h), dp(a.theme().radius), a.color(Role::Card));
  if (!m_chord.valid() && m_recording) {
    painter.textIn(Area(0, 0, w, h), tr(T::Listening), a.font(TextStyle::Title), a.color(Role::Dim), Align::Center);
    return;
  }
  if (!m_chord.valid()) {
    painter.textIn(Area(0, 0, w, h), tr(T::PlayAChord), a.font(TextStyle::Title), a.color(Role::Dim), Align::Center);
    painter.textIn(Area(0, h - dp(28), w, dp(22)), "\u00a9 2026 Fabrizio Di Vittorio", a.font(TextStyle::Small), a.color(Role::Dim), Align::Center);
    return;
  }
  if (m_sounding)
    painter.fillRound(Area(0, h / 5, dp(4), h - 2 * (h / 5)), dp(2), a.color(Role::Accent));
  int chordH = h - notesHeight();
  // the "/" of the bass goes below the baseline
  m_text.draw(painter, (w - m_text.width()) / 2, ChordText::baseline(0, chordH + dp(4), m_text.size()), a.color(m_sounding ? Role::Text : Role::Dim));
  int y = h - notesHeight() / 3;
  for (auto & n : m_notes)
    ChordText::drawNote(painter, n.x, y, n.name, m_noteSize, a.color(&n == &m_notes[0] ? Role::Accent : Role::Dim));
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// History


void History::update()
{
  arrange();
  invalidate();
}


void History::arrange()
{
  m_items.clear();
  int  x = m_area.w, size = app().wide() ? ChordText::S28 : ChordText::S22;
  Chord last;
  for (int i = (int) m_chords.size() - 1; i >= 0; --i) {
    auto chord = ::shown(m_chords[i]);
    // simplified chords may be repeated
    if (!m_items.empty() && chord == last)
      continue;
    last = chord;
    Item item;
    item.text = ChordText::fit(chord, naming(), size, dp(200), m_area.h);
    item.w    = item.text.width() + dp(22);
    if (x - item.w < 0)
      break;
    item.x = x - item.w;
    x     -= item.w + dp(6);
    m_items.push_back(item);
  }
}


void History::draw(Painter & painter)
{
  auto & a = app();
  for (auto & item : m_items) {
    bool newest = &item == &m_items[0];
    Area box(item.x, 0, item.w, m_area.h);
    if (!painter.visible(box))
      continue;
    painter.fillRound(box, m_area.h / 2, a.color(newest ? Role::Accent : Role::Card));
    item.text.draw(painter, item.x + dp(11), ChordText::baseline(0, m_area.h, item.text.size()), a.color(newest ? Role::OnAccent : Role::Dim));
  }
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// NotesView


static constexpr int FirstNote = ChordRecognizer::FIRST_NOTE;
static constexpr int KeysCount = ChordRecognizer::NOTES_COUNT;
static constexpr int WhiteKeys = 38;


static bool isBlack(int key)
{
  return (0b010101001010 >> ((FirstNote + key) % 12)) & 1;
}


// a black key is above the limit between the two white ones
Area NotesView::keyArea(int key) const
{
  int white = 0;
  for (int i = 0; i < key; ++i)
    white += !isBlack(i);
  int const w = m_area.w, x1 = w * white / WhiteKeys;
  if (!isBlack(key))
    return Area(x1, 0, w * (white + 1) / WhiteKeys - x1 - 1, m_area.h);
  int bw = w * 6 / WhiteKeys / 10;
  return Area(x1 - bw / 2, 0, bw, m_area.h * 6 / 10);
}


// the lowest note, when it is the bass of the chord
int NotesView::bassKey() const
{
  int lowest = m_notes ? __builtin_ctzll(m_notes) : -1;
  return lowest >= 0 && (FirstNote + lowest) % 12 == m_bass ? lowest : -1;
}


void NotesView::set(uint64_t notes, int bass)
{
  if (notes == m_notes && bass == m_bass)
    return;
  uint64_t changed = notes ^ m_notes;
  int before = bassKey();
  m_notes = notes;
  m_bass  = bass;
  int after = bassKey();
  if (before != after) {
    if (before >= 0)
      changed |= 1ull << before;
    if (after >= 0)
      changed |= 1ull << after;
  }
  for (int i = 0; i < KeysCount; ++i)
    if ((changed >> i) & 1)
      invalidate(keyArea(i));
}


void NotesView::draw(Painter & painter)
{
  auto & a = app();
  int const bass = bassKey();
  for (int pass = 0; pass < 2; ++pass)
    for (int i = 0; i < KeysCount; ++i) {
      if (isBlack(i) != (pass == 1))
        continue;
      auto area = keyArea(i);
      auto back = pass ? area.inset(-1) : area;
      if (!painter.visible(back))
        continue;
      bool on  = (m_notes >> i) & 1;
      auto lit = i == bass ? Violet : a.color(Role::Accent);
      if (pass) {
        painter.fill(back, a.color(Role::Background));
        if (on)
          painter.fill(area, lit);
      } else
        painter.fillRound(area, dp(2), on ? lit : a.color(Role::Dim));
    }
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SymbolsChoice


SymbolsChoice::SymbolsChoice()
{
  addItem("");
  addItem("");
}


void SymbolsChoice::draw(Painter & painter)
{
  static char const * const Names[2] = { "maj7  m7  m7(b5)", "\u25b37  \u20137  \u00f8" };
  Segmented::draw(painter);
  auto & a    = app();
  int  size   = a.wide() ? ChordText::S22 : ChordText::S18;
  for (int i = 0; i < 2; ++i) {
    auto box   = itemArea(i);
    bool taken = fabsf(m_shown.value - i) < .5f;
    ChordText::drawNote(painter, box.x + (box.w - ChordText::noteWidth(Names[i], size)) / 2, ChordText::baseline(0, box.h, size), Names[i], size,
                        a.color(taken ? Role::OnAccent : Role::Text));
  }
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// TempoView


void TempoView::pressed(int x, int y)
{
  m_lit   = x < m_area.w / 3 ? -1 : x >= m_area.w * 2 / 3 ? 1 : 0;
  m_lastX = x;
  Stepper::pressed(x, y);
}


void TempoView::moved(int x, int)
{
  int d = (x - m_lastX) / dp(5);
  if (!m_dragging && abs(x - m_lastX) > dp(10)) {
    // no longer a button
    Stepper::canceled();
    m_lit      = 0;
    m_dragging = true;
  }
  if (m_dragging && d) {
    m_lastX += d * dp(5);
    changeByUser(std::min(std::max(m_value + d, m_min), m_max));
  }
}


void TempoView::released(int x, int y)
{
  m_lit = 0;
  Stepper::released(x, y);
}


void TempoView::canceled()
{
  m_lit = 0;
  Stepper::canceled();
}


void TempoView::draw(Painter & painter)
{
  auto & a    = app();
  int const w = m_area.w, h = m_area.h, r = dp(21);
  painter.fillRound(Area(0, 0, w, h), dp(a.theme().radius), a.color(Role::Card));
  for (int i : { -1, 1 }) {
    int  x   = i < 0 ? dp(8) + r : w - dp(8) - r, size = dp(20);
    bool can = i < 0 ? m_value > m_min : m_value < m_max, lit = can && m_lit == i;
    painter.fillRound(Area(x - r, h / 2 - r, 2 * r, 2 * r), r, a.color(lit ? Role::Accent : Role::Raised));
    painter.icon(x - size / 2, h / 2 - size / 2, i < 0 ? ft::Icon::Minus : ft::Icon::Plus, size, a.color(lit ? Role::OnAccent : can ? Role::Text : Role::Dim));
  }
  char txt[12];
  snprintf(txt, sizeof(txt), "%d", m_value);
  auto const & huge  = a.font(TextStyle::Huge);
  auto const & small = a.font(TextStyle::Small);
  int top = (h - huge.lineHeight - small.lineHeight) / 2;
  painter.textIn(Area(0, top, w, huge.lineHeight), txt, huge, a.color(Role::Text), Align::Center);
  painter.textIn(Area(0, top + huge.lineHeight, w, small.lineHeight), "bpm", small, a.color(Role::Dim), Align::Center);
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// BigButton


void BigButton::draw(Painter & painter)
{
  auto & a  = app();
  auto back = accent(), fore = onAccent();
  if (m_press > 0)
    back = ft::mix(back, fore, (int) (m_press * 8));
  painter.fillRound(Area(0, 0, m_area.w, m_area.h).inset((int) (m_press * dp(2) + .5f)), dp(a.theme().radius), back);
  auto const & f = a.font(TextStyle::Title);
  int size = dp(40), top = (m_area.h - size - f.lineHeight) / 2;
  painter.icon((m_area.w - size) / 2, top, m_icon, size, fore);
  painter.textIn(Area(0, top + size, m_area.w, f.lineHeight), m_text.c_str(), f, fore, Align::Center);
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// BeatBar


void BeatBar::set(int beat, int bar)
{
  if (beat != m_beat || bar != m_bar) {
    m_beat = beat;
    m_bar  = bar;
    invalidate();
  }
}


void BeatBar::draw(Painter & painter)
{
  auto & a = app();
  auto & m = Meters[options.meter];
  int const w = m_area.w, h = m_area.h;
  int   step = std::min(dp(36), (w - dp(140)) / m.beats);
  float r    = std::min(h, step) * .36f;
  for (int i = 0; i < m.beats; ++i) {
    bool on = i == m_beat, strong = i % m.group == 0;
    painter.circle(step / 2.f + i * step, h / 2.f, on ? r : strong ? r * .8f : r * .55f, on ? (m_bar == 0 ? Violet : a.color(Role::Accent)) : a.color(Role::Raised));
  }
  char txt[40];
  if (m_bar > 0)
    snprintf(txt, sizeof(txt), "%s %d", tr(T::Bar), m_bar);
  else
    snprintf(txt, sizeof(txt), "%s", tr(T::GetReady));
  painter.textIn(Area(w - dp(138), 0, dp(138), h), txt, a.font(TextStyle::Title), m_bar > 0 ? a.color(Role::Text) : Violet, Align::Right);
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ScoreView


static constexpr int ScoreRowHeight = 60;


ScoreView::ScoreView()
  : ListView(ScoreRowHeight)
{
  setVisibleRows(1);       // and the free space
  onDrawRow([this] (int row, Painter & painter, Area const & area) { drawBars(row, painter, area); });
}


int ScoreView::barsCount() const
{
  return m_recording ? std::max(m_beat, 0) / m_song.beatsPerBar() + 1 : m_song.bars;
}


// fewer bars when they are full of chords; only one when two don't fit, not even with the smallest characters
int ScoreView::barsPerRow() const
{
  int const room = (app().width() - dp(40)) / 2 - dp(14);
  int  most = 0, n = 0, last = -1, used = 0;
  bool full = false;
  for (auto & c : m_song.chords) {
    int bar = c.beat / m_song.beatsPerBar();
    if (bar != last)
      n = used = 0;
    last = bar;
    most = std::max(most, ++n);
    if (!full) {
      used += ChordText(c.chord, naming(), ChordText::S15).width() + (n > 1 ? dp(6) : 0);
      full  = n > 1 && used > room;
    }
  }
  return full ? 1 : most > (app().wide() ? 2 : 1) ? 2 : 4;
}


void ScoreView::setSong(Song const * song, bool recording)
{
  m_source    = song;
  m_recording = recording;
  m_follow    = false;
  m_beat      = -1;
  m_song.clear();
  setCount(0);
  update();
  scrollTo(0, false);
}


void ScoreView::update(int beat)
{
  if (!m_source)
    return;
  m_song = ::shown(*m_source);
  int perRow = barsPerRow();
  if (perRow != m_perRow || beat == 0) {
    m_perRow = perRow;
    m_cache.clear();
    invalidate();
  } else {
    int first = beat / m_song.beatsPerBar() / m_perRow;
    for (auto & c : m_cache)
      if (c.row >= first) {
        refresh(c.row);
        c.row = -1;
      }
  }
  updateRows();
}


void ScoreView::updateRows()
{
  int rows = (barsCount() + m_perRow - 1) / m_perRow;
  if (rows != count()) {
    setCount(rows);
    m_follow = m_recording;
  }
}


void ScoreView::setBeat(int beat)
{
  int bar = std::max(m_beat, 0) / m_song.beatsPerBar(), now = beat / m_song.beatsPerBar();
  m_beat = beat;
  if (bar / m_perRow != now / m_perRow)
    refresh(bar / m_perRow);
  refresh(now / m_perRow);
  updateRows();
}


void ScoreView::layout()
{
  ListView::layout();
  if (m_follow) {
    // now the height of the new row is known
    m_follow = false;
    scrollTo(maxPosition());
  }
}


ScoreView::RowCache const & ScoreView::arranged(int row, Area const & area)
{
  size_t rows = area.h > 0 ? m_area.h / area.h + 3 : 1;
  if (m_cache.size() != rows) {
    m_cache.clear();
    m_cache.resize(rows);
  }
  auto & cache = m_cache[row % rows];
  if (cache.row == row)
    return cache;
  cache.row = row;
  cache.bars.clear();
  auto const nm    = naming();
  int const  beats = m_song.beatsPerBar(), width = area.w - dp(8);
  for (int i = 0; i < m_perRow && row * m_perRow + i < barsCount(); ++i) {
    int bar = row * m_perRow + i;
    Bar b;
    b.x = width * i / m_perRow;
    b.w = width * (i + 1) / m_perRow - b.x;
    auto first = std::lower_bound(m_song.chords.begin(), m_song.chords.end(), bar * beats, [] (SongChord const & c, int beat) { return c.beat < beat; });
    auto last  = first;
    while (last != m_song.chords.end() && last->beat < (bar + 1) * beats)
      ++last;
    int count = last - first, room = b.w - dp(14), size = app().wide() ? ChordText::S60 : ChordText::S46;
    // same size for the whole bar
    for (auto c = first; c != last; ++c)
      size = ChordText::fit(c->chord, nm, size, count == 1 ? room : room / count - dp(6), area.h - dp(22)).size();
    // at the position of their beat, moved to the right when the previous one is too long
    int minX = 0, left = 0;       // left = room for the next ones
    for (auto c = first; c != last; ++c)
      left += ChordText(c->chord, nm, size).width() + dp(6);
    for (auto c = first; c != last; ++c) {
      ChordText name(c->chord, nm, size);
      left -= name.width() + dp(6);
      int x = room * (c->beat % beats) / beats;
      x = std::max(minX, std::min(x, room - name.width() - left));
      b.names.push_back(name);
      b.places.push_back(b.x + dp(9) + x);
      minX = x + name.width() + dp(6);
    }
    cache.bars.push_back(std::move(b));
  }
  return cache;
}


void ScoreView::drawBars(int row, Painter & painter, Area const & area)
{
  auto & a    = app();
  auto & bars = arranged(row, area).bars;
  int const beats = m_song.beatsPerBar(), now = m_recording && m_beat >= 0 ? m_beat / beats : -1;
  int const y = area.y + dp(3), h = area.h - dp(6), line = std::max(dp(2), 1);
  for (size_t i = 0; i < bars.size(); ++i) {
    auto & b   = bars[i];
    int  bar   = row * m_perRow + i;
    bool last  = i + 1 == bars.size();
    painter.fill(Area(b.x, y, b.w, h), a.color(bar == now ? Role::Raised : Role::Card));
    painter.fill(Area(b.x, y, line, h), a.color(Role::Dim));
    if (last)
      painter.fill(Area(b.x + b.w - line, y, line, h), a.color(Role::Dim));
    if (i == 0) {
      char txt[12];
      snprintf(txt, sizeof(txt), "%d", bar + 1);
      painter.text(b.x + dp(5), y, txt, a.font(TextStyle::Small), a.color(Role::Dim));
    }
    if (bar == now)
      painter.fill(Area(b.x + line + (b.w - 2 * line) * (m_beat % beats) / beats, y + h - dp(3), (b.w - 2 * line) / beats, dp(3)), a.color(Role::Accent));
    if (b.names.empty()) {
      if (m_song.hasChordBefore(bar) && (!m_recording || bar < now)) {
        // same chord as before
        float cx = b.x + b.w / 2.f, cy = y + h / 2.f, d = dp(6);
        painter.line(cx - d, cy + d * 1.3f, cx + d, cy - d * 1.3f, dp(2), a.color(Role::Dim));
        painter.circle(cx - d, cy - d * .8f, dp(2.4f), a.color(Role::Dim));
        painter.circle(cx + d, cy + d * .8f, dp(2.4f), a.color(Role::Dim));
      }
      continue;
    }
    for (size_t k = 0; k < b.names.size(); ++k)
      b.names[k].draw(painter, b.places[k], ChordText::baseline(y + dp(6), h - dp(6), b.names[k].size()), a.color(Role::Text));
  }
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SongList


std::string songDetails(int meter, int bpm, int bars)
{
  char txt[64];
  snprintf(txt, sizeof(txt), "%d/%d \u00b7 %d bpm \u00b7 %d %s", Meters[meter].beats, Meters[meter].unit, bpm, bars, tr(T::Bars));
  return txt;
}


SongInfo::SongInfo(Song const & song)
  : number(song.number), bpm(song.bpm), meter(song.meter), bars(song.bars)
{
  for (size_t i = 0; i < song.chords.size() && i < 24; ++i)
    chords.push_back(song.chords[i].chord);
}


SongList::SongList(std::vector<SongInfo> const & songs)
  : ListView(62), m_songs(songs)
{
  setVisibleRows(1);       // and the free space
  onDrawRow([this] (int row, Painter & painter, Area const & area) { drawSong(row, painter, area); });
  update();
}


void SongList::update()
{
  m_cache.clear();
  setCount(m_songs.size());
}


void SongList::layout()
{
  m_cache.clear();
  ListView::layout();
}


void SongList::draw(Painter & painter)
{
  ListView::draw(painter);
  if (m_songs.empty())
    painter.textIn(Area(0, 0, m_area.w, m_area.h), tr(T::NoSongs), app().font(TextStyle::Title), app().color(Role::Dim), Align::Center);
}


void SongList::drawSong(int row, Painter & painter, Area const & area)
{
  auto & a    = app();
  auto & song = m_songs[row];
  size_t rows = m_area.h / std::max(area.h, 1) + 3;
  if (m_cache.size() != rows)
    m_cache.resize(rows);
  auto & cache = m_cache[row % rows];
  int const margin = dp(14), size = a.wide() ? ChordText::S28 : ChordText::S22, width = area.w - dp(8);
  if (cache.row != row) {
    cache.row = row;
    cache.names.clear();
    int x = margin;
    Chord last;
    for (auto & c : song.chords) {
      auto chord = ::shown(c);
      // simplified chords may be repeated
      if (!cache.names.empty() && chord == last)
        continue;
      last = chord;
      ChordText name(chord, naming(), size);
      if (x + name.width() > width - margin)
        break;
      x += name.width() + dp(16);
      cache.names.push_back(name);
    }
  }
  Area box(0, area.y + dp(3), width, area.h - dp(6));
  painter.fillRound(box, dp(a.theme().radius), a.color(row == selection() ? Role::Raised : Role::Card));
  char txt[48];
  snprintf(txt, sizeof(txt), "%s %d", tr(T::SongName), song.number);
  Area top(margin, box.y + dp(3), width - 2 * margin, dp(24));
  painter.textIn(top, txt, a.font(TextStyle::Strong), a.color(Role::Text));
  painter.textIn(top, songDetails(song.meter, song.bpm, song.bars).c_str(), a.font(TextStyle::Body), a.color(Role::Dim), Align::Right);
  int x = margin;
  for (auto & name : cache.names) {
    name.draw(painter, x, ChordText::baseline(box.y + dp(26), box.h - dp(28), size), a.color(Role::Accent));
    x += name.width() + dp(16);
  }
}
