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



#include <string.h>
#include <stdlib.h>
#include <ctype.h>

#include "uimenubar.h"


namespace fabgl {



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiMenuPopup: the drop-down window of the open menu (child of the root window, over everything)


class uiMenuPopup : public uiWindow {

public:

  uiMenuPopup(uiMenuBar * bar);

  virtual void processEvent(uiEvent * event);

  void show(int menu, bool highlightFirst);
  void hide();
  void repaintItem(uiMenuBar::Item const * item);

private:

  static constexpr int Border      = 1;
  static constexpr int CheckWidth  = 20;   // left margin, room for the check mark
  static constexpr int ShortcutGap = 24;   // between the item text and its shortcut
  static constexpr int RightMargin = 12;
  static constexpr int SeparatorH  = 7;

  std::vector<uiMenuBar::Item> & items()  { return m_bar->m_menus[m_menu].items; }
  bool selectable(int index)              { return index >= 0 && index < (int) items().size() && !items()[index].separator && items()[index].enabled; }
  int  rowHeight()                        { return m_bar->m_menuBarStyle.textFont->height + 6; }
  Rect itemRect(int index);
  int  itemAt(int y);
  void setHighlight(int index);
  int  nextSelectable(int index, int direction);
  void paintPopup(Rect const & area);
  bool isChooseKey(uiKeyEventInfo const & key, int * item);

