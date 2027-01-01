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

#include "ftbasic.h"
#include "ftapp.h"


#pragma GCC optimize ("O2")


namespace fabgl {
namespace touch {


static inline int minOf(int a, int b) { return a < b ? a : b; }
static inline int maxOf(int a, int b) { return a > b ? a : b; }



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Paragraph


void Paragraph::setText(char const * value)
{
  if (m_text != value) {
    m_text = value;
    invalidate();
    requestLayout();
  }
}


Size Paragraph::measure(int width)
{
  auto const & f = app().font(m_style);
  int lines = 0, w = 0;
  for (char const * s = m_text.c_str(); s; ++lines) {
    char const * next;
    int n = f.lineLength(s, width, &next);
    w = maxOf(w, f.textWidth(s, n));
    s = next;
  }
  return Size { w, lines * f.lineHeight };
}


void Paragraph::draw(Painter & painter)
{
  auto const & f = app().font(m_style);
  auto color = app().color(m_style == TextStyle::Small || !active() ? Role::Dim : Role::Text);
  int  y = 0;
  for (char const * s = m_text.c_str(); s; y += f.lineHeight) {
    char const * next;
    int n = f.lineLength(s, m_area.w, &next);
    if (painter.visible(Area(0, y, m_area.w, f.lineHeight))) {
      int free = m_area.w - f.textWidth(s, n);
      painter.text(m_align == Align::Left ? 0 : m_align == Align::Right ? free : free / 2, y, s, f, color, n);
    }
    s = next;
  }
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// IconView, Image, Divider, Led, Badge


void IconView::draw(Painter & painter)
{
  int size = dp(m_size);
  painter.icon((m_area.w - size) / 2, (m_area.h - size) / 2, m_icon, size, app().color(active() ? m_role : Role::Dim));
}


void Image::setPicture(Picture const & picture)
{
  bool same = picture.width == m_picture->width && picture.height == m_picture->height;
  m_picture = &picture;
  invalidate();
  if (!same)
    requestLayout();
}


void Image::draw(Painter & painter)
{
  painter.picture((m_area.w - m_picture->width) / 2, (m_area.h - m_picture->height) / 2, *m_picture);
}


Size Divider::measure(int width)
{
  return Size { width, maxOf(dp(1), 1) };
}


void Divider::draw(Painter & painter)
{
  int h = maxOf(dp(1), 1);
  painter.fill(Area(0, (m_area.h - h) / 2, m_area.w, h), app().color(Role::Raised));
}


void Led::setOn(bool value)
{
  if (m_on != value) {
    m_on = value;
    invalidate();
  }
}


void Led::bind(Value<bool> & value)
{
  value.listen(this, [this, &value] { setOn(value); });
  setOn(value);
}


void Led::draw(Painter & painter)
{
  auto & a = app();
  float cx = m_area.w * .5f, cy = m_area.h * .5f, r = dp(5);
  auto color = a.color(m_role);
  if (m_on && !a.isVGA()) {
    Area disc((int) (cx - r), (int) (cy - r), (int) (2 * r), (int) (2 * r));
    painter.shadow(disc, (int) r, dp(4), 0, color, 16);
  }
  if (m_on)
    painter.circle(cx, cy, r, color);
  else {
    painter.circle(cx, cy, r, a.color(Role::Raised));
    painter.arc(cx, cy, r, 1, 0, 360, a.color(Role::Dim));
  }
}


void Badge::setValue(int value)
{
  if (m_value != value) {
    invalidate();
    m_value = value;
    invalidate();
    requestLayout();
  }
}


void Badge::bind(Value<int> & value)
{
  value.listen(this, [this, &value] { setValue(value); });
  setValue(value);
}


int Badge::width(int value)
{
  return value < 10 ? dp(18) : value < 100 ? dp(25) : dp(32);
}


Size Badge::measure(int)
{
  return Size { width(m_value), dp(18) };
}


void Badge::draw(Painter & painter, int cx, int cy, int value, Role role)
{
  if (value <= 0)
    return;
  char str[8];
  if (value > 99)
    snprintf(str, sizeof(str), "99+");
  else
    snprintf(str, sizeof(str), "%d", value);
  int  w = width(value), h = dp(18);
  Area a(cx - w / 2, cy - h / 2, w, h);
  auto back = app().color(role);
  painter.fillRound(a, h / 2, back);
  painter.textIn(a, str, app().font(TextStyle::Small), App::textOn(back), Align::Center);
}


void Badge::draw(Painter & painter)
{
  draw(painter, m_area.w / 2, m_area.h / 2, m_value, m_role);
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Spinner


void Spinner::draw(Painter & painter)
{
  auto & a = app();
  float size = minOf(m_area.w, m_area.h), t = size * .12f;
  // the length changes too: between 60 and 240 degrees
  float sweep = 150 + 90 * sinf(m_phase * 4);
  painter.arc(m_area.w * .5f, m_area.h * .5f, size * .5f - t, t, fmodf(m_phase * 300, 360), sweep, a.color(Role::Accent));
  m_seen = true;
  startAnimation();
}


bool Spinner::animate(float seconds)
{
  if (!m_seen)
    return false;
  m_seen   = false;
  m_phase += seconds;
  invalidate();
  return true;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Switch, Checkbox, Radio


Switch::Switch(bool on)
{
  m_checkable = true;
  m_checked   = on;
  m_check     = on;
}


Size Switch::measure(int)
{
  return Size { dp(48), dp(32) };
}


void Switch::draw(Painter & painter)
{
  auto & a = app();
  int   w = dp(46), h = dp(26);
  Area  r((m_area.w - w) / 2, (m_area.h - h) / 2, w, h);
  auto  on   = active() ? accent() : a.color(Role::Dim);
  auto  back = mix(a.color(Role::Raised), on, (int) (m_check * 32 + .5f));
  painter.fillRound(r, h / 2, back);
  if (m_hovered && active())
    painter.frameRound(r, h / 2, maxOf(dp(1.6f), 1), a.color(Role::Text));
  float x = r.x + h * .5f + m_check * (w - h);
  auto knob = m_check > .5f ? onAccent() : a.color(Role::Knob);
  painter.circle(x, r.y + h * .5f, dp(9) + m_press * dp(2), active() ? knob : a.color(Role::Card));
}


Checkbox::Checkbox(char const * text, bool checked)
  : Button(text, ButtonStyle::Plain)
{
  m_checkable = true;
  m_checked   = checked;
  m_check     = checked;
}


Size Checkbox::measure(int)
{
  int text = app().font(TextStyle::Body).textWidth(m_text.c_str());
  return Size { dp(28) + (text ? dp(6) + text : 0), dp(34) };
}


void Checkbox::drawText(Painter & painter)
{
  painter.textIn(Area(dp(34), 0, m_area.w - dp(34), m_area.h), m_text.c_str(), app().font(TextStyle::Body),
                 app().color(active() ? Role::Text : Role::Dim));
}


void Checkbox::draw(Painter & painter)
{
  auto & a = app();
  int  s = dp(20);
  Area box(dp(4), (m_area.h - s) / 2, s, s);
  auto color = active() ? accent() : a.color(Role::Dim);
  int  k = (int) (m_check * 32 + .5f);
  if (k > 0)
    painter.fillRound(box, dp(5), mix(a.color(Role::Raised), color, k));
  if (k < 32)
    painter.frameRound(box, dp(5), maxOf(dp(2), 1), (m_hovered || m_press > 0) && active() ? accent() : a.color(Role::Dim));
  if (m_check > .5f)
    painter.icon(box.x + (s - dp(18)) / 2, box.y + (s - dp(18)) / 2, Icon::Check, dp(18), active() ? onAccent() : a.color(Role::Card));
  drawText(painter);
}


Radio::Radio(Value<int> & value, int index, char const * text)
  : Checkbox(text), m_choice(value), m_index(index)
{
  value.listen(this, [this] { setChecked(m_choice == m_index); });
  m_checked = m_choice == m_index;
  m_check   = m_checked;
}


void Radio::clicked()
{
  m_choice = m_index;
  if (auto f = m_onClick)
    f();
}


void Radio::draw(Painter & painter)
{
  auto & a = app();
  float cx = dp(14), cy = m_area.h * .5f;
  auto color = active() ? accent() : a.color(Role::Dim);
  bool light = active() && (m_check > .5f || m_hovered || m_press > 0);
  painter.arc(cx, cy, dp(9), maxOf(dp(2), 1), 0, 360, light ? color : a.color(Role::Dim));
  if (m_check > .05f)
    painter.circle(cx, cy, dp(5) * m_check, color);
  drawText(painter);
}


Radio & RadioGroup::addOption(char const * text)
{
  return add<Radio>(m_value, m_count++, text);
}


void RadioGroup::bind(Value<int> & value)
{
  m_value = value.get();
  value.listen(this, [this, &value] { m_value = value.get(); });
  m_value.listen(this, [this, &value] { value = m_value.get(); });
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Chip, Tile


Size Chip::measure(int)
{
  int w = app().font(TextStyle::Strong).textWidth(m_text.c_str()) + 2 * dp(12);
  if (m_icon != Icon::None)
    w += dp(28);
  return Size { w, dp(30) };
}


void Tile::setDetail(char const * value)
{
  if (m_detail != value) {
    m_detail = value;
    invalidate();
  }
}


Size Tile::measure(int width)
{
  return Size { minOf(width, dp(110)), dp(84) };
}


int Tile::radius() const
{
  return dp(app().theme().radius);
}


void Tile::draw(Painter & painter)
{
  auto & a  = app();
  bool on   = active();
  int  k    = (int) (m_check * 32 + .5f);
  auto back = mix(a.color(Role::Card), on ? accent() : a.color(Role::Raised), k);
  auto fore = k > 16 && on ? onAccent() : a.color(on ? Role::Text : Role::Dim);
  auto dim  = k > 16 && on ? onAccent() : a.color(Role::Dim);
  Area r    = Area(0, 0, m_area.w, m_area.h).inset((int) (m_press * dp(1.5f) + .5f));
  if (m_press > 0)
    back = mix(back, fore, (int) (m_press * 5));
  float border = a.isVGA() ? a.theme().borderVGA : a.theme().border;
  bool  line   = m_hovered && on;
  painter.fillRound(r, radius(), back);
  if ((border > 0 && k < 32) || line)
    painter.frameRound(r, radius(), maxOf(dp(maxOf((int) border, line ? 2 : 1)), 1), line ? fore : a.color(Role::Border));
  int pad = dp(10), size = dp(26);
  painter.icon(pad, pad, m_icon, size, k > 16 || !on ? fore : accent());
  auto const & strong = a.font(TextStyle::Strong);
  auto const & small  = a.font(TextStyle::Small);
  int y = m_area.h - pad;
  if (!m_detail.empty()) {
    y -= small.lineHeight;
    painter.textIn(Area(pad, y, m_area.w - 2 * pad, small.lineHeight), m_detail.c_str(), small, dim);
  }
  y -= strong.lineHeight - dp(2);
  painter.textIn(Area(pad, y, m_area.w - 2 * pad, strong.lineHeight), m_text.c_str(), strong, fore);
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Choice


int Choice::addItem(char const * text, Icon icon)
{
  m_items.push_back({ text, icon, 0 });
  invalidate();
  requestLayout();
  return (int) m_items.size() - 1;
}


void Choice::setIndex(int value, bool animated)
{
  if (value == m_index || value < 0 || value >= count())
    return;
  m_index = value;
  if (animated && !app().isVGA())
    startAnimation();
  else
    m_shown.jump(value);
  invalidate();
}


void Choice::bind(Value<int> & value)
{
  m_source = &value;
  value.listen(this, [this, &value] { setIndex(value); });
  m_index = value;               // the items may be added later
  m_shown.jump(m_index);
  invalidate();
}


void Choice::choose(int value)
{
  if (value == m_index || value < 0 || value >= count())
    return;
  setIndex(value);
  if (m_source)
    m_source->set(value);
  if (auto f = m_onChange)
    f(value);
}


Area Choice::itemArea(float position) const
{
  float w = (float) m_area.w / maxOf(count(), 1);
  int   x = (int) lroundf(position * w);
  return Area(x, 0, (int) lroundf((position + 1) * w) - x, m_area.h);
}


int Choice::itemAt(int x) const
{
  return minOf(maxOf(x * count() / maxOf(m_area.w, 1), 0), count() - 1);
}


void Choice::pressed(int x, int)
{
  m_down   = itemAt(x);
  m_inside = true;
  invalidate();
}


void Choice::moved(int x, int y)
{
  bool inside = rectDistance(x, y) < dp(16) && itemAt(x) == m_down;
  if (inside != m_inside) {
    m_inside = inside;
    invalidate();
  }
}


void Choice::released(int, int)
{
  int item = m_inside ? m_down : -1;
  canceled();
  choose(item);
}


void Choice::canceled()
{
  m_down   = -1;
  m_inside = false;
  invalidate();
}


bool Choice::animate(float seconds)
{
  m_shown.target = m_index;
  invalidate();
  return m_shown.step(seconds, .005f, 24, .9f);
}


bool Choice::keyPressed(Key key)
{
  int value = key == Key::Left ? m_index - 1 : key == Key::Right ? m_index + 1 : -1;
  if (value < 0 || value >= count())
    return false;
  choose(value);
  return true;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Segmented


Segmented::Segmented(std::initializer_list<char const *> items)
{
  for (auto i : items)
    addItem(i);
}


Size Segmented::measure(int)
{
  auto const & f = app().font(TextStyle::Strong);
  int w = 0;
  for (auto const & i : m_items)
    w = maxOf(w, f.textWidth(i.text.c_str()) + (i.icon != Icon::None ? dp(i.text.empty() ? 22 : 28) : 0));
  return Size { (w + dp(20)) * count(), dp(38) };
}


int Segmented::focusRadius() const
{
  return dp(app().theme().radius * .75f);
}


void Segmented::draw(Painter & painter)
{
  auto & a  = app();
  bool on   = active();
  int  gap  = dp(3), rad = focusRadius();
  auto const & f = a.font(TextStyle::Strong);
  painter.fillRound(Area(0, 0, m_area.w, m_area.h), rad, a.color(Role::Raised));
  if (m_index >= 0 && m_index < count())
    painter.fillRound(itemArea(m_shown.value).inset(gap), maxOf(rad - gap, 0), a.color(on ? Role::Accent : Role::Dim));
  for (int i = 0; i < count(); ++i) {
    auto const & item = m_items[i];
    Area r     = itemArea(i);
    bool taken = fabsf(m_shown.value - i) < .5f;
    auto color = taken ? (on ? a.color(Role::OnAccent) : a.color(Role::Card)) : a.color(on ? Role::Text : Role::Dim);
    if (i == m_down && m_inside && !taken)
      painter.frameRound(r.inset(gap), maxOf(rad - gap, 0), maxOf(dp(1.6f), 1), a.color(Role::Accent));
    int iw = item.icon != Icon::None ? dp(22) : 0, space = iw && !item.text.empty() ? dp(6) : 0;
    int tw = minOf(f.textWidth(item.text.c_str()), r.w - iw - space - 2 * gap);
    int x  = r.x + (r.w - iw - space - tw) / 2;
    if (iw)
      painter.icon(x, (r.h - iw) / 2, item.icon, iw, color);
    if (tw > 0)
      painter.textIn(Area(x + iw + space, 0, tw, r.h), item.text.c_str(), f, color);
  }
}


} } // end of namespaces
