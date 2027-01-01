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

#include "ftcontrols.h"
#include "ftapp.h"


#pragma GCC optimize ("O2")


namespace fabgl {
namespace touch {


static inline int minOf(int a, int b) { return a < b ? a : b; }
static inline int maxOf(int a, int b) { return a > b ? a : b; }


// moves a value to its target in about 4 / rate seconds, returns false when it has arrived
static bool approach(float & value, float target, float rate, float seconds, float precision = .01f)
{
  value = target + (value - target) * expf(-seconds * rate);
  if (fabsf(value - target) > precision)
    return true;
  value = target;
  return false;
}


static constexpr float PRESS_RATE = 24;
static constexpr float VALUE_RATE = 16;



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Label


Font const & Label::font() const
{
  return app().font(m_style);
}


Size Label::measure(int)
{
  auto const & f = font();
  return Size { f.textWidth(m_text.c_str()), f.lineHeight };
}


void Label::draw(Painter & painter)
{
  auto role = m_style == TextStyle::Small || !active() ? Role::Dim : Role::Text;
  painter.textIn(Area(0, 0, m_area.w, m_area.h), m_text.c_str(), font(), app().color(role), m_align);
}


void Label::setText(char const * value)
{
  if (m_text == value)
    return;
  m_text = value;
  // the other controls move only when the text needs more space
  if (font().textWidth(value) > m_area.w)
    requestLayout();
  invalidate();
}



void Label::bind(Value<int> & value, char const * format)
{
  bindWith(value, [f = std::string(format)] (int v) { char s[64]; snprintf(s, sizeof(s), f.c_str(), v); return std::string(s); });
}


void Label::bind(Value<float> & value, char const * format)
{
  bindWith(value, [f = std::string(format)] (float v) { char s[64]; snprintf(s, sizeof(s), f.c_str(), (double) v); return std::string(s); });
}


void Label::bind(Value<std::string> & value)
{
  bindWith(value, [] (std::string v) { return v; });
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Button


Size Button::measure(int)
{
  auto const & f = app().font(TextStyle::Strong);
  int w = m_text.empty() ? 0 : f.textWidth(m_text.c_str());
  if (m_icon != Icon::None)
    w += dp(22) + (w ? dp(6) : 0);
  return Size { maxOf(w + 2 * dp(m_text.empty() ? 8 : 14), dp(38)), dp(38) };
}


void Button::draw(Painter & painter)
{
  auto & a    = app();
  Area  r(0, 0, m_area.w, m_area.h);
  int   rad   = radius();
  auto  card  = a.color(Role::Card);
  auto  text  = a.color(Role::Text);
  // colors of the normal state
  RGB565 back = card, fore = text;
  switch (m_style) {
    case ButtonStyle::Filled:
      back = accent();
      fore = onAccent();
      break;
    case ButtonStyle::Tonal:
      back = a.color(Role::Raised);
      break;
    case ButtonStyle::Outline:
    case ButtonStyle::Plain:
      fore = accent();
      break;
  }
  if (m_checkable) {
    int k = (int) (m_check * 32 + .5f);
    back = mix(back, accent(), k);
    fore = m_check > .5f ? onAccent() : fore;
  }
  bool const on = active();
  if (!on) {
    fore = a.color(Role::Dim);
    if (m_style == ButtonStyle::Filled)
      back = a.color(Role::Raised);
  }
  bool solid = m_style == ButtonStyle::Filled || m_style == ButtonStyle::Tonal || m_check > 0;
  // under the mouse: lighter. On a VGA the color would be dithered: a line instead
  bool const line = m_hovered && on && a.isVGA();
  if (m_hovered && on && !line) {
    back  = mix(back, fore, 3);
    solid = true;
  }
  if (m_press > 0) {
    back  = mix(back, fore, (int) (m_press * 8));
    solid = true;
  }
  // pressed: a little smaller
  Area b = r.inset((int) (m_press * dp(1.5f) + .5f));
  if (solid)
    painter.fillRound(b, rad, back);
  if (m_style == ButtonStyle::Outline)
    painter.frameRound(b, rad, dp(1.6f), on ? accent() : a.color(Role::Dim));
  if (line)
    painter.frameRound(b, rad, dp(1.6f), fore);
  auto const & f = a.font(TextStyle::Strong);
  int size = dp(22);
  int iw   = m_icon != Icon::None ? size : 0;
  int gap  = iw && !m_text.empty() ? dp(6) : 0;
  int tw   = minOf(f.textWidth(m_text.c_str()), m_area.w - iw - gap - dp(8));
  int x    = (m_area.w - iw - gap - tw) / 2;
  if (iw)
    painter.icon(x, (m_area.h - size) / 2, m_icon, size, fore);
  if (tw > 0)
    painter.textIn(Area(x + iw + gap, 0, tw, m_area.h), m_text.c_str(), f, fore);
}


void Button::setText(char const * value)
{
  if (m_text != value) {
    m_text = value;
    if (measure(0).w > m_area.w)
      requestLayout();
    invalidate();
  }
}


void Button::setChecked(bool value)
{
  if (m_checked != value) {
    m_checked = value;
    startAnimation();
  }
}


void Button::setDown(bool value)
{
  if (m_down != value) {
    m_down = value;
    startAnimation();
  }
}


void Button::pressed(int, int)
{
  // the feedback is visible at the next frame, also for a very quick tap
  m_press = .6f;
  setDown(true);
  invalidate();
  if (auto f = m_onPress)
    f();
}


void Button::moved(int x, int y)
{
  setDown(rectDistance(x, y) < dp(16));
}


void Button::released(int, int)
{
  if (!m_down)
    return;
  setDown(false);
  clicked();
}


RGB565 Button::accent() const
{
  return app().color(m_role);
}


RGB565 Button::onAccent() const
{
  return m_role == Role::Accent ? app().color(Role::OnAccent) : App::textOn(accent());
}


int Button::radius() const
{
  return dp(app().theme().radius * .75f);
}


void Button::clicked()
{
  // the callbacks may replace themselves
  if (m_checkable) {
    setChecked(!m_checked);
    if (m_source)
      m_source->set(m_checked);
    if (auto f = m_onChange)
      f(m_checked);
  }
  if (auto f = m_onClick)
    f();
}


bool Button::keyPressed(Key key)
{
  if (key != Key::Enter)
    return false;
  pressed(0, 0);
  return true;
}


void Button::keyReleased(Key)
{
  released(0, 0);
}


int Button::focusRadius() const
{
  return radius();
}


void Button::bind(Value<bool> & value)
{
  m_checkable = true;
  m_source    = &value;
  value.listen(this, [this, &value] { setChecked(value.get()); });
  m_checked = value.get();
  m_check   = m_checked;
  invalidate();
}


void Button::canceled()
{
  setDown(false);
}


bool Button::animate(float seconds)
{
  bool a = approach(m_press, m_down ? 1 : 0, PRESS_RATE, seconds);
  bool b = approach(m_check, m_checked ? 1 : 0, VALUE_RATE, seconds);
  invalidate();
  return a || b;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ValueControl


float ValueControl::position() const
{
  return m_max > m_min ? (m_shown.value - m_min) / (m_max - m_min) : 0;
}


void ValueControl::setRange(int min, int max)
{
  m_min   = min;
  m_max   = max;
  m_value = minOf(maxOf(m_value, min), max);
  m_shown.jump(m_value);
  invalidate();
}


void ValueControl::setValue(int value, bool animated)
{
  value = minOf(maxOf(value, m_min), m_max);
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


void ValueControl::userValue(float position)
{
  position = position < 0 ? 0 : position > 1 ? 1 : position;
  int v = minOf(m_min + (int) lroundf(position * (m_max - m_min) / m_step) * m_step, m_max);
  float from = this->position();
  if (m_dragging) {
    // under the finger, without the steps of the values
    m_shown.jump(m_min + position * (m_max - m_min));
    positionChanged(from, this->position());
  }
  changeByUser(v);
}


void ValueControl::changeByUser(int value)
{
  if (value == m_value)
    return;
  m_value = value;
  startAnimation();
  if (m_source)
    m_source->set(value);
  if (auto f = m_onChange)
    f(value);
}


bool ValueControl::keyPressed(Key key)
{
  if (key != Key::Left && key != Key::Right)
    return false;
  int step = maxOf(m_step, (m_max - m_min) / 50 / m_step * m_step);
  int v    = key == Key::Left ? m_value - step : m_value + step;
  changeByUser(minOf(maxOf(v, m_min), m_max));
  return true;
}


void ValueControl::bind(Value<int> & value)
{
  m_source = &value;
  value.listen(this, [this, &value] { setValue(value.get()); });
  setValue(value.get(), false);
}


void ValueControl::pressed(int, int)
{
  m_down = true;
  startAnimation();
}


void ValueControl::released(int, int)
{
  m_down = m_dragging = false;
  startAnimation();
}


void ValueControl::canceled()
{
  m_down = m_dragging = false;
  startAnimation();
}


bool ValueControl::animate(float seconds)
{
  float from = position();
  bool a = approach(m_press, m_down ? 1 : m_hovered ? .4f : 0, PRESS_RATE, seconds);
  bool b = false;
  if (!m_dragging) {
    m_shown.target = m_value;
    b = m_shown.step(seconds, (m_max - m_min) * .001f);
    // it doesn't bounce beyond the ends
    if (m_shown.value < m_min || m_shown.value > m_max) {
      m_shown.value = m_shown.value < m_min ? m_min : m_max;
      m_shown.speed = 0;
      b = m_shown.value != m_value;
    }
  }
  positionChanged(from, position());
  return a || b;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Slider


Size Slider::measure(int width)
{
  return m_vertical ? Size { dp(32), dp(140) } : Size { minOf(width, dp(160)), dp(32) };
}


float Slider::knobAt(float position) const
{
  return margin() + (m_vertical ? 1 - position : position) * (length() - 2 * margin());
}


float Slider::positionAt(int along) const
{
  float p = (float) (along - margin()) / maxOf(length() - 2 * margin(), 1);
  return m_vertical ? 1 - p : p;
}


void Slider::draw(Painter & painter)
{
  auto & a  = app();
  int   h   = dp(10);
  int   p1  = margin() - h / 2, p2 = length() - margin() + h / 2;
  float k   = knobAt(position());
  auto accent = a.color(active() ? Role::Accent : Role::Dim);
  auto second = active() ? a.color(Role::Accent2) : accent;
  float cx, cy;
  if (m_vertical) {
    int x = (m_area.w - h) / 2;
    painter.fillRound(Area(x, p1, h, p2 - p1), h / 2, a.color(Role::Raised));
    painter.fillRound(Area(x, (int) k - h / 2, h, p2 - (int) k + h / 2), h / 2, Paint::vertically(accent, second, p1, p2));
    cx = m_area.w * .5f;
    cy = k;
  } else {
    int y = (m_area.h - h) / 2;
    painter.fillRound(Area(p1, y, p2 - p1, h), h / 2, a.color(Role::Raised));
    painter.fillRound(Area(p1, y, (int) k - p1 + h / 2, h), h / 2, Paint::horizontal(second, accent, p1, p2));
    cx = k;
    cy = m_area.h * .5f;
  }
  float r = dp(10) + m_press * dp(3);
  painter.circle(cx, cy, r, accent);
  painter.circle(cx, cy, r - dp(3.5f), a.color(Role::Knob));
}


void Slider::positionChanged(float from, float to)
{
  float a = knobAt(from), b = knobAt(to);
  if (a > b)
    std::swap(a, b);
  int r = dp(15), start = (int) a - r, size = (int) (b - a) + 2 * r + 2;
  invalidate(m_vertical ? Area(0, start, m_area.w, size) : Area(start, 0, size, m_area.h));
}


void Slider::pressed(int x, int y)
{
  ValueControl::pressed(x, y);
  m_start = m_vertical ? y : x;
  int d = (int) knobAt(position()) - m_start;
  m_offset = d > -dp(20) && d < dp(20) ? d : 0;
}


void Slider::moved(int x, int y)
{
  int p = m_vertical ? y : x;
  if (!m_dragging && (p > m_start + dp(5) || p < m_start - dp(5)))
    m_dragging = true;
  if (m_dragging)
    userValue(positionAt(p + m_offset));
}


void Slider::released(int x, int y)
{
  // a tap on the line: the knob goes there
  if (!m_dragging && m_offset == 0)
    userValue(positionAt(m_vertical ? y : x));
  ValueControl::released(x, y);
}


bool Slider::keyPressed(Key key)
{
  if (m_vertical)
    key = key == Key::Up ? Key::Right : key == Key::Down ? Key::Left : Key::Tab;
  return ValueControl::keyPressed(key);
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ArcSlider


Size ArcSlider::measure(int width)
{
  int s = minOf(width, dp(150));
  return Size { s, s };
}


ArcSlider::Geometry ArcSlider::geometry() const
{
  Geometry g;
  int size    = minOf(m_area.w, m_area.h);
  g.thickness = maxOf(size * 8 / 100, dp(6));
  g.knob      = g.thickness * .8f;
  g.radius    = size * .5f - g.knob - dp(4);
  g.cx        = m_area.w * .5f;
  // the arc is open at the bottom: the drawing is centered, not the circle
  float below = g.radius * .7071f + g.thickness * .5f;
  float above = g.radius + g.knob;
  g.cy        = (m_area.h + above - below) * .5f;
  if (g.cy < above + dp(3))
    g.cy = above + dp(3);
  return g;
}


Area ArcSlider::textArea() const
{
  auto g = geometry();
  int  w = (int) ((g.radius - g.thickness) * 1.8f);
  int  h = app().font(TextStyle::Huge).lineHeight;
  return Area((int) g.cx - w / 2, (int) g.cy - h / 2, w, h);
}


void ArcSlider::setFormat(char const * format, float scale)
{
  m_format = format;
  m_scale  = scale;
  invalidate();
}


void ArcSlider::setCaption(char const * value)
{
  m_caption = value;
  invalidate();
}


void ArcSlider::draw(Painter & painter)
{
  auto & a = app();
  auto   g = geometry();
  float  p = position();
  auto accent = a.color(active() ? Role::Accent : Role::Dim);
  painter.arc(g.cx, g.cy, g.radius, g.thickness, Start, Sweep, a.color(Role::Raised));
  painter.arc(g.cx, g.cy, g.radius, g.thickness, Start, Sweep * p,
              active() ? Paint::horizontal(a.color(Role::Accent2), accent, (int) (g.cx - g.radius), (int) (g.cx + g.radius)) : Paint(accent));
  float angle = (Start + Sweep * p) * 3.14159265f / 180;
  float kx = g.cx + g.radius * cosf(angle), ky = g.cy + g.radius * sinf(angle);
  float r  = g.knob + m_press * dp(3);
  painter.circle(kx, ky, r, accent);
  painter.circle(kx, ky, r * .62f, a.color(Role::Knob));

  char str[32];
  snprintf(str, sizeof(str), m_format.c_str(), (double) (m_value * m_scale));
  auto t = textArea();
  // the largest font that fits
  auto font = &a.font(TextStyle::Huge);
  if (font->textWidth(str) > t.w)
    font = &a.font(TextStyle::Title);
  painter.textIn(t, str, *font, a.color(Role::Text), Align::Center);
  if (!m_caption.empty()) {
    auto const & small = a.font(TextStyle::Small);
    painter.textIn(Area(t.x, t.y - small.lineHeight + dp(4), t.w, small.lineHeight), m_caption.c_str(), small, a.color(Role::Dim), Align::Center);
  }
}


void ArcSlider::positionChanged(float from, float to)
{
  auto  g = geometry();
  int   r = (int) (g.knob + dp(3)) + 2;
  Area  dirty;
  // box of the part of the arc that changed
  for (int i = 0; i <= 8; ++i) {
    float angle = (Start + Sweep * (from + (to - from) * i / 8)) * 3.14159265f / 180;
    int x = (int) (g.cx + g.radius * cosf(angle)), y = (int) (g.cy + g.radius * sinf(angle));
    dirty = dirty.joined(Area(x - r, y - r, 2 * r + 1, 2 * r + 1));
  }
  invalidate(dirty);
  invalidate(textArea());
}


int ArcSlider::touchDistance(int x, int y) const
{
  auto  g  = geometry();
  float dx = x - g.cx, dy = y - g.cy;
  float d  = fabsf(sqrtf(dx * dx + dy * dy) - g.radius) - g.thickness;
  return d <= 0 ? 0 : (int) d;
}


void ArcSlider::follow(int x, int y)
{
  auto  g = geometry();
  float a = atan2f(y - g.cy, x - g.cx) * 180 / 3.14159265f - Start;
  while (a < 0)
    a += 360;
  float p = a / Sweep;
  if (p > 1)
    p = a > Sweep + (360 - Sweep) / 2 ? 0 : 1;      // in the opening: nearest end
  // a jump from an end to the other one is the finger crossing the opening
  if (m_dragging && fabsf(p - position()) > .6f)
    return;
  m_dragging = true;
  userValue(p);
}


void ArcSlider::pressed(int x, int y)
{
  ValueControl::pressed(x, y);
  follow(x, y);
}


void ArcSlider::moved(int x, int y)
{
  follow(x, y);
}


} } // end of namespaces
