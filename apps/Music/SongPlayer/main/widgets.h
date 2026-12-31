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


// Base class of the controls and the generic ones: button, stepper, segments, list

#pragma once

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <functional>
#include <string>
#include <vector>

#include "fabgl.h"
#include "fabui.h"

#include "surface.h"


enum { UI15, UI18, UI22, UI28, Digits40, Digits64, Digits96 };     // fontAt()


// baseline of a text centered between y and y + h
inline int middle(int y, int h, Font const & f)
{
  return y + (h + f.size * 7 / 10) / 2;
}


// shortens a text that is too wide
inline std::string fitText(std::string text, int width, Font const & font)
{
  if (Surface::textWidth(text.c_str(), font) <= width)
    return text;
  while (!text.empty()) {
    while (!text.empty() && (text.back() & 0xC0) == 0x80)
      text.pop_back();
    if (!text.empty())
      text.pop_back();
    auto t = text + "…";
    if (Surface::textWidth(t.c_str(), font) <= width)
      return t;
  }
  return "";
}


enum class Icon { None, Play, Pause, Stop, Previous, Next, Plus, Minus, Up, Down, List, Roll, Sliders, Stage, Gear, Check, Cross };

void drawIcon(Surface & s, Icon icon, int cx, int cy, int size, Ink ink, Ink back);


////////////////////////////////////////////////////////////////////////////////////////////////////
// A control drawn on a Surface. Every control takes its own finger: two controls can be used together


class Widget : public fabgl::uiControl {

public:

  Widget(fabgl::uiWindow * parent, int x, int y, int w, int h)
    : fabgl::uiControl(parent, fabgl::Point(x, y), fabgl::Size(w, h), true)
  {
    windowProps().focusable  = false;
    windowProps().activable  = false;
    windowProps().touchable  = true;
    windowStyle().borderSize = 0;
    W = w;
    H = h;
  }

  void processEvent(fabgl::uiEvent * event) override
  {
    fabgl::uiControl::processEvent(event);
    auto & mouse = event->params.mouse;
    auto & touch = event->params.touch;
    switch (event->id) {
      case fabgl::UIEVT_PAINT:
      {
        m_pending = fabgl::Rect(0, 0, -1, -1);
        if (frozen)
          break;
        auto area = fabgl::uiControl::clientRect(fabgl::uiOrigin::Window);
        beginPaint(event, area);
        // only the part that changed is drawn
        auto r  = event->params.rect;
        int  x1 = imax(0, r.X1), y1 = imax(0, r.Y1);
        int  x2 = imin(W - 1, r.X2), y2 = imin(H - 1, r.Y2);
        int  w  = x2 - x1 + 1;
        int  h  = w > 0 ? Surface::capacity() / w : 0;
        for (int y = y1; y <= y2 && h > 0; y += h) {
          Surface s(x1, y, w, imin(h, y2 - y + 1));
          paint(s);
          s.show(canvas());
        }
        break;
      }
      case fabgl::UIEVT_MOUSEBUTTONDOWN:
        if (mouse.changedButton == 1 && m_finger < 0) {
          m_finger = MouseFinger;
          m_doubleTap = false;
          touchDown(mouse.status.X, mouse.status.Y);
        }
        break;
      case fabgl::UIEVT_DBLCLICK:
        m_doubleTap = true;
        doubleTap(mouse.status.X, mouse.status.Y);
        break;
      case fabgl::UIEVT_MOUSEMOVE:
        if (m_finger == MouseFinger)
          touchMove(mouse.status.X, mouse.status.Y);
        break;
      case fabgl::UIEVT_MOUSEBUTTONUP:
        if (mouse.changedButton == 1 && m_finger == MouseFinger) {
          m_finger = -1;
          touchUp(mouse.status.X, mouse.status.Y);
        }
        break;
      case fabgl::UIEVT_MOUSEWHEEL:
        wheel(mouse.status.wheelDelta);
        break;
      case fabgl::UIEVT_TOUCHDOWN:
        if (m_finger < 0) {
          m_finger    = touch.finger;
          m_doubleTap = touch.doubleTap;
          touchDown(touch.X, touch.Y);
          if (touch.doubleTap)
            doubleTap(touch.X, touch.Y);
        }
        break;
      case fabgl::UIEVT_TOUCHMOVE:
        if (m_finger == touch.finger)
          touchMove(touch.X, touch.Y);
        break;
      case fabgl::UIEVT_TOUCHUP:
        if (m_finger == touch.finger) {
          m_finger = -1;
          touchUp(touch.X, touch.Y);
        }
        break;
      default:
        break;
    }
  }