  uiMenuBar * m_bar;
  int         m_menu;
  int         m_highlight;
  bool        m_open;
  VirtualKey  m_keyDown;     // key pressed while the menu was open (keys act at the release, see processEvent())
};


uiMenuPopup::uiMenuPopup(uiMenuBar * bar)
  : uiWindow(bar->app()->rootWindow(), Point(0, 0), Size(0, 0), false, 0),
    m_bar(bar),
    m_menu(0),
    m_highlight(-1),
    m_open(false),
    m_keyDown(VK_NONE)
{
  windowStyle().borderSize        = 0;
  windowStyle().focusedBorderSize = 0;
  windowProps().focusable         = true;
  windowProps().activable         = false;
}


Rect uiMenuPopup::itemRect(int index)
{
  int y = Border;
  for (int i = 0; i < index; ++i)
    y += items()[i].separator ? SeparatorH : rowHeight();
  int h = items()[index].separator ? SeparatorH : rowHeight();
  return Rect(Border, y, size().width - 1 - Border, y + h - 1);
}


int uiMenuPopup::itemAt(int y)
{
  for (int i = 0; i < (int) items().size(); ++i) {
    Rect r = itemRect(i);
    if (y >= r.Y1 && y <= r.Y2)
      return i;
  }
  return -1;
}


// repaints only the item that loses the highlight and the one that gets it
void uiMenuPopup::setHighlight(int index)
{
  if (index != m_highlight) {
    int prev = m_highlight;
    m_highlight = index;
    if (prev >= 0)
      repaint(itemRect(prev));
    if (index >= 0)
      repaint(itemRect(index));
  }
}


// first selectable item after "index" (-1 = none) in that direction, "index" itself when there are no others
int uiMenuPopup::nextSelectable(int index, int direction)
{
  int count = (int) items().size();
  int next  = index;
  for (int i = 0; i < count; ++i) {
    next = next < 0 ? (direction > 0 ? 0 : count - 1) : (next + direction + count) % count;
    if (selectable(next))
      return next;
  }
  return index;
}


// repaints an item if it belongs to the menu on the screen
void uiMenuPopup::repaintItem(uiMenuBar::Item const * item)
{
  if (m_open)
    for (int i = 0; i < (int) items().size(); ++i)
      if (&items()[i] == item)
        repaint(itemRect(i));
}


void uiMenuPopup::show(int menu, bool highlightFirst)
{
  m_menu      = menu;
  m_highlight = highlightFirst ? nextSelectable(-1, 1) : -1;
  m_keyDown   = VK_NONE;

  // size: widest text + widest shortcut
  auto cv   = canvas();
  auto font = m_bar->m_menuBarStyle.textFont;
  int textW = 0, shortcutW = 0, height = 2 * Border;
  for (auto & item : items()) {
    if (item.separator) {
      height += SeparatorH;
    } else {
      textW = imax(textW, uiMenuBar::mnemonicExtent(cv, font, item.text));
      if (item.shortcut)
        shortcutW = imax(shortcutW, cv->textExtent(font, item.shortcut));
      height += rowHeight();
    }
  }
  auto & title = m_bar->m_menus[menu];
  int width = imax(title.width, 2 * Border + CheckWidth + textW + (shortcutW ? ShortcutGap + shortcutW : 0) + RightMargin);

  // below the title, inside the screen
  Rect barRect = m_bar->rect(uiOrigin::Screen);
  Size screen  = app()->rootWindow()->size();
  int x = imax(0, imin(barRect.X1 + title.x, screen.width - width));
  int y = barRect.Y2 + 1;
  Rect newRect(x, y, x + width - 1, y + height - 1);

  if (!m_open) {
    // the popup takes only the focus: changing the active window would repaint the whole frame twice (deactivated
    // when the menu opens, activated when it closes)
    m_open = true;
    bringOnTop();
    app()->showWindow(this, true);
    app()->setFocusedWindow(this);
  }

  // painted only once: a change of position or size already paints the whole window
  if (rect(uiOrigin::Parent) == newRect)
    repaint();
  else
    app()->reshapeWindow(this, newRect);
}


void uiMenuPopup::hide()
{
  m_open = false;
  app()->showWindow(this, false);
}


// paints the items that intersect "area" (window coordinates)
void uiMenuPopup::paintPopup(Rect const & area)
{
  auto & style = m_bar->m_menuBarStyle;
  auto cv   = canvas();
  auto font = style.textFont;
  Rect r    = rect(uiOrigin::Window);

  cv->setBrushColor(style.popupBackgroundColor);
  cv->fillRectangle(r.intersection(area));
  if (area.X1 <= r.X1 || area.Y1 <= r.Y1 || area.X2 >= r.X2 || area.Y2 >= r.Y2) {
    cv->setPenColor(style.popupBorderColor);
    cv->drawRectangle(r);
  }

  for (int i = 0; i < (int) items().size(); ++i) {
    auto & item = items()[i];
    Rect ir = itemRect(i);
    if (!ir.intersects(area))
      continue;
    if (item.separator) {
      int y = (ir.Y1 + ir.Y2) / 2;
      cv->setPenColor(style.separatorColor);
      cv->drawLine(ir.X1 + 4, y, ir.X2 - 4, y);
      continue;
    }
    bool highlighted = (i == m_highlight);
    if (highlighted) {
      cv->setBrushColor(style.selectedBackgroundColor);
      cv->fillRectangle(ir);
    }
    RGB888 textColor = !item.enabled ? style.disabledTextColor : (highlighted ? style.selectedTextColor : style.textColor);
    int ty = ir.Y1 + (ir.height() - font->height) / 2;
    if (item.checked) {
      // check mark
      int cx = ir.X1 + 5, cy = ir.Y1 + ir.height() / 2;
      cv->setPenColor(textColor);
      for (int t = 0; t < 2; ++t) {
        cv->drawLine(cx, cy - 1 + t, cx + 3, cy + 2 + t);
        cv->drawLine(cx + 3, cy + 2 + t, cx + 9, cy - 4 + t);
      }
    }
    uiMenuBar::drawMnemonicText(cv, font, ir.X1 + CheckWidth, ty, item.text, textColor);
    if (item.shortcut) {
      RGB888 shortcutColor = !item.enabled ? style.disabledTextColor : (highlighted ? style.selectedTextColor : style.shortcutColor);
      cv->setGlyphOptions(GlyphOptions().FillBackground(false));
      cv->setPenColor(shortcutColor);
      cv->drawText(font, ir.X2 - RightMargin - cv->textExtent(font, item.shortcut) + 1, ty, item.shortcut);
    }
  }
}


// true if "key" chooses an item: Enter (highlighted item) or the mnemonic letter of an item
bool uiMenuPopup::isChooseKey(uiKeyEventInfo const & key, int * item)
{
  if (key.VK == VK_RETURN || key.VK == VK_KP_ENTER) {
    *item = m_highlight;
    return selectable(m_highlight);
  }
  if (!key.LALT && !key.RALT && !key.CTRL && isalnum(key.ASCII)) {
    for (int i = 0; i < (int) items().size(); ++i)
      if (selectable(i) && uiMenuBar::mnemonicOf(items()[i].text) == tolower(key.ASCII)) {
        *item = i;
        return true;
      }
  }
  return false;
}


void uiMenuPopup::processEvent(uiEvent * event)
{
  // a click inside the menu doesn't change the active window (see show())
  if (event->id == UIEVT_MOUSEBUTTONDOWN) {
    if (m_open && event->params.mouse.changedButton == 1)
      app()->captureMouse(this);
    return;
  }

  // show() paints the menu
  if (event->id == UIEVT_SHOW)
    return;

  uiWindow::processEvent(event);

  if (!m_open)
    return;

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, rect(uiOrigin::Window));
      paintPopup(event->params.rect);
      break;

