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



#pragma once


/**
 * @file
 *
 * @brief This file contains fabgl::uiMenuBar, a menu bar with drop-down menus
 */


#include <vector>

#include "fabui.h"


namespace fabgl {


class uiMenuPopup;


/** @brief Contains the menu bar style (the bar and its drop-down menus) */
struct uiMenuBarStyle {
  RGB888           backgroundColor         = RGB888(192, 192, 192);   /**< Background of the bar */
  RGB888           textColor               = RGB888(0, 0, 0);         /**< Menu titles and items */
  RGB888           hoverBackgroundColor    = RGB888(224, 224, 224);   /**< Background of the title under the mouse (no menu open) */
  RGB888           selectedBackgroundColor = RGB888(0, 0, 128);       /**< Background of the open title and of the highlighted item */
  RGB888           selectedTextColor       = RGB888(255, 255, 255);   /**< Text of the open title and of the highlighted item */
  RGB888           disabledTextColor       = RGB888(128, 128, 128);   /**< Text of the disabled items */
  RGB888           shortcutColor           = RGB888(64, 64, 64);      /**< Shortcut texts of the items (e.g. "Ctrl+S") */
  RGB888           popupBackgroundColor    = RGB888(192, 192, 192);   /**< Background of the drop-down menus */
  RGB888           popupBorderColor        = RGB888(0, 0, 0);         /**< Border of the drop-down menus */
  RGB888           separatorColor          = RGB888(128, 128, 128);   /**< Separator lines */
  FontInfo const * textFont                = &FONT_std_14;            /**< Font of titles and items */
};


/**
 * @brief A menu bar with drop-down menus (File, Edit...)
 *
 * Menus are added with addMenu(), their items with addItem() and addSeparator(). In titles and item texts a "&" marks
 * the mnemonic letter, shown underlined: ALT + the letter of a title opens its menu, the letter of an item chooses it
 * while its menu is open. An item can show a shortcut text on the right (e.g. "Ctrl+S"): the shortcut itself is
 * handled by the application, like any other key.
 *
 * A menu opens clicking its title (moving the mouse over the other titles switches menu), with ALT + its letter or with
 * F10 (first menu): the keys reach the bar through processKey(), that the application calls from the onKeyDown of its
 * frame. In an open menu: Up/Down move, Left/Right switch menu, Enter chooses, ESC or a click elsewhere closes.
 * The chosen item calls onSelect with its identifier, after the menu has been closed and the focus given back.
 * onOpen is called before a menu opens: the place to update the state of its items (setItemEnabled(),
 * setItemChecked()).
 *
 * Example:
 *
 *     auto menuBar = new uiMenuBar(frame, frame->clientPos(), Size(frame->clientSize().width, 22));
 *     int file = menuBar->addMenu("&File");
 *     menuBar->addItem(file, CMD_OPEN, "&Open...", "Ctrl+O");
 *     menuBar->addItem(file, CMD_SAVE, "&Save", "Ctrl+S");
 *     menuBar->addSeparator(file);
 *     menuBar->addItem(file, CMD_EXIT, "E&xit");
 *     menuBar->onSelect = [&](int id) { command(id); };
 *     frame->onKeyDown  = [&](uiKeyEventInfo const & key) { if (!menuBar->processKey(key)) shortcut(key); };
 *
 * @ingroup gui
 */
class uiMenuBar : public uiControl {

friend class uiMenuPopup;

public:

  /**
   * @brief Creates a new menu bar
   *
   * @param parent The parent window (usually a frame)
   * @param pos Top-left coordinates of the bar relative to the parent
   * @param size The bar size (the height usually is the font height + 8)
   * @param visible If true, the bar is immediately visible
   * @param styleClassID Optional style class identifier
   */
  uiMenuBar(uiWindow * parent, const Point & pos, const Size & size, bool visible = true, uint32_t styleClassID = 0);

  virtual ~uiMenuBar();

  virtual void processEvent(uiEvent * event);