  void refresh() { refresh(0, 0, W, H); }

  // a part of the control. An area already waiting to be painted isn't requested again
  void refresh(int x, int y, int w, int h)
  {
    if (!state().visible || frozen || w <= 0 || h <= 0)
      return;
    fabgl::Rect r(x, y, x + w - 1, y + h - 1);
    if (m_pendingTime == time && r.X1 >= m_pending.X1 && r.Y1 >= m_pending.Y1 && r.X2 <= m_pending.X2 && r.Y2 <= m_pending.Y2)
      return;
    m_pending     = r;
    m_pendingTime = time;
    repaint(r);
  }

  // true while the page changes: nothing is painted
  static inline bool frozen = false;

  // incremented by the timer of the frame
  static inline int time = 0;

  virtual void paint(Surface & s) = 0;
  virtual void touchDown(int x, int y) { }
  virtual void touchMove(int x, int y) { }
  virtual void touchUp(int x, int y)   { }
  virtual void doubleTap(int x, int y) { }
  virtual void wheel(int delta)        { }

protected:

  bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < W && y < H; }
  bool touched() const            { return m_finger >= 0; }

  int W, H;

private:

  static constexpr int MouseFinger = 100;

  fabgl::Rect m_pending { 0, 0, -1, -1 };
  int  m_pendingTime = -1;
  int  m_finger    = -1;
  bool m_doubleTap = false;
};


////////////////////////////////////////////////////////////////////////////////////////////////////
// Button


class Button : public Widget {

public:

  Button(fabgl::uiWindow * parent, int x, int y, int w, int h, Icon icon, char const * text = "")
    : Widget(parent, x, y, w, h), m_icon(icon), m_text(text) { }

  std::function<void()> onTap;

  Ink  face  = Raised;
  Ink  ink   = Text;
  int  font  = UI18;
  bool onDown = false;       // acts when touched: for the commands that must be in time

  void set(std::string const & text, Icon icon, Ink newFace, Ink newInk)
  {
    if (text == m_text && icon == m_icon && face == newFace && ink == newInk)
      return;
    m_text = text;
    m_icon = icon;
    face   = newFace;
    ink    = newInk;
    refresh();
  }

  void light(bool on, Ink color = Accent) { set(m_text, m_icon, on ? color : Raised, on ? Background : Text); }

  void paint(Surface & s) override
  {
    Ink f = m_pressed ? (face == Raised ? Line : AccentMid) : face;
    s.fill(Background);
    s.roundRect(0, 0, W, H, imin(10, H / 4), f, Background);
    int size = imin(H * 9 / 20, 24);
    if (m_text.empty()) {
      drawIcon(s, m_icon, W / 2, H / 2, size, ink, f);
    } else if (m_icon == Icon::None) {
      s.textInRect(5, 0, W - 10, H, m_text.c_str(), font, ink, f);
    } else {
      size   = imin(size, 18);
      int tw = Surface::textWidth(m_text.c_str(), fontAt(font));
      int x  = (W - tw - size - 7) / 2;
      drawIcon(s, m_icon, x + size / 2, H / 2, size, ink, f);
      s.text(x + size + 7, middle(0, H, fontAt(font)), m_text.c_str(), fontAt(font), ink, f);
    }
  }