    case UIEVT_MOUSEMOVE:
    {
      int index = itemAt(event->params.mouse.status.Y);
      if (selectable(index) && rect(uiOrigin::Window).contains(event->params.mouse.status.X, event->params.mouse.status.Y))
        setHighlight(index);
      break;
    }

    case UIEVT_MOUSELEAVE:
      setHighlight(-1);
      break;

    case UIEVT_MOUSEBUTTONUP:
      // a click on an item, or the button pressed on the title and released on an item
      if (event->params.mouse.changedButton == 1 && rect(uiOrigin::Window).contains(event->params.mouse.status.X, event->params.mouse.status.Y)) {
        int index = itemAt(event->params.mouse.status.Y);
        if (selectable(index))
          m_bar->itemChosen(items()[index].id);
      }
      break;

    case UIEVT_KEYDOWN:
    {
      auto const & key = event->params.key;
      m_keyDown = key.VK;
      switch (key.VK) {
        case VK_UP:
          setHighlight(nextSelectable(m_highlight, -1));
          break;
        case VK_DOWN:
          setHighlight(nextSelectable(m_highlight, 1));
          break;
        case VK_LEFT:
        case VK_RIGHT:
        {
          int count = m_bar->menuCount();
          m_bar->openMenu((m_menu + (key.VK == VK_LEFT ? count - 1 : 1)) % count, true);
          break;
        }
        case VK_F10:
          m_bar->closeMenu();
          break;
        default:
          if (key.LALT || key.RALT)
            m_bar->openMenuByKey(key);   // ALT (or AltGr) + letter of another title
          break;
      }
      break;
    }

    // Enter, ESC and letters act at the release: the release of a key that chose an item would otherwise reach the
    // window that the application opens (a button of a dialog acts on the release of Enter). Only releases of keys
    // pressed with the menu open count (not the ALT+letter or F10 that opened it)
    case UIEVT_KEYUP:
    {
      auto const & key = event->params.key;
      if (key.VK != m_keyDown)
        break;
      m_keyDown = VK_NONE;
      int index;
      if (key.VK == VK_ESCAPE)
        m_bar->closeMenu();
      else if (isChooseKey(key, &index))
        m_bar->itemChosen(items()[index].id);
      break;
    }

    // focus taken by another window (e.g. a click elsewhere): close without giving the focus back
    case UIEVT_KILLFOCUS:
      m_bar->popupClosed();
      break;

    default:
      break;
  }
}


// uiMenuPopup
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiMenuBar


