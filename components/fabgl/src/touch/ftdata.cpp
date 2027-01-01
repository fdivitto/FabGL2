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
#include <algorithm>

#include "ftapp.h"
#include "ftdata.h"
#include "ftgauges.h"


#pragma GCC optimize ("O2")


namespace fabgl {
namespace touch {


static inline int minOf(int a, int b)              { return a < b ? a : b; }
static inline int maxOf(int a, int b)              { return a > b ? a : b; }
static inline int limit(int v, int lo, int hi)     { return v > hi ? maxOf(hi, lo) : v < lo ? lo : v; }



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ListView


static constexpr float HOT_DELAY = .07f;       // s: the light doesn't appear when the finger only moves the list
static constexpr float HOT_TIME  = .15f;


void ListView::setRows(int count, std::function<void(int, ListRow &)> fill)
{
  m_fill = std::move(fill);
  setCount(count);
}


void ListView::setCount(int count)
{
  m_count     = count;
  m_current   = limit(m_current, 0, count - 1);
  m_pressed   = m_hot = m_moved = m_held = -1;
  m_swiping   = m_leaving = false;
  if (m_selection >= count)
    m_selection = -1;
  requestLayout();
  refresh();
}


void ListView::refresh()
{
  for (auto & s : m_slots)
    s.index = -1;
  invalidate();
}


void ListView::refresh(int index)
{
  if (!m_slots.empty() && index >= 0 && m_slots[index % m_slots.size()].index == index)
    m_slots[index % m_slots.size()].index = -1;
  invalidate(rowArea(index));
}


void ListView::onDrawRow(std::function<void(int, Painter &, Area const &)> callback)
{
  m_onDrawRow = std::move(callback);
  invalidate();
}


void ListView::onHold(std::function<void(int)> callback)
{
  m_onHold = std::move(callback);
  onLongPress([this] {
    if (m_held >= 0 && m_onHold) {
      auto f = m_onHold;
      f(m_held);
    }
  });
}


void ListView::onSwipeRow(Icon icon, Role color, std::function<void(int)> callback)
{
  m_swipeIcon  = icon;
  m_swipeColor = color;
  m_onSwipe    = std::move(callback);
}


void ListView::setSelection(int index)
{
  if (index != m_selection) {
    if (m_selection >= 0)
      invalidate(rowArea(m_selection));
    m_selection = index;
    if (index >= 0) {
      m_current = index;
      invalidate(rowArea(index));
    }
  }
}


void ListView::showRow(int index, bool animated)
{
  int y = index * rowHeight();
  if (y < position())
    scrollTo(y, animated);
  else if (y + rowHeight() > position() + viewHeight())
    scrollTo(y + rowHeight() - viewHeight(), animated);
  // the height of the list or of its content isn't known yet
  m_rowToShow = app().m_layout ? index : -1;
}


Size ListView::measure(int width)
{
  return Size { width, minOf(m_visibleRows, maxOf(m_count, 1)) * rowHeight() };
}


void ListView::layout()
{
  size_t slots = m_area.h / maxOf(rowHeight(), 1) + 3;
  if (slots != m_slots.size()) {
    m_slots.resize(slots);
    for (auto & s : m_slots)
      s.index = -1;
  }
  Scroll::layout();
  if (m_rowToShow >= 0)
    showRow(m_rowToShow, false);
}


int ListView::rowAt(int y) const
{
  int p = y + position();
  int i = p < 0 ? -1 : p / maxOf(rowHeight(), 1);
  return i < m_count ? i : -1;
}


ListRow const & ListView::row(int index)
{
  auto & s = m_slots[index % m_slots.size()];
  if (s.index != index) {
    s.index = index;
    // the texts keep their memory
    auto & r = s.row;
    r.text.clear();
    r.detail.clear();
    r.value.clear();
    r.icon    = r.end = Icon::None;
    r.color   = Role::Accent;
    r.checked = r.header = false;
    if (m_fill)
      m_fill(index, r);
  }
  return s.row;
}


void ListView::drawRow(Painter & painter, Area const & area, int index)
{
  auto & a = app();
  auto const & r = row(index);
  bool const on = active();
  int const  margin = dp(12);
  int  left = area.x + margin, right = area.right() - margin;

  if (r.header) {
    auto const & f = a.font(TextStyle::Strong);
    painter.textIn(Area(left, area.bottom() - f.lineHeight - dp(4), right - left, f.lineHeight), r.text.c_str(), f, a.color(Role::Accent));
    return;
  }
  bool const chosen = index == m_selection;
  if (index == m_hot || chosen || (a.focus() == this && index == m_current))
    painter.fill(area, a.color(Role::Raised));

  if (r.icon != Icon::None) {
    int size = dp(22);
    painter.icon(left, area.y + (area.h - size) / 2, r.icon, size, a.color(on ? r.color : Role::Dim));
    left += size + margin;
  }
  // line between two rows: below the texts
  if (index + 1 < m_count)
    painter.fill(Area(left, area.bottom() - 1, area.right() - left, 1), a.color(Role::Raised));
  auto end = r.checked ? Icon::Check : r.end;
  if (end != Icon::None) {
    int size = dp(18);
    right -= size;
    painter.icon(right, area.y + (area.h - size) / 2, end, size, a.color(r.checked ? Role::Accent : Role::Dim));
    right -= dp(6);
  }
  auto const & body = a.font(chosen ? TextStyle::Strong : TextStyle::Body), & small = a.font(TextStyle::Small);
  if (!r.value.empty()) {
    int w = minOf(body.textWidth(r.value.c_str()), (right - left) / 2);
    painter.textIn(Area(right - w, area.y, w, area.h), r.value.c_str(), body, a.color(Role::Dim), Align::Right);
    right -= w + dp(8);
  }
  auto color = a.color(!on ? Role::Dim : chosen ? Role::Accent : Role::Text);
  if (r.detail.empty())
    painter.textIn(Area(left, area.y, right - left, area.h), r.text.c_str(), body, color);
  else {
    int y = area.y + (area.h - body.lineHeight - small.lineHeight) / 2;
    painter.textIn(Area(left, y, right - left, body.lineHeight), r.text.c_str(), body, color);
    painter.textIn(Area(left, y + body.lineHeight, right - left, small.lineHeight), r.detail.c_str(), small, a.color(Role::Dim));
  }
}


void ListView::draw(Painter & painter)
{
  auto & a = app();
  painter.fill(Area(0, 0, m_area.w, m_area.h), a.color(m_back));
  if (m_slots.empty() || rowHeight() <= 0)
    return;
  int first = maxOf(position(), 0) / rowHeight(), last = minOf((position() + m_area.h - 1) / rowHeight(), m_count - 1);
  for (int i = first; i <= last; ++i) {
    auto r = rowArea(i);
    if (!painter.visible(r))
      continue;
    auto state = painter.state();
    painter.clip(r);
    int dx = i == m_moved ? (int) m_offset.value : 0;
    if (dx < 0) {
      // the action appears behind the row
      int size = dp(22);
      painter.fill(Area(r.right() + dx, r.y, -dx, r.h), a.color(m_swipeColor));
      painter.clip(Area(r.right() + dx, r.y, -dx, r.h));
      painter.icon(r.right() - size - dp(18), r.y + (r.h - size) / 2, m_swipeIcon, size, App::textOn(a.color(m_swipeColor)));
      painter.setState(state);
      painter.clip(Area(r.x, r.y, r.w + dx, r.h));
    }
    auto shifted = r.moved(dx, 0);
    if (m_onDrawRow)
      m_onDrawRow(i, painter, shifted);
    else
      drawRow(painter, shifted, i);
    painter.setState(state);
  }
}


void ListView::drawOver(Painter & painter)
{
  Scroll::drawOver(painter);
  if (!m_fast || !m_count)
    return;
  // where the list is: text at the left of the scroll bar
  auto & a = app();
  auto t   = thumb();
  int  row = limit((position() + viewHeight() / 2) / rowHeight(), 0, m_count - 1);
  std::string text;
  if (m_index)
    text = m_index(row);
  else {
    auto const & full = this->row(row).text;
    size_t n = full.empty() ? 0 : 1;
    while (n && n < full.size() && (full[n] & 0xc0) == 0x80)
      ++n;
    text = full.substr(0, n);
  }
  auto const & f = a.font(TextStyle::Title);
  int h = dp(40), w = maxOf(f.textWidth(text.c_str()) + dp(20), h);
  Area r(t.x - dp(12) - w, limit(t.y + t.h / 2 - h / 2, 0, viewHeight() - h), w, h);
  painter.fillRound(r, h / 2, a.color(Role::Accent));
  painter.textIn(r, text.c_str(), f, a.color(Role::OnAccent), Align::Center);
  painter.fillRound(t, dp(2), a.color(Role::Accent));
}


void ListView::fastTo(int y)
{
  auto t = thumb();
  int range = maxOf(viewHeight() - t.h, 1);
  scrollTo((int) ((int64_t) limit(y - t.h / 2, 0, range) * maxPosition() / range), false);
}


void ListView::pressed(int x, int y)
{
  m_pressed = m_held = -1;
  if (x >= m_area.w - dp(26) && maxPosition() > 4 * viewHeight()) {
    m_fast = true;
    invalidate();
    fastTo(y);
    return;
  }
  int i = rowAt(y);
  if (i < 0 || m_leaving || (!m_onDrawRow && row(i).header))
    return;
  m_pressed = m_held = i;
  m_startX  = x;
  m_time    = 0;
  startAnimation();
}


void ListView::moved(int x, int y)
{
  if (m_fast) {
    fastTo(y);
    return;
  }
  if (m_pressed < 0 || !m_onSwipe)
    return;
  int dx = x - m_startX;
  if (!m_swiping && abs(dx) > dp(8)) {
    m_swiping = true;
    m_startX  = x;
    dx        = 0;
    if (m_moved >= 0 && m_moved != m_pressed)
      invalidate(rowArea(m_moved));
    m_moved = m_pressed;
    if (m_hot >= 0) {
      invalidate(rowArea(m_hot));
      m_hot = -1;
    }
  }
  if (m_swiping) {
    m_offset.jump(minOf(dx, 0));
    invalidate(rowArea(m_moved));
  }
}


void ListView::choose(int index)
{
  m_current = index;
  if (m_selectable)
    setSelection(index);
  if (auto f = m_onSelect)
    f(index);
}


void ListView::released(int, int)
{
  if (m_fast) {
    canceled();
    return;
  }
  int i = m_pressed;
  m_pressed = -1;
  if (m_swiping) {
    m_swiping = false;
    m_leaving = -m_offset.value > maxOf(m_area.w / 3, dp(80));
    m_offset.target = m_leaving ? -m_area.w : 0;
    startAnimation();
    return;
  }
  if (i < 0)
    return;
  // a quick touch: the light is seen anyway
  if (m_hot != i) {
    if (m_hot >= 0)
      invalidate(rowArea(m_hot));
    m_hot = i;
    invalidate(rowArea(i));
  }
  m_time = 0;
  startAnimation();
  choose(i);
}


void ListView::canceled()
{
  if (m_fast) {
    m_fast = false;
    invalidate();
  }
  m_pressed = -1;
  if (m_hot >= 0)
    invalidate(rowArea(m_hot));
  m_hot = -1;
  if (m_swiping) {
    m_swiping       = false;
    m_offset.target = 0;
    startAnimation();
  }
}


bool ListView::animate(float seconds)
{
  bool moving = Scroll::animate(seconds);
  m_time += seconds;
  if (m_pressed >= 0) {
    if (m_hot != m_pressed && m_time >= HOT_DELAY && !m_swiping) {
      m_hot = m_pressed;
      invalidate(rowArea(m_hot));
    }
    moving |= m_hot != m_pressed && !m_swiping;
  } else if (m_hot >= 0) {
    if (m_time >= HOT_TIME) {
      invalidate(rowArea(m_hot));
      m_hot = -1;
    } else
      moving = true;
  }
  if (m_moved >= 0 && !m_swiping) {
    int  i = m_moved;
    bool going = app().isVGA() ? false : m_offset.step(seconds, 1, 24, 1);
    invalidate(rowArea(i));
    if (going)
      moving = true;
    else {
      m_offset.jump(0);
      m_moved = -1;
      if (m_leaving) {
        m_leaving = false;
        if (auto f = m_onSwipe)
          f(i);
      }
    }
  }
  return moving;
}


bool ListView::keyPressed(Key key)
{
  if (!m_count)
    return false;
  if (key == Key::Enter) {
    if (!row(m_current).header)
      choose(m_current);
    return true;
  }
  if (key != Key::Up && key != Key::Down)
    return false;
  // over the titles of the groups
  int i = m_current, step = key == Key::Up ? -1 : 1;
  do
    i += step;
  while (i >= 0 && i < m_count && !m_onDrawRow && !m_slots.empty() && row(i).header);
  if (i < 0 || i >= m_count)
    return false;
  invalidate(rowArea(m_current));
  m_current = i;
  invalidate(rowArea(i));
  showRow(i);
  return true;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Chart


void ChartSeries::push(float value)
{
  int capacity = m_chart.m_points;
  m_old.clear();
  if (capacity && (int) m_values.size() >= capacity) {
    m_values[m_first] = value;
    m_first = (m_first + 1) % m_values.size();
  } else {
    if (m_first) {
      std::rotate(m_values.begin(), m_values.begin() + m_first, m_values.end());
      m_first = 0;
    }
    m_values.push_back(value);
  }
  m_chart.update(false);
}


void ChartSeries::set(std::vector<float> values)
{
  int capacity = m_chart.m_points;
  if (capacity && (int) values.size() > capacity)
    values.erase(values.begin(), values.end() - capacity);
  // from what is on the screen now
  std::vector<float> now;
  for (int i = 0; i < count(); ++i)
    now.push_back(m_chart.value(*this, i));
  m_old    = std::move(now);
  m_values = std::move(values);
  m_first  = 0;
  m_old.resize(m_values.size(), m_chart.m_low > 0 ? m_chart.m_low : m_chart.m_high < 0 ? m_chart.m_high : 0);
  m_chart.m_change = m_chart.isVisibleNow() ? 0 : 1;
  m_chart.startAnimation();
  m_chart.update(false);
}


Chart::~Chart()
{
  for (auto s : m_series)
    delete s;
}


ChartSeries & Chart::addSeries(char const * name, Role color, ChartStyle style)
{
  m_series.push_back(new ChartSeries(*this, name, color, style));
  update(true);
  return *m_series.back();
}


void Chart::setRange(float min, float max)
{
  m_fixed = max > min;
  m_min   = min;
  m_max   = max;
  update(true);
}


void Chart::setLabels(std::vector<std::string> labels)
{
  m_labels = std::move(labels);
  update(true);
}


// 1, 2 or 5 multiplied by a power of 10
static float niceStep(float v)
{
  float p = powf(10, floorf(log10f(v)));
  float m = v / p;
  return (m <= 1.001f ? 1 : m <= 2.001f ? 2 : m <= 5.001f ? 5 : 10) * p;
}


bool Chart::isVisibleNow() const
{
  return !app().isVGA() && shown() && m_area.h > 0;
}


int Chart::columns() const
{
  if (m_points)
    return m_points;
  int n = 1;
  for (auto s : m_series)
    n = maxOf(n, s->count());
  return n;
}


std::string Chart::format(float value) const
{
  char text[32];
  snprintf(text, sizeof(text), m_format.c_str(), fabsf(value) < m_step * 1e-3f ? 0.0 : (double) value);
  return text;
}


void Chart::update(bool all)
{
  auto & a = app();
  if (!a.output())
    return;
  float low = m_min, high = m_max;
  if (!m_fixed) {
    bool any = false;
    low = high = 0;
    for (auto s : m_series)
      for (int i = 0; i < s->count(); ++i) {
        float v = s->at(i);
        if (!isfinite(v))
          continue;
        low  = any ? fminf(low, v)  : v;
        high = any ? fmaxf(high, v) : v;
        any  = true;
      }
    for (auto s : m_series)
      if (s->m_style == ChartStyle::Bars) {
        low  = fminf(low, 0);
        high = fmaxf(high, 0);
      }
    if (high - low < 1e-6f * fmaxf(fabsf(high), 1)) {
      high += 1;
      low  -= low != 0;
    }
  }
  auto const & small = a.font(TextStyle::Small);
  bool legend = false;
  for (auto s : m_series)
    legend |= !s->m_name.empty();
  int top    = legend ? small.lineHeight + dp(4) : dp(4);
  int bottom = m_labels.empty() ? (m_axes ? small.lineHeight / 2 : dp(2)) : small.lineHeight + dp(4);
  if (!legend && m_axes)
    top = small.lineHeight / 2;
  int height = maxOf(m_area.h - top - bottom, 1);
  float step = niceStep((high - low) / limit(height / dp(30), 2, 6));
  if (!m_fixed) {
    low  = floorf(low / step + 1e-3f) * step;
    high = ceilf(high / step - 1e-3f) * step;
  }
  all |= low != m_low || high != m_high || step != m_step;
  m_low  = low;
  m_high = high;
  m_step = step;
  int left = dp(2);
  if (m_axes) {
    left = 0;
    for (float v = ceilf(low / step - 1e-3f) * step; v <= high + step * .01f; v += step)
      left = maxOf(left, small.textWidth(format(v).c_str()));
    left += dp(6);
  }
  Area plot(left, top, maxOf(m_area.w - left - dp(4), 1), height);
  all |= !(plot == m_plot);
  m_plot = plot;
  if (all || m_touched >= 0)
    invalidate();
  else
    invalidate(m_plot.inset(-dp(4)));
}


// with a fixed number of points the last value is at the right
int Chart::column(ChartSeries const & s, int index) const
{
  return m_points ? m_points - s.count() + index : index;
}


float Chart::columnX(int column) const
{
  int n = columns();
  for (auto s : m_series)
    if (s->m_style == ChartStyle::Bars)
      return m_plot.x + (column + .5f) * m_plot.w / n;
  return m_plot.x + (n > 1 ? (float) column * (m_plot.w - 1) / (n - 1) : m_plot.w * .5f);
}


float Chart::value(ChartSeries const & s, int index) const
{
  float v = s.at(index);
  if (m_change < 1 && index < (int) s.m_old.size()) {
    float k = 1 - (1 - m_change) * (1 - m_change) * (1 - m_change);
    v = s.m_old[index] + (v - s.m_old[index]) * k;
  }
  return v;
}


float Chart::valueY(float value) const
{
  float k = (value - m_low) / (m_high - m_low);
  k = k < 0 ? 0 : k > 1 ? 1 : k;
  return m_plot.bottom() - 1 - k * (m_plot.h - 1);
}


void Chart::drawArea(Painter & painter, ChartSeries const & s)
{
  auto & a = app();
  auto color = a.color(s.m_color), back = a.color(m_back);
  // on a VGA a mixed color would be made of dots
  auto paint = a.isVGA() ? Paint(a.color(Role::Raised)) : Paint::vertically(mix(back, color, 15), mix(back, color, 2), m_plot.y, m_plot.bottom());
  int n = s.count();
  if (n < 2)
    return;
  // the columns that fill the strip are drawn together: only the ones that the line crosses are drawn one by one
  auto const strip = painter.clipArea();
  int const bottom = minOf(m_plot.bottom(), strip.bottom());
  int i = 0, full = -1;
  float x1 = columnX(column(s, 0)), x2 = columnX(column(s, 1)), v1 = valueY(value(s, 0)), v2 = valueY(value(s, 1));
  float slope = (v2 - v1) / fmaxf(x2 - x1, 1e-3f);
  int const end = minOf((int) columnX(column(s, n - 1)) + 1, strip.right());
  for (int x = maxOf((int) ceilf(x1), strip.x); x < end; ++x) {
    bool next = false;
    while (x > x2 && i + 2 < n) {
      ++i;
      x1   = x2;
      v1   = v2;
      x2   = columnX(column(s, i + 1));
      v2   = valueY(value(s, i + 1));
      next = true;
    }
    if (next)
      slope = (v2 - v1) / fmaxf(x2 - x1, 1e-3f);
    int y = (int) (v1 + slope * (x - x1) + .5f);
    if (y <= strip.y) {
      if (full < 0)
        full = x;
      continue;
    }
    if (full >= 0)
      painter.fill(Area(full, strip.y, x - full, bottom - strip.y), paint);
    full = -1;
    if (y < bottom)
      painter.fill(Area(x, y, 1, bottom - y), paint);
  }
  if (full >= 0 && end > full)
    painter.fill(Area(full, strip.y, end - full, bottom - strip.y), paint);
}


void Chart::drawLine(Painter & painter, ChartSeries const & s)
{
  auto color = app().color(s.m_color);
  float const width = app().dp(2);
  int n = s.count();
  if (n == 1) {
    painter.circle(columnX(column(s, 0)), valueY(value(s, 0)), width, color);
    return;
  }
  if (n > m_plot.w * 2) {
    // more values than pixels: from the smallest to the largest of each column
    int i = 0;
    for (int x = m_plot.x; x < m_plot.right() && i < n; ++x) {
      float top = 1e9f, bottom = -1e9f;
      for (int k = i; k < n && (k == i || columnX(column(s, k)) < x + 1); i = k++) {
        float y = valueY(value(s, k));
        top     = fminf(top, y);
        bottom  = fmaxf(bottom, y);
      }
      if (columnX(column(s, i)) >= x - 1)
        painter.fill(Area(x, (int) top, 1, (int) bottom - (int) top + 2), color);
    }
    return;
  }
  float x1 = columnX(column(s, 0)), y1 = valueY(value(s, 0));
  int const margin = (int) width + 1;
  for (int i = 1; i < n; ++i) {
    float x2 = columnX(column(s, i)), y2 = valueY(value(s, i));
    int   top = (int) fminf(y1, y2) - margin;
    if (painter.visible(Area((int) x1 - margin, top, (int) (x2 - x1) + 2 * margin + 1, (int) fmaxf(y1, y2) - top + margin + 1)))
      painter.line(x1, y1, x2, y2, width, color);
    x1 = x2;
    y1 = y2;
  }
}


void Chart::drawBars(Painter & painter, ChartSeries const & s, int index, int count)
{
  auto & a = app();
  auto color = a.color(s.m_color), light = mix(color, a.color(Role::Text), a.isVGA() ? 0 : 8);
  float slot = (float) m_plot.w / columns(), gap = slot > dp(6) ? slot * .22f : slot > 2 ? 1 : 0;
  float width = (slot - gap) / count;
  float zero = valueY(0);
  for (int i = 0; i < s.count(); ++i) {
    int   c = column(s, i);
    float x = m_plot.x + c * slot + gap / 2 + index * width, y = valueY(value(s, i));
    int   x1 = (int) (x + .5f), x2 = maxOf((int) (x + width + .5f) - (count > 1 && width > 4), x1 + 1);
    int   y1 = (int) fminf(y, zero), y2 = (int) (fmaxf(y, zero) + .5f);
    Area  r(x1, y1, x2 - x1, maxOf(y2 - y1, 1));
    if (!painter.visible(r))
      continue;
    auto paint = c == m_touched ? light : color;
    int radius = minOf(minOf(r.w / 2, dp(4)), r.h / 2);
    if (radius > 1) {
      // round only at the end of the value
      painter.fillRound(r, radius, paint);
      painter.fill(y <= zero ? Area(r.x, r.bottom() - radius, r.w, radius) : Area(r.x, r.y, r.w, radius), paint);
    } else
      painter.fill(r, paint);
  }
}


void Chart::draw(Painter & painter)
{
  auto & a = app();
  auto const & small = a.font(TextStyle::Small);
  auto dim = a.color(Role::Dim), line = a.color(Role::Raised);

  if (m_axes)
    for (float v = ceilf(m_low / m_step - 1e-3f) * m_step; v <= m_high + m_step * .01f; v += m_step) {
      int y = (int) (valueY(v) + .5f);
      painter.fill(Area(m_plot.x, y, m_plot.w, 1), line);
      painter.textIn(Area(0, y - small.lineHeight / 2, m_plot.x - dp(6), small.lineHeight), format(v).c_str(), small, dim, Align::Right);
    }

  // names, and the values under the finger
  int x = m_plot.x;
  for (auto s : m_series) {
    auto text = s->m_name;
    if (m_touched >= 0) {
      int i = m_touched - column(*s, 0);
      if (i >= 0 && i < s->count())
        text += (text.empty() ? "" : " ") + format(s->at(i));
    }
    if (s->m_name.empty())
      continue;
    painter.fillRound(Area(x, small.lineHeight / 2 - dp(4), dp(8), dp(8)), dp(3), a.color(s->m_color));
    x += dp(12);
    painter.textIn(Area(x, 0, m_area.w - x, small.lineHeight), text.c_str(), small, a.color(m_touched >= 0 ? Role::Text : Role::Dim));
    x += small.textWidth(text.c_str()) + dp(14);
  }

  if (!m_labels.empty()) {
    int widest = 1;
    for (auto const & l : m_labels)
      widest = maxOf(widest, small.textWidth(l.c_str()) + dp(6));
    int   n    = columns();
    float slot = (float) m_plot.w / n;
    int   every = maxOf((int) ceilf(widest / slot), 1);
    for (int i = 0; i < (int) m_labels.size() && i < n; i += every) {
      int w  = small.textWidth(m_labels[i].c_str());
      int lx = limit((int) columnX(i) - w / 2, 0, m_area.w - w);
      painter.text(lx, m_area.h - small.lineHeight, m_labels[i].c_str(), small, i == m_touched ? a.color(Role::Text) : dim);
    }
  }

  if (!painter.visible(m_plot.inset(-dp(4))))
    return;
  if (m_touched >= 0)
    painter.fill(Area((int) columnX(m_touched), m_plot.y, maxOf(dp(1), 1), m_plot.h), dim);
  int bars = 0, index = 0;
  for (auto s : m_series)
    bars += s->m_style == ChartStyle::Bars;
  for (auto s : m_series) {
    if (!s->count())
      continue;
    if (s->m_style == ChartStyle::Bars) {
      drawBars(painter, *s, index++, bars);
      continue;
    }
    if (s->m_style == ChartStyle::Area)
      drawArea(painter, *s);
    drawLine(painter, *s);
  }
  for (auto s : m_series) {
    int i = m_touched - column(*s, 0);
    if (m_touched >= 0 && s->m_style != ChartStyle::Bars && i >= 0 && i < s->count()) {
      float cx = columnX(m_touched), cy = valueY(s->at(i));
      painter.circle(cx, cy, dp(5), a.color(m_back));
      painter.circle(cx, cy, dp(3.5f), a.color(s->m_color));
    }
  }
}


void Chart::pressed(int x, int)
{
  int n = columns(), best = 0;
  for (int i = 1; i < n; ++i)
    if (fabsf(columnX(i) - x) < fabsf(columnX(best) - x))
      best = i;
  if (best != m_touched) {
    m_touched = best;
    invalidate();
  }
}


void Chart::canceled()
{
  if (m_touched >= 0) {
    m_touched = -1;
    invalidate();
  }
}


bool Chart::animate(float seconds)
{
  if (m_change >= 1)
    return false;
  m_change = fminf(m_change + seconds * 3, 1);
  invalidate(m_plot.inset(-dp(4)));
  return m_change < 1;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Calendar


static char const * const DAYS[] = { "Mo", "Tu", "We", "Th", "Fr", "Sa", "Su" };

char const * const * Calendar::s_days = DAYS;


int Date::weekday() const
{
  static uint8_t const SHIFT[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
  int y = year - (month < 3);
  return (y + y / 4 - y / 100 + y / 400 + SHIFT[month - 1] + day + 6) % 7;
}


Date Date::plus(int days) const
{
  int y = year, m = month, d = day + days;
  while (d < 1) {
    if (--m < 1) {
      m = 12;
      --y;
    }
    d += DatePicker::daysOf(y, m);
  }
  while (d > DatePicker::daysOf(y, m)) {
    d -= DatePicker::daysOf(y, m);
    if (++m > 12) {
      m = 1;
      ++y;
    }
  }
  return Date { (int16_t) y, (uint8_t) m, (uint8_t) d };
}


Calendar::Calendar(Date const & date)
  : m_date(date), m_end(date), m_cursor(date), m_year(date.year), m_month(date.month)
{
}


void Calendar::setDate(Date const & value)
{
  if (value == m_date && value == m_end)
    return;
  m_date = m_end = m_cursor = value;
  m_choosingEnd  = false;
  m_year   = value.year;
  m_month  = value.month;
  m_months = false;
  invalidate();
}


void Calendar::setPeriod(Date const & first, Date const & last)
{
  setDate(first);
  m_end = last < first ? first : last;
  invalidate();
}


void Calendar::showMonth(int year, int month)
{
  m_year   = year;
  m_month  = month;
  m_months = false;
  invalidate();
}


void Calendar::bind(Value<Date> & value)
{
  m_source = &value;
  value.listen(this, [this, &value] { setDate(value); });
  setDate(value);
}


Size Calendar::measure(int width)
{
  (void) width;
  return Size { 7 * dp(38), headerHeight() + namesHeight() + 6 * dp(28) };
}


Area Calendar::partArea(int part) const
{
  int const h = headerHeight();
  switch (part) {
    case Previous: return Area(0, 0, h, h);
    case Next:     return Area(m_area.w - h, 0, h, h);
    case Title:    return Area(h, 0, m_area.w - 2 * h, h);
    case Nothing:  return Area();
  }
  int columns = m_months ? 3 : 7, rows = m_months ? 4 : 6, top = h + (m_months ? 0 : namesHeight());
  int c = part % columns, r = part / columns, height = m_area.h - top;
  int x1 = c * m_area.w / columns, x2 = (c + 1) * m_area.w / columns, y1 = r * height / rows, y2 = (r + 1) * height / rows;
  return Area(x1, top + y1, x2 - x1, y2 - y1);
}


int Calendar::partAt(int x, int y) const
{
  for (int p : { Previous, Next, Title })
    if (partArea(p).contains(x, y))
      return p;
  for (int i = 0, n = m_months ? 12 : 42; i < n; ++i)
    if (partArea(i).contains(x, y))
      return i;
  return Nothing;
}


Date Calendar::cellDate(int cell) const
{
  Date first { m_year, m_month, 1 };
  return first.plus(cell - (first.weekday() - m_firstWeekday + 7) % 7);
}


void Calendar::drawDay(Painter & painter, int cell)
{
  auto r = partArea(cell);
  if (!painter.visible(r))
    return;
  auto & a = app();
  auto d = cellDate(cell);
  bool const other = d.month != m_month, on = active() && allowed(d);
  bool const first = d == m_date, last = m_periods ? d == m_end : first;
  int  size = minOf(r.h - dp(2), r.w);
  Area c(r.x + (r.w - size) / 2, r.y + (r.h - size) / 2, size, size);
  auto color = a.color(!on || other ? Role::Dim : Role::Text);

  // a period: a band from the first day to the last one
  if (m_periods && m_date < m_end && !(d < m_date) && !(m_end < d)) {
    int x1 = first ? c.x + size / 2 : r.x, x2 = last ? c.x + size / 2 : r.right();
    painter.fill(Area(x1, c.y, x2 - x1, size), a.color(Role::Raised));
  }
  if (first || last) {
    painter.fillRound(c, size / 2, a.color(Role::Accent));
    color = a.color(Role::OnAccent);
  } else if (cell == m_part)
    painter.fillRound(c, size / 2, a.color(Role::Raised));
  if (m_hasToday && d == m_today && !first && !last)
    painter.frameRound(c, size / 2, maxOf(dp(1.5f), 1), a.color(Role::Accent));
  if (a.focus() == this && d == m_cursor)
    painter.frameRound(c, size / 2, maxOf(dp(2), 1), a.color(Role::Text));
  char text[4];
  snprintf(text, sizeof(text), "%d", d.day);
  // in the smaller font, a mark below leaves the number readable
  painter.textIn(c, text, a.font(first || last ? TextStyle::Strong : TextStyle::Body), color, Align::Center);
  auto mark = m_marks && on ? m_marks(d) : Role::Count;
  if (mark != Role::Count)
    painter.circle(c.x + size * .5f, c.bottom() - dp(3.5f), dp(2), first || last ? color : a.color(mark));
}


void Calendar::draw(Painter & painter)
{
  auto & a = app();
  auto const & strong = a.font(TextStyle::Strong);
  int const size = dp(20);
  for (int p : { Previous, Next }) {
    auto r = partArea(p);
    if (m_part == p)
      painter.fillRound(r.inset(dp(2)), minOf(dp(a.theme().radius), r.h / 2 - dp(2)), a.color(Role::Raised));
    painter.icon(r.x + (r.w - size) / 2, r.y + (r.h - size) / 2, p == Previous ? Icon::Back : Icon::Forward, size, a.color(Role::Accent));
  }
  auto names = DatePicker::monthNames();
  auto title = (m_months ? std::string() : std::string(names[m_month - 1]) + " ") + std::to_string(m_year);
  painter.textIn(partArea(Title), title.c_str(), strong, a.color(m_part == Title ? Role::Accent : Role::Text), Align::Center);

  if (m_months) {
    for (int i = 0; i < 12; ++i) {
      auto r = partArea(i).inset(dp(3));
      bool current = m_year == m_date.year && i + 1 == m_date.month;
      int  radius  = minOf(dp(a.theme().radius), r.h / 2);
      if (current || i == m_part)
        painter.fillRound(r, radius, a.color(current ? Role::Accent : Role::Raised));
      painter.textIn(r, names[i], current ? strong : a.font(TextStyle::Body), a.color(current ? Role::OnAccent : Role::Text), Align::Center);
    }
    return;
  }
  for (int i = 0; i < 7; ++i) {
    int x1 = i * m_area.w / 7, x2 = (i + 1) * m_area.w / 7;
    painter.textIn(Area(x1, headerHeight(), x2 - x1, namesHeight()), s_days[(i + m_firstWeekday) % 7], a.font(TextStyle::Small), a.color(Role::Dim), Align::Center);
  }
  for (int i = 0; i < 42; ++i)
    drawDay(painter, i);
}


void Calendar::move(int months)
{
  int m = m_year * 12 + m_month - 1 + (m_months ? months * 12 : months);
  m = limit(m, m_first.year * 12 + m_first.month - 1, m_last.year * 12 + m_last.month - 1);
  m_year  = m / 12;
  m_month = m % 12 + 1;
  invalidate();
}


void Calendar::choose(Date const & d)
{
  if (!allowed(d))
    return;
  if (m_periods && m_choosingEnd && !(d < m_date)) {
    m_end         = d;
    m_choosingEnd = false;
  } else {
    m_date = m_end = d;
    m_choosingEnd  = m_periods;
  }
  m_cursor = d;
  m_year   = d.year;
  m_month  = d.month;
  invalidate();
  if (m_source) {
    auto end = m_end;
    bool choosing = m_choosingEnd;
    m_source->set(m_date);
    m_end         = end;
    m_choosingEnd = choosing;
  }
  if (auto f = m_onSelect)
    f(d);
}


void Calendar::pressed(int x, int y)
{
  m_part   = partAt(x, y);
  m_startX = x;
  invalidate(partArea(m_part));
}


void Calendar::moved(int x, int)
{
  if (m_part != Nothing && abs(x - m_startX) > dp(10)) {
    invalidate(partArea(m_part));
    m_part = Nothing;
  }
}


void Calendar::released(int x, int)
{
  int part = m_part;
  canceled();
  if (part == Nothing) {
    if (abs(x - m_startX) > dp(36))
      move(x < m_startX ? 1 : -1);
  } else if (part == Previous || part == Next)
    move(part == Next ? 1 : -1);
  else if (part == Title) {
    m_months = !m_months;
    invalidate();
  } else if (m_months)
    showMonth(m_year, part + 1);
  else
    choose(cellDate(part));
}


void Calendar::canceled()
{
  if (m_part != Nothing) {
    invalidate(partArea(m_part));
    m_part = Nothing;
  }
}


bool Calendar::keyPressed(Key key)
{
  int days = 0;
  switch (key) {
    case Key::Left:  days = -1; break;
    case Key::Right: days = 1;  break;
    case Key::Up:    days = -7; break;
    case Key::Down:  days = 7;  break;
    case Key::Enter:
      choose(m_cursor);
      return true;
    default:
      return false;
  }
  auto d = m_cursor.plus(days);
  if (!allowed(d))
    return true;
  m_cursor = d;
  showMonth(d.year, d.month);
  return true;
}


} } // end of namespaces