  void touchDown(int x, int y) override
  {
    m_pressed = true;
    refresh();
    if (onDown && onTap)
      onTap();
  }

  void touchMove(int x, int y) override
  {
    // some tolerance: a finger moves a little
    if (m_pressed && (x < -12 || y < -12 || x >= W + 12 || y >= H + 12)) {
      m_pressed = false;
      refresh();
    }
  }

  void touchUp(int x, int y) override
  {
    if (m_pressed) {
      m_pressed = false;
      refresh();
      if (!onDown && onTap)
        onTap();
    }
  }

private:

  Icon        m_icon;
  std::string m_text;
  bool        m_pressed = false;
};


////////////////////////////////////////////////////////////////////////////////////////////////////
// Stepper: "-", value, "+". Holding a side repeats the step. A double touch of the value = default


class Stepper : public Widget {

public:

  Stepper(fabgl::uiWindow * parent, int x, int y, int w, int h, char const * label)
    : Widget(parent, x, y, w, h), m_label(label) { }

  std::function<void(int)>    onStep;
  std::function<std::string()> text;
  std::function<void()>       onReset;
  bool repeat = true;

  // called by the timer of the frame (every 40 ms)
  void tick()
  {
    if (m_side && repeat && ++m_ticks > 10 && (m_ticks > 40 || (m_ticks & 1)))
      step(m_side);
  }

  void paint(Surface & s) override
  {
    s.fill(Background);
    s.roundRect(0, 0, W, H, imin(10, H / 4), Card, Background);
    int b = side();
    for (int i = 0; i < 2; ++i) {
      Ink f = m_side == (i ? 1 : -1) ? Line : Raised;
      s.roundRect(i ? W - b : 0, 0, b, H, imin(10, H / 4), f, Background);
      drawIcon(s, i ? Icon::Plus : Icon::Minus, i ? W - b / 2 : b / 2, H / 2, imin(18, b / 2), Text, f);
    }
    auto t = text ? text() : "";
    int  w = W - 2 * b - 4;
    if (*m_label && H >= 40) {
      s.textInRect(b + 2, 2, w, H * 2 / 5, m_label, UI15, Soft, Card);
      s.textInRect(b + 2, H * 2 / 5 - 2, w, H * 3 / 5, t.c_str(), H >= 50 ? UI22 : UI18, Text, Card);
    } else {
      // small screens: the label in the same line, when there is room
      auto all = std::string(m_label) + " " + t;
      s.textInRect(b + 2, 0, w, H, Surface::textWidth(all.c_str(), fontAt(UI15)) <= w ? all.c_str() : t.c_str(), UI18, Text, Card);
    }
  }

  void touchDown(int x, int y) override
  {
    m_side  = x < side() + 4 ? -1 : (x >= W - side() - 4 ? 1 : 0);
    m_ticks = 0;
    if (m_side)
      step(m_side);
  }

  void touchUp(int x, int y) override
  {
    m_side = 0;
    refresh();
  }

  void doubleTap(int x, int y) override
  {
    if (x >= side() + 4 && x < W - side() - 4 && onReset) {
      onReset();
      refresh();
    }
  }

  void wheel(int delta) override { step(delta > 0 ? 1 : -1); }

private:

  int side() const { return imin(H, W * 3 / 10); }

  void step(int d)
  {
    if (onStep)
      onStep(d);
    refresh();
  }

  char const * m_label;
  int          m_side  = 0;
  int          m_ticks = 0;
};


////////////////////////////////////////////////////////////////////////////////////////////////////
// Segments: one choice of a few


// horizontal slider, 0..100: the value moves with the finger, without jumping where it has been touched
class Slider : public Widget {

public:

  Slider(fabgl::uiWindow * parent, int x, int y, int w, int h, char const * label)
    : Widget(parent, x, y, w, h), m_label(label) { }

  std::function<int()>                       value;
  std::function<void(int)>                   onChange;
  std::function<void()>                      onReset;      // double tap
  std::function<std::string()>               text;
  std::function<bool()>                      own;          // false = value of the song: another color
  std::function<bool()>                      enabled;

