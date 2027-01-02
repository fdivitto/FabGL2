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
#include <math.h>
#include <stdio.h>

#include "ftgauges.h"
#include "ftapp.h"


#pragma GCC optimize ("O2")


namespace fabgl {
namespace touch {


static inline int   minOf(int a, int b)                     { return a < b ? a : b; }
static inline int   maxOf(int a, int b)                     { return a > b ? a : b; }
static inline int   limit(int v, int lo, int hi)            { return v < lo ? lo : v > hi ? hi : v; }
static inline float limitF(float v, float lo, float hi)     { return v < lo ? lo : v > hi ? hi : v; }

static constexpr float RAD = 3.14159265f / 180;


static bool approach(float & value, float target, float rate, float seconds)
{
  value = target + (value - target) * expf(-seconds * rate);
  if (fabsf(value - target) > .01f)
    return true;
  value = target;
  return false;
}



// area of a part of a ring, between two radii. Angles in degrees
static Area ringArea(float cx, float cy, float r1, float r2, float a1, float a2)
{
  Area a;
  for (int i = 0; i <= 8; ++i) {
    float angle = (a1 + (a2 - a1) * i / 8) * RAD, c = cosf(angle), s = sinf(angle);
    for (float r : { r1, r2 })
      a = a.joined(Area((int) floorf(cx + r * c) - 1, (int) floorf(cy + r * s) - 1, 3, 3));
  }
  // between two points the circle is a little outside
  return a.inset(-(int) (r2 * .02f + 2));
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// RangeSlider


RangeSlider::RangeSlider(int min, int max, int low, int high)
  : m_min(min), m_max(maxOf(max, min + 1)), m_value { low, high }
{
  m_shown[0].jump(low);
  m_shown[1].jump(high);
}


Size RangeSlider::measure(int width)
{
  return Size { minOf(width, dp(160)), dp(32) };
}


float RangeSlider::knobX(int i) const
{
  int margin = dp(15);
  return margin + (m_shown[i].value - m_min) / (m_max - m_min) * (m_area.w - 2 * margin);
}


void RangeSlider::draw(Painter & painter)
{
  auto & a = app();
  int   h  = dp(10), x1 = dp(15) - h / 2, x2 = m_area.w - dp(15) + h / 2, y = (m_area.h - h) / 2;
  float k1 = knobX(0), k2 = knobX(1);
  auto accent = a.color(active() ? Role::Accent : Role::Dim);
  painter.fillRound(Area(x1, y, x2 - x1, h), h / 2, a.color(Role::Raised));
  painter.fill(Area((int) k1, y, (int) (k2 - k1), h), active() ? Paint::horizontal(a.color(Role::Accent2), accent, x1, x2) : Paint(accent));
  for (int n = 0; n < 2; ++n) {
    int   i = n ? m_active : 1 - m_active;      // the last one moved is over the other
    float r = dp(10) + m_press[i] * dp(3);
    painter.circle(knobX(i), m_area.h * .5f, r, accent);
    painter.circle(knobX(i), m_area.h * .5f, r - dp(3.5f), a.color(Role::Knob));
  }
}


void RangeSlider::setValues(int low, int high)
{
  low  = limit(low, m_min, m_max);
  high = limit(high, low, m_max);
  if (low != m_value[0] || high != m_value[1]) {
    m_value[0] = low;
    m_value[1] = high;
    startAnimation();
  }
}


void RangeSlider::bind(Value<int> & low, Value<int> & high)
{
  m_source[0] = &low;
  m_source[1] = &high;
  auto update = [this, &low, &high] { setValues(low, high); };
  low.listen(this, update);
  high.listen(this, update);
  update();
}


void RangeSlider::userValue(int i, int value)
{
  value = i ? limit(value, m_value[0], m_max) : limit(value, m_min, m_value[1]);
  if (value == m_value[i])
    return;
  m_value[i] = value;
  startAnimation();
  if (m_source[i])
    m_source[i]->set(value);
  if (auto f = m_onChange)
    f(m_value[0], m_value[1]);
}


void RangeSlider::pressed(int x, int)
{
  float d0 = fabsf(x - knobX(0)), d1 = fabsf(x - knobX(1));
  m_active = d0 == d1 ? (x > knobX(1) || m_value[0] == m_min) : d1 < d0;
  int d = (int) knobX(m_active) - x;
  m_offset = abs(d) < dp(20) ? d : 0;
  m_down   = true;
  startAnimation();
}


void RangeSlider::moved(int x, int)
{
  int margin = dp(15);
  float p = (float) (x + m_offset - margin) / maxOf(m_area.w - 2 * margin, 1);
  userValue(m_active, m_min + (int) lroundf(limitF(p, 0, 1) * (m_max - m_min)));
}


void RangeSlider::released(int x, int y)
{
  if (!m_offset)
    moved(x, y);
  canceled();
}


void RangeSlider::canceled()
{
  m_down = false;
  startAnimation();
}


bool RangeSlider::animate(float seconds)
{
  bool moving = false;
  for (int i = 0; i < 2; ++i) {
    moving |= approach(m_press[i], i != m_active ? 0 : m_down ? 1 : m_hovered ? .4f : 0, 24, seconds);
    m_shown[i].target = m_value[i];
    moving |= m_shown[i].step(seconds, (m_max - m_min) * .001f, 40, 1);
  }
  invalidate();
  return moving;
}


bool RangeSlider::keyPressed(Key key)
{
  if (key == Key::Enter) {       // the other knob
    m_active ^= 1;
    startAnimation();
    return true;
  }
  if (key != Key::Left && key != Key::Right)
    return false;
  int step = maxOf((m_max - m_min) / 50, 1);
  userValue(m_active, m_value[m_active] + (key == Key::Left ? -step : step));
  return true;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Knob


Size Knob::measure(int width)
{
  int s = minOf(width, dp(64)), text = app().font(TextStyle::Small).lineHeight;
  return Size { s, s + (m_caption.empty() ? 0 : text) + (m_onText ? text : 0) };
}


Area Knob::discArea() const
{
  int text = app().font(TextStyle::Small).lineHeight;
  int top  = m_caption.empty() ? 0 : text;
  return Area(0, top, m_area.w, maxOf(m_area.h - top - (m_onText ? text : 0), 1));
}


int Knob::focusRadius() const
{
  return m_caption.empty() && !m_onText ? m_area.h / 2 : dp(app().theme().radius * .75f);
}


void Knob::draw(Painter & painter)
{
  auto & a    = app();
  Area  disk  = discArea();
  auto const & font = a.font(TextStyle::Small);
  // the names may be a little wider than the knob
  int   more  = dp(4);
  if (!m_caption.empty())
    painter.textIn(Area(-more, 0, m_area.w + 2 * more, disk.y), m_caption.c_str(), font, a.color(Role::Dim), Align::Center);
  if (m_onText)
    painter.textIn(Area(-more, disk.bottom(), m_area.w + 2 * more, m_area.h - disk.bottom()), m_onText(m_value).c_str(), font,
                   a.color(active() ? Role::Text : Role::Dim), Align::Center);
  float size = minOf(disk.w, disk.h), cx = disk.w * .5f, cy = disk.y + disk.h * .5f;
  float t    = maxOf((int) (size * .07f), 2), r = size * .5f - t - dp(1);
  float p    = position();
  auto accent = a.color(active() ? Role::Accent : Role::Dim);
  // from the middle when the range has two signs
  float zero = m_min < 0 && m_max > 0 ? (float) -m_min / (m_max - m_min) : 0;
  float from = fminf(zero, p), to = fmaxf(zero, p);
  painter.arc(cx, cy, r, t, 135, 270, a.color(Role::Raised));
  if (to > from)
    painter.arc(cx, cy, r, t, 135 + 270 * from, 270 * (to - from), accent);
  float disc = r - t - dp(1);
  painter.circle(cx, cy, disc, a.color(Role::Raised));
  if (m_press > 0)
    painter.arc(cx, cy, disc - 1, 2, 0, 360, accent);
  float angle = (135 + 270 * p) * RAD, c = cosf(angle), s = sinf(angle);
  painter.line(cx + c * disc * .45f, cy + s * disc * .45f, cx + c * disc * .8f, cy + s * disc * .8f, maxOf(dp(3), 2), a.color(active() ? Role::Text : Role::Dim));
}


void Knob::pressed(int x, int y)
{
  ValueControl::pressed(x, y);
  m_startX = x;
  m_startY = y;
  m_startPosition = position();
}


void Knob::moved(int x, int y)
{
  // the longer movement decides: a finger never goes perfectly straight
  int dx = x - m_startX, dy = m_startY - y;
  int d  = abs(dx) > abs(dy) ? dx : dy;
  if (!m_dragging && abs(d) > dp(4)) {
    m_dragging = true;
    m_startX   = x;
    m_startY   = y;
    return;
  }
  if (m_dragging)
    userValue(m_startPosition + (float) d / dp(150));
}


void Knob::released(int x, int y)
{
  bool tap = !m_dragging;
  ValueControl::released(x, y);
  if (tap && m_tapTime && app().time() - m_tapTime < 350) {
    m_tapTime = 0;
    changeByUser(limit(m_default, m_min, m_max));
  } else
    m_tapTime = tap ? app().time() : 0;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Stepper


Size Stepper::measure(int)
{
  auto const & f = app().font(TextStyle::Strong);
  auto width = [&] (int value) {
    char str[32];
    snprintf(str, sizeof(str), m_format.c_str(), value);
    return f.textWidth(m_onText ? m_onText(value).c_str() : str);
  };
  return Size { 2 * dp(38) + maxOf(width(m_min), width(m_max)) + 2 * dp(10), dp(38) };
}


int Stepper::focusRadius() const
{
  return dp(app().theme().radius * .75f);
}


void Stepper::draw(Painter & painter)
{
  auto & a  = app();
  Area r(0, 0, m_area.w, m_area.h);
  int  side = minOf(m_area.h, m_area.w / 3), size = dp(20), rad = focusRadius();
  painter.fillRound(r, rad, a.color(Role::Raised));
  for (int i : { -1, 1 }) {
    Area b(i < 0 ? 0 : m_area.w - side, 0, side, m_area.h);
    bool can = active() && (i < 0 ? m_value > m_min : m_value < m_max);
    bool lit = m_side == i && can;
    if (lit)
      painter.fillRound(b, rad, a.color(Role::Accent));
    painter.icon(b.x + (b.w - size) / 2, (b.h - size) / 2, i < 0 ? Icon::Minus : Icon::Plus, size,
                 a.color(lit ? Role::OnAccent : can ? Role::Text : Role::Dim));
  }
  char str[32];
  snprintf(str, sizeof(str), m_format.c_str(), m_value);
  painter.textIn(Area(side, 0, m_area.w - 2 * side, m_area.h), m_onText ? m_onText(m_value).c_str() : str, a.font(TextStyle::Strong), a.color(active() ? Role::Text : Role::Dim), Align::Center);
}


void Stepper::step()
{
  changeByUser(limit(m_value + m_side * m_step, m_min, m_max));
  m_shown.jump(m_value);
  invalidate();
}


void Stepper::pressed(int x, int y)
{
  m_side    = x < m_area.w / 3 ? -1 : x >= m_area.w * 2 / 3 ? 1 : 0;
  m_repeat  = .5f;
  m_stepped = false;
  ValueControl::pressed(x, y);
}


void Stepper::moved(int x, int y)
{
  if (rectDistance(x, y) > dp(16))
    canceled();
}


void Stepper::released(int x, int y)
{
  // the first step at the release: the finger may have been there to scroll the page
  if (m_side && !m_stepped)
    step();
  m_side = 0;
  ValueControl::released(x, y);
}


void Stepper::canceled()
{
  m_side = 0;
  ValueControl::canceled();
}


bool Stepper::animate(float seconds)
{
  if (m_side) {
    m_repeat -= seconds;
    if (m_repeat <= 0) {
      m_repeat  = .08f;
      m_stepped = true;
      step();
    }
  }
  m_shown.jump(m_value);
  invalidate();
  return m_side != 0;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Indicator


float Indicator::position() const
{
  return m_max > m_min ? limitF((m_shown.value - m_min) / (m_max - m_min), 0, 1) : 0;
}


void Indicator::setValue(int value, bool animated)
{
  value = limit(value, m_min, m_max);
  if (value == m_value)
    return;
  m_value = value;
  if (animated)
    startAnimation();
  else {
    float from = position();
    m_shown.jump(value);
    positionChanged(from, position());
  }
}


void Indicator::setRange(int min, int max)
{
  m_min   = min;
  m_max   = max;
  m_value = limit(m_value, min, max);
  m_shown.jump(m_value);
  invalidate();
}


void Indicator::bind(Value<int> & value)
{
  value.listen(this, [this, &value] { setValue(value); });
  setValue(value, false);
}


bool Indicator::animate(float seconds)
{
  float from = position();
  m_shown.target = m_value;
  bool moving = m_shown.step(seconds, (m_max - m_min) * .001f, 14, .9f);
  positionChanged(from, position());
  return moving;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Progress, ProgressRing


Size Progress::measure(int width)
{
  return Size { minOf(width, dp(160)), dp(14) };
}


void Progress::setIndeterminate(bool value)
{
  m_indeterminate = value;
  invalidate();
}


void Progress::draw(Painter & painter)
{
  auto & a = app();
  int h = dp(8), y = (m_area.h - h) / 2;
  painter.fillRound(Area(0, y, m_area.w, h), h / 2, a.color(Role::Raised));
  auto paint = Paint::horizontal(a.color(Role::Accent2), a.color(Role::Accent), 0, m_area.w);
  if (m_indeterminate) {
    int w = m_area.w / 3;
    float p = .5f - .5f * cosf(m_phase * 3);
    painter.fillRound(Area((int) (p * (m_area.w - w)), y, w, h), h / 2, paint);
    m_seen = true;
    startAnimation();
  } else if (m_shown.value > m_min)
    painter.fillRound(Area(0, y, maxOf((int) (position() * m_area.w), h), h), h / 2, paint);
}


bool Progress::animate(float seconds)
{
  if (!m_indeterminate)
    return Indicator::animate(seconds);
  if (!m_seen)
    return false;
  m_seen   = false;
  m_phase += seconds;
  invalidate();
  return true;
}


void Progress::positionChanged(float from, float to)
{
  int a = (int) (fminf(from, to) * m_area.w), b = (int) (fmaxf(from, to) * m_area.w), r = dp(8);
  invalidate(Area(a - r, 0, b - a + 2 * r, m_area.h));
}


Size ProgressRing::measure(int width)
{
  int s = minOf(width, dp(90));
  return Size { s, s };
}


void ProgressRing::draw(Painter & painter)
{
  auto & a = app();
  float size = minOf(m_area.w, m_area.h), t = size * .1f, r = size * .5f - t * .5f - 1;
  float cx = m_area.w * .5f, cy = m_area.h * .5f;
  painter.arc(cx, cy, r, t, 0, 360, a.color(Role::Raised));
  if (m_shown.value > m_min)
    painter.arc(cx, cy, r, t, 270, 360 * position(), Paint::horizontal(a.color(Role::Accent2), a.color(Role::Accent), (int) (cx - r), (int) (cx + r)));
  char str[32];
  snprintf(str, sizeof(str), m_format.c_str(), m_value);
  painter.textIn(Area(0, 0, m_area.w, m_area.h), str, a.font(TextStyle::Title), a.color(Role::Text), Align::Center);
}

void ProgressRing::positionChanged(float from, float to)
{
  float size = minOf(m_area.w, m_area.h), t = size * .1f, r = size * .5f - t * .5f - 1;
  // with the round end
  float more = t / r / RAD;
  float a1 = 270 + 360 * fminf(from, to) - more, a2 = 270 + 360 * fmaxf(from, to) + more;
  if (from <= 0 || to <= 0 || a2 - a1 > 180) {
    invalidate();
    return;
  }
  invalidate(ringArea(m_area.w * .5f, m_area.h * .5f, r - t * .5f, r + t * .5f, a1, a2));
  int w = (int) (size * .7f), h = app().font(TextStyle::Title).lineHeight;
  invalidate(Area((m_area.w - w) / 2, (m_area.h - h) / 2 - 1, w, h + 2));
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Gauge


Size Gauge::measure(int width)
{
  int s = minOf(width, dp(150));
  return Size { s, s * 4 / 5 };
}


void Gauge::setFormat(char const * format, float scale)
{
  m_format = format;
  m_scale  = scale;
  invalidate();
}


void Gauge::geometry(float * r, float * cx, float * cy) const
{
  // the lowest points are the ends of the arc: 150 degrees = half radius below the center
  *r  = fminf(m_area.w * .5f, m_area.h / 1.6f) - dp(4);
  *cx = m_area.w * .5f;
  *cy = (m_area.h - *r * 1.5f) * .5f + *r;
}


void Gauge::positionChanged(float from, float to)
{
  float r, cx, cy;
  geometry(&r, &cx, &cy);
  invalidate(ringArea(cx, cy, r * .46f, r * .76f, Start + Sweep * fminf(from, to), Start + Sweep * fmaxf(from, to)).inset(-dp(3)));
  int w = (int) (r * .9f), h = app().font(TextStyle::Title).lineHeight;
  invalidate(Area((int) cx - w / 2, (int) cy - h / 2, w, h));
}


void Gauge::draw(Painter & painter)
{
  auto & a = app();
  float r, cx, cy;
  geometry(&r, &cx, &cy);
  float t  = maxOf((int) (r * .1f), 3);
  painter.arc(cx, cy, r, t, Start, Sweep, a.color(Role::Raised));
  float from = 0;
  for (auto const & z : m_zones) {
    float to = limitF((float) (z.end - m_min) / maxOf(m_max - m_min, 1), from, 1);
    if (to > from)
      painter.arc(cx, cy, r, t, Start + Sweep * from, Sweep * (to - from), a.color(z.role));
    from = to;
  }
  for (int i = 0; i <= m_ticks && m_ticks; ++i) {
    float angle = (Start + Sweep * i / m_ticks) * RAD, c = cosf(angle), s = sinf(angle);
    float r1 = r - t - dp(1), r2 = r1 - (i % 5 ? dp(3) : dp(6));
    painter.line(cx + c * r1, cy + s * r1, cx + c * r2, cy + s * r2, dp(1.2f), a.color(Role::Dim));
  }
  // the needle leaves the middle to the value
  float angle = (Start + Sweep * position()) * RAD, c = cosf(angle), s = sinf(angle);
  painter.line(cx + c * r * .46f, cy + s * r * .46f, cx + c * r * .76f, cy + s * r * .76f, dp(4), a.color(Role::Accent));
  char str[32];
  snprintf(str, sizeof(str), m_format.c_str(), (double) (m_value * m_scale));
  auto const & title = a.font(TextStyle::Title);
  auto const & small = a.font(TextStyle::Small);
  int w = (int) (r * .9f), y = (int) cy - title.lineHeight / 2;
  painter.textIn(Area((int) cx - w / 2, y, w, title.lineHeight), str, title, a.color(Role::Text), Align::Center);
  if (!m_caption.empty())
    painter.textIn(Area((int) cx - w / 2, y + title.lineHeight - dp(2), w, small.lineHeight), m_caption.c_str(), small, a.color(Role::Dim), Align::Center);
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// LevelMeter


Size LevelMeter::measure(int width)
{
  return m_vertical ? Size { dp(14), dp(140) } : Size { minOf(width, dp(160)), dp(14) };
}


int LevelMeter::count() const
{
  return limit((m_vertical ? m_area.h : m_area.w) / maxOf(dp(7), 1), 4, 64);
}


void LevelMeter::draw(Painter & painter)
{
  auto & a  = app();
  int  n    = count(), length = m_vertical ? m_area.h : m_area.w, thick = m_vertical ? m_area.w : m_area.h;
  int  gap  = maxOf(dp(2), 1), lit = (int) lroundf(m_level * n), peak = (int) lroundf(m_peak * n) - 1;
  for (int i = 0; i < n; ++i) {
    int  p1 = i * (length + gap) / n, p2 = (i + 1) * (length + gap) / n - gap;
    bool on = i < lit || i == peak;
    auto color = a.color(!on ? Role::Raised : i * 10 < n * 7 ? Role::Ok : i * 10 < n * 9 ? Role::Warning : Role::Danger);
    painter.fillRound(m_vertical ? Area(0, length - p2, thick, p2 - p1) : Area(p1, 0, p2 - p1, thick), dp(1), color);
  }
}


bool LevelMeter::animate(float seconds)
{
  int  n = count(), lit = (int) lroundf(m_level * n), peak = (int) lroundf(m_peak * n);
  float target = m_max > m_min ? (float) (m_value - m_min) / (m_max - m_min) : 0;
  // quick to rise, slow to fall, like the real ones
  bool moving = approach(m_level, target, target > m_level ? 40 : 10, seconds);
  if (m_level >= m_peak) {
    m_peak = m_level;
    m_hold = 1;
  } else if (m_hold > 0)
    m_hold -= seconds;
  else
    m_peak = fmaxf(m_peak - seconds, m_level);
  m_shown.jump(m_value);
  // only the lights that change
  int newLit = (int) lroundf(m_level * n), newPeak = (int) lroundf(m_peak * n);
  int length = m_vertical ? m_area.h : m_area.w;
  auto change = [&] (int i1, int i2) {
    if (i1 == i2)
      return;
    if (i1 > i2)
      std::swap(i1, i2);
    int p1 = (i1 - 1) * length / n - dp(2), p2 = (i2 + 1) * length / n + dp(2);
    invalidate(m_vertical ? Area(0, length - p2, m_area.w, p2 - p1) : Area(p1, 0, p2 - p1, m_area.h));
  };
  change(lit, newLit);
  change(peak, newPeak);
  return moving || m_peak > m_level;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Roller


Roller::Roller(std::vector<std::string> items)
  : ValueControl(0, maxOf((int) items.size() - 1, 0), 0), m_items(std::move(items))
{
  m_item = [this] (int i) { return i < (int) m_items.size() ? m_items[i] : std::string(); };
}


Roller::Roller(int count, std::function<std::string(int)> item)
  : ValueControl(0, maxOf(count - 1, 0), 0), m_item(std::move(item))
{
}


int Roller::wrap(int value) const
{
  return m_cyclic ? ((value % count()) + count()) % count() : limit(value, 0, m_max);
}


void Roller::setCount(int value)
{
  m_max   = maxOf(value - 1, 0);
  m_value = minOf(m_value, m_max);
  m_target = m_value;
  m_shown.jump(m_value);
  m_width = 0;
  invalidate();
  requestLayout();
}


Size Roller::measure(int)
{
  if (!m_width) {
    auto const & f = app().font(TextStyle::Strong);
    // many items: a sample is enough
    for (int i = 0; i <= m_max; i += maxOf(m_max / 60, 1))
      m_width = maxOf(m_width, f.textWidth(m_item(i).c_str()));
    m_width = maxOf(m_width, 1);
  }
  return Size { m_width + 2 * dp(9), m_rows * rowHeight() };
}


int Roller::focusRadius() const
{
  return dp(app().theme().radius * .75f);
}


void Roller::draw(Painter & painter)
{
  auto & a    = app();
  int   h     = rowHeight();
  float mid   = m_area.h * .5f;
  painter.fillRound(Area(0, (int) (mid - h * .5f), m_area.w, h), focusRadius(), a.color(Role::Raised));
  auto const & strong = a.font(TextStyle::Strong);
  auto const & body   = a.font(TextStyle::Body);
  int first = (int) floorf(m_shown.value - m_rows * .5f - .5f), last = (int) ceilf(m_shown.value + m_rows * .5f + .5f);
  for (int i = first; i <= last; ++i) {
    if (!m_cyclic && (i < 0 || i > m_max))
      continue;
    float d = fabsf(i - m_shown.value);
    Area  r(0, (int) lroundf(mid + (i - m_shown.value - .5f) * h), m_area.w, h);
    if (!painter.visible(r))
      continue;
    bool chosen = d < .5f;
    auto color  = a.color(chosen && active() ? Role::Text : Role::Dim);
    if (!chosen && !a.isVGA())       // the far ones vanish
      color = mix(color, a.color(Role::Card), limit((int) ((d - .5f) * 28 / (m_rows * .5f)), 0, 26));
    painter.textIn(r, m_item(wrap(i)).c_str(), chosen ? strong : body, color, Align::Center);
  }
}


void Roller::goTo(int value)
{
  value = wrap(value);
  float target = value;
  if (m_cyclic)
    target += roundf((m_shown.value - value) / count()) * count();
  m_target = target;
  startAnimation();
}


void Roller::select(int value, bool animated)
{
  value = wrap(value);
  if (value == m_value && !m_down)
    return;
  m_value = value;
  if (m_down)
    return;                      // the finger is moving it
  goTo(value);
  if (!animated) {
    m_target = value;
    m_shown.jump(value);
    invalidate();
  }
}


void Roller::settle(float position)
{
  int target = (int) lroundf(position);
  if (!m_cyclic)
    target = limit(target, 0, m_max);
  m_target = target;
  startAnimation();
  changeByUser(wrap(target));
}


void Roller::pressed(int x, int y)
{
  m_y     = m_startY = y;
  m_last  = m_shown.value;
  m_speed = 0;
  ValueControl::pressed(x, y);
}


void Roller::moved(int, int y)
{
  if (!m_dragging && abs(y - m_startY) < dp(5))
    return;
  if (!m_dragging) {
    m_dragging = true;
    m_y = y;
  }
  float v = m_shown.value - (float) (y - m_y) / rowHeight();
  if (!m_cyclic)
    v = limitF(v, -.4f, m_max + .4f);
  m_y = y;
  m_shown.jump(v);
  invalidate();
}


void Roller::released(int x, int y)
{
  bool dragged = m_dragging;
  ValueControl::released(x, y);
  if (dragged) {
    m_shown.speed = m_speed;
    settle(m_shown.value + m_speed * .2f);
  } else
    settle(roundf(m_shown.value) + roundf((y - m_area.h * .5f) / rowHeight()));
}


void Roller::canceled()
{
  ValueControl::canceled();
  settle(m_shown.value);
}


bool Roller::animate(float seconds)
{
  if (m_down) {
    // speed of the finger
    if (seconds > 0)
      m_speed += ((m_shown.value - m_last) / seconds - m_speed) * .4f;
    m_last = m_shown.value;
    return true;
  }
  m_shown.target = m_target;
  bool moving = m_shown.step(seconds, .004f, 13, 1);
  if (!moving) {
    // back to the first turn
    m_target = wrap((int) lroundf(m_target));
    m_shown.jump(m_target);
  }
  invalidate();
  return moving;
}


bool Roller::keyPressed(Key key)
{
  if (key != Key::Up && key != Key::Down)
    return false;
  settle(m_target + (key == Key::Up ? -1 : 1));
  return true;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// TimePicker, DatePicker


static std::string twoDigits(int i)
{
  char s[12];
  snprintf(s, sizeof(s), "%02d", i);
  return s;
}


TimePicker::TimePicker(int hour, int minute)
{
  setJustify(Justify::Center);
  m_hour   = &add<Roller>(24, twoDigits);
  add<Label>(":", TextStyle::Title);
  m_minute = &add<Roller>(60, twoDigits);
  for (auto r : { m_hour, m_minute }) {
    r->setCyclic(true);
    r->onChange([this] (int) { changed(); });
  }
  m_hour->select(hour, false);
  m_minute->select(minute, false);
}


void TimePicker::setTime(int hour, int minute)
{
  m_hour->select(hour);
  m_minute->select(minute);
}


void TimePicker::bind(Value<int> & minutes)
{
  m_source = &minutes;
  auto update = [this, &minutes] { int v = minutes; setTime(v / 60, v % 60); };
  minutes.listen(this, update);
  update();
}


void TimePicker::changed()
{
  if (m_source)
    m_source->set(hour() * 60 + minute());
  if (auto f = m_onChange)
    f(hour(), minute());
}


static char const * const MONTHS[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

char const * const * DatePicker::s_months = MONTHS;


int DatePicker::daysOf(int year, int month)
{
  if (month == 2)
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0 ? 29 : 28;
  return month == 4 || month == 6 || month == 9 || month == 11 ? 30 : 31;
}


DatePicker::DatePicker(int year, int month, int day, int firstYear, int lastYear)
  : m_firstYear(firstYear)
{
  m_gap = 4;
  setJustify(Justify::Center);
  m_day   = &add<Roller>(daysOf(year, month), [] (int i) { return std::to_string(i + 1); });
  m_month = &add<Roller>(12, [names = s_months] (int i) { return std::string(names[i]); });
  m_year  = &add<Roller>(lastYear - firstYear + 1, [firstYear] (int i) { return std::to_string(firstYear + i); });
  m_day->setCyclic(true);
  m_month->setCyclic(true);
  m_day->select(day - 1, false);
  m_month->select(month - 1, false);
  m_year->select(year - firstYear, false);
  for (auto r : { m_day, m_month, m_year })
    r->onChange([this] (int) { changed(); });
}


void DatePicker::setDate(int year, int month, int day)
{
  m_year->select(year - m_firstYear);
  m_month->select(month - 1);
  if (m_day->count() != daysOf(year, month))
    m_day->setCount(daysOf(year, month));
  m_day->select(day - 1);
}


void DatePicker::changed()
{
  // February 30th doesn't exist: the last day of the month
  int days = daysOf(year(), month());
  if (m_day->count() != days)
    m_day->setCount(days);
  if (auto f = m_onChange)
    f(year(), month(), day());
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ColorPicker


// hue 0..360, the others 0..1
static uint32_t fromHSV(float h, float s, float v)
{
  uint32_t color = 0;
  for (int n : { 5, 3, 1 }) {      // red, green, blue
    float k = fmodf(n + h / 60, 6);
    float m = fmaxf(0, fminf(fminf(k, 4 - k), 1));
    color = (color << 8) | (uint32_t) lroundf((v - v * s * m) * 255);
  }
  return color;
}


ColorPicker::ColorPicker(uint32_t color)
{
  setColor(color);
  app().useManyColors(true);
}


ColorPicker::~ColorPicker()
{
  if (App::instance())
    app().useManyColors(false);
}


uint32_t ColorPicker::color() const
{
  return fromHSV(m_hue, m_saturation, m_brightness);
}


void ColorPicker::setColor(uint32_t value)
{
  value &= 0xffffff;
  if (value == color())
    return;
  float r = ((value >> 16) & 255) / 255.0f, g = ((value >> 8) & 255) / 255.0f, b = (value & 255) / 255.0f;
  float high = fmaxf(r, fmaxf(g, b)), d = high - fminf(r, fminf(g, b));
  // gray and black don't have a hue: the previous one remains
  if (d > 0) {
    m_hue = 60 * (high == r ? (g - b) / d : high == g ? 2 + (b - r) / d : 4 + (r - g) / d);
    if (m_hue < 0)
      m_hue += 360;
  }
  m_brightness = high;
  if (high > 0)
    m_saturation = d / high;
  invalidate();
}


void ColorPicker::bind(Value<uint32_t> & value)
{
  m_source = &value;
  value.listen(this, [this, &value] { setColor(value); });
  setColor(value);
}


Size ColorPicker::measure(int width)
{
  return Size { minOf(width, dp(220)), dp(150) };
}


Area ColorPicker::square() const  { return Area(dp(8), dp(8), m_area.w - 2 * dp(8), m_area.h - dp(50)); }
Area ColorPicker::bar() const     { return Area(dp(8), m_area.h - dp(28), m_area.w - dp(54), dp(14)); }
Area ColorPicker::sample() const  { return Area(m_area.w - dp(36), m_area.h - dp(34), dp(28), dp(26)); }


void ColorPicker::draw(Painter & painter)
{
  auto & a = app();
  auto  s = square(), b = bar();
  painter.colorSquare(s, fromHSV(m_hue, 1, 1));
  for (int i = 0; i < 6; ++i) {
    int x1 = b.x + b.w * i / 6, x2 = b.x + b.w * (i + 1) / 6;
    painter.fill(Area(x1, b.y, x2 - x1, b.h), Paint::horizontal(rgb(fromHSV(i * 60, 1, 1)), rgb(fromHSV((i + 1) * 60, 1, 1)), x1, x2));
  }
  auto now = rgb(color());
  painter.fillRound(sample(), dp(6), now);
  painter.frameRound(sample(), dp(6), maxOf(dp(1), 1), a.color(Role::Dim));
  auto mark = [&] (float x, float y, RGB565 c) {
    painter.circle(x, y, dp(8), 0x0000);
    painter.circle(x, y, dp(7), 0xffff);
    painter.circle(x, y, dp(5), c);
  };
  mark(s.x + m_saturation * (s.w - 1), s.y + (1 - m_brightness) * (s.h - 1), now);
  mark(b.x + m_hue / 360 * (b.w - 1), b.y + b.h * .5f, rgb(fromHSV(m_hue, 1, 1)));
}


void ColorPicker::pressed(int x, int y)
{
  m_part = y < square().bottom() + dp(6) ? 1 : 2;
  moved(x, y);
}


void ColorPicker::moved(int x, int y)
{
  auto before = color();
  if (m_part == 1) {
    auto s = square();
    m_saturation = limitF((float) (x - s.x) / maxOf(s.w - 1, 1), 0, 1);
    m_brightness = 1 - limitF((float) (y - s.y) / maxOf(s.h - 1, 1), 0, 1);
  } else if (m_part == 2) {
    auto b = bar();
    m_hue = limitF((float) (x - b.x) / maxOf(b.w - 1, 1), 0, 1) * 359.9f;
  }
  invalidate();
  auto value = color();
  if (value == before)
    return;
  if (m_source)
    m_source->set(value);
  if (auto f = m_onChange)
    f(value);
}


void ColorPicker::released(int, int)
{
  m_part = 0;
}


} } // end of namespaces
