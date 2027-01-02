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


} } // end of namespaces