  // called by the timer of the frame: the value can be changed by the song
  void tick()
  {
    if (value && value() != m_shown)
      refresh();
  }

  void paint(Surface & s) override
  {
    bool on = !enabled || enabled(), mine = !own || own();
    int  v  = m_shown = value ? value() : 0;
    s.fill(Background);
    s.roundRect(0, 0, W, H, imin(10, H / 4), Card, Background);
    s.text(12, middle(0, H, fontAt(UI18)), m_label, fontAt(UI18), on ? Text : Dim, Card);
    int x0 = left(), x1 = right(), x = x0 + (x1 - x0) * v / 100, y = H / 2;
    s.rect(x0, y - 3, x1 - x0, 6, Background);
    s.rect(x0, y - 3, x - x0, 6, !on ? Line : (mine ? Accent : Soft));
    int kh = imin(H - 8, 34);
    s.roundRect(x - KNOB / 2, y - kh / 2, KNOB, kh, 5, !on ? Line : (m_drag ? Text : Soft), Card);
    s.rect(x - 1, y - kh / 2 + 4, 2, kh - 8, Background);
    auto t = text ? text() : std::to_string(v) + "%";
    s.textInRect(x1 + KNOB / 2 + 4, 0, W - x1 - KNOB / 2 - 8, H, t.c_str(), UI18, !on ? Dim : (mine ? Text : Soft), Card);
  }

  void touchDown(int x, int y) override
  {
    m_drag       = (!enabled || enabled()) && x > left() - KNOB;
    m_startX     = x;
    m_startValue = value();
    refresh();
  }

  void touchMove(int x, int y) override
  {
    if (m_drag)
      change(m_startValue + (x - m_startX) * 100 / (right() - left()));
  }

  void touchUp(int x, int y) override
  {
    m_drag = false;
    refresh();
  }

  void doubleTap(int x, int y) override
  {
    if (m_drag && onReset) {
      onReset();
      m_drag = false;
      refresh();
    }
  }

  void wheel(int delta) override
  {
    if (!enabled || enabled())
      change(value() + delta * 2);
  }

private:

  static constexpr int KNOB = 22;

  int left() const  { return W * 27 / 100 + KNOB / 2; }
  int right() const { return W - W * 21 / 100 - KNOB / 2; }

  void change(int v)
  {
    v = iclamp(v, 0, 100);
    if (v != value()) {
      onChange(v);
      refresh();
    }
  }

  char const * m_label;
  int          m_shown = -1;
  bool         m_drag  = false;
  int          m_startX = 0, m_startValue = 0;
};


class Segments : public Widget {

public:

  Segments(fabgl::uiWindow * parent, int x, int y, int w, int h, std::vector<char const *> const & items)
    : Widget(parent, x, y, w, h), m_items(items) { }

  std::function<void(int)> onChange;

  int  value() const { return m_value; }

  void setValue(int value)
  {
    if (m_value != value) {
      m_value = value;
      refresh();
    }
  }

  void paint(Surface & s) override
  {
    int n = m_items.size();
    s.fill(Background);
    s.roundRect(0, 0, W, H, imin(10, H / 4), Card, Background);
    for (int i = 0; i < n; ++i) {
      int  x   = W * i / n, w = W * (i + 1) / n - x;
      bool sel = i == m_value;
      if (sel)
        s.roundRect(x + 3, 3, w - 6, H - 6, imin(8, H / 4), Accent, Card);
      s.textInRect(x + 5, 0, w - 10, H, m_items[i], UI18, sel ? Background : Soft, sel ? Accent : Card);
    }
  }

  void touchDown(int x, int y) override
  {
    int v = iclamp(x * (int) m_items.size() / W, 0, (int) m_items.size() - 1);
    if (v != m_value) {
      setValue(v);
      if (onChange)
        onChange(v);
    }
  }

private:

