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
#include <stdlib.h>

#include <algorithm>

#include "digits.h"
#include "engine.h"
#include "songs.h"
#include "views.h"


using ft::Align;
using ft::Area;
using ft::Icon;
using ft::Painter;
using ft::RGB565;
using ft::Role;
using ft::TextStyle;


static constexpr int TracksColors = 7;

// for the VGA only 00, 55, AA, FF
static uint32_t const TrackTFT[TracksColors] = { 0xff981e, 0x4a9eff, 0x3edc88, 0xa482ff, 0xffde5a, 0xff5458, 0xaeb7c8 };
static uint32_t const TrackVGA[TracksColors] = { 0xffaa00, 0x55aaff, 0x55ff55, 0xaa55ff, 0xffff55, 0xff5555, 0xaaaaaa };

static constexpr uint32_t ChosenTFT = 0x4c2e10;
static constexpr uint32_t ChosenVGA = 0x550000;


RGB565 trackColor(int track)
{
  return ft::rgb((ft::App::instance()->isVGA() ? TrackVGA : TrackTFT)[track % TracksColors]);
}


RGB565 chosenColor()
{
  return ft::rgb(ft::App::instance()->isVGA() ? ChosenVGA : ChosenTFT);
}


std::vector<uint32_t> extraColors()
{
  std::vector<uint32_t> r(TrackVGA, TrackVGA + TracksColors);
  r.push_back(ChosenVGA);
  return r;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// StateButton


void StateButton::set(char const * text, bool on, Role role)
{
  setText(text);
  if (role != m_role)
    setRole(role);
  if (on != checked())
    setChecked(on);
}


// the space is shared equally, the texts change
ft::Size StateButton::measure(int)
{
  return ft::Size { dp(38), dp(38) };
}


void StateButton::clicked()
{
  // the function may replace itself
  if (auto f = m_onClick)
    f();
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// Header


void Header::setSong(std::string const & title, std::string const & details)
{
  if (title != m_title || details != m_details) {
    m_title   = title;
    m_details = details;
    invalidate();
  }
}


void Header::setMessage(std::string const & text)
{
  if (text != m_message) {
    m_message = text;
    invalidate();
  }
}


void Header::setInfo(std::string const & text)
{
  if (text != m_info) {
    m_info = text;
    invalidate(Area(m_area.w - infoWidth(), 0, infoWidth(), m_area.h));
  }
}


ft::Size Header::measure(int width)
{
  return ft::Size { width, dp(36) };
}


void Header::draw(Painter & painter)
{
  auto & a     = app();
  auto & title = a.font(TextStyle::Strong), & small = a.font(TextStyle::Small);
  int w = m_area.w - infoWidth() - dp(8);
  int y = (m_area.h - title.lineHeight - small.lineHeight) / 2;
  painter.textIn(Area(dp(4), y, w, title.lineHeight), m_title.c_str(), title, a.color(Role::Text));
  y += title.lineHeight;
  if (m_message.empty())
    painter.textIn(Area(dp(4), y, w, small.lineHeight), m_details.c_str(), small, a.color(Role::Dim));
  else
    painter.textIn(Area(dp(4), y, w, small.lineHeight), m_message.c_str(), small, a.color(Role::Danger));
  painter.textIn(Area(m_area.w - infoWidth(), 0, infoWidth() - dp(4), m_area.h), m_info.c_str(), a.font(TextStyle::Strong), a.color(Role::Accent), Align::Right);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// Rail


void Rail::select(int index)
{
  if (m_index != index) {
    invalidate(item(m_index));
    m_index = index;
    invalidate(item(m_index));
  }
}


ft::Size Rail::measure(int)
{
  return ft::Size { dp(52), dp(52) * Count };
}


void Rail::draw(Painter & painter)
{
  static Icon const         Icons[Count] = { Icon::List, Icon::Notes, Icon::Mixer, Icon::Microphone, Icon::Gear };
  static char const * const Names[Count] = { "Songs", "Player", "Mixer", "Live", "Setup" };
  auto & a    = app();
  auto & font = a.font(TextStyle::Small);
  painter.fill(Area(0, 0, m_area.w, m_area.h), a.color(Role::Card));
  for (int i = 0; i < Count; ++i) {
    auto r = item(i);
    if (!painter.visible(r))
      continue;
    bool chosen = i == m_index;
    if (chosen) {
      painter.fill(r, chosenColor());
      painter.fill(Area(r.x, r.y, dp(3), r.h), a.color(Role::Accent));
    }
    auto color = a.color(chosen ? Role::Accent : Role::Dim);
    int  size  = dp(24), y = r.y + (r.h - size - font.lineHeight) / 2;
    painter.icon((r.w - size) / 2, y, Icons[i], size, color);
    painter.textIn(Area(0, y + size, r.w, font.lineHeight), Names[i], font, color, Align::Center);
  }
}


void Rail::pressed(int, int y)
{
  int i = fabgl::iclamp(y * Count / std::max(1, m_area.h), 0, Count - 1);
  if (onSelect)
    onSelect(i);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// Timeline


void Timeline::setSong(float duration, std::vector<float> const & marks)
{
  m_duration = duration;
  m_marks    = marks;
  m_drag     = -1;
  m_loopTo   = 0;
  m_position = 0;
  m_lastX    = knobX(0);
  m_lastSec  = 0;
  invalidate();
}


void Timeline::setLoop(float from, float to)
{
  if (from != m_loopFrom || to != m_loopTo) {
    m_loopFrom = from;
    m_loopTo   = to;
    invalidate();
  }
}


void Timeline::setPosition(float seconds)
{
  m_position = seconds;
  update();
}


void Timeline::update()
{
  int x = knobX(shown()), sec = (int) shown();
  if (x != m_lastX) {
    int r = dp(8) + 1;
    invalidate(Area(std::min(x, m_lastX) - r, lineY() - r, abs(x - m_lastX) + 2 * r, 2 * r));
  }
  if (sec != m_lastSec)
    invalidate(Area(0, 0, dp(60), lineY() - dp(8)));
  m_lastX   = x;
  m_lastSec = sec;
}


int Timeline::knobX(float seconds) const
{
  int margin = dp(8);
  return margin + (m_duration > 0 ? (int) (std::clamp(seconds / m_duration, 0.0f, 1.0f) * (m_area.w - 2 * margin)) : 0);
}


ft::Size Timeline::measure(int width)
{
  return ft::Size { std::min(width, dp(100)), dp(42) };
}


void Timeline::draw(Painter & painter)
{
  auto & a    = app();
  auto & font = a.font(TextStyle::Strong);
  int  y = lineY(), x = knobX(shown()), margin = dp(6), line = dp(5);
  char t[16];
  auto time = [&] (float v) {
    snprintf(t, sizeof(t), "%d:%02d", (int) v / 60, (int) v % 60);
    return t;
  };
  Area top(margin, 0, m_area.w - 2 * margin, y - dp(8));
  painter.textIn(top, time(shown()), font, a.color(m_drag >= 0 ? Role::Accent : Role::Text));
  painter.textIn(top, time(m_duration), font, a.color(Role::Dim), Align::Right);
  if (m_loopTo > 0)
    painter.fill(Area(knobX(m_loopFrom), y - dp(7), knobX(m_loopTo) - knobX(m_loopFrom), 2 * dp(7)), chosenColor());
  painter.fillRound(Area(margin, y - line / 2, m_area.w - 2 * margin, line), line / 2, a.color(Role::Raised));
  painter.fillRound(Area(margin, y - line / 2, x - margin, line), line / 2, a.color(Role::Accent));
  for (auto m : m_marks)
    painter.fill(Area(knobX(m), y - dp(5), 1, 2 * dp(5)), a.color(Role::Dim));
  painter.circle(x, y, dp(8), a.color(Role::Text));
}


void Timeline::pressed(int x, int y)
{
  moved(x, y);
  invalidate(Area(0, 0, dp(60), lineY() - dp(8)));
}


void Timeline::moved(int x, int)
{
  int margin = dp(8);
  m_drag = std::clamp((x - margin) / (float) std::max(1, m_area.w - 2 * margin), 0.0f, 1.0f) * m_duration;
  update();
}


void Timeline::released(int, int)
{
  float to = m_drag;
  canceled();
  if (to >= 0 && m_duration > 0) {
    setPosition(to);
    if (onSeek)
      onSeek(to);
  }
}


void Timeline::canceled()
{
  m_drag = -1;
  update();
  invalidate(Area(0, 0, dp(60), lineY() - dp(8)));
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// ValueStepper


void ValueStepper::setText(std::string const & text)
{
  if (text != m_text) {
    m_text = text;
    invalidate();
  }
}


ft::Size ValueStepper::measure(int)
{
  return ft::Size { dp(38), dp(38) };
}


int ValueStepper::focusRadius() const
{
  return dp(std::min<int>(app().theme().radius, 19));
}


void ValueStepper::draw(Painter & painter)
{
  auto & a    = app();
  int  w = m_area.w, h = m_area.h, side = w * 3 / 10, size = dp(18);
  painter.fillRound(Area(0, 0, w, h), focusRadius(), a.color(Role::Raised));
  for (int i : { -1, 1 }) {
    Area b(i < 0 ? 0 : w - side, 0, side, h);
    if (m_side == i)
      painter.fillRound(b, focusRadius(), a.color(Role::Accent));
    painter.icon(b.x + (b.w - size) / 2, (h - size) / 2, i < 0 ? Icon::Minus : Icon::Plus, size, a.color(m_side == i ? Role::OnAccent : Role::Text));
  }
  auto & small = a.font(TextStyle::Small), & value = a.font(TextStyle::Strong);
  int  y = (h - small.lineHeight - value.lineHeight) / 2;
  painter.textIn(Area(side, y, w - 2 * side, small.lineHeight), m_name, small, a.color(Role::Dim), Align::Center);
  painter.textIn(Area(side, y + small.lineHeight, w - 2 * side, value.lineHeight), m_text.c_str(), value, a.color(Role::Text), Align::Center);
}


void ValueStepper::step(int direction)
{
  if (onStep)
    onStep(direction);
}


void ValueStepper::pressed(int x, int)
{
  int side = m_area.w * 3 / 10;
  m_side = x < side ? -1 : (x >= m_area.w - side ? 1 : 0);
  invalidate();
  if (m_side) {
    m_time = .5f;
    startAnimation();
    step(m_side);
  }
}


bool ValueStepper::wheelTurned(int steps)
{
  step(-steps);
  return true;
}


void ValueStepper::released(int x, int y)
{
  if (!m_side && rectDistance(x, y) == 0 && onReset)
    onReset();
  canceled();
}


void ValueStepper::canceled()
{
  m_side = 0;
  invalidate();
}


bool ValueStepper::animate(float seconds)
{
  if (!m_side || !m_repeat)
    return false;
  m_time -= seconds;
  if (m_time <= 0) {
    m_time = .08f;
    step(m_side);
  }
  return true;
}


bool ValueStepper::keyPressed(ft::Key key)
{
  if (key == ft::Key::Left || key == ft::Key::Right)
    step(key == ft::Key::Left ? -1 : 1);
  else if (key == ft::Key::Enter && onReset)
    onReset();
  else
    return false;
  return true;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// SongView


ft::Size SongView::measure(int width)
{
  return ft::Size { width, dp(80) };
}


void SongView::clear()
{
  m_kind = Kind::None;
  m_notes.clear();
  invalidate();
}


void SongView::songChanged()
{
  clear();
  m_order = m_row = m_playX = m_firstBar = -1;
  if (engine.isMOD())
    m_kind = Kind::MOD;
  if (engine.isMIDI()) {
    m_kind = Kind::MIDI;
    auto & file = engine.file();
    m_minKey = 127;
    m_maxKey = 0;
    m_drums  = false;
    for (int i = 0; i < 16; ++i) {
      auto & c = file.channel(i);
      if (!c.notes)
        continue;
      if (c.drums)
        m_drums = true;
      else {
        m_minKey = std::min<int>(m_minKey, c.minKey);
        m_maxKey = std::max<int>(m_maxKey, c.maxKey);
      }
    }
    if (m_minKey > m_maxKey) {
      m_minKey = 48;
      m_maxKey = 72;
    }
    // at least two octaves
    while (m_maxKey - m_minKey < 24) {
      ++m_maxKey;
      --m_minKey;
    }
  }
  m_off = offTracks();
  tick();
}


void SongView::layout()
{
  // the size may have changed
  if (m_kind == Kind::MIDI)
    setWindow(true);
}


// the window doesn't scroll: it moves of m_bars bars when the song reaches its end
void SongView::setWindow(bool always)
{
  if (m_area.empty())
    return;
  m_bars = app().wide() ? 4 : 2;
  int bar, beat;
  auto & file = engine.file();
  file.barAt(engine.tick(), &bar, &beat);
  int first = bar / m_bars * m_bars;
  if (always || first != m_firstBar) {
    m_firstBar = first;
    m_start    = file.barTick(first);
    m_end      = file.barTick(first + m_bars);
    findNotes();
    invalidate();
  }
}


int SongView::tickX(uint32_t tick) const
{
  return tick <= m_start ? 0 : (int) ((int64_t) (tick - m_start) * m_area.w / std::max<int64_t>(1, m_end - m_start));
}


int SongView::keyY(int key) const
{
  int rollH = m_area.h - drumsHeight() - topHeight();
  return topHeight() + (m_maxKey - key) * rollH / (m_maxKey - m_minKey + 1);
}


// what the notes of the window look like: draw() is called for every strip
void SongView::findNotes()
{
  struct Started { uint32_t tick; uint8_t channel; uint8_t key; };
  std::vector<Started> started;
  m_notes.clear();

  uint8_t track[16] = { };
  auto & tracks = engine.tracks();
  for (int i = 0; i < (int) tracks.size(); ++i)
    track[tracks[i].index] = i;
  int const noteH = std::max(dp(3), (m_area.h - drumsHeight() - topHeight()) / (m_maxKey - m_minKey + 1));

  auto note = [&] (Started const & s, uint32_t end) {
    if (end <= m_start || s.tick >= m_end)
      return;
    int x1 = tickX(s.tick), x2 = std::min(m_area.w, tickX(end));
    m_notes.push_back({ (int16_t) x1, (int16_t) keyY(s.key), (int16_t) std::max(3, x2 - x1 - 1), (uint8_t) noteH, track[s.channel] });
  };

  // the notes that start before the window too
  auto & file = engine.file();
  int const n = file.eventsCount(), drumsH = drumsHeight(), size = dp(4);
  for (int i = file.find(file.barTick(std::max(0, m_firstBar - 4))); i < n; ++i) {
    auto & e  = file.event(i);
    int    ch = e.status & 15, type = e.status >> 4;
    if (e.tick >= m_end)
      break;
    if (type != 8 && type != 9)
      continue;
    bool on = type == 9 && e.data2;
    if (file.channel(ch).drums) {
      if (on && e.tick >= m_start) {
        // drums from the low ones to the cymbals
        int k = fabgl::iclamp(e.data1, 35, 82);
        int y = m_area.h - size - 1 - (k - 35) * (drumsH - 2 * size) / 47;
        m_notes.push_back({ (int16_t) tickX(e.tick), (int16_t) y, (int16_t) size, (uint8_t) size, track[ch] });
      }
      continue;
    }
    auto s = std::find_if(started.begin(), started.end(), [&] (Started const & s) { return s.channel == ch && s.key == e.data1; });
    if (s != started.end()) {
      note(*s, e.tick);
      *s = started.back();
      started.pop_back();
    }
    if (on)
      started.push_back({ e.tick, (uint8_t) ch, e.data1 });
  }
  for (auto & s : started)
    note(s, m_end);
}


uint32_t SongView::offTracks() const
{
  uint32_t r = 0;
  for (int i = 0; i < (int) engine.tracks().size(); ++i) {
    auto & s = engine.strip(i);
    if (s.mute || s.gain == 0)
      r |= 1u << i;
  }
  return r;
}


void SongView::tick()
{
  if (m_kind == Kind::None || m_area.empty())
    return;
  if (auto off = offTracks(); off != m_off) {
    m_off = off;
    invalidate();
  }
  if (m_kind == Kind::MIDI) {
    setWindow(false);
    int x = tickX(engine.tick());
    if (x != m_playX) {
      if (m_playX >= 0 && abs(x - m_playX) < m_area.w / 4)
        invalidate(Area(std::min(x, m_playX), 0, abs(x - m_playX) + dp(2), m_area.h));
      else
        invalidate();
      m_playX = x;
    }
  } else {
    int order = engine.mod().order(), row = engine.mod().row(), n = rowsShown();
    if (order != m_order || row / n != m_row / n)
      invalidate();
    else if (row != m_row)
      for (int r : { row, m_row })
        invalidate(Area(0, dp(22) + r % n * rowHeight(), m_area.w, rowHeight()));
    m_order = order;
    m_row   = row;
  }
}


void SongView::draw(Painter & painter)
{
  painter.fillRound(Area(0, 0, m_area.w, m_area.h), dp(6), app().color(Role::Card));
  if (m_kind == Kind::MIDI)
    drawRoll(painter);
  else if (m_kind == Kind::MOD)
    drawPattern(painter);
}


void SongView::drawRoll(Painter & painter)
{
  auto & a    = app();
  auto & file = engine.file();
  auto & font = a.font(TextStyle::Small);
  int const w = m_area.w, h = m_area.h, top = topHeight(), drumsH = drumsHeight();
  auto const line = a.color(Role::Raised), strong = a.color(Role::Dim), off = a.color(Role::Raised);
  auto const clip = painter.clipArea();

  // octaves
  for (int k = (m_minKey + 11) / 12 * 12; k <= m_maxKey; k += 12)
    painter.fill(Area(0, keyY(k - 1), w, 1), line);
  if (drumsH)
    painter.fill(Area(0, h - drumsH - 1, w, 1), strong);

  // repeated part
  uint32_t const from = engine.loopStart(), to = engine.loopEnd();
  if (to && from < m_end && to > m_start)
    painter.fill(Area(tickX(from), 0, std::min(w, tickX(to)) - tickX(from), top), chosenColor());

  // bars and beats
  for (int b = m_firstBar; b < m_firstBar + m_bars; ++b) {
    uint32_t t1 = file.barTick(b), t2 = file.barTick(b + 1), step = std::max<uint32_t>(1, file.beatTicks(t1));
    for (uint32_t t = t1; t < t2; t += step)
      painter.fill(Area(tickX(t), t == t1 ? 0 : top, 1, h), t == t1 ? strong : line);
    if (b < file.barsCount()) {
      char n[16];
      snprintf(n, sizeof(n), "%d", b + 1);
      painter.textIn(Area(tickX(t1) + dp(5), 0, dp(40), top), n, font, strong);
    }
  }

  for (auto & n : m_notes)
    if (n.x < clip.right() && n.x + n.w > clip.x && n.y < clip.bottom() && n.y + n.h > clip.y)
      painter.fill(Area(n.x, n.y, n.w, n.h), (m_off >> n.track) & 1 ? off : trackColor(n.track));

  painter.fill(Area(m_playX, 0, dp(2), h), a.color(Role::Text));
}


int SongView::channelsShown() const
{
  return fabgl::iclamp(m_area.w / dp(74), 1, std::max(1, engine.mod().tracks()));
}


void SongView::drawPattern(Painter & painter)
{
  auto & a   = app();
  auto & mod = engine.mod();
  auto & font = a.font(TextStyle::Small), & bold = a.font(TextStyle::Strong);
  int const title = dp(22), left = dp(32), n = rowsShown(), h = rowHeight(), channels = channelsShown(), cw = columnWidth();
  int const now = std::max(0, m_row), first = now / n * n, pattern = mod.pattern(std::max(0, m_order));
  char t[24];

  for (int c = 0; c < channels; ++c) {
    bool off = (m_off >> c) & 1;
    Area box(left + c * cw + 2, 0, cw - 4, title - dp(3));
    if (!painter.visible(box))
      continue;
    snprintf(t, sizeof(t), off ? "%d off" : "%d", c + 1);
    painter.fillRound(box, dp(4), off ? a.color(Role::Raised) : trackColor(c));
    painter.textIn(box, t, bold, off ? a.color(Role::Dim) : ft::App::textOn(trackColor(c)), Align::Center);
  }

  // columns of a cell: note, sample, effect
  bool const all = cw >= dp(92);
  int const  x1  = (cw - dp(all ? 82 : 50)) / 2, x2 = x1 + dp(30), x3 = x2 + dp(26);
  for (int i = 0; i < n; ++i) {
    int  row = first + i;
    Area r(0, title + i * h, m_area.w, h);
    if (!painter.visible(r))
      continue;
    bool current = row == now;
    if (current || row % 4 == 0)
      painter.fill(Area(r.x, r.y, r.w, r.h - 1), current ? chosenColor() : a.color(Role::Raised));
    snprintf(t, sizeof(t), "%02d", row);
    painter.textIn(Area(0, r.y, left, h), t, font, a.color(current ? Role::Accent : Role::Dim), Align::Center);
    for (int c = 0; c < channels; ++c) {
      auto cell = mod.cell(pattern, row, c);
      int  x    = left + c * cw;
      bool off  = (m_off >> c) & 1;
      if (cell.note != 0xFF) {
        static char const Names[] = "C-C#D-D#E-F-F#G-G#A-A#B-";
        snprintf(t, sizeof(t), "%.2s%d", Names + (cell.note % 12) * 2, cell.note / 12);
        painter.textIn(Area(x + x1, r.y, dp(30), h), t, font, a.color(off ? Role::Dim : Role::Text));
      } else
        painter.fill(Area(x + x1 + dp(8), r.y + h / 2, dp(3), 1), a.color(Role::Dim));
      if (cell.sample) {
        snprintf(t, sizeof(t), "%02d", cell.sample);
        painter.textIn(Area(x + x2, r.y, dp(24), h), t, font, off ? a.color(Role::Dim) : trackColor(c));
      }
      if (all && (cell.effect || cell.parameter)) {
        snprintf(t, sizeof(t), "%X%02X", cell.effect, cell.parameter);
        painter.textIn(Area(x + x3, r.y, dp(30), h), t, font, a.color(Role::Dim));
      }
    }
  }
}


void SongView::released(int x, int y)
{
  if (rectDistance(x, y) != 0)
    return;
  if (m_kind == Kind::MIDI) {
    int  bar, beat;
    auto & file = engine.file();
    file.barAt(m_start + (uint32_t) ((int64_t) (m_end - m_start) * x / std::max(1, m_area.w)), &bar, &beat);
    engine.seekTick(file.barTick(bar));
  } else if (m_kind == Kind::MOD && y < dp(22) && x >= dp(32)) {
    int c = (x - dp(32)) / columnWidth();
    if (c < channelsShown() && onMute)
      onMute(c);
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// SongList


SongList::SongList()
  : ListView(RowHeight)
{
  setVisibleRows(1);       // and the free space
  onDrawRow([this] (int row, Painter & painter, Area const & area) { drawSong(row, painter, area); });
  onSelect([this] (int row) {
    int zone = m_zone;
    m_zone = -1;
    if (onRow)
      onRow(row, zone);
  });
}


void SongList::update()
{
  if (count() != (int) rows.size())
    setCount(rows.size());
  else
    invalidate();
}


int SongList::zones(int row) const
{
  return state.numbered ? (state.editing ? 3 : 0) : (rows[row].folder ? 0 : 1);
}


void SongList::setDown(int row)
{
  int h = dp(RowHeight);
  for (int i : { m_down, row })
    if (i >= 0)
      invalidate(Area(0, i * h - position(), m_area.w, h));
  m_down = row;
}


void SongList::pressed(int x, int y)
{
  ListView::pressed(x, y);
  int row = (y + position()) / dp(RowHeight);
  setDown(!ListView::dragging() && row < (int) rows.size() ? row : -1);
}


void SongList::released(int x, int y)
{
  int row = m_down;
  setDown(-1);
  m_zone = -1;
  if (row >= 0 && row < (int) rows.size()) {
    int zone = (m_area.w - dp(8) - x) / zoneWidth();
    m_zone = zone < zones(row) ? std::max(0, zone) : -1;
  }
  ListView::released(x, y);
}


void SongList::canceled()
{
  setDown(-1);
  ListView::canceled();
}


void SongList::draw(Painter & painter)
{
  ListView::draw(painter);
  if (rows.empty())
    painter.textIn(Area(0, 0, m_area.w, m_area.h), emptyText.c_str(), app().font(TextStyle::Body), app().color(Role::Dim), Align::Center);
}


void SongList::drawSong(int i, Painter & painter, Area const & area)
{
  auto & a    = app();
  auto & row  = rows[i];
  bool const now = i == state.playing;
  Area box(0, area.y + dp(2), area.w - dp(8), area.h - dp(4));
  painter.fillRound(box, dp(8), now ? chosenColor() : a.color(i == selection() || i == m_down ? Role::Raised : Role::Card));
  if (i == selection() && now)
    painter.frameRound(box, dp(8), dp(1), a.color(Role::Accent));

  int const z = zoneWidth(), size = dp(20);
  int right = box.right();
  auto icon = [&] (int zone, Icon icon, Role role) {
    painter.icon(box.right() - zone * z - (z + size) / 2, box.y + (box.h - size) / 2, icon, size, a.color(role));
  };
  if (int n = zones(i); n == 3) {
    icon(2, Icon::Up,    i > 0 ? Role::Text : Role::Raised);
    icon(1, Icon::Down,  i + 1 < (int) rows.size() ? Role::Text : Role::Raised);
    icon(0, Icon::Close, Role::Danger);
    right -= 3 * z;
  } else if (n == 1) {
    bool in = i < (int) state.inList.size() && state.inList[i];
    icon(0, in ? Icon::Check : Icon::Plus, in ? Role::Ok : Role::Dim);
    right -= z;
  }

  int x = box.x + dp(8);
  if (state.numbered) {
    char n[16];
    snprintf(n, sizeof(n), "%d", i + 1);
    painter.textIn(Area(x, box.y, dp(26), box.h), n, a.font(TextStyle::Strong), a.color(now ? Role::Accent : Role::Dim), Align::Center);
  } else
    painter.icon(x + dp(3), box.y + (box.h - size) / 2, row.folder ? Icon::Folder : (now ? Icon::Play : Icon::Notes), size,
                 a.color(row.folder || now ? Role::Accent : Role::Dim));
  x += dp(34);

  auto & body = a.font(TextStyle::Strong), & small = a.font(TextStyle::Small);
  if (i == state.confirm) {
    painter.textIn(Area(x, box.y, right - x, box.h), "Touch again to change song", body, a.color(Role::Warning));
    return;
  }
  if (!row.folder) {
    auto kind = isModule(row.path) ? "MOD" : "MIDI";
    int  w    = small.textWidth(kind) + dp(8);
    painter.textIn(Area(right - w, box.y, w - dp(6), box.h), kind, small, a.color(Role::Dim), Align::Right);
    right -= w + dp(4);
  }
  if (auto inc = includedSong(row.path)) {
    int y = box.y + (box.h - body.lineHeight - small.lineHeight) / 2;
    painter.textIn(Area(x, y, right - x, body.lineHeight), row.title.c_str(), body, a.color(Role::Text));
    painter.textIn(Area(x, y + body.lineHeight, right - x, small.lineHeight), inc->author, small, a.color(Role::Dim));
  } else
    painter.textIn(Area(x, box.y, right - x, box.h), row.title.c_str(), body, a.color(Role::Text));
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// ChoiceList


ChoiceList::ChoiceList(bool strong)
  : ListView(RowHeight),
    m_strong(strong)
{
  setVisibleRows(1);
  onDrawRow([this] (int i, Painter & painter, Area const & area) {
    auto & a  = app();
    bool   on = i == chosen;
    Area   box(0, area.y + dp(2), area.w - dp(8), area.h - dp(4));
    painter.fillRound(box, dp(8), on && m_strong ? a.color(Role::Accent) : (on ? chosenColor() : a.color(Role::Card)));
    painter.textIn(Area(box.x + dp(10), box.y, box.w - dp(16), box.h), rows[i].c_str(), a.font(TextStyle::Strong),
                   a.color(on && m_strong ? Role::OnAccent : (on ? Role::Accent : Role::Text)));
  });
  onSelect([this] (int i) {
    if (onChoose)
      onChoose(i);
  });
}


void ChoiceList::update()
{
  if (count() != (int) rows.size())
    setCount(rows.size());
  else
    invalidate();
}


void ChoiceList::draw(Painter & painter)
{
  ListView::draw(painter);
  if (rows.empty())
    painter.textIn(Area(0, 0, m_area.w, m_area.h), "Not in this bank", app().font(TextStyle::Body), app().color(Role::Dim), Align::Center);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// SampleList


SampleList::SampleList()
  : ListView(42)
{
  setVisibleRows(1);
  onDrawRow([this] (int i, Painter & painter, Area const & area) {
    auto & a    = app();
    auto & row  = rows[i];
    auto & font = a.font(TextStyle::Strong);
    Area   box(0, area.y + dp(2), area.w - dp(8), area.h - dp(4));
    int    w    = dp(84);
    Area   kind(box.right() - w - dp(4), box.y + dp(4), w, box.h - dp(8));
    char   t[16];
    snprintf(t, sizeof(t), "%02d", (row.sample + 1) & 31);
    painter.fillRound(box, dp(8), a.color(Role::Card));
    painter.textIn(Area(box.x + dp(10), box.y, dp(28), box.h), t, font, a.color(Role::Dim));
    painter.textIn(Area(box.x + dp(42), box.y, kind.x - box.x - dp(50), box.h), row.name.empty() ? "(no name)" : row.name.c_str(), font,
                   a.color(row.name.empty() ? Role::Dim : Role::Text));
    painter.fillRound(kind, dp(6), a.color(row.drum ? Role::Accent : Role::Raised));
    painter.textIn(kind, row.drum ? "Drum" : "Notes", font, a.color(row.drum ? Role::OnAccent : Role::Text), Align::Center);
  });
  onSelect([this] (int i) {
    if (onChoose)
      onChoose(i);
  });
}


void SampleList::update()
{
  if (count() != (int) rows.size())
    setCount(rows.size());
  else
    invalidate();
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// Strip


// area of a line of text centered in some rows: as high as the font, or a strip with only its last rows wouldn't be drawn
static Area lineArea(Area const & a, ft::Font const & font)
{
  return Area(a.x, a.y + (a.h - font.lineHeight) / 2, a.w, font.lineHeight);
}


Strip::Strip()
{
  onDoubleTap([this] {
    if (m_last == Part::Fader)
      setValue(75);
  });
}


ft::Size Strip::measure(int)
{
  return ft::Size { dp(40), dp(150) };
}


void Strip::layout()
{
  m_nameH    = dp(46);
  m_buttonY  = m_nameH + dp(2);
  m_buttonH  = dp(30);
  m_faderY   = m_buttonY + m_buttonH + dp(6);
  // the button of the effects. Small screens: the volume in dB is in its place while the fader moves
  m_effectsH = dp(28);
  m_effectsY = m_area.h - m_effectsH - dp(3);
  m_tall     = m_area.h >= dp(196);
  m_faderH   = std::max(knob() + 1, m_effectsY - m_faderY - dp(m_tall ? 20 : 5));
  splitName();
}


void Strip::setTrack(int track)
{
  m_track = track;
  m_part  = m_last = Part::None;
  m_level = 0;
  m_meter = 0;
  m_mute  = m_solo = m_own = false;
  m_text  = track == Master ? "MASTER" : "";
  m_value = track == Master ? engine.masterFader() : 0;
  splitName();
  if (track >= 0) {
    m_number = engine.tracks()[track].index + 1;
    tick();
  }
  invalidate();
}


// name of the instrument, on two lines
void Strip::splitName()
{
  m_line[0] = m_line[1] = "";
  m_nameFont = &app().font(TextStyle::Small);
  if (m_track < 0 || m_text.empty() || m_area.empty())
    return;
  char const * next = nullptr;
  // a smaller font when a word is longer than the line
  int const room = m_area.w - 4;
  auto fits = [&] {
    for (size_t a = 0; a < m_text.size(); ) {
      size_t b = std::min(m_text.find(' ', a), m_text.size());
      if (m_nameFont->textWidth(m_text.substr(a, b - a).c_str()) > room)
        return false;
      a = b + 1;
    }
    return true;
  };
  for (int size : { 15, 13 })
    if (size < m_nameFont->size && !fits())
      m_nameFont = &ft::findFont(ft::FontFamily::Text, size);
  int n = m_nameFont->lineLength(m_text.c_str(), room, &next);
  m_line[0] = m_text.substr(0, n);
  m_line[1] = next ? next : "";
}


void Strip::invalidateFader()
{
  invalidate(Area(0, m_faderY - 2, meterX() - 1, m_faderH + 4));
  invalidate(Area(0, m_faderY + m_faderH, m_area.w, m_area.h - m_faderY - m_faderH));      // value in dB
}


void Strip::tick()
{
  if (m_track == Empty)
    return;
  // peak level with a slow fall, 60 dB in the height of the fader
  float level = m_track == Master ? engine.takeMasterLevel() : engine.strip(m_track).takeLevel();
  m_level = fmaxf(level, m_level * 0.86f);
  int px  = m_level > 0.001f ? (int) ((60 + 20 * log10f(m_level)) * m_faderH / 60) : 0;
  px      = fabgl::iclamp(px, 0, m_faderH);
  if (px != m_meter) {
    int a = std::min(px, m_meter), b = std::max(px, m_meter);
    m_meter = px;
    invalidate(Area(meterX(), m_faderY + m_faderH - b, meterWidth(), b - a));
  }
  int value = m_track == Master ? engine.masterFader() : engine.fader(m_track);
  if (value != m_value) {
    m_value = value;
    invalidateFader();
  }
  if (m_track < 0)
    return;
  auto & s = engine.strip(m_track);
  if (s.mute != m_mute) {
    m_mute = s.mute;
    invalidate();
  }
  if (s.solo != m_solo) {
    m_solo = s.solo;
    invalidateButtons();
  }
  if (bool own = engine.ownEffects(m_track); own != m_own) {
    m_own = own;
    invalidate(effectsArea());
  }
  // the instrument can change during the song
  if (auto text = engine.instrumentName(m_track); text != m_text) {
    m_text = text;
    splitName();
    invalidate(Area(0, 0, m_area.w, m_buttonY));
  }
}


void Strip::draw(Painter & painter)
{
  auto & a = app();
  int const w = m_area.w;
  auto const card = a.color(Role::Card), dim = a.color(Role::Dim), raised = a.color(Role::Raised), back = a.color(Role::Background), text = a.color(Role::Text);
  painter.fillRound(Area(0, 0, w, m_area.h), dp(8), card);
  if (m_track == Empty)
    return;
  bool const master = m_track == Master;
  auto const color  = m_mute ? raised : (master ? text : trackColor(m_track));
  auto & strong = a.font(TextStyle::Strong), & small = a.font(TextStyle::Small);

  // level
  int const bottom = m_faderY + m_faderH, yellow = m_faderH * 50 / 60, red = m_faderH * 57 / 60;
  painter.fill(Area(meterX(), m_faderY, meterWidth(), m_faderH), back);
  auto level = [&] (int from, int to, Role role) {
    to = std::min(to, m_meter);
    if (to > from)
      painter.fill(Area(meterX(), bottom - to, meterWidth(), to - from), a.color(role));
  };
  level(0, yellow, Role::Ok);
  level(yellow, red, Role::Warning);
  level(red, m_faderH, Role::Danger);

  if (painter.visible(Area(0, 0, w, m_buttonY))) {
    painter.fill(Area(dp(8), 0, w - 2 * dp(8), dp(3)), color);
    if (master)
      painter.textIn(Area(dp(2), dp(4), w - 2 * dp(2), m_nameH - dp(4)), m_text.c_str(), small, text, Align::Center);
    else {
      char n[16];
      snprintf(n, sizeof(n), "%d", m_number);
      int h = (m_nameH - dp(4)) / 3;
      painter.textIn(lineArea(Area(0, dp(4), w, h), small), n, small, m_mute ? dim : color, Align::Center);
      for (int i = 0; i < 2; ++i)
        painter.textIn(lineArea(Area(1, dp(4) + (i + 1) * h, w - 2, h), *m_nameFont), m_line[i].c_str(), *m_nameFont, m_mute ? dim : text, Align::Center);
    }
  }

  if (!master && painter.visible(Area(0, m_buttonY, w, m_buttonH))) {
    int bw = (w - 3 * dp(3)) / 2;
    Area m(dp(3), m_buttonY, bw, m_buttonH), s(w - dp(3) - bw, m_buttonY, bw, m_buttonH);
    painter.fillRound(m, dp(6), m_mute ? a.color(Role::Danger) : raised);
    painter.textIn(m, "M", strong, m_mute ? ft::App::textOn(a.color(Role::Danger)) : text, Align::Center);
    painter.fillRound(s, dp(6), m_solo ? a.color(Role::Warning) : raised);
    painter.textIn(s, "S", strong, m_solo ? ft::App::textOn(a.color(Role::Warning)) : text, Align::Center);
  }

  // fader
  bool const held = m_part == Part::Fader;
  int const cx = (w - dp(15)) / 2, y = faderY(m_value), kw = std::min(w - dp(24), dp(44)), line = dp(4);
  painter.fill(Area(cx - line / 2, m_faderY, line, m_faderH), back);
  painter.fill(Area(cx - line / 2, y, line, bottom - y), color);
  painter.fill(Area(dp(3), faderY(75), dp(5), 1), dim);
  painter.fillRound(Area(cx - kw / 2, y - knob() / 2, kw, knob()), dp(5), held ? text : dim);
  painter.fill(Area(cx - kw / 2 + dp(4), y - 1, kw - 2 * dp(4), 2), back);

  // value
  if (m_tall || master || held) {
    char t[16];
    if (m_value <= 0)
      strcpy(t, "off");
    else if (m_value == 75)
      strcpy(t, "0 dB");
    else
      snprintf(t, sizeof(t), "%+.1f", Engine::faderDecibel(m_value));
    Area r = m_tall ? Area(0, bottom + dp(2), w, m_effectsY - bottom - dp(4)) : Area(0, m_effectsY, w, m_effectsH);
    painter.textIn(lineArea(r, small), t, small, held ? a.color(Role::Accent) : dim, Align::Center);
  }
  if (!master && (m_tall || !held)) {
    bool down = m_part == Part::Effects;
    painter.fillRound(effectsArea(), dp(6), down ? dim : (m_own ? a.color(Role::Accent) : raised));
    painter.textIn(effectsArea(), "FX", strong, m_own && !down ? a.color(Role::OnAccent) : text, Align::Center);
  }
}


void Strip::setValue(int value)
{
  value = fabgl::iclamp(value, 0, 100);
  if (m_track == Empty || value == m_value)
    return;
  m_value = value;
  if (m_track == Master) {
    engine.setMasterFader(value);
    if (onMaster)
      onMaster();
  } else
    engine.setFader(m_track, value);
  invalidateFader();
}


void Strip::pressed(int x, int y)
{
  m_part = Part::None;
  if (m_track == Empty)
    return;
  if (m_track == Master || (y >= m_faderY - dp(3) && y < m_effectsY - 1)) {
    m_part       = Part::Fader;
    m_startY     = y;
    m_startValue = m_value;
    invalidateFader();
  } else if (y >= m_effectsY - 1) {
    m_part = Part::Effects;
    invalidate(effectsArea());
  } else if (y >= m_buttonY - dp(2)) {
    // at the touch, as on a real mixer
    m_part = x < m_area.w / 2 ? Part::Mute : Part::Solo;
    if (m_part == Part::Mute)
      engine.toggleMute(m_track);
    else
      engine.toggleSolo(m_track);
    tick();
    if (onChange)
      onChange();
  } else
    m_part = Part::Name;
  m_last = m_part;
}


void Strip::moved(int, int y)
{
  if (m_part == Part::Fader)
    setValue(m_startValue + (m_startY - y) * 100 / (m_faderH - knob()));
}


void Strip::released(int x, int y)
{
  auto part = m_part;
  canceled();
  if (rectDistance(x, y) != 0)
    return;
  if (part == Part::Effects && y >= m_effectsY - dp(12) && onEffects)
    onEffects(m_track);
  else if (part == Part::Name && y < m_buttonY + m_buttonH && onInstrument)
    onInstrument(m_track);
}


void Strip::canceled()
{
  auto part = m_part;
  m_part = Part::None;
  if (part == Part::Fader)
    invalidateFader();
  else if (part == Part::Effects)
    invalidate(effectsArea());
}


bool Strip::wheelTurned(int steps)
{
  if (m_track == Empty)
    return false;
  setValue(m_value - steps * 2);
  return true;
}


bool Strip::keyPressed(ft::Key key)
{
  if (key == ft::Key::Up || key == ft::Key::Down)
    setValue(m_value + (key == ft::Key::Up ? 2 : -2));
  else if (key == ft::Key::Enter && m_track >= 0 && onInstrument)
    onInstrument(m_track);
  else
    return false;
  return true;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// NamedSlider


NamedSlider::NamedSlider(char const * name)
  : m_name(name)
{
  onDoubleTap([this] {
    if (enabled() && onReset)
      onReset();
  });
}


void NamedSlider::set(int value, std::string const & text, bool own)
{
  if (value != m_value || text != m_text || own != m_own) {
    m_value = value;
    m_text  = text;
    m_own   = own;
    invalidate();
  }
}


ft::Size NamedSlider::measure(int width)
{
  return ft::Size { width, dp(30) };
}


void NamedSlider::draw(Painter & painter)
{
  auto & a    = app();
  auto & font = a.font(TextStyle::Strong);
  bool on = enabled();
  int  w = m_area.w, h = m_area.h, x0 = left(), x1 = right(), x = x0 + (x1 - x0) * m_value / 100, line = dp(6), kw = dp(20), kh = std::min(h - dp(8), dp(32));
  painter.fillRound(Area(0, 0, w, h), dp(8), a.color(Role::Card));
  painter.textIn(Area(dp(10), 0, x0 - dp(20), h), m_name, font, a.color(on ? Role::Text : Role::Dim));
  painter.fillRound(Area(x0, (h - line) / 2, x1 - x0, line), line / 2, a.color(Role::Background));
  painter.fillRound(Area(x0, (h - line) / 2, x - x0, line), line / 2, a.color(!on ? Role::Raised : (m_own ? Role::Accent : Role::Dim)));
  painter.fillRound(Area(x - kw / 2, (h - kh) / 2, kw, kh), dp(5), a.color(!on ? Role::Raised : (m_drag ? Role::Text : Role::Dim)));
  if (on)
    painter.fill(Area(x - 1, (h - kh) / 2 + dp(4), 2, kh - 2 * dp(4)), a.color(Role::Background));
  painter.textIn(Area(x1 + dp(14), 0, w - x1 - dp(18), h), on ? m_text.c_str() : "", font, a.color(m_own ? Role::Text : Role::Dim), Align::Center);
}


void NamedSlider::change(int value)
{
  value = fabgl::iclamp(value, 0, 100);
  if (value != m_value && onChange)
    onChange(value);
}


void NamedSlider::pressed(int x, int)
{
  m_drag       = x > left() - dp(20);
  m_startX     = x;
  m_startValue = m_value;
  invalidate();
}


void NamedSlider::moved(int x, int)
{
  if (m_drag)
    change(m_startValue + (x - m_startX) * 100 / std::max(1, right() - left()));
}


void NamedSlider::released(int, int)
{
  canceled();
}


void NamedSlider::canceled()
{
  m_drag = false;
  invalidate();
}


bool NamedSlider::wheelTurned(int steps)
{
  change(m_value - steps * 2);
  return true;
}


bool NamedSlider::keyPressed(ft::Key key)
{
  if (key == ft::Key::Left || key == ft::Key::Right)
    change(m_value + (key == ft::Key::Left ? -2 : 2));
  else if (key == ft::Key::Enter && onReset)
    onReset();
  else
    return false;
  return true;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// BeatView


ft::Size BeatView::measure(int)
{
  return ft::Size { dp(150), dp(72) };
}


void BeatView::tick()
{
  int bar = 0, beat = 0, beats = 4;
  if (engine.isMIDI()) {
    engine.file().barAt(engine.tick(), &bar, &beat, &beats);
    if (engine.state() == fabgl::SongState::CountIn) {
      beat = std::max(0, engine.countInBeat() - 1) % std::max(1, beats);
      bar  = -1;
    }
  } else if (engine.isMOD()) {
    bar  = engine.mod().order();
    beat = engine.mod().row() / 4 % 4;
  }
  bool playing = engine.isPlaying();
  if (bar != m_bar || beat != m_beat || beats != m_beats || playing != m_playing) {
    // the number doesn't change at every beat
    if (bar == m_bar && bar >= 0 && playing == m_playing && beats == m_beats)
      invalidate(Area(0, m_area.h - m_area.h / 7 - dp(7), m_area.w, m_area.h / 7 + dp(7)));
    else
      invalidate();
    m_bar     = bar;
    m_beat    = beat;
    m_beats   = beats;
    m_playing = playing;
  }
}


void BeatView::draw(Painter & painter)
{
  auto & a = app();
  int const w = m_area.w, h = m_area.h, lampH = h / 7, lampY = h - lampH - dp(6);
  painter.fillRound(Area(0, 0, w, h), dp(10), a.color(Role::Card));
  char t[16];
  snprintf(t, sizeof(t), "%d", m_bar < 0 ? m_beat - m_beats : m_bar + 1);
  auto & digits = lampY >= 76 ? Digits96 : Digits64;
  // the figures are in the lower part of the line
  painter.textIn(Area(0, lampY / 2 - digits.size * 64 / 100, w, digits.lineHeight), t, digits, a.color(m_bar < 0 ? Role::Warning : (m_playing ? Role::Text : Role::Dim)), Align::Center);
  int n = fabgl::iclamp(m_beats, 1, 12), g = dp(4), lw = (w - 2 * dp(10) + g) / n - g;
  for (int i = 0; i < n; ++i) {
    bool on = i == m_beat && m_playing;
    painter.fillRound(Area(dp(10) + i * (lw + g), lampY, lw, lampH), dp(4), a.color(on ? (i == 0 ? Role::Accent : Role::Ok) : Role::Raised));
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// WordsView


ft::Size WordsView::measure(int width)
{
  return ft::Size { width, dp(72) };
}


void WordsView::songChanged(std::string const & next)
{
  m_next = next;
  m_line = m_syllable = -1;
  tick();
  prepare();
  invalidate();
}


void WordsView::tick()
{
  int line = -1, syllable = -1;
  auto & l = engine.lyrics();
  uint32_t t = engine.tick();
  for (int i = 0; i < (int) l.size() && l[i].tick <= t; ++i)
    line = i;
  if (line >= 0) {
    for (auto & x : l[line].syllables)
      if (x.tick <= t)
        ++syllable;
    // the line has been sung: after two bars shows the next one (line = count after the last one)
    if (!l[line].syllables.empty() && t > l[line].syllables.back().tick + engine.file().division() * 8) {
      ++line;
      syllable = -1;
    }
  }
  if (line != m_line) {
    m_line     = line;
    m_syllable = syllable;
    prepare();
    invalidate();
  } else if (syllable != m_syllable) {
    m_syllable = syllable;
    invalidate(Area(0, 0, m_area.w, m_area.h / 3 + dp(4)));
  }
}


// the lines shown, with the largest font that fits
void WordsView::prepare()
{
  auto & l = engine.lyrics();
  int const first = std::max(0, m_line);
  for (auto & line : m_lines)
    line.clear();
  m_words = first < (int) l.size();
  if (!m_words || m_area.empty())
    return;
  int const room = m_area.w - 2 * dp(8);
  std::string whole[3];
  for (int i = 0; i < 3 && first + i < (int) l.size(); ++i)
    for (auto & x : l[first + i].syllables)
      whole[i] += x.text;
  for (auto style : { TextStyle::Title, TextStyle::Strong, TextStyle::Body, TextStyle::Small }) {
    m_font = &app().font(style);
    if (m_font->lineHeight <= m_area.h / 3 && std::all_of(whole, whole + 3, [&] (std::string const & s) { return m_font->textWidth(s.c_str()) <= room; }))
      break;
  }
  for (int i = 0; i < 3 && first + i < (int) l.size(); ++i) {
    int x = std::max(dp(8), (m_area.w - m_font->textWidth(whole[i].c_str())) / 2);
    for (auto & s : l[first + i].syllables) {
      m_lines[i].push_back({ x, s.text });
      x += m_font->textWidth(s.text.c_str());
    }
  }
}


void WordsView::draw(Painter & painter)
{
  auto & a = app();
  int const w = m_area.w, h = m_area.h;
  painter.fillRound(Area(0, 0, w, h), dp(10), a.color(Role::Card));
  if (!m_words) {
    painter.textIn(lineArea(Area(dp(8), h / 9, w - 2 * dp(8), h / 3), a.font(TextStyle::Body)), m_next.empty() ? "Last song" : "Next", a.font(TextStyle::Body), a.color(Role::Dim), Align::Center);
    painter.textIn(lineArea(Area(dp(8), h * 4 / 9, w - 2 * dp(8), h * 4 / 9), a.font(TextStyle::Title)), m_next.c_str(), a.font(TextStyle::Title), a.color(Role::Text), Align::Center);
    return;
  }
  painter.clip(Area(dp(4), 0, w - 2 * dp(4), h));
  int lineH = (h - dp(8)) / 3;
  for (int i = 0; i < 3; ++i) {
    int y = dp(4) + i * lineH + (lineH - m_font->lineHeight) / 2, n = 0;
    // the part already sung has another color
    for (auto & p : m_lines[i]) {
      bool now = i == 0 && m_line >= 0;
      painter.text(p.x, y, p.text.c_str(), *m_font, a.color(now ? (n <= m_syllable ? Role::Accent : Role::Text) : Role::Dim));
      ++n;
    }
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// PadsView


ft::Size PadsView::measure(int width)
{
  return ft::Size { width, dp(40) * m_rows };
}


void PadsView::songChanged()
{
  m_page    = 0;
  m_current = m_pending = -1;
  m_names.clear();
  for (auto & s : engine.sections())
    m_names.push_back(s.name);
  tick();
  invalidate();
}


Area PadsView::pad(int i) const
{
  int g = dp(4), w = (m_area.w + g) / Columns - g, h = (m_area.h + g) / m_rows - g;
  return Area(i % Columns * (w + g), i / Columns * (h + g), w, h);
}


void PadsView::tick()
{
  int current = engine.currentSection(), pending = engine.pendingSection();
  if (current == m_current && pending == m_pending)
    return;
  int was[2] = { m_current, m_pending }, page = m_page;
  // the page follows the song
  if (current != m_current && current >= 0 && paged())
    m_page = current / perPage();
  m_current = current;
  m_pending = pending;
  if (page != m_page)
    invalidate();
  else
    for (int i : { was[0], was[1], current, pending })
      if (i >= 0 && i / perPage() == m_page)
        invalidate(pad(i % perPage()));
}


void PadsView::draw(Painter & painter)
{
  auto & a    = app();
  auto & font = a.font(TextStyle::Strong);
  for (int i = 0; i < pads(); ++i) {
    auto r = pad(i);
    if (!painter.visible(r))
      continue;
    int k = m_page * perPage() + i;
    if (paged() && i == perPage()) {
      painter.fillRound(r, dp(8), a.color(Role::Card));
      painter.textIn(r, "More...", font, a.color(Role::Dim), Align::Center);
    } else if (k >= (int) m_names.size())
      painter.fillRound(r, dp(8), a.color(Role::Card));
    else {
      bool now = k == m_current, next = k == m_pending;
      auto role = next ? Role::Warning : (now ? Role::Accent : Role::Raised);
      painter.fillRound(r, dp(8), a.color(role));
      // the next one is the same color on the VGA
      if (next)
        painter.frameRound(r, dp(8), dp(3), a.color(Role::Text));
      painter.textIn(Area(r.x + dp(5), r.y, r.w - 2 * dp(5), r.h), m_names[k].c_str(), font, now || next ? ft::App::textOn(a.color(role)) : a.color(Role::Text), Align::Center);
    }
  }
}


void PadsView::pressed(int x, int y)
{
  int i = fabgl::iclamp(y * m_rows / std::max(1, m_area.h), 0, m_rows - 1) * Columns + fabgl::iclamp(x * Columns / std::max(1, m_area.w), 0, Columns - 1);
  if (paged() && i == perPage()) {
    int pages = ((int) m_names.size() + perPage() - 1) / perPage();
    m_page = (m_page + 1) % pages;
    invalidate();
  } else if (m_page * perPage() + i < (int) m_names.size()) {
    engine.jumpToSection(m_page * perPage() + i);
    tick();
  }
}