uiMenuBar::uiMenuBar(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_popup(nullptr),
    m_openMenu(-1),
    m_hoverMenu(-1),
    m_opening(false),
    m_prevFocused(nullptr)
{
  objectType().uiMenuBar = true;

  windowStyle().borderSize = 0;
  windowProps().focusable  = false;

  if (app()) {
    m_popup = new uiMenuPopup(this);
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiMenuBar::~uiMenuBar()
{
  for (auto & menu : m_menus) {
    free(menu.title);
    for (auto & item : menu.items) {
      free(item.text);
      free(item.shortcut);
    }
  }
  if (m_popup && app())
    app()->destroyWindow(m_popup);
}


// text width without the "&" marks
int uiMenuBar::mnemonicExtent(Canvas * canvas, FontInfo const * font, char const * text)
{
  char buf[128];
  int len = 0;
  for (char const * p = text; *p && len < (int) sizeof(buf) - 1; ++p)
    if (*p != '&')
      buf[len++] = *p;
  buf[len] = 0;
  return canvas->textExtent(font, buf);
}


// draws the text without the "&" marks, the mnemonic letter underlined
void uiMenuBar::drawMnemonicText(Canvas * canvas, FontInfo const * font, int x, int y, char const * text, RGB888 const & color)
{
  char buf[128];
  int len = 0, mnemonic = -1;
  for (char const * p = text; *p && len < (int) sizeof(buf) - 1; ++p) {
    if (*p == '&' && p[1]) {
      mnemonic = len;
      continue;
    }
    buf[len++] = *p;
  }
  buf[len] = 0;
  canvas->setGlyphOptions(GlyphOptions().FillBackground(false));
  canvas->setPenColor(color);
  canvas->drawText(font, x, y, buf);
  if (mnemonic >= 0) {
    char c = buf[mnemonic + 1];
    buf[mnemonic + 1] = 0;
    int x2 = x + canvas->textExtent(font, buf) - 1;
    buf[mnemonic + 1] = c;
    c = buf[mnemonic];
    buf[mnemonic] = 0;
    int x1 = x + canvas->textExtent(font, buf);
    canvas->drawLine(x1, y + font->height, imax(x1, x2 - 1), y + font->height);
  }
}


// lowercase mnemonic letter of the text, 0 if none
int uiMenuBar::mnemonicOf(char const * text)
{
  char const * p = strchr(text, '&');
  return p && p[1] ? tolower(p[1]) : 0;
}


int uiMenuBar::addMenu(char const * title)
{
  Menu menu;
  menu.title = strdup(title);
  menu.x     = 0;
  menu.width = 0;
  m_menus.push_back(menu);
  updateTitlePositions();
  return (int) m_menus.size() - 1;
}


void uiMenuBar::addItem(int menu, int id, char const * text, char const * shortcut)
{
  if (menu >= 0 && menu < menuCount())
    m_menus[menu].items.push_back({ strdup(text), shortcut ? strdup(shortcut) : nullptr, id, true, false, false });
}


void uiMenuBar::addSeparator(int menu)
{
  if (menu >= 0 && menu < menuCount())
    m_menus[menu].items.push_back({ nullptr, nullptr, -1, false, false, true });
}


uiMenuBar::Item * uiMenuBar::findItem(int id)
{
  for (auto & menu : m_menus)
    for (auto & item : menu.items)
      if (!item.separator && item.id == id)
        return &item;
  return nullptr;
}


void uiMenuBar::setItemEnabled(int id, bool value)
{
  auto item = findItem(id);
  if (item && item->enabled != value) {
    item->enabled = value;
    if (m_popup && !m_opening)
      m_popup->repaintItem(item);
  }
}


void uiMenuBar::setItemChecked(int id, bool value)
{
  auto item = findItem(id);
  if (item && item->checked != value) {
    item->checked = value;
    if (m_popup && !m_opening)
      m_popup->repaintItem(item);
  }
}


bool uiMenuBar::itemEnabled(int id)
{
  auto item = findItem(id);
  return item && item->enabled;
}


bool uiMenuBar::itemChecked(int id)
{
  auto item = findItem(id);
  return item && item->checked;
}


void uiMenuBar::updateTitlePositions()
{
  int x = 2;
  for (auto & menu : m_menus) {
    menu.x     = x;
    menu.width = mnemonicExtent(canvas(), m_menuBarStyle.textFont, menu.title) + 16;
    x += menu.width;
  }
}


int uiMenuBar::titleAt(int x)
{
  for (int i = 0; i < menuCount(); ++i)
    if (x >= m_menus[i].x && x < m_menus[i].x + m_menus[i].width)
      return i;
  return -1;
}


void uiMenuBar::openMenu(int menu, bool highlightFirst)
{
  if (menu < 0 || menu >= menuCount() || !m_popup)
    return;
  // the items changed here are painted by show()
  m_opening = true;
  onOpen(menu);
  m_opening = false;
  if (m_openMenu < 0)
    m_prevFocused = app()->focusedWindow();
  int prev = m_openMenu;
  m_openMenu = menu;
  repaintTitle(prev);
  repaintTitle(menu);
  m_popup->show(menu, highlightFirst);
}


// closed by the bar (ESC, item chosen, click on the title): the focus goes back where it was
void uiMenuBar::closeMenu()
{
  if (m_openMenu < 0)
    return;
  popupClosed();
  if (m_prevFocused)
    app()->setFocusedWindow(m_prevFocused);
}


// the drop-down window is hidden
void uiMenuBar::popupClosed()
{
  if (m_openMenu < 0)
    return;
  int prev = m_openMenu;
  m_openMenu = -1;
  m_popup->hide();
  repaintTitle(prev);
}


void uiMenuBar::repaintTitle(int menu)
{
  if (menu >= 0 && menu < menuCount()) {
    Rect r = uiControl::clientRect(uiOrigin::Window);
    repaint(Rect(r.X1 + m_menus[menu].x, r.Y1, r.X1 + m_menus[menu].x + m_menus[menu].width - 1, r.Y2));
  }
}


void uiMenuBar::itemChosen(int id)
{
  closeMenu();
  onSelect(id);
}


bool uiMenuBar::processKey(uiKeyEventInfo const & key)
{
  // while a menu is open the keys are for it: the frame gets a copy of them (it is still the active window)
  if (m_openMenu >= 0)
    return true;
  if (key.VK == VK_F10 && !key.LALT && !key.RALT && !key.CTRL && !key.SHIFT) {
    openMenu(0, true);
    return true;
  }
  return openMenuByKey(key);
}


// ALT + mnemonic letter of a title
bool uiMenuBar::openMenuByKey(uiKeyEventInfo const & key)
{
  if (uiIsAltShortcut(key, key.ASCII)) {
    int letter = 0;
    if (key.VK >= VK_a && key.VK <= VK_z)
      letter = 'a' + (key.VK - VK_a);
    else if (key.VK >= VK_A && key.VK <= VK_Z)
      letter = 'a' + (key.VK - VK_A);
    else if (isalnum(key.ASCII))
      letter = tolower(key.ASCII);
    if (letter)
      for (int i = 0; i < menuCount(); ++i)
        if (mnemonicOf(m_menus[i].title) == letter) {
          openMenu(i, true);
          return true;
        }
  }
  return false;
}


void uiMenuBar::paintMenuBar()
{
  auto cv   = canvas();
  auto font = m_menuBarStyle.textFont;
  Rect r    = uiControl::clientRect(uiOrigin::Window);

  cv->setBrushColor(m_menuBarStyle.backgroundColor);
  cv->fillRectangle(r);

  int ty = r.Y1 + (r.height() - font->height) / 2;
  for (int i = 0; i < menuCount(); ++i) {
    auto & menu = m_menus[i];
    Rect tr = Rect(r.X1 + menu.x, r.Y1, r.X1 + menu.x + menu.width - 1, r.Y2);
    RGB888 textColor = m_menuBarStyle.textColor;
    if (i == m_openMenu) {
      cv->setBrushColor(m_menuBarStyle.selectedBackgroundColor);
      cv->fillRectangle(tr);
      textColor = m_menuBarStyle.selectedTextColor;
    } else if (i == m_hoverMenu && m_openMenu < 0) {
      cv->setBrushColor(m_menuBarStyle.hoverBackgroundColor);
      cv->fillRectangle(tr);
    }
    drawMnemonicText(cv, font, tr.X1 + 8, ty, menu.title, textColor);
  }
}


void uiMenuBar::processEvent(uiEvent * event)
{
  // a click on the bar doesn't take the focus or the activation: the menus give the focus back where it was
  if (event->id == UIEVT_MOUSEBUTTONDOWN) {
    if (event->params.mouse.changedButton == 1) {
      int menu = titleAt(event->params.mouse.status.X);
      if (menu >= 0 && menu == m_openMenu)
        closeMenu();
      else if (menu >= 0)
        openMenu(menu, false);
      else
        closeMenu();
    }
    return;
  }

  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintMenuBar();
      break;

    case UIEVT_MOUSEMOVE:
    {
      int menu = titleAt(event->params.mouse.status.X);
      if (m_openMenu >= 0) {
        // a menu is open: the title under the mouse opens its menu
        if (menu >= 0 && menu != m_openMenu)
          openMenu(menu, false);
      } else if (menu != m_hoverMenu) {
        repaintTitle(m_hoverMenu);
        m_hoverMenu = menu;
        repaintTitle(m_hoverMenu);
      }
      break;
    }

    case UIEVT_MOUSELEAVE:
      if (m_hoverMenu >= 0) {
        int prev = m_hoverMenu;
        m_hoverMenu = -1;
        repaintTitle(prev);
      }
      break;

    default:
      break;
  }
}


// uiMenuBar
////////////////////////////////////////////////////////////////////////////////////////////////////



} // end of namespace
