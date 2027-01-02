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
#include <stdio.h>

#include "views.h"


using ft::Align;
using ft::Area;
using ft::Painter;
using ft::Role;
using ft::TextStyle;


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Mixer


Area Mixer::stripArea(int i) const
{
  int x = i * m_area.w / Instruments;
  return Area(x, 0, (i + 1) * m_area.w / Instruments - x, m_area.h);
}


int Mixer::stripAt(int x) const
{
  int i = 0;
  while (i < Instruments - 1 && x >= stripArea(i).right())
    ++i;
  return i;
}


void Mixer::setLevel(int i, int value)
{
  if (m_strips[i].level != value) {
    m_strips[i].level = value;
    auto r = stripArea(i);
    invalidate(Area(r.x, 0, r.w, bottom() + dp(2)));
  }
}


void Mixer::setMuted(int i, bool value)
{
  if (m_strips[i].muted != value) {
    m_strips[i].muted = value;
    invalidate(stripArea(i));
  }
}


void Mixer::setLit(int i, bool value)
{
  if (m_strips[i].lit != value) {
    m_strips[i].lit = value;
    auto r = stripArea(i);
    invalidate(Area(r.x, 0, r.w, top()));
  }
}


void Mixer::setSelection(int i)
{
  if (i != m_selection) {
    for (int k : { m_selection, i })
      if (k >= 0)
        invalidate(stripArea(k));
    m_selection = i;
  }
}


void Mixer::change(int i, int level)
{
  level = std::min(std::max(level, 0), 100);
  if (level == m_strips[i].level)
    return;
  setLevel(i, level);
  if (onLevel)
    onLevel(i, level);
}


void Mixer::pressed(int x, int y)
{
  int i = stripAt(x);
  if (y >= bottom()) {
    if (onName)
      onName(i);
    return;
  }
  if (m_lastTap == i && app().time() - m_lastTime < 300) {
    m_lastTap = -1;
    change(i, InstrumentList[i].level);
  } else
    m_lastTap = i;
  m_fingers[app().finger()] = { i, y, m_strips[i].level };
  invalidate(stripArea(i));
}


// the fader doesn't jump under the finger: it moves as much as it
void Mixer::moved(int, int y)
{
  auto & f = m_fingers[app().finger()];
  if (f.strip < 0)
    return;
  if (abs(y - f.y) > dp(4))
    m_lastTap = -1;
  change(f.strip, f.level + (f.y - y) * 100 / std::max(travel(), 1));
}


void Mixer::released(int, int)
{
  auto & f = m_fingers[app().finger()];
  if (f.strip >= 0) {
    int i = f.strip;
    f.strip = -1;
    m_lastTime = app().time();
    invalidate(stripArea(i));
  }
}


void Mixer::canceled()
{
  for (auto & f : m_fingers)
    f.strip = -1;
  invalidate();
}


bool Mixer::wheelTurned(int steps)
{
  int i = stripAt(app().eventX() - screenArea().x);
  change(i, m_strips[i].level - steps * 2);
  return true;
}


