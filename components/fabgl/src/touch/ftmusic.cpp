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
#include <stdio.h>

#include "ftmusic.h"
#include "ftapp.h"


#pragma GCC optimize ("O2")


namespace fabgl {
namespace touch {


static inline int minOf(int a, int b)                     { return a < b ? a : b; }
static inline int maxOf(int a, int b)                     { return a > b ? a : b; }


// white keys from C to each note of the octave
static uint8_t const WhitesBefore[12] = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 };


static bool blackNote(int note)
{
  return 0b010101001010 >> (note % 12) & 1;
}


static int whitesBelow(int note)
{
  return note / 12 * 7 + WhitesBefore[note % 12];
}


Piano::Piano(int keys, int note)
  : m_note(note), m_state(maxOf(keys, 1))
{
  m_whites = maxOf(whitesBelow(note + Piano::keys()) - whitesBelow(note), 1);
}


bool Piano::isBlack(int key) const
{
  return blackNote(m_note + key);
}


Size Piano::measure(int width)
{
  return Size { width, dp(90) };
}


Area Piano::keyArea(int key) const
{
  int i = whitesBelow(m_note + key) - whitesBelow(m_note);
  int x = i * m_area.w / m_whites;
  if (isBlack(key)) {
    int w = maxOf(m_area.w * 5 / (m_whites * 8), 4);
    return Area(x - w / 2, 0, w, m_area.h * 6 / 10);
  }
  return Area(x, 0, (i + 1) * m_area.w / m_whites - x, m_area.h);
}


int Piano::keyAt(int x, int y) const
{
  if (x < 0 || y < 0 || x >= m_area.w || y >= m_area.h)
    return -1;
  // the black ones are over the others
  int white = -1;
  for (int i = 0; i < keys(); ++i) {
    auto a = keyArea(i);
    if (x >= a.x && x < a.right() && y < a.bottom()) {
      if (isBlack(i))
        return i;
      white = i;
    }
  }
  return white;
}


void Piano::setNote(int value)
{
  releaseAll();
  for (auto & s : m_state)
    s = 0;
  m_note   = value;
  m_whites = maxOf(whitesBelow(value + keys()) - whitesBelow(value), 1);
  invalidate();
}


bool Piano::isDown(int note) const
{
  int key = note - m_note;
  return key >= 0 && key < keys() && m_state[key];
}


void Piano::hold(int key, int source, bool on)
{
  if (key < 0 || key >= keys() || (bool) (m_state[key] & source) == on)
    return;
  int before = m_state[key];
  int after  = on ? before | source : before & ~source;
  m_state[key] = after;
  if (!before != !after)
    invalidate(keyArea(key));
  bool played = before & ~Lit, plays = after & ~Lit;
  if (played != plays && m_onNote) {
    auto callback = m_onNote;
    callback(m_note + key, plays);
  }
}


void Piano::releaseAll()
{
  for (int i = 0; i < keys(); ++i)
    hold(i, 0x7f & m_state[i], false);
  m_finger[0] = m_finger[1] = -1;
}


// -1 = no key
void Piano::slide(int finger, int key)
{
  int old = m_finger[finger];
  if (key == old)
    return;
  m_finger[finger] = key;
  // the new note first: a synthesizer with one voice plays legato
  hold(key, Finger << finger, true);
  hold(old, Finger << finger, false);
}


void Piano::pressed(int x, int y)
{
  slide(app().finger(), keyAt(x, y));
}


void Piano::released(int, int)
{
  slide(app().finger(), -1);
}


void Piano::canceled()
{
  slide(0, -1);
  slide(1, -1);
}


void Piano::drawKey(Painter & painter, int key)
{
  auto & a    = app();
  auto   r    = keyArea(key);
  bool   down = m_state[key], black = isBlack(key);
  int    gap  = maxOf(dp(1), 1), rad = dp(3), front = minOf(dp(5), r.h / 8);
  if (!painter.visible(r))
    return;
  auto accent = a.color(Role::Accent);

  // the front of the key is darker, and it can't be seen while the key is down
  RGB565 top, side;
  if (black) {
    top  = down ? accent : rgb(0x000000);
    side = down ? accent : rgb(a.isVGA() ? 0x555555 : 0x3a3d45);
  } else {
    top  = down ? accent : rgb(a.isVGA() ? 0xffffff : 0xf2f3f7);
    side = down ? accent : rgb(a.isVGA() ? 0xaaaaaa : 0xb4b8c4);
    r.x += gap;
    r.w -= gap;
  }
  auto s = painter.state();
  painter.clip(r);
  // the upper corners are beyond the area
  painter.fillRound(Area(r.x, r.y - rad, r.w, r.h + rad), rad, side);
  int edge = black ? maxOf(dp(2), 1) : 0;
  painter.fillRound(Area(r.x + edge, r.y - rad, r.w - 2 * edge, r.h + rad - front), rad, top);
  painter.setState(s);

  auto const & f  = a.font(TextStyle::Small);
  auto   ink      = down ? a.color(Role::OnAccent) : rgb(black ? 0xaaaaaa : 0x555555);
  Area   t(r.x - dp(4), r.bottom() - front - f.lineHeight - dp(2), r.w + dp(8), f.lineHeight);
  if (!black && m_names) {
    char name[16];
    int  note = m_note + key;
    snprintf(name, sizeof(name), "%c%d", "C D EF G A B"[note % 12], note / 12 - 1);
    // where there is no room, only the C
    if (note % 12 == 0 || f.textWidth(name) < r.w - dp(2))
      painter.textIn(t, name, f, ink, Align::Center);
    t.y -= f.lineHeight;
  }
  if (key < (int) m_labels.size() && !m_labels[key].empty())
    painter.textIn(t, m_labels[key].c_str(), a.font(TextStyle::Strong), ink, Align::Center);
}


void Piano::draw(Painter & painter)
{
  painter.fill(Area(0, 0, m_area.w, m_area.h), rgb(0x000000));
  for (bool black : { false, true })
    for (int i = 0; i < keys(); ++i)
      if (isBlack(i) == black)
        drawKey(painter, i);
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Pads


Pads::Pads(int columns, int rows)
  : m_columns(maxOf(columns, 1)), m_rows(maxOf(rows, 1)), m_pads(m_columns * m_rows)
{
}


Size Pads::measure(int width)
{
  return Size { width, m_rows * dp(56) };
}


Area Pads::padArea(int pad) const
{
  int c = pad % m_columns, r = pad / m_columns, gap = dp(4);
  int w = m_area.w + gap, h = m_area.h + gap;
  int x = c * w / m_columns, y = r * h / m_rows;
  return Area(x, y, (c + 1) * w / m_columns - x - gap, (r + 1) * h / m_rows - y - gap);
}


void Pads::setText(int pad, char const * text)
{
  if (m_pads[pad].text != text) {
    m_pads[pad].text = text;
    invalidate(padArea(pad));
  }
}


void Pads::setLabel(int pad, char const * text)
{
  if (m_pads[pad].label != text) {
    m_pads[pad].label = text;
    invalidate(padArea(pad));
  }
}


void Pads::setSelection(int pad)
{
  if (pad != m_selection) {
    for (int p : { m_selection, pad })
      if (p >= 0 && p < count())
        invalidate(padArea(p));
    m_selection = pad;
  }
}


void Pads::change(int pad, int bits, bool on)
{
  auto & s = m_pads[pad].state;
  int  n   = on ? s | bits : s & ~bits;
  if (n != s) {
    s = n;
    invalidate(padArea(pad));
  }
}


void Pads::hold(int pad, int source, bool on)
{
  if (pad < 0 || pad >= count() || (bool) (m_pads[pad].state & source) == on)
    return;
  bool before = isDown(pad);
  change(pad, source, on);
  if (before == isDown(pad))
    return;
  auto callback = on ? m_onPress : m_onRelease;
  if (callback)
    callback(pad);
}


void Pads::pressed(int x, int y)
{
  // the space between two pads belongs to the one before it
  int f = app().finger();
  int c = minOf(maxOf(x, 0) * m_columns / maxOf(m_area.w, 1), m_columns - 1);
  int r = minOf(maxOf(y, 0) * m_rows / maxOf(m_area.h, 1), m_rows - 1);
  m_finger[f] = r * m_columns + c;
  hold(m_finger[f], Finger << f, true);
}


void Pads::released(int, int)
{
  int f = app().finger();
  hold(m_finger[f], Finger << f, false);
  m_finger[f] = -1;
}


void Pads::canceled()
{
  for (int f = 0; f < 2; ++f) {
    hold(m_finger[f], Finger << f, false);
    m_finger[f] = -1;
  }
}


void Pads::drawPad(Painter & painter, int pad)
{
  auto   r = padArea(pad);
  if (!painter.visible(r))
    return;
  auto & a     = app();
  auto & p     = m_pads[pad];
  bool   down  = isDown(pad), lit = p.state & Lit, muted = p.state & Muted;
  int    round = minOf(dp(8), minOf(r.w, r.h) / 4);
  painter.fillRound(r, round, a.color(down || lit ? Role::Accent : muted ? Role::Card : Role::Raised));
  if (pad == m_selection)
    painter.frameRound(r, round, maxOf(dp(2), 1), a.color(down || lit ? Role::Text : Role::Accent));
  else if (muted && !down && !lit)
    painter.frameRound(r, round, maxOf(dp(1), 1), a.color(Role::Raised));

  auto color = a.color(down || lit ? Role::OnAccent : muted ? Role::Dim : Role::Text);
  auto s     = painter.state();
  painter.clip(r);
  // the largest font with which the longest line fits
  std::vector<std::string> lines(1);
  for (char c : p.text)
    if (c == '\n')
      lines.push_back("");
    else
      lines.back() += c;
  auto f = &a.font(TextStyle::Strong);
  for (auto & l : lines)
    if (f->textWidth(l.c_str()) > r.w - dp(4))
      f = &a.font(TextStyle::Small);
  int const h    = f->lineHeight - maxOf(dp(1), 1);
  int const room = p.label.empty() || r.h > dp(60) ? 0 : dp(6);       // the label is above the text
  int       y    = r.y + room + (r.h - room - h * (int) lines.size()) / 2;
  for (auto & l : lines) {
    painter.textIn(Area(r.x, y, r.w, f->lineHeight), l.c_str(), *f, color, Align::Center);
    y += h;
  }
  if (!p.label.empty()) {
    auto & small = a.font(TextStyle::Small);
    painter.textIn(Area(r.x, r.y + dp(1), r.w - dp(4), small.lineHeight), p.label.c_str(), small, a.color(down || lit ? Role::OnAccent : Role::Dim), Align::Right);
  }
  painter.setState(s);
}


void Pads::draw(Painter & painter)
{
  for (int i = 0; i < count(); ++i)
    drawPad(painter, i);
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// StepGrid


StepGrid::StepGrid(int rows, int columns)
  : m_columns(maxOf(columns, 1)), m_active(m_columns), m_shown(maxOf(rows, 1)), m_rows(m_shown), m_cells(m_shown * m_columns)
{
  onLongPress([this] { held(); });
}


Size StepGrid::measure(int width)
{
  return Size { width, headerHeight() + m_shown * dp(m_shown > 8 ? 13 : 18) };
}


// the rows that are not shown have an empty area
Area StepGrid::rowArea(int row) const
{
  int i = row - m_first;
  if (i < 0 || i >= m_shown)
    return Area();
  int top = headerHeight(), h = m_area.h - top;
  int y = i * h / m_shown;
  return Area(0, top + y, m_area.w, (i + 1) * h / m_shown - y);
}


Area StepGrid::cellArea(int row, int column) const
{
  auto r = rowArea(row);
  if (r.empty())
    return r;
  int left = labelWidth(), w = m_area.w - left;
  r.x = left + column * w / m_columns;
  r.w = left + (column + 1) * w / m_columns - r.x;
  return r;
}


Area StepGrid::columnArea(int column) const
{
  auto r = cellArea(m_first, column);
  return Area(r.x, 0, r.w, m_area.h);
}


bool StepGrid::cellAt(int x, int y, int & row, int & column) const
{
  int top = headerHeight(), left = labelWidth(), w = m_area.w - left, h = m_area.h - top;
  if (y < top || y >= m_area.h || x < 0 || x >= m_area.w || h <= 0 || w <= 0)
    return false;
  row = m_first;
  while (row < m_first + m_shown - 1 && y >= rowArea(row).bottom())
    ++row;
  column = -1;
  if (x >= left) {
    column = 0;
    while (column < m_columns - 1 && x >= cellArea(row, column).right())
      ++column;
  }
  return column < m_active;
}


void StepGrid::setLabel(int row, char const * text)
{
  m_rows[row].label = text;
  invalidate(rowArea(row));
}


void StepGrid::setValue(int row, int column, int value)
{
  auto & c = m_cells[row * m_columns + column];
  if (c != value) {
    c = value;
    invalidate(cellArea(row, column));
  }
}


void StepGrid::setPlayhead(int column)
{
  if (column != m_playhead) {
    for (int c : { m_playhead, column })
      if (c >= 0 && c < m_columns)
        invalidate(columnArea(c));
    m_playhead = column;
  }
}


void StepGrid::setActiveColumns(int value)
{
  value = minOf(maxOf(value, 0), m_columns);
  if (value != m_active) {
    m_active = value;
    invalidate();
  }
}


void StepGrid::setFirstNumber(int value)
{
  if (value != m_number) {
    m_number = value;
    invalidate();
  }
}


void StepGrid::setVisibleRows(int first, int count)
{
  count = minOf(maxOf(count, 1), rows());
  first = minOf(maxOf(first, 0), rows() - count);
  if (first != m_first || count != m_shown) {
    canceled();
    m_first = first;
    m_shown = count;
    invalidate();
  }
}


void StepGrid::setSelection(int row)
{
  if (row != m_selection) {
    for (int r : { m_selection, row })
      if (r >= 0 && r < rows())
        invalidate(rowArea(r));
    m_selection = row;
  }
}


void StepGrid::setMuted(int row, bool value)
{
  if (m_rows[row].muted != value) {
    m_rows[row].muted = value;
    invalidate(rowArea(row));
  }
}


void StepGrid::setLit(int row, bool value)
{
  if (m_rows[row].lit != value) {
    m_rows[row].lit = value;
    auto r = rowArea(row);
    invalidate(Area(0, r.y, dp(8), r.h));
  }
}


void StepGrid::changeByUser(int row, int column, int value)
{
  if (StepGrid::value(row, column) == value)
    return;
  setValue(row, column, value);
  auto callback = m_onChange;
  if (callback)
    callback(row, column, value);
}


void StepGrid::pressed(int x, int y)
{
  m_row = -1;
  int row, column;
  if (!cellAt(x, y, row, column))
    return;
  if (column < 0) {
    auto callback = m_onLabel;
    if (callback)
      callback(row);
    return;
  }
  m_row    = row;
  m_column = column;
  // a full cell may be wanted with another value: it is cleared later
  m_clears = value(row, column) != 0;
  m_paint  = m_clears ? 0 : 2;
  if (!m_clears)
    changeByUser(row, column, m_paint);
}


// the finger stays on its row, also when it leaves it a little
void StepGrid::moved(int x, int)
{
  if (m_row < 0)
    return;
  int column = 0;
  while (column < m_active - 1 && x >= cellArea(m_first, column).right())
    ++column;
  paintTo(column);
}


void StepGrid::paintTo(int column)
{
  if (column == m_column)
    return;
  if (m_clears) {
    m_clears = false;
    changeByUser(m_row, m_column, 0);
  }
  // a quick finger jumps over some cells
  int const row = m_row, step = column > m_column ? 1 : -1;
  while (m_column != column) {
    m_column += step;
    changeByUser(row, m_column, m_paint);
  }
}


void StepGrid::released(int, int)
{
  int row = m_row;
  m_row = -1;
  if (row >= 0 && m_clears)
    changeByUser(row, m_column, 0);
}


void StepGrid::canceled()
{
  m_row = -1;
}


// long press or right button: normal, accent, soft
void StepGrid::held()
{
  auto at = screenArea();
  int row, column;
  if (!cellAt(app().eventX() - at.x, app().eventY() - at.y, row, column))
    return;
  if (column < 0) {
    auto callback = m_onLabelHold;
    if (callback)
      callback(row);
    return;
  }
  static uint8_t const Next[4] = { 2, 2, 3, 1 };
  changeByUser(row, column, Next[value(row, column) & 3]);
}


bool StepGrid::wheelTurned(int steps)
{
  auto at = screenArea();
  int row, column;
  if (cellAt(app().eventX() - at.x, app().eventY() - at.y, row, column) && column >= 0)
    changeByUser(row, column, minOf(maxOf(value(row, column) - steps, 0), 3));
  return true;
}


void StepGrid::draw(Painter & painter)
{
  auto & a     = app();
  auto & small = a.font(TextStyle::Small);
  auto   card  = a.color(Role::Card), raised = a.color(Role::Raised), dim = a.color(Role::Dim), text = a.color(Role::Text), accent = a.color(Role::Accent);
  auto   back  = a.color(Role::Background);
  // the column being played. A VGA has no colors between these ones
  auto   light = a.isVGA() ? dim : mix(raised, text, 9);
  int    gap   = maxOf(dp(1), 1);

  // numbers of the beats, or of all the steps
  if (painter.visible(Area(0, 0, m_area.w, headerHeight())))
    for (int c = 0; c < m_columns; ++c) {
      auto r = columnArea(c);
      char n[12];
      snprintf(n, sizeof(n), "%d", m_number + c);
      bool beat = c % 4 == 0;
      if (c < m_active && (beat || r.w > dp(16)))
        painter.textIn(Area(r.x - dp(6), 0, r.w + dp(12), headerHeight()), n, small, c == m_playhead ? accent : beat ? text : dim, Align::Center);
    }

  for (int row = m_first; row < m_first + m_shown; ++row) {
    auto r = rowArea(row);
    if (!painter.visible(r))
      continue;
    auto & info = m_rows[row];
    Area name(0, r.y, labelWidth() - gap, r.h);
    if (painter.visible(name)) {
      if (row == m_selection)
        painter.fill(Area(name.x, name.y, name.w, name.h - gap), raised);
      if (info.lit) {
        int h = minOf(r.h - 2 * gap, dp(10));
        painter.fill(Area(dp(2), r.y + (r.h - gap - h) / 2, dp(4), h), accent);
      }
      // the font is taller than the smallest rows: what is outside would not be drawn again with the other rows
      int y = r.y + (r.h - gap - small.lineHeight) / 2;
      auto state = painter.state();
      painter.clip(name);
      painter.textIn(Area(dp(9), y, name.w - dp(9), small.lineHeight), info.label.c_str(), small, info.muted ? dim : row == m_selection ? accent : text);
      painter.setState(state);
      if (info.muted) {
        int w = minOf(small.textWidth(info.label.c_str()), name.w - dp(9));
        painter.fill(Area(dp(9), r.y + (r.h - gap) / 2, w, gap), dim);
      }
    }
    for (int c = 0; c < m_active; ++c) {
      auto q = cellArea(row, c);
      if (!painter.visible(q))
        continue;
      q.w -= gap;
      q.h -= gap;
      // the beats have different backgrounds
      painter.fill(q, c == m_playhead ? light : c / 4 % 2 ? card : raised);
      int v = value(row, c);
      if (!v)
        continue;
      // soft = smaller, accent = lighter
      if (v == 1) {
        int w = q.w / 2, h = maxOf(q.h / 2, 3);
        q = Area(q.x + (q.w - w) / 2, q.y + (q.h - h) / 2, w, h);
      } else
        q = q.inset(gap);
      int round = minOf(dp(3), minOf(q.w, q.h) / 3);
      if (info.muted) {
        painter.fillRound(q, round, dim);
        if (v != 3)
          painter.fillRound(q.inset(maxOf(gap, 2)), round, back);
      } else
        painter.fillRound(q, round, v == 3 ? text : accent);
    }
  }
}

} } // end of namespaces
