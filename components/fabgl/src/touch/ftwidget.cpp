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

#include "ftwidget.h"
#include "ftapp.h"


#pragma GCC optimize ("O2")


namespace fabgl {
namespace touch {


static inline int minOf(int a, int b) { return a < b ? a : b; }
static inline int maxOf(int a, int b) { return a > b ? a : b; }



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Spring


bool Spring::step(float seconds, float precision, float rate, float damping)
{
  // small steps: stable also when a frame is late
  while (seconds > 0) {
    float dt = seconds < .004f ? seconds : .004f;
    speed += ((target - value) * rate * rate - 2 * damping * rate * speed) * dt;
    value += speed * dt;
    seconds -= dt;
  }
  if (fabsf(value - target) > precision || fabsf(speed) > precision * rate)
    return true;
  value = target;
  speed = 0;
  return false;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Widget


App & Widget::app()
{
  return *App::instance();
}


int Widget::dp(float units)
{
  return app().dp(units);
}


Widget::~Widget()
{
  if (App::instance())
    app().forget(this);
  if (m_bound)
    ValueBase::forget(this);
  delete m_gestures;
  while (m_child) {
    auto next = m_child->m_next;
    delete m_child;
    m_child = next;
  }
}


void Widget::append(Widget * w)
{
  w->m_parent = this;
  auto p = &m_child;
  while (*p)
    p = &(*p)->m_next;
  *p = w;
  requestLayout();
}


void Widget::remove()
{
  if (!m_parent)
    return;
  invalidate();
  requestLayout();
  app().detach(this);
  for (auto p = &m_parent->m_child; *p; p = &(*p)->m_next)
    if (*p == this) {
      *p = m_next;
      break;
    }
  m_parent = nullptr;
  m_next   = nullptr;
}


void Widget::clear()
{
  auto & c = content();
  while (c.m_child)
    c.m_child->remove();
}


bool Widget::shown() const
{
  for (auto w = this; w; w = w->m_parent)
    if (!w->m_visible)
      return false;
  return true;
}


void Widget::setTooltip(char const * text)                  { gestures().tip       = text; }


bool Widget::isInside(Widget const * w) const
{
  auto p = this;
  while (p && p != w)
    p = p->m_parent;
  return p;
}


Widget::Gestures & Widget::gestures()
{
  if (!m_gestures)
    m_gestures = new Gestures;
  return *m_gestures;
}


void Widget::onTap(std::function<void()> callback)          { gestures().tap       = std::move(callback); }
void Widget::onDoubleTap(std::function<void()> callback)    { gestures().doubleTap = std::move(callback); }
void Widget::onLongPress(std::function<void()> callback)    { gestures().longPress = std::move(callback); }
void Widget::onSwipe(std::function<void(Swipe)> callback)   { gestures().swipe     = std::move(callback); }


bool Widget::keyPressed(Key key)
{
  if (key != Key::Enter || !m_gestures || !m_gestures->tap)
    return false;
  auto f = m_gestures->tap;
  f();
  return true;
}


int Widget::focusRadius() const
{
  return dp(app().theme().radius);
}


bool Widget::active() const
{
  for (auto w = this; w; w = w->m_parent)
    if (!w->m_enabled)
      return false;
  return true;
}


void Widget::requestLayout()
{
  app().requestLayout();
}


void Widget::setGrow(int value)
{
  m_grow = value;
  requestLayout();
}


void Widget::setSize(int width, int height)
{
  m_fixedW = width;
  m_fixedH = height;
  requestLayout();
}


void Widget::setSpan(int columns, int rows)
{
  m_spanX = columns;
  m_spanY = rows;
  requestLayout();
}


void Widget::setPlace(Place horizontal, Place vertical)
{
  m_placeX = horizontal;
  m_placeY = vertical;
  requestLayout();
}


void Widget::setVisible(bool value)
{
  if (m_visible != value) {
    invalidate();
    m_visible = value;
    invalidate();
    requestLayout();
  }
}


void Widget::setEnabled(bool value)
{
  if (m_enabled != value) {
    m_enabled = value;
    invalidate();
  }
}


Area Widget::screenArea() const
{
  Area a = m_area;
  for (auto p = m_parent; p; p = p->m_parent)
    a = a.moved(p->m_area.x, p->m_area.y + p->childrenOffset());
  return a;
}


void Widget::invalidate(Area const & a)
{
  spreadInvalid(a.clipped(Area(0, 0, m_area.w, m_area.h)));
}


void Widget::invalidate()
{
  // what may be drawn around the widget too: shadow and line of the focus
  int around = overflow();
  if (app().focus() == this)
    around = maxOf(around, app().spread());
  spreadInvalid(Area(0, 0, m_area.w, m_area.h).inset(-around));
}


// r = coordinates of this widget. Clipped by the containers: what is scrolled away is not drawn
void Widget::spreadInvalid(Area r)
{
  r = r.moved(m_area.x, m_area.y);
  auto w = this;
  while (w->m_parent) {
    if (!w->m_visible)
      return;
    w = w->m_parent;
    r = r.moved(0, w->childrenOffset());
    if (w->clipsChildren())
      r = r.clipped(Area(0, 0, w->m_area.w, w->m_area.h));
    r = r.moved(w->m_area.x, w->m_area.y);
  }
  app().invalidate(w, r);
}


void Widget::place(Area const & a)
{
  if (a == m_area)
    return;
  invalidate();
  m_area = a;
  invalidate();
}


void Widget::placeIn(Area const & cell)
{
  Area a = cell;
  bool naturalW = m_placeX != Place::Fill || m_fixedW, naturalH = m_placeY != Place::Fill || m_fixedH;
  if (naturalW || naturalH) {
    auto s = measured(cell.w);
    if (naturalW) {
      a.w = minOf(s.w, cell.w);
      a.x = m_placeX == Place::Start ? cell.x : m_placeX == Place::End ? cell.right() - a.w : cell.x + (cell.w - a.w) / 2;
    }
    if (naturalH) {
      a.h = minOf(s.h, cell.h);
      a.y = m_placeY == Place::Start ? cell.y : m_placeY == Place::End ? cell.bottom() - a.h : cell.y + (cell.h - a.h) / 2;
    }
  }
  place(a);
  layout();
}


void Widget::startAnimation()
{
  if (!m_animating) {
    m_animating = true;
    app().addAnimation(this);
  }
}


Size Widget::measured(int width)
{
  if (m_fixedW)
    width = dp(m_fixedW);
  Size s = m_fixedW && m_fixedH ? Size { 0, 0 } : measure(width);
  if (m_fixedW)
    s.w = width;
  if (m_fixedH)
    s.h = dp(m_fixedH);
  return s;
}


int Widget::rectDistance(int x, int y) const
{
  int dx = x < 0 ? -x : x >= m_area.w ? x - m_area.w + 1 : 0;
  int dy = y < 0 ? -y : y >= m_area.h ? y - m_area.h + 1 : 0;
  return maxOf(dx, dy);
}


void Widget::drawTree(Painter & painter)
{
  if (!m_visible)
    return;
  bool const clips = clipsChildren(), focused = app().focus() == this;
  int  const around = overflow();
  if (!painter.visible(m_area.inset(clips && !focused ? -around : -app().spread())))
    return;
  auto state = painter.state();
  painter.translate(m_area.x, m_area.y);
  auto outer = painter.state();
  Area const box(0, 0, m_area.w, m_area.h);
  painter.clip(box.inset(-around));
  draw(painter);
  if (clips)
    painter.clip(box);
  else
    painter.setState(outer);
  auto inner = painter.state();
  painter.translate(0, childrenOffset());
  for (auto w = m_child; w; w = w->m_next)
    w->drawTree(painter);
  painter.setState(inner);
  drawOver(painter);
  if (focused) {
    painter.setState(outer);
    int d = app().dp(3);
    painter.frameRound(box.inset(-d), focusRadius() + d, app().dp(2), app().color(Role::Text));
  }
  painter.setState(state);
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Box


Size Box::measure(int width)
{
  int const pad = dp(m_padding), gap = dp(m_gap);
  int inner = width - 2 * pad;
  int main = 0, cross = 0, count = 0;
  for (auto w = m_child; w; w = w->m_next) {
    if (!w->m_visible)
      continue;
    auto s = w->measured(inner);
    main += m_row ? s.w : s.h;
    cross = maxOf(cross, m_row ? s.h : s.w);
    ++count;
  }
  main += maxOf(count - 1, 0) * gap;
  return m_row ? Size { main + 2 * pad, cross + 2 * pad } : Size { cross + 2 * pad, main + 2 * pad };
}


void Box::layout()
{
  int const pad = dp(m_padding), gap = dp(m_gap);
  int const innerW = m_area.w - 2 * pad, innerH = m_area.h - 2 * pad;
  int used = 0, grow = 0, count = 0;
  for (auto w = m_child; w; w = w->m_next) {
    if (!w->m_visible)
      continue;
    auto s = w->measured(innerW);
    used += m_row ? s.w : s.h;
    grow += w->m_grow;
    ++count;
  }
  used += maxOf(count - 1, 0) * gap;
  int extra = (m_row ? innerW : innerH) - used;
  int pos = pad, between = 0;
  if (extra > 0 && !grow)
    switch (m_justify) {
      case Justify::Start:
        break;
      case Justify::Center:
        pos += extra / 2;
        break;
      case Justify::End:
        pos += extra;
        break;
      case Justify::Between:
        between = count > 1 ? extra : 0;
        break;
    }
  for (auto w = m_child; w; w = w->m_next) {
    if (!w->m_visible)
      continue;
    auto s = w->measured(innerW);
    int size = m_row ? s.w : s.h;
    if (w->m_grow && (extra > 0 || m_row)) {
      // the remainder goes to the last ones
      int share = extra * w->m_grow / grow;
      size   = maxOf(size + share, 0);
      extra -= share;
      grow  -= w->m_grow;
    }
    w->placeIn(m_row ? Area(pos, pad, size, innerH) : Area(pad, pos, innerW, size));
    pos += size + gap;
    if (between > 0 && --count > 0) {
      int share = between / count;
      pos     += share;
      between -= share;
    }
  }
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Flow, Stack


template <typename F>
Size Flow::arrange(int width, F place)
{
  int const gap = dp(m_gap);
  int x = 0, y = 0, rowH = 0, maxW = 0;
  // two passes for each row: all its children are as tall as the tallest one
  for (auto first = m_child; first; ) {
    x = rowH = 0;
    auto end = first;
    for (; end; end = end->m_next) {
      if (!end->m_visible)
        continue;
      auto s = end->measured(width);
      if (x > 0 && x + s.w > width)
        break;
      x   += s.w + gap;
      rowH = maxOf(rowH, s.h);
    }
    maxW = maxOf(maxW, x - gap);
    x = 0;
    for (auto w = first; w != end; w = w->m_next)
      if (w->m_visible) {
        int size = minOf(w->measured(width).w, width);
        place(w, Area(x, y, size, rowH));
        x += size + gap;
      }
    if (rowH)
      y += rowH + gap;
    first = end;
  }
  return Size { maxOf(maxW, 0), maxOf(y - gap, 0) };
}


Size Flow::measure(int width)
{
  return arrange(width, [] (Widget *, Area const &) { });
}


void Flow::layout()
{
  arrange(m_area.w, [] (Widget * w, Area const & a) { w->placeIn(a); });
}


Size Stack::measure(int width)
{
  Size size = { 0, 0 };
  for (auto w = m_child; w; w = w->m_next)
    if (w->m_visible) {
      auto s = w->measured(width);
      size.w = maxOf(size.w, s.w);
      size.h = maxOf(size.h, s.h);
    }
  return size;
}


void Stack::layout()
{
  for (auto w = m_child; w; w = w->m_next)
    if (w->m_visible)
      w->placeIn(Area(0, 0, m_area.w, m_area.h));
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Grid


void Grid::chooseColumns(int width)
{
  if (m_minWidth) {
    int gap = dp(m_gap);
    m_columns = minOf(maxOf((width + gap) / (dp(m_minWidth) + gap), 1), 8);
  }
}


template <typename F>
int Grid::arrange(F place)
{
  uint8_t taken[MaxRows] = { };
  int rows = 0;
  for (auto w = m_child; w; w = w->m_next) {
    if (!w->m_visible)
      continue;
    int sx = minOf(w->m_spanX, m_columns), sy = w->m_spanY;
    bool placed = false;
    for (int r = 0; r + sy <= MaxRows && !placed; ++r)
      for (int c = 0; c + sx <= m_columns && !placed; ++c) {
        uint8_t mask = ((1 << sx) - 1) << c;
        bool free = true;
        for (int i = 0; i < sy; ++i)
          free = free && !(taken[r + i] & mask);
        if (!free)
          continue;
        for (int i = 0; i < sy; ++i)
          taken[r + i] |= mask;
        place(w, c, r);
        rows   = maxOf(rows, r + sy);
        placed = true;
      }
  }
  return rows;
}


int Grid::rowHeights(int width, int * heights)
{
  int const gap = dp(m_gap);
  int const cell = (width - (m_columns - 1) * gap) / m_columns;
  for (int i = 0; i < MaxRows; ++i)
    heights[i] = 0;
  auto cellWidth = [&] (Widget * w) { int s = minOf(w->m_spanX, m_columns); return s * cell + (s - 1) * gap; };
  int rows = arrange([&] (Widget * w, int, int r) {
    if (w->m_spanY == 1)
      heights[r] = maxOf(heights[r], w->measured(cellWidth(w)).h);
  });
  // children on more rows: the rows grow when they don't fit
  arrange([&] (Widget * w, int, int r) {
    if (w->m_spanY > 1) {
      int sum = (w->m_spanY - 1) * gap;
      for (int i = 0; i < w->m_spanY; ++i)
        sum += heights[r + i];
      int missing = w->measured(cellWidth(w)).h - sum;
      for (int i = 0; missing > 0 && i < w->m_spanY; ++i) {
        int share = missing / (w->m_spanY - i);
        heights[r + i] += share;
        missing        -= share;
      }
    }
  });
  return rows;
}


Size Grid::measure(int width)
{
  chooseColumns(width);
  int heights[MaxRows];
  int rows = rowHeights(width, heights);
  int h = maxOf(rows - 1, 0) * dp(m_gap);
  for (int i = 0; i < rows; ++i)
    h += heights[i];
  return Size { width, h };
}


void Grid::layout()
{
  chooseColumns(m_area.w);
  int const gap = dp(m_gap);
  int heights[MaxRows], tops[MaxRows + 1];
  int rows = rowHeights(m_area.w, heights);
  int extra = m_area.h - maxOf(rows - 1, 0) * gap;
  for (int i = 0; i < rows; ++i)
    extra -= heights[i];
  int y = 0;
  for (int i = 0; i < rows; ++i) {
    if (extra > 0) {
      int share = extra / (rows - i);
      heights[i] += share;
      extra      -= share;
    }
    tops[i] = y;
    y += heights[i] + gap;
  }
  tops[rows] = y;
  // edges of the columns computed from the total width: the rounding never adds up
  auto left = [&] (int c) { return c * (m_area.w + gap) / m_columns; };
  arrange([&] (Widget * w, int c, int r) {
    int sx = minOf(w->m_spanX, m_columns);
    w->placeIn(Area(left(c), tops[r], left(c + sx) - gap - left(c), tops[r + w->m_spanY] - gap - tops[r]));
  });
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Card, Page


void Card::drawCard(Painter & painter, Area const & r, Role back)
{
  auto & a = app();
  auto const & theme = a.theme();
  float line = a.isVGA() ? theme.borderVGA : theme.border;
  int  radius = dp(theme.radius), border = line > 0 ? maxOf(dp(line), 1) : 0;
  if (shadowSize())
    painter.shadow(r, radius, dp(theme.shadow.blur), dp(theme.shadow.offset), a.shadowColor(), theme.shadow.strength);
  if (border)
    painter.fillRound(r, radius, a.color(Role::Border));
  painter.fillRound(r.inset(border), maxOf(radius - border, 0), a.color(back));
}


int Card::shadowSize()
{
  auto const & s = app().theme().shadow;
  return s.strength && !app().isVGA() ? dp(s.blur) + dp(s.offset) : 0;
}


void Card::draw(Painter & painter)
{
  drawCard(painter, Area(0, 0, m_area.w, m_area.h), Role::Card);
}


int Card::overflow() const
{
  return shadowSize();
}


void Page::draw(Painter & painter)
{
  painter.fill(Area(0, 0, m_area.w, m_area.h), app().color(Role::Background));
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Scroll


static constexpr float FRICTION     = 2.8f;     // 1/s
static constexpr float EDGE_RATE    = 14;       // 1/s, return from beyond the end
static constexpr float RESISTANCE   = .4f;      // finger movement beyond the end
static constexpr float STOP_SPEED   = 12;       // pixels/s
static constexpr float BAR_TIME     = .6f;      // s


void Scroll::layout()
{
  int content = contentHeight(m_area.w);
  if (content != m_content) {
    m_content = content;
    if (m_bar > 0) {
      // the scroll bar changes too
      invalidate(m_drawnThumb);
      invalidate(thumb());
    }
  }
  Box::layout();
  if (m_state != State::Held && m_position > maxPosition())
    setPosition(maxPosition());
}


Area Scroll::thumb() const
{
  int view   = viewHeight();
  int size   = maxOf(dp(24), (int) ((int64_t) view * view / maxOf(m_content, 1)));
  int margin = dp(3);
  int range  = maxOf(maxPosition(), 1);
  int pos    = minOf(maxOf(m_shown, 0), range);
  return Area(m_area.w - dp(4) - margin, margin + (int) ((int64_t) (view - size - 2 * margin) * pos / range), dp(4), size);
}


void Scroll::drawOver(Painter & painter)
{
  m_drawnThumb = Area();
  if (m_bar <= 0 || maxPosition() == 0)
    return;
  m_drawnThumb = thumb();
  auto color = mix(app().color(Role::Background), app().color(Role::Dim), (int) (m_bar * 32));
  painter.fillRound(thumb(), dp(2), color);
}


void Scroll::setPosition(float value)
{
  m_position = value;
  int shown = (int) lroundf(value);
  if (shown != m_shown) {
    int dy = m_shown - shown;
    m_shown   = shown;
    m_bar     = 1;
    m_barTime = BAR_TIME;
    app().scrolled(this, dy);
    startAnimation();
  }
}


void Scroll::setInset(int value)
{
  if (value == m_inset)
    return;
  m_inset = value;
  if (m_bar > 0)
    invalidate();                // the scroll bar is elsewhere
  if (m_state != State::Held && m_position > maxPosition())
    scrollTo(maxPosition());
}


void Scroll::hold()
{
  m_state = State::Held;
  m_speed = 0;
}


void Scroll::dragBy(int dy)
{
  float move = -dy;
  bool beyond = (m_position < 0 && move < 0) || (m_position > maxPosition() && move > 0);
  setPosition(m_position + (beyond ? move * RESISTANCE : move));
}


void Scroll::drop(float speed)
{
  m_speed = -speed;
  m_state = State::Free;
  startAnimation();
}


void Scroll::scrollTo(int y, bool animated)
{
  m_target = minOf(maxOf(y, 0), maxPosition());
  m_rowToShow = -1;
  m_speed  = 0;
  if (animated) {
    m_state = State::Target;
    startAnimation();
  } else {
    m_state = State::Idle;
    setPosition(m_target);
  }
}


void Scroll::reveal(Widget const & widget)
{
  // position without the scrolling
  int y = 0;
  for (auto w = &widget; w && w != this; w = w->m_parent)
    y += w->m_area.y + (w != &widget ? w->childrenOffset() : 0);
  int margin = dp(16);
  int pos = m_state == State::Target ? (int) m_target : m_shown;
  if (y - margin < pos)
    scrollTo(y - margin);
  else if (y + widget.m_area.h + margin > pos + viewHeight())
    scrollTo(y + widget.m_area.h + margin - viewHeight());
}


void Scroll::wheel(int dy)
{
  scrollTo((m_state == State::Target ? (int) m_target : m_shown) + dy);
}


bool Scroll::animate(float seconds)
{
  switch (m_state) {
    case State::Free: {
      float limit = m_position < 0 ? 0 : maxPosition();
      if (m_position < 0 || m_position > maxPosition()) {
        // beyond the end: the speed vanishes at once and the page comes back
        m_speed *= expf(-seconds * 25);
        float p = m_position + m_speed * seconds;
        p = limit + (p - limit) * expf(-seconds * EDGE_RATE);
        if (fabsf(p - limit) < .5f) {
          p       = limit;
          m_state = State::Idle;
        }
        setPosition(p);
      } else {
        setPosition(m_position + m_speed * seconds);
        m_speed *= expf(-seconds * FRICTION);
        if (fabsf(m_speed) < STOP_SPEED && m_position >= 0 && m_position <= maxPosition())
          m_state = State::Idle;
      }
      break;
    }
    case State::Target: {
      float p = m_target + (m_position - m_target) * expf(-seconds * EDGE_RATE);
      if (fabsf(p - m_target) < .5f) {
        p       = m_target;
        m_state = State::Idle;
      }
      setPosition(p);
      break;
    }
    default:
      break;
  }
  // the scroll bar fades out a little after the last movement
  if (m_bar > 0 && m_state != State::Held) {
    if (m_barTime > 0)
      m_barTime -= seconds;
    else {
      m_bar -= seconds * 4;
      if (m_bar < 0)
        m_bar = 0;
      invalidate(thumb());
    }
  }
  return moving() || (m_bar > 0 && m_state != State::Held);
}


} } // end of namespaces