void Mixer::draw(Painter & painter)
{
  auto & a     = app();
  auto & small = a.font(TextStyle::Small);
  auto   accent = a.color(Role::Accent), dim = a.color(Role::Dim), raised = a.color(Role::Raised), text = a.color(Role::Text);
  for (int i = 0; i < Instruments; ++i) {
    auto r = stripArea(i);
    if (!painter.visible(r))
      continue;
    auto const & s = m_strips[i];
    int  cx  = r.x + r.w / 2;
    int  y   = top() + (100 - s.level) * travel() / 100;       // of the cap
    int  low = bottom();
    if (i == m_selection)
      painter.fillRound(Area(r.x + 1, 0, r.w - 2, m_area.h), dp(6), a.color(Role::Card));
    // the value while the finger moves it, else the light of the instrument
    if (held(i)) {
      char n[12];
      snprintf(n, sizeof(n), "%d", s.level);
      painter.textIn(Area(r.x - dp(4), 0, r.w + dp(8), top()), n, small, accent, Align::Center);
    } else
      painter.circle(cx, top() * .5f, dp(3.2f), s.lit ? accent : raised);
    int w = dp(4);
    painter.fillRound(Area(cx - w / 2, top(), w, low - top()), w / 2, raised);
    painter.fillRound(Area(cx - w / 2, y + capHeight() / 2, w, low - y - capHeight() / 2), w / 2, s.muted ? dim : accent);
    int cw = std::min(r.w - dp(6), dp(30));
    painter.fillRound(Area(cx - cw / 2, y, cw, capHeight()), dp(4), s.muted ? dim : text);
    painter.fill(Area(cx - cw / 2 + dp(3), y + capHeight() / 2 - dp(1), cw - 2 * dp(3), std::max(dp(2), 1)), a.color(Role::Background));
    Area b(r.x + dp(2), low + dp(6), r.w - 2 * dp(2), m_area.h - low - dp(6));
    painter.fillRound(b, dp(5), s.muted ? a.color(Role::Danger) : raised);
    painter.textIn(b, InstrumentList[i].shortName, a.font(TextStyle::Strong), s.muted ? a.color(Role::OnAccent) : text, Align::Center);
  }
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// PatternName


void PatternName::set(int index, char const * name, bool modified)
{
  if (index == m_index && modified == m_modified && m_name == name)
    return;
  m_index    = index;
  m_name     = name;
  m_modified = modified;
  invalidate();
}


void PatternName::draw(Painter & painter)
{
  auto & a = app();
  auto const & f = a.font(TextStyle::Strong);
  painter.fillRound(Area(0, 0, m_area.w, m_area.h), dp(8), a.color(m_hovered ? Role::Raised : Role::Card));
  if (a.isVGA())
    painter.frameRound(Area(0, 0, m_area.w, m_area.h), dp(8), dp(1), a.color(Role::Border));
  char number[12];
  snprintf(number, sizeof(number), "%02d", m_index + 1);
  int  x = dp(8), w = f.textWidth("00");
  painter.textIn(Area(x, 0, w + dp(2), m_area.h), number, f, a.color(Role::Accent));
  x += w + dp(7);
  int  dot = m_modified ? dp(10) : 0;
  painter.textIn(Area(x, 0, m_area.w - x - dp(4) - dot, m_area.h), m_name.c_str(), f, a.color(Role::Text));
  if (m_modified)
    painter.circle(m_area.w - dp(8), m_area.h * .5f, dp(3.2f), a.color(Role::Accent));
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// StatusStrip


// the beats are a little separated
Area StatusStrip::lightArea(int index) const
{
  int w = dp(11), gap = dp(4);
  int total = Lights * w + 3 * gap;
  return Area(m_area.w - dp(6) - total + index * w + index / 4 * gap, 0, w, m_area.h);
}


Area StatusStrip::textArea() const
{
  int x = dp(90);
  return Area(x, 0, lightArea(0).x - x - dp(6), m_area.h);
}


void StatusStrip::setText(std::string const & value)
{
  if (m_text != value) {
    m_text = value;
    invalidate(textArea());
  }
}


void StatusStrip::setStep(int value)
{
  if (m_step != value) {
    for (int s : { m_step, value })
      if (s >= 0)
        invalidate(lightArea(s % Lights));
    m_step = value;
  }
}


void StatusStrip::draw(Painter & painter)
{
  auto & a = app();
  auto const & f = a.font(TextStyle::Small);
  painter.textIn(Area(dp(8), 0, dp(80), m_area.h), "FabGL Drum", f, a.color(Role::Dim));
  painter.textIn(textArea(), m_text.c_str(), f, a.color(Role::Accent));
  for (int i = 0; i < Lights; ++i) {
    auto r = lightArea(i);
    if (painter.visible(r))
      painter.circle(r.x + r.w * .5f, r.h * .5f, dp(3.5f), a.color(m_step >= 0 && m_step % Lights == i ? Role::Accent : i % 4 ? Role::Raised : Role::Dim));
  }
}