  std::vector<char const *> m_items;
  int                       m_value = 0;
};


////////////////////////////////////////////////////////////////////////////////////////////////////
// List scrolled with the finger, with the wheel or with the scroll bar


class ListView : public Widget {

public:

  ListView(fabgl::uiWindow * parent, int x, int y, int w, int h, int rowHeight)
    : Widget(parent, x, y, w, h), m_row(rowHeight) { }

  std::function<int()>                                    count;
  std::function<void(Surface &, int, int, int, int, int)> paintRow;     // index, x, y, w, h
  std::function<void(int, int)>                           onTap;        // index, x

  int  selected = -1;
  char const * emptyText = "";

  int rowWidth() const { return W - BAR; }

  void changed()
  {
    m_scroll = iclamp(m_scroll, 0, maxScroll());
    refresh();
  }

  void scrollTop()
  {
    m_scroll = 0;
    m_speed  = 0;
  }

  void showRow(int index)
  {
    if (index < 0)
      return;
    int s = m_scroll;
    if (index * m_row < s)
      s = index * m_row;
    if ((index + 1) * m_row > s + H)
      s = (index + 1) * m_row - H;
    m_scroll = iclamp(s, 0, maxScroll());
    refresh();
  }

  // the list keeps moving after the finger leaves it
  void tick()
  {
    if (!touched() && m_speed != 0) {
      int s = m_scroll;
      m_scroll = iclamp(m_scroll + m_speed, 0, maxScroll());
      m_speed  = m_speed * 9 / 10;
      if (m_scroll == s)
        m_speed = 0;
      else
        refresh();
    }
  }

  void paint(Surface & s) override
  {
    s.fill(Background);
    int n = count ? count() : 0;
    if (n == 0)
      s.textInRect(10, 0, W - 20, H, emptyText, UI18, Dim, Background);
    for (int i = m_scroll / m_row; i < n && i * m_row - m_scroll < H; ++i)
      paintRow(s, i, 0, i * m_row - m_scroll, W - BAR, m_row - 3);
    if (maxScroll() > 0) {
      int h = imax(24, H * H / (n * m_row));
      s.roundRect(W - 5, (H - h) * m_scroll / maxScroll(), 5, h, 2, Line, Background);
    }
  }

  void touchDown(int x, int y) override
  {
    m_startY  = m_lastY = y;
    m_start   = m_scroll;
    m_moved   = m_speed != 0;            // a touch stops the movement
    m_bar     = x >= W - 2 * BAR && maxScroll() > 0;
    m_speed   = 0;
  }

  void touchMove(int x, int y) override
  {
    if (abs(y - m_startY) > 8)
      m_moved = true;
    if (!m_moved)
      return;
    int s = m_scroll;
    if (m_bar)
      m_scroll = iclamp(y * maxScroll() / H, 0, maxScroll());
    else
      m_scroll = iclamp(m_start + m_startY - y, 0, maxScroll());
    m_speed = m_bar ? 0 : (m_speed + (m_lastY - y) * 2) / 2;
    m_lastY = y;
    if (s != m_scroll)
      refresh();
  }

  void touchUp(int x, int y) override
  {
    m_speed = iclamp(m_speed, -120, 120);
    if (m_moved || !inside(x, y))
      return;
    int i = (y + m_scroll) / m_row;
    if (i < count() && x < W - BAR && onTap)
      onTap(i, x);
  }

  void wheel(int delta) override
  {
    m_scroll = iclamp(m_scroll - delta * m_row, 0, maxScroll());
    refresh();
  }

private:

  static constexpr int BAR = 12;

  int maxScroll() const { return imax(0, (count ? count() : 0) * m_row - 3 - H); }

  int  m_row;
  int  m_scroll = 0;
  int  m_start  = 0;
  int  m_startY = 0;
  int  m_lastY  = 0;
  int  m_speed  = 0;
  bool m_moved  = false;
  bool m_bar    = false;
};
