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


#pragma once


/**
 * @file
 *
 * @brief FabTouch: text fields and keyboard on the screen
 */


#include <stdint.h>
#include <functional>
#include <string>
#include <vector>

#include "ftwidget.h"
#include "ftvalue.h"
#include "ftpanels.h"


namespace fabgl {
namespace touch {


/** @addtogroup touch
 *  @{ */


/**
 * @brief Keys of a keyboard on the screen
 *
 * Each page is a text: rows separated by line feeds, keys separated by spaces. A key types its own text (also more than one
 * character, like ".com") or is a command: {shift} {back} {enter} {space} {hide} {left} {right}, {abc} {123} {more} to go
 * to the first, second and third page, {none} = empty space. A number after a colon is the width: {space:4}, default 1.
 *
 * Example:
 *
 *     static KeyboardLayout const Phone = { "Phone", "1 2 3 {back}\n4 5 6 {hide}\n7 8 9 {none}\n* 0 # {enter}", nullptr, nullptr, "0+" };
 */
struct KeyboardLayout {
  char const * name;           /**< Shown on the space bar */
  char const * letters;
  char const * symbols;        /**< Second page, nullptr = the keyboard has one page */
  char const * more;           /**< Third page, nullptr = none */
  char const * alternatives;   /**< Long press: groups separated by spaces, a key followed by its other characters. "eèé3" */
};


/** @brief Included keyboards */
struct KeyboardLayouts {
  static KeyboardLayout const English;
  static KeyboardLayout const Italian;
  static KeyboardLayout const French;
  static KeyboardLayout const German;
  static KeyboardLayout const Spanish;
  static KeyboardLayout const Integer;      /**< Digits and sign */
  static KeyboardLayout const Decimal;      /**< Digits, sign and point */
};


class KeyPreview;


/**
 * @brief Keyboard on the screen
 *
 * The application doesn't need to create it: it opens by itself when a TextField is touched. It can be used also as a
 * control of a page, for example a numeric pad: see onKey().
 *
 * A long press on a letter shows its other forms, a finger sliding on the space bar moves the cursor.
 */
class Keyboard : public Widget {

public:

  Keyboard(KeyboardLayout const & layout = KeyboardLayouts::English);

  /**
   * @brief Keyboards in use: a long press on the space bar goes to the next one
   *
   * @param layouts The keyboards
   * @param first The one to start from, nullptr = the first of the list
   */
  void setLayouts(std::vector<KeyboardLayout const *> layouts, KeyboardLayout const * first = nullptr);
  void setLayout(KeyboardLayout const & layout)     { setLayouts({ &layout }); }

  KeyboardLayout const & keys() const               { return *m_layouts[m_current]; }

  /** @brief Receives the text of the keys instead of the field being edited: "\b" = delete, "\n" = Enter */
  void onKey(std::function<void(char const *)> callback)    { m_onKey = std::move(callback); }

protected:

  friend class KeyboardLayer;

  Size measure(int width) override;
  void layout() override                            { arrange(); }
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override   { return rectDistance(x, y) ? -1 : 0; }
  Drag dragKind() const override                    { return Drag::Any; }
  bool dragging() const override                    { return m_key >= 0; }
  bool nextFinger() const override                  { return true; }
  bool keepsEditing() const override                { return true; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override                          { release(); }
  bool animate(float seconds) override;

private:

  enum class Action : uint8_t { Text, Shift, Back, Enter, Space, Hide, Left, Right, Page, None };

  struct Cap {
    Action      action;
    uint8_t     page;
    std::string text;
    float       x, width;        // in keys
    int         row;
    Area        area;
  };

  void parse();
  void arrange();
  void drawCap(Painter & painter, int index);
  int  find(int x, int y) const;
  std::string label(Cap const & cap) const;
  std::string alternatives(Cap const & cap) const;
  void setPage(int page);
  void setShift(int value);
  void act(Cap const & cap);
  void send(std::string const & text);
  void release();
  void showPreview();
  int  choiceAt(int x) const;

  std::vector<KeyboardLayout const *> m_layouts;
  int              m_current = 0;
  int              m_page    = 0;
  int              m_shift   = 0;          // 1 = next letter, 2 = locked
  uint32_t         m_shiftTime = 0;
  std::vector<Cap> m_caps;
  float            m_columns = 1;
  int              m_rows    = 1;
  int              m_key     = -1;         // pressed
  float            m_time    = 0;          // seconds from the touch
  int              m_repeats = 0;
  bool             m_sliding = false;      // space bar: the finger moves the cursor
  int              m_slideX  = 0;
  int              m_startX  = 0;
  std::string      m_choices;              // other characters on the screen
  int              m_choice  = 0;
  KeyPreview *     m_preview = nullptr;
  std::function<void(char const *)> m_onKey;
};


/** @brief The character of the key under the finger, above it, or the other characters of that key */
class KeyPreview : public Widget {

public:

  KeyPreview()                     { m_visible = false; }

  /** @brief key = area of the key in the parent. A text of one character or more, each one in its own cell */
  void show(Area const & key, std::string const & text, int selected, int cell);
  void hide()                      { setVisible(false); }

  int cell() const                 { return m_cell; }

protected:

  Size measure(int) override       { return Size { m_area.w, m_area.h }; }
  void draw(Painter & painter) override;

private:

