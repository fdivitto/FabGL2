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
#include <string.h>
#include <algorithm>

#include "ftapp.h"
#include "ftpanels.h"
#include "fttext.h"


#pragma GCC optimize ("O2")


namespace fabgl {
namespace touch {


static inline int minOf(int a, int b) { return a < b ? a : b; }
static inline int maxOf(int a, int b) { return a > b ? a : b; }


// On a VGA: flat colors among the 64 available, and no shadows
//   Background  Card      Raised    Text      Dim       Accent    Accent2   OnAccent  Border    Knob      Ok        Warning   Danger
Theme const Themes::Midnight = { "Midnight",
  { { 0x0b1020, 0x182038, 0x26304f, 0xeef2ff, 0x93a0c4, 0x6d8bff, 0x4fd6c8, 0x0b1020, 0x26304f, 0xeef2ff, 0x46d18a, 0xffb84d, 0xff6b78 } },
  { { 0x000000, 0x000055, 0x555555, 0xffffff, 0xaaaaaa, 0x55aaff, 0x55ffaa, 0x000000, 0x555555, 0xffffff, 0x55ffaa, 0xffaa00, 0xff5555 } },
  16, 0, 0, { 0, 0, 0, false, 0 } };

Theme const Themes::Porcelain = { "Porcelain",
  { { 0xe7efef, 0xffffff, 0xdee3e7, 0x1b2430, 0x5c6775, 0x0a7d6c, 0xf08a3c, 0xffffff, 0xdee3e7, 0xffffff, 0x1a8a4a, 0xb86e00, 0xc9303f } },
  { { 0xffffff, 0xffffff, 0xaaaaaa, 0x000000, 0x555555, 0x005555, 0xff5500, 0xffffff, 0xaaaaaa, 0xffffff, 0x00aa00, 0xff5500, 0xaa0000 } },
  18, 0, 1, { 8, 2, 6, false, 0x24304a } };

Theme const Themes::Studio = { "Studio",
  { { 0x1c1b1a, 0x312c29, 0x413e3a, 0xf3ece0, 0xa79d8e, 0xff9a2e, 0xe5482d, 0x1c1b1a, 0x4b4742, 0xf3ece0, 0x7cc36a, 0xffc83d, 0xff5a4a } },
  { { 0x000000, 0x000000, 0x555555, 0xffffff, 0xaaaaaa, 0xffaa00, 0xff5500, 0x000000, 0x555555, 0xffffff, 0x55ff55, 0xffff55, 0xff5555 } },
  6, 1, 1, { 0, 0, 0, false, 0 } };

Theme const Themes::Neon = { "Neon",
  { { 0x000000, 0x050b12, 0x10303c, 0xdffcff, 0x5fa3ae, 0x00e5ff, 0xff3fa4, 0x000000, 0x0b7f92, 0xdffcff, 0x3dff9e, 0xffd23f, 0xff4d6d } },
  { { 0x000000, 0x000000, 0x005555, 0xffffff, 0x55aaaa, 0x00ffff, 0xff55aa, 0x000000, 0x00aaaa, 0xffffff, 0x55ff55, 0xffff00, 0xff5555 } },
  3, 1, 1, { 7, 0, 9, true, 0 } };

Theme const Themes::Paper = { "Paper",
  { { 0xf4ead6, 0xfbf5e8, 0xe2d3b5, 0x33281a, 0x74644b, 0xb5402a, 0x3f6b57, 0xfff8ea, 0xcdbb98, 0xfff8ea, 0x3f7a3a, 0xa86400, 0xb3261e } },
  { { 0xffffaa, 0xffffff, 0xaaaa55, 0x000000, 0x555500, 0xaa0000, 0xff5500, 0xffffff, 0xaaaa55, 0xffffff, 0x005500, 0xff5500, 0xff0000 } },
  10, 1, 1, { 0, 0, 0, false, 0 } };

Theme const Themes::Contrast = { "Contrast",
  { { 0x000000, 0x000000, 0x333333, 0xffffff, 0xdddddd, 0xffe000, 0x00d0ff, 0x000000, 0xffffff, 0xffffff, 0x00e060, 0xffb000, 0xff5a5a } },
  { { 0x000000, 0x000000, 0x555555, 0xffffff, 0xffffff, 0xffff00, 0x00aaff, 0x000000, 0xffffff, 0xffffff, 0x00ff00, 0xffaa00, 0xff5555 } },
  8, 2, 2, { 0, 0, 0, false, 0 } };


Theme const & Themes::get(int index)
{
  static Theme const * const LIST[Count] = { &Midnight, &Porcelain, &Studio, &Neon, &Paper, &Contrast };
  return *LIST[minOf(maxOf(index, 0), Count - 1)];
}


App * App::s_instance = nullptr;


App::App()
  : m_theme(&Themes::Midnight)
{
  s_instance = this;
  m_animations.reserve(16);
}


App::~App()
{
  for (auto w : m_trash)
    delete w;
  m_trash.clear();
  // first the page: its controls may close what they have opened
  delete m_page;
  while (!m_layers.empty()) {
    auto l = m_layers.back().layer;
    m_layers.pop_back();
    delete l;
  }
  s_instance = nullptr;
}


void App::setOutput(Output * output)
{
  m_output = output;
  m_width  = output->width();
  m_height = output->height();
  m_scale  = output->scale();
  m_task   = output->currentTask();      // until run() the page belongs to the task that builds it
  m_fonts[(int) TextStyle::Body]   = &findFont(FontFamily::Text,   dp(15));
  m_fonts[(int) TextStyle::Small]  = &findFont(FontFamily::Text,   dp(13));
  m_fonts[(int) TextStyle::Strong] = &findFont(FontFamily::Bold,   dp(15));
  m_fonts[(int) TextStyle::Title]  = &findFont(FontFamily::Bold,   dp(21));
  m_fonts[(int) TextStyle::Huge]   = &findFont(FontFamily::Digits, dp(44));
  setTheme(*m_theme);
}


Page & App::page()
{
  if (!m_page)
    m_page = new Page;
  return *m_page;
}


// 0..255
static int luminance(uint32_t c)
{
  return (((c >> 16) & 255) * 54 + ((c >> 8) & 255) * 183 + (c & 255) * 19) >> 8;
}


RGB565 App::textOn(RGB565 c)
{
  return (c >> 11) * 2 * 54 + ((c >> 5) & 63) * 183 + (c & 31) * 2 * 19 > 120 * 64 ? 0x0000 : 0xffff;
}


RGB565 App::shadowColor() const
{
  return m_theme->shadow.glow ? color(Role::Accent) : rgb(m_theme->shadow.color);
}


// colors between the old theme (0) and the new one (32)
void App::mixColors(int k)
{
  for (int i = 0; i < (int) Role::Count; ++i)
    m_colors[i] = mix(m_oldColors[i], m_newColors[i], k);
}


void App::setTheme(Theme const & theme, uint32_t accent)
{
  m_theme = &theme;
  if (!m_output)
    return;
  auto palette = m_output->isVGA() ? theme.vga : theme.tft;
  if (accent != ThemeAccent) {
    accent &= 0xffffff;
    bool light = luminance(palette.colors[(int) Role::Card]) > 127;
    palette.colors[(int) Role::Accent]   = accent;
    palette.colors[(int) Role::OnAccent] = luminance(accent) > 120 ? 0x000000 : 0xffffff;
    // other end of the gradients: the same color, nearer to the text
    uint32_t second = 0;
    for (int i = 0; i < 24; i += 8) {
      int c = (accent >> i) & 255;
      second |= (uint32_t) (light ? c * 5 / 8 : c + (255 - c) / 2) << i;
    }
    palette.colors[(int) Role::Accent2] = second;
    if (m_output->isVGA())
      for (auto r : { Role::Accent, Role::Accent2 }) {
        int v = VGAQuantizer::pack(rgb(palette.colors[(int) r]));
        palette.colors[(int) r] = (v & 3) * 0x550000 + ((v >> 2) & 3) * 0x5500 + (v >> 4) * 0x55;
      }
  }
  for (int i = 0; i < (int) Role::Count; ++i) {
    m_oldColors[i] = m_colors[i];
    m_newColors[i] = rgb(palette.colors[i]);
  }
  // a VGA changes its 16 colors at once
  m_themeTime = m_drawn && !m_output->isVGA() ? 0 : 1;
  mixColors(m_themeTime < 1 ? 0 : 32);
  m_spread = maxOf(dp(3) + 1, dp(theme.shadow.blur) + dp(theme.shadow.offset));

  updatePalette();
  addDirty(Area(0, 0, m_width, m_height));
}


void App::setExtraColors(std::vector<uint32_t> colors)
{
  m_extraColors = std::move(colors);
  if (isVGA()) {
    updatePalette();
    addDirty(Area(0, 0, m_width, m_height));
  }
}


void App::useManyColors(bool value)
{
  bool before = m_manyColors > 0;
  m_manyColors += value ? 1 : -1;
  if (before != (m_manyColors > 0) && isVGA()) {
    updatePalette();
    addDirty(Area(0, 0, m_width, m_height));
  }
}


void App::updatePalette()
{
  if (!m_output->isVGA())
    return;
  // the colors of the theme, then the ones between them (antialiasing, gradients)
  static const Role PAIRS[][2] = {
    { Role::Accent2, Role::Accent }, { Role::Card, Role::Text }, { Role::Accent, Role::OnAccent }, { Role::Card, Role::Accent },
    { Role::Background, Role::Text }, { Role::Card, Role::Accent2 }, { Role::Background, Role::Card }, { Role::Raised, Role::Text },
    { Role::Card, Role::Dim },
  };
  uint8_t colors[16];
  int count = 0;
  auto add = [&] (RGB565 c) {
    auto v = VGAQuantizer::pack(c);
    if (count < 16 && !memchr(colors, v, count))
      colors[count++] = v;
  };
  for (auto c : m_colors)
    add(c);
  for (auto c : m_extraColors)
    add(rgb(c));
  if (m_manyColors > 0)
    for (uint32_t c : { 0x000000, 0xffffff, 0xff0000, 0x00ff00, 0x0000ff, 0xffff00, 0xff00ff, 0x00ffff })
      add(rgb(c));
  for (int k : { 16, 8, 24 })
    for (auto & p : PAIRS)
      add(mix(color(p[0]), color(p[1]), k));
  while (count < 16) {
    colors[count] = colors[0];
    ++count;
  }
  m_output->setPalette(colors, count);
}


void App::forget(Widget * w)
{
  if (m_scroller == w) {
    addDirty(Area(0, 0, m_width, m_height));
    m_scroller     = nullptr;
    m_scrollRedraw = true;
  }
  if (m_editor == w) {
    m_editor = nullptr;
    edit(nullptr);
  }
  if (m_insetScroll == w)
    m_insetScroll = nullptr;
  if (m_insetLayer == w)
    m_insetLayer = nullptr;
  if (m_keyboard == w)
    m_keyboard = nullptr;
  std::replace(m_animations.begin(), m_animations.end(), w, (Widget *) nullptr);
  auto drop = [w] (Widget * & p) { if (p == w) p = nullptr; };
  for (auto & f : m_fingers) {
    if (f.ends == w)
      f.ends = nullptr;
    drop(f.target);
    drop(f.tapped);
    drop(f.longer);
    drop(f.swiper);
    if (f.scroller == w) {
      f.scroller  = nullptr;
      f.scrolling = false;
    }
    if (f.pager == w) {
      f.pager  = nullptr;
      f.paging = false;
    }
  }
  for (auto & o : m_layers)
    drop(o.focus);
  drop(m_hover);
  drop(m_focus);
  drop(m_lastTapped);
}


// a widget leaves the page: nothing that is going on may use it or its children any more
void App::detach(Widget * w)
{
  auto inside = [w] (Widget * p) { return p && p->isInside(w); };
  auto drop   = [&] (Widget * & p) { if (inside(p)) p = nullptr; };
  if (m_editor && m_editor->isInside(w))
    edit(nullptr);
  if (inside(m_scroller)) {
    addDirty(Area(0, 0, m_width, m_height));
    m_scroller     = nullptr;
    m_scrollDY     = 0;
    m_scrollRedraw = true;
  }
  for (auto & f : m_fingers) {
    drop(f.target);
    drop(f.tapped);
    drop(f.longer);
    drop(f.swiper);
    if (inside(f.scroller)) {
      f.scroller  = nullptr;
      f.scrolling = false;
    }
    if (inside(f.pager)) {
      f.pager  = nullptr;
      f.paging = false;
    }
  }
  for (auto & o : m_layers)
    drop(o.focus);
  if (inside(m_hover))
    hideTip();
  drop(m_hover);
  drop(m_focus);
  drop(m_lastTapped);
  m_trash.push_back(w);
}


void App::invalidate(Widget * root, Area const & area)
{
  if (root == m_page)
    addDirty(area);
  else
    for (auto & o : m_layers)
      if (root == o.layer)
        addDirty(area);
}


// adds an area to draw: near areas are joined, when this doesn't add many pixels
void App::addDirty(Area area)
{
  if (!m_output)
    return;
  area = area.clipped(Area(0, 0, m_width, m_height));
  if (area.empty())
    return;
  auto g = m_output->grid();
  int right  = minOf((area.right() + g.w - 1) / g.w * g.w, m_width);
  int bottom = minOf((area.bottom() + g.h - 1) / g.h * g.h, m_height);
  area.x = area.x / g.w * g.w;
  area.y = area.y / g.h * g.h;
  area.w = right - area.x;
  area.h = bottom - area.y;
  auto pixels = [] (Area const & a) { return a.w * a.h; };
  for (int i = 0; i < m_dirtyCount; ) {
    auto j = area.joined(m_dirty[i]);
    if (pixels(j) <= (pixels(area) + pixels(m_dirty[i])) * 5 / 4) {
      area       = j;
      m_dirty[i] = m_dirty[--m_dirtyCount];
      i = 0;
    } else
      ++i;
  }
  if (m_dirtyCount == MaxDirty) {
    int best = 0, bestCost = INT32_MAX;
    for (int i = 0; i < MaxDirty; ++i) {
      int cost = pixels(area.joined(m_dirty[i])) - pixels(m_dirty[i]);
      if (cost < bestCost) {
        bestCost = cost;
        best     = i;
      }
    }
    m_dirty[best] = m_dirty[best].joined(area);
  } else
    m_dirty[m_dirtyCount++] = area;
}


// true when the rows of a container can be moved by the display: nothing else is drawn in its area
bool App::rowsFree(Scroll * s, Area const & region)
{
  if (!s->plain() || !m_layers.empty())
    return false;
  for (Widget * w = s; w->m_parent; w = w->m_parent) {
    auto parent = w->m_parent;
    if (parent->asScroll() && parent->asScroll()->m_bar > 0)
      return false;
    for (auto next = w->m_next; next; next = next->m_next)
      if (next->m_visible && next->screenArea().inset(next->clipsChildren() ? -next->overflow() : -m_spread).touches(region))
        return false;
  }
  auto f = focus();
  return !f || !f->shown() || f->isInside(s) || !f->screenArea().inset(-m_spread).touches(region);
}


// the content of a container moved by dy pixels. When the display can move its rows only what appears is drawn
void App::scrolled(Scroll * s, int dy)
{
  if (!s->shown())
    return;
  auto region = s->screenArea().clipped(Area(0, 0, m_width, m_height));
  bool reversed = m_scroller && (m_scrollDY > 0) != (dy > 0);
  if (m_scrollRedraw || (m_scroller && m_scroller != s) || reversed || !m_output || !m_output->canScroll(region) || !rowsFree(s, region)) {
    // "reversed": what has changed while it was out of the screen may be visible again
    if (m_scroller)
      addDirty(m_scroller->screenArea());
    m_scroller     = nullptr;
    m_scrollDY     = 0;
    m_scrollRedraw = true;
    addDirty(region);
    return;
  }
  m_scroller  = s;
  m_scrollDY += dy;
  // what had to be drawn has moved too
  Area old[MaxDirty];
  int  count = m_dirtyCount;
  for (int i = 0; i < count; ++i)
    old[i] = m_dirty[i];
  m_dirtyCount = 0;
  for (int i = 0; i < count; ++i) {
    addDirty(old[i].clipped(region).moved(0, dy).clipped(region));
    if (!region.contains(old[i]))
      addDirty(old[i]);
  }
}


// movement of the rows for this frame, and the areas that it uncovers
Motion App::takeMotion()
{
  Motion m;
  auto s = m_scroller;
  if (s) {
    m.region = s->screenArea().clipped(Area(0, 0, m_width, m_height));
    m.dy     = m_scrollDY;
    if (abs(m.dy) >= m.region.h) {
      addDirty(m.region);
      m.dy = 0;
    } else {
      auto r = m.region;
      addDirty(m.dy > 0 ? Area(r.x, r.y, r.w, m.dy) : Area(r.x, r.bottom() + m.dy, r.w, -m.dy));
      // what is drawn over the content hasn't moved: scroll bar and mouse pointer
      auto origin = s->screenArea();
      addDirty(s->m_drawnThumb.moved(origin.x, origin.y + m.dy).clipped(r));
      if (s->m_bar > 0)
        addDirty(s->thumb().moved(origin.x, origin.y));
      addDirty(m_drawnPointer.clipped(r).moved(0, m.dy).clipped(r));
      if (m_pointerVisible)
        addDirty(pointerArea());
    }
  }
  m_scroller     = nullptr;
  m_scrollDY     = 0;
  m_scrollRedraw = false;
  return m;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// input


// nearest widget that receives the touch. x, y = coordinates of the parent of w
Widget * App::findWidget(Widget * w, int x, int y, int reach, int * best)
{
  if (!w->m_visible || !w->m_enabled)
    return nullptr;
  x -= w->m_area.x;
  y -= w->m_area.y;
  if (w->rectDistance(x, y) > reach)
    return nullptr;
  Widget * found = nullptr;
  int d = w->touchDistance(x, y);
  if (d < 0 && w->rectDistance(x, y) == 0) {
    // with a gesture, or scrolling: they give way to the controls inside them, also to the ones near the finger
    if (w->m_gestures)
      d = maxOf(reach - 1, 0);
    else if ((w->asScroll() && w->asScroll()->maxPosition() > 0) || (w->asPager() && w->asPager()->count() > 1))
      d = reach;
  }
  // "=": the last one is drawn over the others
  if (d >= 0 && d <= reach && d <= *best) {
    *best = d;
    found = w;
  }
  for (auto c = w->m_child; c; c = c->m_next) {
    auto f = findWidget(c, x, y - w->childrenOffset(), reach, best);
    if (f)
      found = f;
  }
  return found;
}


static constexpr int LONG_PRESS_MS = 500;
static constexpr int DOUBLE_TAP_MS = 300;


enum { TapGesture, LongGesture, SwipeGesture };


// the widget or the nearest of its containers with a gesture
Widget * App::withGesture(Widget * w, int kind)
{
  for (; w; w = w->m_parent) {
    auto g = w->m_gestures;
    if (g && (kind == TapGesture ? g->tap || g->doubleTap : kind == LongGesture ? g->longPress || !g->tip.empty() : (bool) g->swipe))
      return w;
  }
  return nullptr;
}


// the finger has been still long enough: from now on it doesn't do anything else
void App::longPressed(Finger & f)
{
  auto target = f.target;
  auto longer = f.longer;
  m_eventX = f.x;
  m_eventY = f.y;
  f = Finger();
  if (target)
    target->canceled();
  if (auto callback = longer->m_gestures->longPress)
    callback();
  else
    showTip(longer);
}


// returns true while a finger may become a long press
bool App::checkLongPress()
{
  bool waiting = false;
  for (auto & f : m_fingers)
    if (f.active && f.longer) {
      if ((int) (m_time - f.start) >= LONG_PRESS_MS)
        longPressed(f);
      else
        waiting = true;
    }
  return waiting;
}


void App::contextClick(int x, int y)
{
  m_eventX = x;
  m_eventY = y;
  auto w = withGesture(hitTest(x, y, dp(12)), LongGesture);
  if (!w)
    return;
  if (auto callback = w->m_gestures->longPress)
    callback();
  else
    showTip(w);
}


void App::touch(int finger, TouchAction action, int x, int y, uint32_t timeMS)
{
  if (finger < 0 || finger >= Fingers || !m_page)
    return;
  auto & f = m_fingers[finger];
  m_finger = finger;
  m_eventX = x;
  m_eventY = y;

  // coordinates of the target
  auto local = [&] (int & lx, int & ly) {
    auto a = f.target->screenArea();
    lx = x - a.x;
    ly = y - a.y;
  };
  int lx, ly;

  switch (action) {

    case TouchAction::Down: {
      // the end of the previous touch has been lost
      if (f.active && f.target)
        f.target->canceled();
      f = Finger();
      f.active = true;
      f.startX = f.x = x;
      f.startY = f.y = y;
      f.time   = f.start = timeMS;
      changeFocus(m_focus, false);
      hideTip();
      auto hit = hitTest(x, y, dp(12));
      auto root = inputRoot();
      f.target = hit;
      // only the widget under the finger: a tap on a button of a card is not a tap on the card
      f.tapped = withGesture(hit, TapGesture) == hit ? hit : nullptr;
      f.swiper = withGesture(hit ? hit : root, SwipeGesture);
      f.longer = withGesture(hit ? hit : root, LongGesture);
      if (f.longer != hit && hit && hit->dragKind() != Drag::None)
        f.longer = nullptr;       // a slider may be held
      // a control works with one finger
      for (auto & o : m_fingers)
        if (f.target && &o != &f && o.active && o.target == f.target && !f.target->manyFingers()) {
          if (f.target->nextFinger()) {
            o.target = nullptr;
            auto a = f.target->screenArea();
            f.target->released(o.x - a.x, o.y - a.y);
          } else
            f.target = nullptr;
        }
      f.ends = m_editor && hit != m_editor && !(hit && hit->keepsEditing()) ? m_editor : nullptr;
      // the innermost containers that move
      for (Widget * w = hit ? hit : root; w; w = w->m_parent) {
        auto s = w->asScroll();
        if (s && !f.scroller && s->maxPosition() > 0)
          f.scroller = s;
        auto p = w->asPager();
        if (p && !f.pager && p->count() > 1)
          f.pager = p;
      }
      for (auto & o : m_fingers)
        if (&o != &f && o.active && o.pager == f.pager)
          f.pager = nullptr;
      if (f.swiper && f.pager && f.pager->isInside(f.swiper))
        f.swiper = nullptr;
      // a finger stops the pages while they slide. Almost arrived: it's already for what the page contains
      if (f.pager && f.pager->moving() && !f.pager->finish()) {
        f.pager->hold();
        f.paging   = true;
        f.target   = f.tapped = f.longer = f.swiper = nullptr;
        f.scroller = nullptr;
      }
      for (auto & o : m_fingers)
        if (&o != &f && o.active && o.scrolling && o.scroller == f.scroller)
          f.scroller = nullptr;
      if (f.scroller && f.scroller->moving()) {
        // the finger stops the page
        f.scroller->hold();
        f.scrolling = true;
        f.target    = f.tapped = f.longer = f.swiper = nullptr;
      }
      if (f.target) {
        // the focus of the keyboard starts again from here
        if (f.target->focusable())
          m_focus = f.target;
        local(lx, ly);
        f.target->pressed(lx, ly);
      }
      break;
    }

    case TouchAction::Move: {
      if (!f.active)
        return;
      int dx = x - f.x, dy = y - f.y;
      int dt = maxOf(timeMS - f.time, 1);
      f.speed  += (dy * 1000.0f / dt - f.speed) * .5f;
      f.speedX += (dx * 1000.0f / dt - f.speedX) * .5f;
      f.x    = x;
      f.y    = y;
      f.time = timeMS;
      if (f.scrolling) {
        if (f.scroller)
          f.scroller->dragBy(dy);
        return;
      }
      if (f.paging) {
        if (f.pager)
          f.pager->dragBy(dx);
        return;
      }
      int tx = abs(x - f.startX), ty = abs(y - f.startY);
      auto kind = f.target ? f.target->dragKind() : Drag::None;
      if (maxOf(tx, ty) > dp(7))
        f.tapped = f.longer = nullptr;
      if (f.swiping)
        return;
      if (f.swiper && kind == Drag::None && ((tx > dp(12) && tx > ty * 3 / 2) || (!f.scroller && ty > dp(12) && ty > tx * 3 / 2))) {
        f.swiping = true;
        if (f.target) {
          auto target = f.target;
          f.target = nullptr;
          target->canceled();
        }
        return;
      }
      if (f.pager && tx > dp(10) && tx > ty * 3 / 2 && kind != Drag::Horizontal && kind != Drag::Any && !(f.target && f.target->dragging())) {
        if (f.target)
          f.target->canceled();
        f.target = nullptr;
        // at the end of the inner pages the outer ones move
        for (Widget * w = f.pager; w; w = w->m_parent)
          if (auto p = w->asPager(); p && p->canMove(x - f.startX)) {
            f.pager = p;
            break;
          }
        f.paging = true;
        f.pager->hold();
        f.pager->dragBy(x - f.startX);
        return;
      }
      if (f.scroller && ty > dp(7) && ty > tx && kind != Drag::Vertical && kind != Drag::Any && !(f.target && f.target->dragging())) {
        if (f.target)
          f.target->canceled();
        f.target    = nullptr;
        f.scrolling = true;
        f.scroller->hold();
        f.scroller->dragBy(dy);
        return;
      }
      if (f.target) {
        local(lx, ly);
        f.target->moved(lx, ly);
      }
      break;
    }

    case TouchAction::Up: {
      if (!f.active)
        return;
      auto target   = f.target;
      auto scroller = f.scrolling ? f.scroller : nullptr;
      auto pager    = f.paging ? f.pager : nullptr;
      float speedX  = (int) (timeMS - f.time) > 60 ? 0 : f.speedX;
      auto swiper   = f.swiping ? f.swiper : nullptr;
      auto tapped   = f.tapped;
      auto ends     = scroller || pager || swiper ? nullptr : f.ends;
      int  dx = x - f.startX, dy = y - f.startY;
      float speed   = (int) (timeMS - f.time) > 60 ? 0 : f.speed;
      if (target)
        local(lx, ly);
      f = Finger();
      if (scroller)
        scroller->drop(speed);
      if (pager)
        pager->drop(speedX);
      bool second = tapped && tapped == m_lastTapped && (int) (timeMS - m_lastTapTime) < DOUBLE_TAP_MS;
      m_lastTapped  = second ? nullptr : tapped;
      m_lastTapTime = timeMS;
      // the application may change everything in these calls: removed widgets live until the next frame
      if (target)
        target->released(lx, ly);
      if (tapped) {
        auto tap = tapped->m_gestures->tap, doubleTap = tapped->m_gestures->doubleTap;
        if (tap)
          tap();
        if (second && doubleTap)
          doubleTap();
      }
      if (swiper && maxOf(abs(dx), abs(dy)) >= dp(36)) {
        auto swipe = swiper->m_gestures->swipe;
        swipe(abs(dx) > abs(dy) ? (dx < 0 ? Swipe::Left : Swipe::Right) : (dy < 0 ? Swipe::Up : Swipe::Down));
      }
      // a tap elsewhere, which hasn't started to edit another field
      if (ends && ends == m_editor)
        edit(nullptr);
      break;
    }

  }
}


Area App::pointerArea() const
{
  return Area(m_pointerX, m_pointerY, Painter::PointerWidth, Painter::PointerHeight);
}


void App::movePointer(int x, int y)
{
  if (m_pointerVisible)
    addDirty(pointerArea());
  m_pointerVisible = true;
  m_pointerX = x;
  m_pointerY = y;
  addDirty(pointerArea());
  // a control keeps the light while the button is down
  if (!m_fingers[0].active) {
    auto w = hitTest(x, y, 0);
    setHover(w && w->focusable() ? w : nullptr);
  }
}


void App::hidePointer()
{
  if (m_pointerVisible) {
    addDirty(pointerArea());
    m_pointerVisible = false;
  }
  setHover(nullptr);
}


void App::setHover(Widget * w)
{
  if (w == m_hover)
    return;
  auto old = m_hover;
  m_hover = w;
  hideTip();
  if (w && w->m_gestures && !w->m_gestures->tip.empty())
    m_tipTimer = after(600, [this] { if (m_hover) showTip(m_hover); });
  if (old) {
    old->m_hovered = false;
    old->hoverChanged();
  }
  if (w) {
    w->m_hovered = true;
    w->hoverChanged();
  }
}


void App::wheel(int x, int y, int delta)
{
  m_eventX = x;
  m_eventY = y;
  hideTip();
  Widget * w = hitTest(x, y, dp(12));
  if (!w)
    w = inputRoot();
  for (; w; w = w->m_parent) {
    if (w->active() && w->wheelTurned(delta))
      return;
    auto s = w->asScroll();
    if (s && s->maxPosition() > 0) {
      s->wheel(delta * dp(48));
      return;
    }
  }
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// keyboard


void App::changeFocus(Widget * w, bool visible)
{
  visible = visible && w;
  if (w == m_focus && visible == m_focusVisible)
    return;
  auto old = focus();
  if (old) {
    old->invalidate();           // the line too: the focus is still there
    if (m_enterDown) {
      m_enterDown = false;
      old->canceled();
    }
  }
  m_focus        = w;
  m_focusVisible = visible;
  if (visible) {
    w->invalidate();
    for (auto p = w->m_parent; p; p = p->m_parent)
      if (auto s = p->asScroll())
        s->reveal(*w);
    edit(w->asTextField(), false);
  }
}


// the controls that may have the focus, in the order of the page
void App::collectFocusable(Widget * w, std::vector<Widget *> & list)
{
  if (!w->m_visible || !w->m_enabled)
    return;
  if (w->focusable())
    list.push_back(w);
  for (auto c = w->m_child; c; c = c->m_next)
    collectFocusable(c, list);
}


Widget * App::nextFocus(Key key)
{
  std::vector<Widget *> list;
  collectFocusable(inputRoot(), list);
  if (list.empty())
    return nullptr;
  auto current = std::find(list.begin(), list.end(), m_focus);
  if (current == list.end())
    return list.front();
  int index = current - list.begin(), count = list.size();
  if (key == Key::Tab)
    return list[(index + 1) % count];
  if (key == Key::BackTab)
    return list[(index + count - 1) % count];

  // arrows: the nearest one in that direction, better when it is in front of the current one
  auto a = m_focus->screenArea();
  Widget * best = nullptr;
  int bestCost = INT32_MAX;
  for (auto w : list) {
    if (w == m_focus)
      continue;
    auto b = w->screenArea();
    int distance, side;
    if (key == Key::Left || key == Key::Right) {
      distance = key == Key::Right ? b.x - a.right() : a.x - b.right();
      side     = maxOf(maxOf(b.y - a.bottom(), a.y - b.bottom()), 0);
    } else {
      distance = key == Key::Down ? b.y - a.bottom() : a.y - b.bottom();
      side     = maxOf(maxOf(b.x - a.right(), a.x - b.right()), 0);
    }
    if (distance < 0)
      continue;
    int center = key == Key::Left || key == Key::Right ? abs(2 * b.y + b.h - 2 * a.y - a.h) : abs(2 * b.x + b.w - 2 * a.x - a.w);
    int cost = distance * 4 + side * 8 + center / 4;
    if (cost < bestCost) {
      bestCost = cost;
      best     = w;
    }
  }
  return best;
}


// container moved by the keys
Scroll * App::keyScroller()
{
  auto root = inputRoot();
  if (m_focus && m_focus->shown() && m_focus->isInside(root))
    for (auto w = m_focus; w; w = w->m_parent)
      if (w->asScroll() && w->asScroll()->maxPosition() > 0)
        return w->asScroll();
  // the first one on the screen
  std::vector<Widget *> list = { root };
  for (size_t i = 0; i < list.size(); ++i) {
    auto w = list[i];
    if (w->asScroll() && w->asScroll()->maxPosition() > 0)
      return w->asScroll();
    for (auto c = w->m_child; c; c = c->m_next)
      if (c->m_visible)
        list.push_back(c);
  }
  return nullptr;
}


void App::type(char const * text)
{
  if (m_editor && m_editor->isInside(inputRoot())) {
    hideKeyboard();
    m_editor->insert(text);
  }
}


bool App::shortcut(KeyPress const & press)
{
  if (!m_page || !m_onKey || isModal())
    return false;
  bool function = press.key >= Key::F1;
  if (!function && m_editor && m_editor->isInside(inputRoot()))
    return false;
  // the callback may replace itself
  auto callback = m_onKey;
  return callback(press);
}


void App::keyUp(KeyPress const & press)
{
  if (auto callback = m_onKeyUp)
    callback(press);
}


void App::key(Key key, bool down, bool shift)
{
  if (!m_page)
    return;

  if (down && m_editor && m_editor->isInside(inputRoot())) {
    hideKeyboard();
    if (key == Key::Escape) {
      edit(nullptr);
      changeFocus(m_focus, false);
      return;
    }
    if (m_editor->editKey(key, shift))
      return;
  }
  if (key >= Key::Backspace)
    return;

  // the callbacks may remove the control
  auto current = focus();

  if (key == Key::Enter && !down) {
    if (m_enterDown) {
      m_enterDown = false;
      if (current)
        current->keyReleased(key);
    }
    return;
  }
  if (!down || (key == Key::Enter && m_enterDown))
    return;

  switch (key) {

    case Key::Escape:
      hideTip();
      if (auto layer = topModal()) {
        if (layer->m_dismissable)
          layer->close();
      } else if (current)
        changeFocus(m_focus, false);
      else if (m_onBack) {
        auto callback = m_onBack;
        callback();
      }
      return;

    case Key::PageUp:
    case Key::PageDown:
    case Key::Home:
    case Key::End:
      if (auto s = keyScroller()) {
        int step = s->area().h * 3 / 4;
        if (key == Key::Home || key == Key::End)
          s->scrollTo(key == Key::Home ? 0 : s->maxPosition());
        else
          s->wheel(key == Key::PageUp ? -step : step);
      }
      return;

    default:
      break;
  }

  // from a field chosen with the mouse or the finger the keys go on at once
  if (!current && m_editor && m_editor->isInside(inputRoot()))
    current = m_focus = m_editor;

  if (!current) {
    // the first key only shows where the focus is
    std::vector<Widget *> list;
    collectFocusable(inputRoot(), list);
    bool valid = m_focus && std::find(list.begin(), list.end(), m_focus) != list.end();
    if (valid)
      changeFocus(m_focus, true);
    else if (!list.empty())
      changeFocus(list.front(), true);
    return;
  }

  if (!current->active() || !current->shown()) {
    changeFocus(nextFocus(Key::Tab), true);
    return;
  }

  if (key == Key::Enter)
    m_enterDown = true;
  if (key != Key::Tab && key != Key::BackTab && current->keyPressed(key))
    return;
  if (key == Key::Enter)
    return;
  if (auto w = nextFocus(key))
    changeFocus(w, true);
  else if (key == Key::Up || key == Key::Down) {
    if (auto s = keyScroller())
      s->wheel(key == Key::Up ? -dp(48) : dp(48));
  }
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// editing of the texts


void App::setKeyboards(std::vector<KeyboardLayout const *> layouts)
{
  m_keyboards = std::move(layouts);
  m_language  = nullptr;
}


void App::hideKeyboard()
{
  if (m_keyboard) {
    auto k = m_keyboard;
    m_keyboard    = nullptr;
    m_placeEditor = true;
    k->close();
    requestLayout();
  }
}


void App::edit(TextField * field, bool keyboard)
{
  auto old = m_editor;
  if (field != old) {
    m_editor = field;
    stop(m_caretTimer);
    m_caretTimer = 0;
    if (old)
      old->setEditing(false);
    if (field) {
      m_focus = field;
      field->setEditing(true);
      m_caretTimer = every(500, [this] { if (m_editor) m_editor->blink(); });
    }
  }
  if (field && keyboard && !m_physicalKeyboard) {
    if (!m_keyboard) {
      m_keyboard = new KeyboardLayer;
      addLayer(m_keyboard);
    }
    m_keyboard->keyboard().setLayouts(field->keyboards(m_keyboards), m_language);
    m_placeEditor = true;
    requestLayout();
  } else
    hideKeyboard();
}


// Enter in a field: the next one of the page or of the dialog
bool App::editNext()
{
  std::vector<Widget *> list;
  collectFocusable(inputRoot(), list);
  auto i = std::find(list.begin(), list.end(), (Widget *) m_editor);
  while (i != list.end() && ++i != list.end())
    if (auto f = (*i)->asTextField()) {
      if (m_focusVisible)
        changeFocus(f, true);
      else
        edit(f, m_keyboard);
      return true;
    }
  return false;
}


// makes room for the keyboard, after the layout
void App::placeEditor()
{
  m_placeEditor = false;
  Scroll * scroll = nullptr;
  Layer *  layer  = nullptr;
  int      height = m_keyboard ? m_keyboard->keyboardHeight() : 0;
  if (height) {
    Widget * root = m_editor;
    for (Widget * w = m_editor; w; w = w->m_parent) {
      if (!scroll)
        scroll = w->asScroll();
      root = w;
    }
    if (root != m_page) {
      for (auto & o : m_layers)
        if (o.layer == root)
          layer = o.layer;
      scroll = nullptr;
    }
  }
  if (m_insetScroll && m_insetScroll != scroll)
    m_insetScroll->setInset(0);
  if (m_insetLayer && m_insetLayer != layer) {
    m_insetLayer->m_inset = 0;
    m_insetLayer->layout();
  }
  m_insetScroll = scroll;
  m_insetLayer  = layer;
  if (scroll) {
    scroll->setInset(maxOf(scroll->screenArea().bottom() - (m_height - height), 0));
    scroll->reveal(*m_editor);
  }
  if (layer) {
    layer->m_inset = height;
    layer->layout();
    layer->m_panel->reveal(*m_editor);
  }
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// over the page


Layer * App::topModal() const
{
  for (int i = (int) m_layers.size() - 1; i >= 0; --i)
    if (m_layers[i].layer->m_modal && !m_layers[i].layer->m_closing)
      return m_layers[i].layer;
  return nullptr;
}


Widget * App::inputRoot() const
{
  auto l = topModal();
  return l ? (Widget *) l : m_page;
}


Widget * App::hitTest(int x, int y, int reach)
{
  int best = INT32_MAX;
  for (int i = (int) m_layers.size() - 1; i >= 0; --i) {
    auto l = m_layers[i].layer;
    if (l->m_closing || l->m_passive)
      continue;
    auto w = findWidget(l, x, y, reach, &best);
    if (w || l->m_modal)
      return w;
  }
  return m_page ? findWidget(m_page, x, y, reach, &best) : nullptr;
}


void App::cancelFingers()
{
  for (auto & f : m_fingers) {
    auto old = f;
    f = Finger();
    if (old.target)
      old.target->canceled();
    if (old.scrolling && old.scroller)
      old.scroller->drop(0);
    if (old.paging && old.pager)
      old.pager->drop(0);
  }
}


void App::addLayer(Layer * layer)
{
  page();
  layer->m_area = Area(0, 0, m_width, m_height);
  if (layer->m_modal) {
    bool keyboard = m_focusVisible;
    if (!m_keepEditing)
      edit(nullptr);
    cancelFingers();
    setHover(nullptr);
    m_layers.push_back({ layer, m_focus });
    changeFocus(nullptr, false);
    m_focusLayer = keyboard ? layer : nullptr;
  } else
    m_layers.push_back({ layer, nullptr });
  layer->startAnimation();
  layer->invalidateAll();
  requestLayout();
}


// the input goes back to what is under the layer
void App::layerClosing(Layer * layer)
{
  hideTip();
  if (m_editor && m_editor->isInside(layer))
    edit(nullptr);
  if (m_focusLayer == layer)
    m_focusLayer = nullptr;
  if (!layer->m_modal)
    return;
  for (auto & f : m_fingers)
    if (f.active && f.target && f.target->isInside(layer))
      cancelFingers();
  setHover(nullptr);
  for (auto & o : m_layers)
    if (o.layer == layer && (!m_focus || m_focus->isInside(layer)))
      changeFocus(o.focus, m_focusVisible);
}


void App::removeLayer(Layer * layer)
{
  for (size_t i = 0; i < m_layers.size(); ++i)
    if (m_layers[i].layer == layer) {
      layer->m_panel->invalidate();
      m_layers.erase(m_layers.begin() + i);
      detach(layer);
      return;
    }
}


void App::toast(char const * text, int ms, char const * action, std::function<void()> onAction)
{
  if (m_toast)
    m_toast->close();
  auto & t = show<Toast>(text, action, std::move(onAction));
  m_toast  = &t;
  t.m_gone = [this, &t] { if (m_toast == &t) m_toast = nullptr; };
  t.m_timer = after(ms, [&t] { t.close(); });
}


void App::showTip(Widget * w)
{
  hideTip();
  auto & t = show<Tooltip>(w->m_gestures->tip.c_str(), w->screenArea());
  m_tip    = &t;
  t.m_gone = [this, &t] { if (m_tip == &t) m_tip = nullptr; };
  t.m_timer = after(2500, [&t] { t.close(); });
}


void App::hideTip()
{
  if (m_tipTimer)
    stop(m_tipTimer);
  m_tipTimer = 0;
  if (m_tip) {
    auto t = m_tip;
    m_tip = nullptr;
    t->close();
  }
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// timers and animations


int App::every(int ms, std::function<void()> function)
{
  m_timers.push_back({ m_nextId, (uint32_t) maxOf(ms, 1), 0, false, false, std::move(function) });
  return m_nextId++;
}


int App::after(int ms, std::function<void()> function)
{
  m_timers.push_back({ m_nextId, (uint32_t) maxOf(ms, 1), 0, false, true, std::move(function) });
  return m_nextId++;
}


int App::animate(int ms, std::function<void(float)> step, Ease ease, std::function<void()> end)
{
  m_tweens.push_back({ m_nextId, ease, maxOf(ms, 1) * .001f, 0, std::move(step), std::move(end) });
  return m_nextId++;
}


void App::stop(int id)
{
  // erased later: the lists may be in use
  for (auto & t : m_timers)
    if (t.id == id)
      t.id = 0;
  for (auto & t : m_tweens)
    if (t.id == id)
      t.id = 0;
}


void App::runTimers()
{
  // a function may add or stop timers
  for (size_t i = 0, count = m_timers.size(); i < count; ++i) {
    auto & t = m_timers[i];
    if (!t.id)
      continue;
    if (!t.started) {
      t.started = true;
      t.next    = m_time + t.period;
    } else if ((int32_t) (m_time - t.next) >= 0) {
      t.next += t.period;
      if ((int32_t) (m_time - t.next) >= 0)
        t.next = m_time + t.period;      // late: the lost calls are not repeated
      if (t.once)
        t.id = 0;
      auto function = t.function;
      function();
    }
  }
  m_timers.erase(std::remove_if(m_timers.begin(), m_timers.end(), [] (Timer const & t) { return !t.id; }), m_timers.end());
  // the new ones start now
  for (auto & t : m_timers)
    if (!t.started) {
      t.started = true;
      t.next    = m_time + t.period;
    }
}


int App::nextTimer() const
{
  int best = -1;
  for (auto & t : m_timers) {
    int ms = t.started ? maxOf((int32_t) (t.next - m_time), 0) : 0;
    if (best < 0 || ms < best)
      best = ms;
  }
  return best;
}


bool App::runTweens(float seconds)
{
  for (size_t i = 0, count = m_tweens.size(); i < count; ++i) {
    if (!m_tweens[i].id)
      continue;
    auto & t = m_tweens[i];
    t.time += seconds;
    float p = t.time >= t.duration ? 1 : t.time / t.duration;
    bool finished = p >= 1;
    switch (t.ease) {
      case Ease::Linear: break;
      case Ease::In:     p = p * p * p; break;
      case Ease::Out:    p = 1 - (1 - p) * (1 - p) * (1 - p); break;
      case Ease::InOut:  p = p * p * (3 - 2 * p); break;
    }
    auto step = t.step;
    if (step)
      step(p);                           // it may add animations: the vector moves
    if (finished && m_tweens[i].id) {
      m_tweens[i].id = 0;
      auto end = m_tweens[i].end;
      if (end)
        end();
    }
  }
  m_tweens.erase(std::remove_if(m_tweens.begin(), m_tweens.end(), [] (Tween const & t) { return !t.id; }), m_tweens.end());
  return !m_tweens.empty();
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// frames


bool App::frame(uint32_t timeMS)
{
  if (!m_output)
    return false;
  page();

  // after a pause the animations start from the first frame, not from the last one drawn before it
  float seconds = m_running ? minOf(timeMS - m_time, 100) * .001f : 0;
  m_time = timeMS;

  auto trash = std::move(m_trash);
  m_trash.clear();
  for (auto w : trash)
    delete w;

  bool delivered = deliverValues();
  runTimers();
  bool holding = checkLongPress();

  if (m_themeTime < 1) {
    m_themeTime = m_themeTime + seconds * 4;
    if (m_themeTime > 1)
      m_themeTime = 1;
    mixColors((int) (m_themeTime * 32));
    addDirty(Area(0, 0, m_width, m_height));
  }

  bool tweens = runTweens(seconds);

  // an animation may start others, or delete widgets (the entry becomes null)
  size_t count = m_animations.size();
  for (size_t i = 0; i < count; ++i) {
    auto w = m_animations[i];
    if (w && !w->animate(seconds) && m_animations[i]) {
      w->m_animating  = false;
      m_animations[i] = nullptr;
    }
  }
  m_animations.erase(std::remove(m_animations.begin(), m_animations.end(), (Widget *) nullptr), m_animations.end());
  m_running = !m_animations.empty() || tweens || holding || !delivered || m_themeTime < 1;

  if (m_layout) {
    m_layout = false;
    m_page->place(Area(0, 0, m_width, m_height));
    m_page->layout();      // draws again only what moves
    for (auto & o : m_layers) {
      o.layer->m_area = Area(0, 0, m_width, m_height);
      o.layer->layout();
    }
  }

  if (m_editor && (!m_editor->shown() || !m_editor->active()))
    edit(nullptr);
  if (m_placeEditor)
    placeEditor();

  if (m_focusLayer) {
    auto w = m_focusLayer->firstFocus();
    if (!w)
      w = nextFocus(Key::Tab);
    m_focusLayer = nullptr;
    changeFocus(w, true);
  }

  if (m_dirtyCount > 0 || m_scroller)
    render();

  // a control may start its animation when it is drawn
  m_running |= !m_animations.empty();
  return m_running;
}


void App::render()
{
  auto start = m_output->micros();
  auto motion = takeMotion();
  m_output->beginFrame(m_dirty, m_dirtyCount, motion);
  auto grid = m_output->grid();
  uint32_t drawTime = 0;
  for (int i = 0; i < m_dirtyCount; ++i) {
    auto const & a = m_dirty[i];
    for (int y = a.y; y < a.bottom(); ) {
      int  capacity;
      auto pixels = m_output->buffer(&capacity);
      Area strip(a.x, y, a.w, minOf(a.bottom() - y, capacity / a.w / grid.h * grid.h));
      auto t = m_output->micros();
      Painter painter(pixels, strip);
      // what is completely behind a panel is not drawn
      int first = (int) m_layers.size() - 1;
      while (first >= 0 && !m_layers[first].layer->solidArea().contains(strip))
        --first;
      if (first < 0)
        m_page->drawTree(painter);
      for (int i = maxOf(first, 0); i < (int) m_layers.size(); ++i)
        m_layers[i].layer->drawTree(painter);
      if (m_pointerVisible && pointerArea().touches(strip))
        painter.pointer(m_pointerX, m_pointerY);
      drawTime += m_output->micros() - t;
      m_output->push(strip, pixels);
      y += strip.h;
      m_stats.pixels += strip.w * strip.h;
      m_stats.strips += 1;
    }
  }
  m_dirtyCount   = 0;
  m_drawn        = true;
  m_drawnPointer = m_pointerVisible ? pointerArea() : Area();
  m_output->endFrame();
  uint32_t total = m_output->micros() - start;
  m_stats.frames += 1;
  m_stats.drawUS += drawTime;
  m_stats.sendUS += total - drawTime;
  if (total > m_stats.maxFrameUS)
    m_stats.maxFrameUS = total;
}


} } // end of namespaces