  /**
   * @brief Adds a menu
   *
   * @param title Title of the menu, "&" before the mnemonic letter (e.g. "&File")
   *
   * @return Index of the menu (0 = first)
   */
  int addMenu(char const * title);

  /**
   * @brief Adds an item to a menu
   *
   * @param menu Index of the menu (from addMenu())
   * @param id Identifier of the item, passed to onSelect
   * @param text Text of the item, "&" before the mnemonic letter (e.g. "&Save")
   * @param shortcut Optional text shown on the right (e.g. "Ctrl+S")
   */
  void addItem(int menu, int id, char const * text, char const * shortcut = nullptr);

  /**
   * @brief Adds a separator line to a menu
   *
   * @param menu Index of the menu (from addMenu())
   */
  void addSeparator(int menu);

  /**
   * @brief Enables or disables an item (a disabled item is gray and can't be chosen)
   *
   * @param id Identifier of the item
   * @param value True to enable
   */
  void setItemEnabled(int id, bool value);

  /**
   * @brief Shows or hides the check mark of an item
   *
   * @param id Identifier of the item
   * @param value True to show the check mark
   */
  void setItemChecked(int id, bool value);

  /** @brief Returns true if the item is enabled */
  bool itemEnabled(int id);

  /** @brief Returns true if the item has the check mark */
  bool itemChecked(int id);

  /** @brief Number of menus */
  int menuCount()                      { return (int) m_menus.size(); }

  /**
   * @brief Opens a menu
   *
   * @param menu Index of the menu
   * @param highlightFirst If true the first item is highlighted (opened with the keyboard)
   */
  void openMenu(int menu, bool highlightFirst = true);

  /** @brief Closes the open menu, if any, and gives the focus back */
  void closeMenu();

  /** @brief Index of the open menu, -1 if none */
  int openMenuIndex()                  { return m_openMenu; }

  /**
   * @brief Handles the keys that open the menus: ALT + mnemonic letter of a title, F10
   *
   * Call it from the onKeyDown of the frame that contains the bar.
   *
   * @param key The key event
   *
   * @return True if the key opened a menu, or a menu is open (the application should ignore the key)
   */
  bool processKey(uiKeyEventInfo const & key);

  /**
   * @brief Sets or gets menu bar style
   *
   * @return L-value representing menu bar style
   */
  uiMenuBarStyle & menuBarStyle()      { return m_menuBarStyle; }

  /**
   * @brief Called with the index of the menu that is going to open: update here the state of its items
   */
  Delegate<int> onOpen;

  /**
   * @brief Called with the identifier of the chosen item, after the menu has been closed
   */
  Delegate<int> onSelect;

private:

  struct Item {
    char * text;
    char * shortcut;
    int    id;
    bool   enabled;
    bool   checked;
    bool   separator;
  };

  struct Menu {
    char *            title;
    int               x;       // position and width of the title in the bar
    int               width;
    std::vector<Item> items;
  };

  static int  mnemonicExtent(Canvas * canvas, FontInfo const * font, char const * text);
  static void drawMnemonicText(Canvas * canvas, FontInfo const * font, int x, int y, char const * text, RGB888 const & color);
  static int  mnemonicOf(char const * text);

  void paintMenuBar();
  void repaintTitle(int menu);
  bool openMenuByKey(uiKeyEventInfo const & key);
  void updateTitlePositions();
  int  titleAt(int x);
  Item * findItem(int id);
  void popupClosed();
  void itemChosen(int id);

  uiMenuBarStyle    m_menuBarStyle;
  std::vector<Menu> m_menus;
  uiMenuPopup *     m_popup;
  int               m_openMenu;      // -1 = none
  int               m_hoverMenu;     // title under the mouse
  bool              m_opening;       // onOpen() is running
  uiWindow *        m_prevFocused;   // focused window before the menu opened
};


} // end of namespace


using fabgl::uiMenuBar;
using fabgl::uiMenuBarStyle;