  std::string m_text;
  int         m_selected = 0;
  int         m_cell     = 1;
};


/** @brief Used by App: the keyboard of the fields */
class KeyboardLayer : public Layer {

public:

  KeyboardLayer();

  Keyboard & keyboard()            { return *m_keys; }

  /** @brief Pixels covered when it is open */
  int keyboardHeight()             { return panelArea().h; }

protected:

  Area panelArea() override;

private:

  Keyboard *   m_keys;
};


/** @brief Kinds of TextField */
enum class TextKind : uint8_t {
  Text,
  Password,      /**< Dots instead of the characters, with a button to see them */
  Integer,       /**< Digits and sign, with a numeric keyboard */
  Decimal,       /**< As before, with a point */
};


/**
 * @brief A field to write a text
 *
 * A touch opens the keyboard on the screen, and the page makes room for it. With a real keyboard there are also: arrows
 * with SHIFT to select, CTRL + C, X, V, A. A double tap selects a word, a long press opens the menu (copy, paste...).
 * The text is UTF-8.
 *
 * Example:
 *
 *     static Value<std::string> name;
 *
 *     page.add<TextField>("Your name").bind(name);
 */
class TextField : public Widget {

public:

  TextField(char const * placeholder = "", TextKind kind = TextKind::Text);

  std::string const & text() const                  { return m_text; }

  /** @brief Changes the text without calling onChange() */
  void setText(std::string const & value);

  /** @brief Icon at the left */
  void setIcon(Icon icon)                           { m_icon = icon; requestLayout(); invalidate(); }

  /** @brief More than one line: long lines are wrapped, Enter starts a new one. The height is for these lines */
  void setLines(int count)                          { m_rows = count; requestLayout(); }

  /** @brief Maximum number of characters, 0 = no limit */
  void setMaxLength(int value)                      { m_maxLength = value; }

  /** @brief Keyboard of this field. nullptr = the ones of App::setKeyboards() */
  void setKeyboard(KeyboardLayout const * layout)   { m_layout = layout; }

  /** @brief Shows the field in red with a message below. Empty = no error */
  void setError(char const * message);

  /** @brief Called at every change made by the user */
  void onChange(std::function<void(std::string const &)> callback)   { m_onChange = std::move(callback); }

  /** @brief Called by the Enter key. Without it, Enter goes to the next field */
  void onSubmit(std::function<void(std::string const &)> callback)   { m_onSubmit = std::move(callback); }

  /** @brief The text and the value follow each other */
  void bind(Value<std::string> & value);

  bool editing() const                              { return m_editing; }

  /** @brief Selects a part of the text (bytes). start = end: only moves the cursor */
  void select(int start, int end);
  std::string selection() const                     { return m_text.substr(first(), last() - first()); }

  /** @brief Writes a text in place of the selection, as the user does */
  void insert(std::string const & text);

protected:

  friend class App;
  friend class Keyboard;

  Size measure(int width) override;
  void layout() override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override   { return rectDistance(x, y); }
  Drag dragKind() const override                    { return !m_dragging ? Drag::None : m_rows > 1 ? Drag::Any : Drag::Horizontal; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override                          { m_dragging = false; }
  bool focusable() const override                   { return true; }
  bool keyPressed(Key key) override;
  TextField * asTextField() override                { return this; }

private:

  struct Line { int start, length; };    // in the text shown

  // called by App
  void setEditing(bool value);
  void blink();
  bool editKey(Key key, bool shift);
  std::vector<KeyboardLayout const *> keyboards(std::vector<KeyboardLayout const *> const & layouts) const;

  void submit();
  void showMenu();
  void selectWord();
  void changed();                        // the user changed the text
  void textChanged();                    // lines, cursor
  bool accepts(std::string const & text, char c) const;
  int  first() const                     { return m_caret < m_anchor ? m_caret : m_anchor; }
  int  last() const                      { return m_caret < m_anchor ? m_anchor : m_caret; }
  void moveCaret(int position, bool selecting = false);
  int  before(int position) const;       // start of the previous character
  int  after(int position) const;
  Font const & font() const;
  int  boxHeight() const;
  Area textArea() const;
  bool hasButton() const;
  std::string shownText() const;         // dots for a password
  int  toShown(int position) const;
  int  fromShown(int position) const;
  void breakLines();
  int  lineOf(int shownPosition) const;
  int  positionAt(int x, int y) const;
  Area caretArea() const;
  void reveal();

  std::string m_text;
  std::string m_placeholder;
  std::string m_error;
  TextKind    m_kind;
  Icon        m_icon      = Icon::None;
  uint8_t     m_rows      = 1;
  bool        m_editing   = false;
  bool        m_caretOn   = false;
  bool        m_dragging  = false;
  bool        m_readable  = false;       // password
  int         m_maxLength = 0;
  int         m_caret     = 0;           // bytes
  int         m_anchor    = 0;
  int         m_scrollX   = 0;
  int         m_scrollY   = 0;
  int         m_column    = -1;          // pixels, for the up and down arrows
  std::vector<Line>           m_lines;
  KeyboardLayout const *      m_layout = nullptr;
  Value<std::string> *        m_source = nullptr;
  std::function<void(std::string const &)> m_onChange;
  std::function<void(std::string const &)> m_onSubmit;
};


/** @} */


} } // end of namespaces
