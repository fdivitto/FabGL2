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

#include "views.h"


using ft::Align;
using ft::Area;
using ft::Paint;
using ft::Painter;
using ft::RGB565;
using ft::Role;
using ft::TextStyle;
using fabgl::ResonantLowPassFilter;


static constexpr struct { uint32_t tft, vga; } Inks[(int) Ink::Count] = {
  { 0x5a3c12, 0x550000 },      // Shade: below the curves
  { 0x3a363c, 0x555555 },      // Grid
};


static inline float limit(float v, float lo, float hi)
{
  return v < lo ? lo : v > hi ? hi : v;
}


RGB565 ink(Ink value)
{
  auto & i = Inks[(int) value];
  return ft::rgb(ft::App::instance()->isVGA() ? i.vga : i.tft);
}


std::vector<uint32_t> vgaInks()
{
  std::vector<uint32_t> r;
  for (auto & i : Inks)
    r.push_back(i.vga);
  return r;
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// WaveChoice


WaveChoice::WaveChoice(Shape shape, int count)
  : m_shape(shape)
{
  for (int i = 0; i < count; ++i)
    addItem("");
}


void WaveChoice::draw(Painter & painter)
{
  auto & a = app();
  int  gap = m_area.w > dp(150) ? dp(2) : dp(1);
  for (int i = 0; i < count(); ++i) {
    auto r     = itemArea(i).inset(gap);
    bool taken = i == index(), held = i == m_down && m_inside;
    painter.fillRound(r, dp(8), a.color(taken ? Role::Accent : Role::Raised));
    if (held && !taken)
      painter.frameRound(r, dp(8), dp(1.6f), a.color(Role::Accent));
    // the picture: one period
    int   w = (int) limit(r.w - dp(r.w > dp(32) ? 12 : 6), 2, 64), h = r.h - dp(16);
    float y[64];
    for (int x = 0; x < w; ++x)
      y[x] = r.y + r.h * .5f - m_shape(i, x * 255 / (w - 1)) * h * .5f / 127;
    painter.curve(r.x + (r.w - w) / 2, y, w, dp(1.8f), a.color(taken ? Role::OnAccent : Role::Text));
  }
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Graph


void Graph::drawBack(Painter & painter)
{
  painter.fillRound(Area(0, 0, m_area.w, m_area.h), dp(6), app().color(Role::Background));
}


void Graph::drawCurve(Painter & painter, bool active)
{
  auto p = plot();
  if (m_dirty || (int) m_curve.size() != p.w) {
    m_dirty = false;
    m_curve.resize(p.w);
    calculate();
  }
  if (active)
    painter.fillBelow(p.x, m_curve.data(), p.w, p.bottom(), ink(Ink::Shade));
  painter.curve(p.x, m_curve.data(), p.w, dp(2), app().color(active ? Role::Accent : Role::Dim));
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// WaveGraph


void WaveGraph::calculate()
{
  auto  p = plot();
  float h = p.h * .5f - dp(2);
  for (int x = 0; x < p.w; ++x)
    m_curve[x] = p.y + p.h * .5f - m_shape(m_wave, (x * 384 / p.w) & 255) * h / 127;
}


void WaveGraph::draw(Painter & painter)
{
  auto p = plot();
  drawBack(painter);
  painter.fill(Area(p.x, p.y + p.h / 2, p.w, 1), ink(Ink::Grid));
  drawCurve(painter);
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// EnvelopeGraph


void EnvelopeGraph::setTimes(Times const & value)
{
  auto & t = m_times;
  if (t.attack != value.attack || t.decay != value.decay || t.sustain != value.sustain || t.release != value.release) {
    t = value;
    changed();
  }
}


// always the same scale: the shape changes with the times
float EnvelopeGraph::msToPixels() const
{
  return (float) (plot().w - dp(20)) / (MaxAttack + MaxDecay + MaxRelease);
}


void EnvelopeGraph::points(Point * p) const
{
  auto  r  = plot();
  float ms = msToPixels(), top = r.y + dp(3), bottom = r.bottom() - 1;
  float level = bottom - (bottom - top) * m_times.sustain / 100;
  p[0] = { (float) r.x, bottom };
  p[1] = { r.x + m_times.attack * ms, top };
  p[2] = { p[1].x + m_times.decay * ms, level };
  p[3] = { r.right() - 1 - m_times.release * ms, level };
  p[4] = { (float) r.right() - 1, bottom };
}


void EnvelopeGraph::calculate()
{
  Point p[5];
  points(p);
  int s = 0;
  for (size_t i = 0; i < m_curve.size(); ++i) {
    float x = plot().x + (float) i;
    while (s < 3 && x > p[s + 1].x)
      ++s;
    float w = p[s + 1].x - p[s].x;
    m_curve[i] = w > 0 ? p[s].y + (p[s + 1].y - p[s].y) * limit((x - p[s].x) / w, 0, 1) : p[s + 1].y;
  }
}


void EnvelopeGraph::draw(Painter & painter)
{
  auto & a = app();
  auto   r = plot();
  Point  p[5];
  points(p);
  drawBack(painter);
  for (int i = 1; i < 4; ++i)
    painter.fill(Area((int) p[i].x, r.y, 1, r.h), ink(Ink::Grid));
  drawCurve(painter);
  for (int i = 1; i < 4; ++i) {
    bool held = i == m_point;
    painter.circle(p[i].x, p[i].y, dp(held ? 5 : 3), a.color(held ? Role::Text : Role::Accent));
  }
}


void EnvelopeGraph::pressed(int x, int y)
{
  Point p[5];
  points(p);
  // the nearest one; where two are together, the one on the side of the finger
  int   best = 1;
  float distance = 1e9f;
  for (int i = 1; i < 4; ++i) {
    float d = fabsf(p[i].x - x) + fabsf(p[i].y - y) * .5f;
    if (d < distance || (d == distance && x > p[i].x)) {
      distance = d;
      best     = i;
    }
  }
  m_point   = best;
  m_offsetX = p[best].x - x;
  m_offsetY = p[best].y - y;
  invalidate();
}


void EnvelopeGraph::moved(int x, int y)
{
  if (!m_point)
    return;
  auto  r  = plot();
  Point p[5];
  points(p);
  float ms = msToPixels(), px = x + m_offsetX, py = y + m_offsetY;
  auto  t  = m_times;
  if (m_point == 1)
    t.attack = (int) lroundf(limit((px - p[0].x) / ms, 0, MaxAttack));
  else if (m_point == 2)
    t.decay = (int) lroundf(limit((px - p[1].x) / ms, 0, MaxDecay));
  else
    t.release = (int) lroundf(limit((p[4].x - px) / ms, 0, MaxRelease));
  if (m_point > 1)
    t.sustain = (int) lroundf(limit((p[0].y - py) / (p[0].y - r.y - dp(3)), 0, 1) * 100);
  auto & o = m_times;
  if (t.attack != o.attack || t.decay != o.decay || t.sustain != o.sustain || t.release != o.release) {
    setTimes(t);
    if (onChange)
      onChange(t);
  }
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// FilterGraph


float FilterGraph::xOf(float frequency) const
{
  return logf(frequency / MinFrequency) / logf(MaxFrequency / MinFrequency);
}


float FilterGraph::yOf(float dB) const
{
  auto p = plot();
  return p.y + (MaxDB - limit(dB, MinDB, MaxDB)) * (p.h - 1) / (MaxDB - MinDB);
}


void FilterGraph::layout()
{
  Graph::layout();
  int w = plot().w;
  m_frequencies.clear();
  for (int x = 0; x < w + Step; x += Step)
    m_frequencies.push_back(MinFrequency * powf(MaxFrequency / MinFrequency, (float) x / (w - 1)));
}


void FilterGraph::update(bool on, int cutoff, int resonance)
{
  if (on == m_on && cutoff == m_cutoff && resonance == m_resonance)
    return;
  m_on        = on;
  m_cutoff    = cutoff;
  m_resonance = resonance;
  changed();
}


void FilterGraph::calculate()
{
  float y1 = yOf(0), y2 = y1;
  for (size_t x = 0; x < m_curve.size(); ++x) {
    int k = x % Step;
    if (k == 0) {
      y1 = x ? y2 : m_on ? yOf(m_player.response(m_frequencies[0])) : y1;
      y2 = m_on ? yOf(m_player.response(m_frequencies[x / Step + 1])) : y1;
    }
    m_curve[x] = y1 + (y2 - y1) * k / Step;
  }
}


void FilterGraph::draw(Painter & painter)
{
  auto & a = app();
  auto   p = plot();
  auto const & f = a.font(TextStyle::Small);
  drawBack(painter);
  int x100 = p.x + (int) (xOf(100) * (p.w - 1)), x1k = p.x + (int) (xOf(1000) * (p.w - 1));
  auto grid = ink(Ink::Grid);
  painter.fill(Area(x100, p.y, 1, p.h), grid);
  painter.fill(Area(x1k, p.y, 1, p.h), grid);
  painter.fill(Area(p.x, (int) yOf(0), p.w, 1), grid);
  drawCurve(painter, m_on);
  painter.text(x100 + dp(3), p.bottom() - f.lineHeight, "100", f, a.color(Role::Dim));
  painter.text(x1k + dp(3), p.bottom() - f.lineHeight, "1k", f, a.color(Role::Dim));
  if (!m_on) {
    painter.textIn(Area(p.x, p.y, p.w, f.lineHeight + dp(4)), "Bypass", f, a.color(Role::Text), Align::Center);
    return;
  }
  // the point that the finger moves
  float hz = ResonantLowPassFilter::cutoffFromPosition(m_cutoff), x = p.x + xOf(hz) * (p.w - 1);
  int   i  = (int) limit(x - p.x, 0, p.w - 1);
  painter.circle(x, m_curve[i], dp(m_down ? 6 : 4), a.color(m_down ? Role::Text : Role::Accent));
}


void FilterGraph::pressed(int x, int y)
{
  m_down           = true;
  m_startX         = x;
  m_startY         = y;
  m_startCutoff    = m_cutoff;
  m_startResonance = m_resonance;
  invalidate();
}


// the values start from where they are: they never jump
void FilterGraph::moved(int x, int y)
{
  if (!m_down || !m_on)
    return;
  // the cutoff point stays under the finger: the range of the knob is a part of the graph
  float range = (xOf(ResonantLowPassFilter::cutoffFromPosition(100)) - xOf(ResonantLowPassFilter::cutoffFromPosition(0))) * plot().w;
  int cutoff    = (int) lroundf(limit(m_startCutoff + (x - m_startX) * 100 / range, 0, 100));
  int resonance = (int) lroundf(limit(m_startResonance + (m_startY - y) * 100.0f / plot().h, 0, 100));
  if ((cutoff != m_cutoff || resonance != m_resonance) && onChange)
    onChange(cutoff, resonance);
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// WheelKnob


bool WheelKnob::wheelTurned(int steps)
{
  int step = (m_max - m_min) / 50;
  changeByUser((int) limit(m_value - steps * (step > 1 ? step : 1), m_min, m_max));
  return true;
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// PresetName


void PresetName::set(int index, char const * name, bool modified)
{
  if (index == m_index && modified == m_modified && m_name == name)
    return;
  m_index    = index;
  m_name     = name;
  m_modified = modified;
  invalidate();
}


void PresetName::draw(Painter & painter)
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
  int  star = m_modified ? dp(10) : 0;
  painter.textIn(Area(x, 0, m_area.w - x - dp(6) - star, m_area.h), m_name.c_str(), f, a.color(Role::Text));
  if (m_modified)
    painter.circle(m_area.w - dp(9), m_area.h * .5f, dp(3.2f), a.color(Role::Accent));
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// StatusStrip


Area StatusStrip::ledArea(int index) const
{
  int w = dp(13), count = m_voices.size();
  if (index < 0) {
    int text = app().font(TextStyle::Small).textWidth("Voices");
    return Area(m_area.w - dp(6) - count * w - text - dp(6) - dp(12) - w, 0, w, m_area.h);
  }
  return Area(m_area.w - dp(6) - (count - index) * w, 0, w, m_area.h);
}


void StatusStrip::setVoice(int index, int state)
{
  if (m_voices[index] != state) {
    m_voices[index] = state;
    invalidate(ledArea(index));
  }
}


void StatusStrip::setConnected(bool value)
{
  if (m_connected != value) {
    m_connected = value;
    invalidate(ledArea(-1));
  }
}


void StatusStrip::draw(Painter & painter)
{
  auto & a = app();
  auto const & f = a.font(TextStyle::Small);
  painter.textIn(Area(dp(8), 0, m_area.w / 2, m_area.h), "FabGL Synth", f, a.color(Role::Dim));
  auto led = [&] (int i, Role color) {
    auto r = ledArea(i);
    if (painter.visible(r))
      painter.circle(r.x + r.w * .5f, r.h * .5f, dp(4), a.color(color));
  };
  led(-1, m_connected ? Role::Ok : Role::Raised);
  auto m = ledArea(-1), v = ledArea(0);
  painter.textIn(Area(m.x - dp(60), 0, dp(57), m_area.h), "MIDI", f, a.color(Role::Dim), Align::Right);
  painter.textIn(Area(v.x - dp(70), 0, dp(66), m_area.h), "Voices", f, a.color(Role::Dim), Align::Right);
  for (size_t i = 0; i < m_voices.size(); ++i)
    led(i, m_voices[i] == 0 ? Role::Raised : m_voices[i] == 1 ? Role::Ok : Role::Warning);
}
