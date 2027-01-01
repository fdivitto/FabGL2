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

#include "ftpanels.h"
#include "ftapp.h"


#pragma GCC optimize ("O2")


namespace fabgl {
namespace touch {


static inline int minOf(int a, int b)              { return a < b ? a : b; }
static inline int maxOf(int a, int b)              { return a > b ? a : b; }
static inline int limit(int v, int lo, int hi)     { return v > hi ? maxOf(hi, lo) : v < lo ? lo : v; }



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Pager


int Pager::count() const
{
  int n = 0;
  for (auto w = m_child; w; w = w->m_next)
    ++n;
  return n;
}


Size Pager::measure(int width)
{
  // it takes the free space: the height of its pages doesn't count
  return Size { width, dp(120) };
}


void Pager::layout()
{
  m_index = limit(m_index, 0, count() - 1);
  if (m_state == State::Idle)
    m_shown.jump(m_index);
  // the hidden pages are arranged when they appear
  for (auto w = m_child; w; w = w->m_next)
    w->m_visible = false;
  arrange();
}


void Pager::arrange()
{
  int const w = m_area.w, h = m_area.h - (m_dots ? dp(18) : 0);
  int i = 0;
  for (auto c = m_child; c; c = c->m_next, ++i) {
    int  x = (int) lroundf((i - m_shown.value) * w);
    bool visible = x > -w && x < w;
    if (visible) {
      bool changed = !c->m_visible || c->m_area.w != w || c->m_area.h != h;
      c->m_area    = Area(x, 0, w, h);
      c->m_visible = true;
      if (changed)
        c->layout();
    } else
      c->m_visible = false;
  }
}


void Pager::setIndex(int value, bool animated)
{
  if (value < 0 || value >= count() || value == m_index)
    return;
  m_index = value;
  if (m_state == State::Held)
    return;
  invalidate();
  if (animated && !app().isVGA() && shown()) {
    m_state = State::Free;
    // from far away: only the last page is crossed
    if (fabsf(m_shown.value - value) > 1)
      m_shown.value = value + (m_shown.value < value ? -1 : 1);
    startAnimation();
  } else {
    m_state = State::Idle;
    m_shown.jump(value);
    arrange();
  }
}


void Pager::bind(Value<int> & value)
{
  m_source = &value;
  value.listen(this, [this, &value] { setIndex(value); });
  m_index = value;               // the pages may be added later
  requestLayout();
}


void Pager::changeByUser(int value)
{
  if (value == m_index)
    return;
  m_index = value;
  if (m_source)
    m_source->set(value);
  if (auto f = m_onChange)
    f(value);
}


void Pager::hold()
{
  m_state = State::Held;
  m_start = (int) lroundf(m_shown.value);
  m_drag  = 0;
  m_shown.speed = 0;
}


bool Pager::finish()
{
  if (fabsf(m_shown.value - m_index) > .2f)
    return false;
  m_shown.jump(m_index);
  m_state = State::Idle;
  arrange();
  invalidate();
  return true;
}


void Pager::dragBy(int dx)
{
  if (!dx)
    return;
  float d = (float) -dx / maxOf(m_area.w, 1);
  m_drag += d;
  // a VGA can't draw all the pixels quickly enough: the page changes when the finger leaves
  if (app().isVGA())
    return;
  float v = m_shown.value;
  if ((v < 0 && d < 0) || (v > count() - 1 && d > 0))
    d *= .3f;
  m_shown.jump(v + d);
  arrange();
  invalidate();
}


void Pager::drop(float speed)
{
  float place = m_start + m_drag;
  int   next  = (int) lroundf(place);
  if (fabsf(speed) > dp(250))
    next = m_start + (speed < 0 ? 1 : -1);
  next = limit(limit(next, m_start - 1, m_start + 1), 0, count() - 1);
  m_shown.speed = app().isVGA() ? 0 : -speed / maxOf(m_area.w, 1);
  m_state = State::Free;
  startAnimation();
  changeByUser(next);
}


bool Pager::animate(float seconds)
{
  if (m_state != State::Free)
    return false;
  m_shown.target = m_index;
  bool moving = !app().isVGA() && m_shown.step(seconds, .002f, 18, 1);
  if (!moving) {
    m_shown.jump(m_index);
    m_state = State::Idle;
  }
  arrange();
  invalidate();
  return moving;
}


void Pager::drawOver(Painter & painter)
{
  if (!m_dots)
    return;
  int n = count(), step = dp(14), y = m_area.h - dp(8);
  for (int i = 0; i < n; ++i) {
    bool current = lroundf(m_shown.value) == i;
    painter.circle(m_area.w * .5f + (i - (n - 1) * .5f) * step, y, dp(current ? 4 : 3), app().color(current ? Role::Accent : Role::Dim));
  }
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// TabBar, NavBar, Tabs, NavView


Size TabBar::measure(int width)
{
  return Size { width, dp(40) };
}


void TabBar::draw(Painter & painter)
{
  auto & a = app();
  auto const & f = a.font(TextStyle::Strong);
  int line = maxOf(dp(3), 2);
  painter.fill(Area(0, m_area.h - 1, m_area.w, 1), a.color(Role::Raised));
  for (int i = 0; i < count(); ++i) {
    auto const & item = m_items[i];
    Area r      = itemArea(i);
    bool taken  = fabsf(m_shown.value - i) < .5f;
    bool lit    = taken || (i == m_down && m_inside);
    auto color  = a.color(!active() ? Role::Dim : lit ? Role::Accent : Role::Text);
    int  iw = item.icon != Icon::None ? dp(20) : 0, space = iw && !item.text.empty() ? dp(6) : 0;
    int  tw = minOf(f.textWidth(item.text.c_str()), r.w - iw - space - dp(8));
    int  x  = r.x + (r.w - iw - space - tw) / 2;
    if (iw)
      painter.icon(x, (r.h - iw) / 2, item.icon, iw, color);
    if (tw > 0)
      painter.textIn(Area(x + iw + space, 0, tw, r.h), item.text.c_str(), f, color);
  }
  if (count()) {
    Area r = itemArea(m_shown.value);
    painter.fillRound(Area(r.x + dp(8), m_area.h - line, r.w - 2 * dp(8), line), line / 2, a.color(Role::Accent));
  }
}


void NavBar::setBadge(int item, int value)
{
  if (item >= 0 && item < count() && m_items[item].badge != value) {
    m_items[item].badge = value;
    invalidate();
  }
}


Size NavBar::measure(int width)
{
  return Size { width, dp(50) };
}


void NavBar::draw(Painter & painter)
{
  auto & a = app();
  auto const & f = a.font(TextStyle::Small);
  painter.fill(Area(0, 0, m_area.w, m_area.h), a.color(Role::Card));
  painter.fill(Area(0, 0, m_area.w, 1), a.color(Role::Raised));
  int size = dp(22), pillW = dp(52), pillH = dp(26), y = dp(4);
  if (count()) {
    Area r = itemArea(m_shown.value);
    painter.fillRound(Area(r.x + (r.w - pillW) / 2, y, pillW, pillH), pillH / 2, a.color(Role::Accent));
  }
  for (int i = 0; i < count(); ++i) {
    auto const & item = m_items[i];
    Area r     = itemArea(i);
    bool taken = fabsf(m_shown.value - i) < .5f;
    int  cx    = r.x + r.w / 2;
    if (i == m_down && m_inside && !taken)
      painter.frameRound(Area(cx - pillW / 2, y, pillW, pillH), pillH / 2, maxOf(dp(1.6f), 1), a.color(Role::Accent));
    painter.icon(cx - size / 2, y + (pillH - size) / 2, item.icon, size, a.color(taken ? Role::OnAccent : Role::Dim));
    painter.textIn(Area(r.x + 2, y + pillH, r.w - 4, m_area.h - y - pillH), item.text.c_str(), f, a.color(taken ? Role::Text : Role::Dim), Align::Center);
    Badge::draw(painter, cx + dp(16), y + dp(8), item.badge, Role::Danger);
  }
}


Tabs::Tabs()
  : m_bar(add<TabBar>()), m_pager(add<Pager>())
{
  m_gap  = 0;
  m_grow = 1;
  m_bar.bind(m_value);
  m_pager.bind(m_value);
}


Page & Tabs::addTab(char const * text, Icon icon)
{
  m_bar.addItem(text, icon);
  return m_pager.addPage();
}


NavView::NavView()
  : m_pager(add<Pager>()), m_bar(add<NavBar>())
{
  m_gap  = 0;
  m_grow = 1;
  m_bar.bind(m_value);
  m_pager.bind(m_value);
}


Page & NavView::addPage(char const * text, Icon icon)
{
  m_bar.addItem(text, icon);
  return m_pager.addPage();
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Expander, Accordion


Size Expander::Title::measure(int width)
{
  return Size { width, dp(30) };
}


void Expander::Title::draw(Painter & painter)
{
  auto & a  = app();
  int  size = dp(22);
  auto color = a.color(active() && (m_press > 0 || m_hovered) ? Role::Accent : active() ? Role::Text : Role::Dim);
  painter.textIn(Area(0, 0, m_area.w - size - dp(6), m_area.h), m_text.c_str(), a.font(TextStyle::Strong), color);
  painter.icon(m_area.w - size, (m_area.h - size) / 2, m_icon, size, color);
}


Size Expander::Body::measure(int width)
{
  auto s = Box::measure(width);
  return Size { s.w, (int) (s.h * m_share + .5f) };
}


Expander::Expander(char const * title, bool open)
{
  m_title = &add<Title>(title, ButtonStyle::Plain, open ? Icon::Up : Icon::Down);
  auto body = &add<Body>();
  m_body = body;
  m_title->onClick([this] {
    setOpen(!m_open);
    if (auto f = m_onChange)
      f(m_open);
  });
  m_open          = open;
  m_body->m_share = open;
  ((Widget *) m_body)->m_visible = open;
}


void Expander::setOpen(bool value, bool animated)
{
  if (m_open == value)
    return;
  m_open = value;
  m_title->setIcon(value ? Icon::Up : Icon::Down);
  if (value) {
    m_body->setVisible(true);
    if (m_opened)
      m_opened();
  }
  // on a VGA everything below would be drawn again too many times
  if (!animated || app().isVGA() || !shown()) {
    m_body->m_share = value;
    m_body->setVisible(value);
    requestLayout();
  } else
    startAnimation();
}


bool Expander::animate(float seconds)
{
  float target = m_open ? 1 : 0;
  m_body->m_share = target + (m_body->m_share - target) * expf(-seconds * 18);
  bool moving = fabsf(m_body->m_share - target) > .01f;
  if (!moving) {
    m_body->m_share = target;
    m_body->setVisible(m_open);
  }
  requestLayout();
  return moving;
}


Expander & Accordion::addSection(char const * title)
{
  auto & e = add<Expander>(title);
  e.m_opened = [this, &e] {
    for (auto w = m_child; w; w = w->next())
      if (w != &e)
        static_cast<Expander *>(w)->setOpen(false);
  };
  return e;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SettingsRow, SettingsList


SettingsRow::SettingsRow(Icon icon, char const * text, char const * detail)
{
  m_padding = 10;
  m_gap     = 10;
  if (icon != Icon::None)
    add<IconView>(icon, 24, Role::Accent).setPlace(Place::Fill, Place::Center);
  auto & texts = add<Column>();
  texts.setGap(0);
  texts.setGrow(1);
  texts.setPlace(Place::Fill, Place::Center);
  texts.add<Label>(text);
  m_detail = &texts.add<Label>(detail, TextStyle::Small);
  m_detail->setVisible(*detail);
}


void SettingsRow::setDetail(char const * value)
{
  m_detail->setText(value);
  m_detail->setVisible(*value);
}


void SettingsRow::draw(Painter & painter)
{
  auto & a = app();
  if (m_down || m_hovered) {
    int gap = dp(4);
    painter.fillRound(Area(gap, gap, m_area.w - 2 * gap, m_area.h - 2 * gap), dp(6), a.color(Role::Raised));
  }
  if (m_next)
    painter.fill(Area(dp(10), m_area.h - 1, m_area.w - 2 * dp(10), 1), a.color(Role::Raised));
}


void SettingsRow::setDown(bool value)
{
  if (m_down != value) {
    m_down = value;
    invalidate();
  }
}


void SettingsRow::pressed(int, int)       { setDown(true); }
void SettingsRow::released(int, int)      { setDown(false); }
void SettingsRow::canceled()              { setDown(false); }


void SettingsRow::moved(int x, int y)
{
  if (rectDistance(x, y) > 0)
    setDown(false);
}


SettingsRow & SettingsList::addRow(Icon icon, char const * text, char const * detail)
{
  return add<SettingsRow>(icon, text, detail);
}


Switch & SettingsList::addSwitch(Icon icon, char const * text, char const * detail, bool on)
{
  auto & row = addRow(icon, text, detail);
  auto & s   = row.add<Switch>(on);
  s.setPlace(Place::Fill, Place::Center);
  row.onTap([&s] { s.toggle(); });
  return s;
}


SettingsRow & SettingsList::addLink(Icon icon, char const * text, char const * detail, std::function<void()> onClick)
{
  auto & row = addRow(icon, text, detail);
  row.add<IconView>(Icon::Forward, 20, Role::Dim).setPlace(Place::Fill, Place::Center);
  row.onTap(std::move(onClick));
  return row;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Panel


void Panel::draw(Painter & painter)
{
  // toward its side it goes on out of the screen: no round corners there
  Area r(0, 0, m_area.w, m_area.h);
  int  more = dp(app().theme().radius) + dp(4);
  if (m_layer.m_side == Layer::Side::Bottom)
    r.h += more;
  if (m_layer.m_side == Layer::Side::Left) {
    r.x -= more;
    r.w += more;
    r.y -= more;
    r.h += 2 * more;
  }
  Card::drawCard(painter, r, Role::Card);
  auto & a = app();
  // on a VGA there is no shadow, and the card may have the color of the page
  if (a.isVGA() && a.theme().borderVGA == 0)
    painter.frameRound(r, dp(a.theme().radius), maxOf(dp(1), 1), a.color(Role::Border));
  if (m_layer.m_side == Layer::Side::Bottom && m_layer.m_dismissable)
    painter.fillRound(Area(m_area.w / 2 - dp(18), dp(5), dp(36), dp(4)), dp(2), a.color(Role::Raised));
}


// the empty parts of the panel: less than every control near the finger
int Panel::touchDistance(int x, int y) const
{
  return rectDistance(x, y) == 0 ? dp(12) : -1;
}


Drag Panel::dragKind() const
{
  if (!m_layer.m_dismissable)
    return Drag::None;
  switch (m_layer.m_side) {
    case Layer::Side::Bottom: return m_grip || maxPosition() == 0 ? Drag::Vertical : Drag::None;
    case Layer::Side::Left:   return Drag::Horizontal;
    default:                  return Drag::None;
  }
}


void Panel::pressed(int x, int y)
{
  auto a = screenArea();
  m_startX = a.x + x;
  m_startY = a.y + y;
  m_grip   = y < dp(28);
}


void Panel::moved(int x, int y)
{
  if (dragKind() == Drag::None)
    return;
  auto a = screenArea();
  int  d = m_layer.m_side == Layer::Side::Bottom ? a.y + y - m_startY : m_startX - a.x - x;
  m_layer.m_drag = maxOf(d, 0);
  if (!app().isVGA())
    requestLayout();
}


void Panel::released(int, int)
{
  int size = m_layer.m_side == Layer::Side::Bottom ? m_area.h : m_area.w;
  if (m_layer.m_drag > minOf(size / 3, dp(80))) {
    // it goes on from where it is
    m_layer.m_open = app().isVGA() ? 1 : fmaxf(1 - (float) m_layer.m_drag / size, 0);
    m_layer.m_drag = 0;
    m_layer.close();
  } else
    canceled();
}


void Panel::canceled()
{
  m_layer.m_drag = 0;
  requestLayout();
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Layer


Layer::Layer(bool modal, bool scrim)
  : m_modal(modal), m_scrim(scrim)
{
  auto panel = new Panel(*this);
  append(panel);
  m_panel = panel;
  m_panel->setPadding(14);
}


Layer::~Layer()
{
  if (App::instance() && m_timer)
    app().stop(m_timer);
  if (m_gone)
    m_gone();
}


Widget & Layer::content()
{
  return *m_panel;
}


void Layer::close()
{
  if (m_closing)
    return;
  m_closing = true;
  invalidateAll();
  app().layerClosing(this);
  startAnimation();
  if (auto f = m_onClose)
    f();
}


Size Layer::panelSize(int width)
{
  return m_panel->measured(width);
}


void Layer::layout()
{
  auto a = panelArea();
  if (m_inset) {
    // above the keyboard
    int bottom = m_area.h - m_inset;
    a.h = minOf(a.h, bottom - dp(4));
    a.y = minOf(a.y, bottom - a.h);
  }
  float hidden = 1 - m_open;
  switch (m_side) {
    case Side::Bottom:
      a.y += m_drag + (int) (hidden * a.h);
      break;
    case Side::Left:
      a.x -= m_drag + (int) (hidden * a.w);
      break;
    case Side::None:
      a.y += (int) (hidden * dp(24));
      break;
  }
  m_panel->place(a);
  m_panel->layout();
}


void Layer::draw(Painter & painter)
{
  // not gradually: the whole screen would be drawn at every frame
  if (!m_scrim || m_closing)
    return;
  Area all(0, 0, m_area.w, m_area.h);
  if (app().isVGA())
    painter.mesh(all);
  else
    painter.darken(all, 16);
}


int Layer::touchDistance(int, int) const
{
  return m_modal ? dp(12) : -1;
}


void Layer::released(int, int)
{
  if (m_dismissable)
    close();
}


bool Layer::animate(float seconds)
{
  float target = m_closing ? 0 : 1;
  m_open = app().isVGA() ? target : target + (m_open - target) * expf(-seconds * 20);
  bool moving = fabsf(m_open - target) > .01f;
  if (!moving)
    m_open = target;
  if (!moving && m_closing)
    app().removeLayer(this);
  else
    requestLayout();
  return moving;
}


void Layer::invalidateAll()
{
  if (m_scrim)
    invalidate();
  else
    m_panel->invalidate();
}


Area Layer::solidArea() const
{
  int r = dp(app().theme().radius);
  return m_panel->m_area.inset(maxOf(r / 2, dp(3)));
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Dialog, BottomSheet, Drawer


Dialog::Dialog(char const * title, char const * text)
  : Layer(true, true)
{
  m_panel->setGap(12);
  if (*title)
    m_panel->add<Paragraph>(title, TextStyle::Title);
  if (*text)
    m_panel->add<Paragraph>(text);
  m_body = &m_panel->add<Column>();
  m_body->setVisible(false);
}


Button & Dialog::addButton(char const * text, std::function<void()> onClick, ButtonStyle style)
{
  if (!m_buttons)
    m_buttons = &m_panel->add<Row>();
  auto & b = m_buttons->add<Button>(text, style);
  b.setGrow(1);
  b.onClick([this, onClick = std::move(onClick)] {
    close();
    if (onClick)
      onClick();
  });
  return b;
}


Area Dialog::panelArea()
{
  m_body->setVisible(m_body->hasChildren());
  int w = minOf(m_area.w - 2 * dp(16), dp(310));
  int h = minOf(panelSize(w).h, m_area.h - 2 * dp(10));
  return Area((m_area.w - w) / 2, (m_area.h - h) / 2, w, h);
}


BottomSheet::BottomSheet(char const * title)
  : Layer(true, true)
{
  m_side = Side::Bottom;
  m_panel->add<Spacer>();
  if (*title)
    m_panel->add<Label>(title, TextStyle::Title);
}


Area BottomSheet::panelArea()
{
  int w = minOf(m_area.w, dp(480));
  int h = minOf(panelSize(w).h, m_area.h - dp(30));
  return Area((m_area.w - w) / 2, m_area.h - h, w, h);
}


Drawer::Drawer(char const * title)
  : Layer(true, true)
{
  m_side = Side::Left;
  m_panel->setGap(4);
  if (*title)
    m_panel->add<Label>(title, TextStyle::Title);
}


MenuItem & Drawer::addItem(char const * text, Icon icon, std::function<void()> onClick, bool current)
{
  auto & item = add<MenuItem>(text, icon, current);
  item.onClick([this, onClick = std::move(onClick)] {
    close();
    if (onClick)
      onClick();
  });
  return item;
}


Area Drawer::panelArea()
{
  return Area(0, 0, minOf(m_area.w * 3 / 4, dp(250)), m_area.h);
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Menu, Dropdown


MenuItem::MenuItem(char const * text, Icon icon, bool checked)
  : Button(text, ButtonStyle::Plain, icon)
{
  m_checked = checked;
  m_check   = checked;
}


Size MenuItem::measure(int)
{
  int w = app().font(TextStyle::Body).textWidth(m_text.c_str()) + 2 * dp(10) + (m_icon != Icon::None ? dp(32) : 0) + dp(28);
  return Size { w, dp(36) };
}


void MenuItem::draw(Painter & painter)
{
  auto & a = app();
  auto color = a.color(!active() ? Role::Dim : m_checked ? Role::Accent : Role::Text);
  if (m_press > 0 || (m_hovered && active()))
    painter.fillRound(Area(0, 0, m_area.w, m_area.h), radius(), a.color(Role::Raised));
  int x = dp(10), size = dp(22), y = (m_area.h - size) / 2;
  if (m_icon != Icon::None) {
    painter.icon(x, y, m_icon, size, color);
    x += dp(32);
  }
  painter.textIn(Area(x, 0, m_area.w - x - dp(32), m_area.h), m_text.c_str(), a.font(m_checked ? TextStyle::Strong : TextStyle::Body), color);
  if (m_checked)
    painter.icon(m_area.w - dp(6) - size, y, Icon::Check, size, color);
}


Menu::Menu(Widget const & anchor)
  : Layer(true, false), m_anchor(anchor.screenArea())
{
  m_panel->setPadding(6);
  m_panel->setGap(0);
}


MenuItem & Menu::addItem(char const * text, std::function<void()> onClick, Icon icon, bool checked)
{
  auto & item = add<MenuItem>(text, icon, checked);
  if (checked)
    m_checked = &item;
  item.onClick([this, onClick = std::move(onClick)] {
    close();
    if (onClick)
      onClick();
  });
  return item;
}


Area Menu::panelArea()
{
  int margin = dp(6), gap = dp(4);
  auto s = panelSize(m_area.w - 2 * margin);
  int  w = minOf(maxOf(s.w, m_anchor.w), m_area.w - 2 * margin);
  int  below = m_area.h - margin - m_anchor.bottom() - gap, above = m_anchor.y - gap - margin;
  // on the side with more room, or over the control when there isn't enough
  int  y;
  if (s.h <= below)
    y = m_anchor.bottom() + gap;
  else if (s.h <= above)
    y = m_anchor.y - gap - s.h;
  else {
    s.h = minOf(s.h, m_area.h - 2 * margin);
    y   = limit(m_anchor.y + m_anchor.h / 2 - s.h / 2, margin, m_area.h - margin - s.h);
  }
  return Area(limit(m_anchor.x, margin, m_area.w - margin - w), y, w, s.h);
}


Dropdown::Dropdown(std::vector<std::string> options, int index)
  : Button("", ButtonStyle::Tonal), m_options(std::move(options)), m_index(index)
{
}


Dropdown::~Dropdown()
{
  if (m_menu) {
    // the options of the menu would use this control
    m_menu->onClose(nullptr);
    m_menu->close();
  }
}


void Dropdown::setIndex(int value)
{
  if (value != m_index && value >= 0 && value < (int) m_options.size()) {
    m_index = value;
    invalidate();
  }
}


void Dropdown::bind(Value<int> & value)
{
  m_source = &value;
  value.listen(this, [this, &value] { setIndex(value); });
  setIndex(value);
}


Size Dropdown::measure(int)
{
  auto const & f = app().font(TextStyle::Body);
  int w = 0;
  for (auto const & o : m_options)
    w = maxOf(w, f.textWidth(o.c_str()));
  return Size { w + 2 * dp(12) + dp(26), dp(38) };
}


void Dropdown::draw(Painter & painter)
{
  auto & a   = app();
  auto color = a.color(active() ? Role::Text : Role::Dim);
  Area r(0, 0, m_area.w, m_area.h);
  painter.fillRound(r, radius(), a.color(Role::Raised));
  if ((m_press > 0 || m_hovered || m_menu) && active())
    painter.frameRound(r, radius(), maxOf(dp(1.6f), 1), a.color(Role::Accent));
  int size = dp(20);
  if (m_index >= 0 && m_index < (int) m_options.size())
    painter.textIn(Area(dp(12), 0, m_area.w - dp(18) - size - dp(6), m_area.h), m_options[m_index].c_str(), a.font(TextStyle::Body), color);
  painter.icon(m_area.w - size - dp(8), (m_area.h - size) / 2, Icon::Down, size, color);
}


void Dropdown::clicked()
{
  if (m_menu)
    return;
  auto & menu = app().show<Menu>(*this);
  for (int i = 0; i < (int) m_options.size(); ++i)
    menu.addItem(m_options[i].c_str(), [this, i] {
      if (i == m_index)
        return;
      setIndex(i);
      if (m_source)
        m_source->set(i);
      if (auto f = m_onSelect)
        f(i);
    }, Icon::None, i == m_index);
  m_menu = &menu;
  menu.onClose([this]      { m_menu = nullptr; invalidate(); });
  invalidate();
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Toast, Tooltip


Toast::Toast(char const * text, char const * action, std::function<void()> onAction)
  : Layer(false, false)
{
  m_panel->setPadding(action ? 6 : 10);
  auto & row = m_panel->add<Row>();
  if (action)
    row.add<Spacer>().setGrow(0);
  row.add<Label>(text).setGrow(1);
  if (action)
    row.add<Button>(action, ButtonStyle::Plain).onClick([this, onAction = std::move(onAction)] {
      close();
      if (onAction)
        onAction();
    });
}


Area Toast::panelArea()
{
  auto s = panelSize(m_area.w - 2 * dp(16));
  int  w = minOf(s.w, m_area.w - 2 * dp(16));
  return Area((m_area.w - w) / 2, m_area.h - dp(60) - s.h, w, s.h);
}


Tooltip::Tooltip(char const * text, Area const & anchor)
  : Layer(false, false), m_anchor(anchor)
{
  m_passive = true;
  m_panel->setPadding(6);
  m_panel->add<Paragraph>(text, TextStyle::Small);
}


Area Tooltip::panelArea()
{
  int  margin = dp(6), most = minOf(m_area.w - 2 * margin, dp(220));
  auto s = panelSize(most);
  int  w = minOf(s.w, most);
  int  y = m_anchor.y - s.h - margin;
  if (y < margin)
    y = m_anchor.bottom() + margin;
  return Area(limit(m_anchor.x + m_anchor.w / 2 - w / 2, margin, m_area.w - margin - w), limit(y, margin, m_area.h - margin - s.h), w, s.h);
}


} } // end of namespaces
