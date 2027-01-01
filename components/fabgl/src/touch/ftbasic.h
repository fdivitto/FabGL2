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
 * @brief FabTouch: simple controls. Switches, choices, pictures, texts on more lines
 */


#include <vector>

#include "ftcontrols.h"


namespace fabgl {
namespace touch {


/** @addtogroup touch
 *  @{ */


/** @brief A text on more lines, divided between the words */
class Paragraph : public Widget {

public:

  Paragraph(char const * text = "", TextStyle style = TextStyle::Body, Align align = Align::Left)
    : m_text(text), m_style(style), m_align(align) { }

  void setText(char const * value);
  char const * text() const      { return m_text.c_str(); }

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;

private:

  std::string m_text;
  TextStyle   m_style;
  Align       m_align;
};


/** @brief An icon */
class IconView : public Widget {

public:

  /** @brief size = units */
  IconView(Icon icon, int size = 24, Role role = Role::Text) : m_icon(icon), m_role(role), m_size(size) { }

  void setIcon(Icon value)       { m_icon = value; invalidate(); }
  void setRole(Role value)       { m_role = value; invalidate(); }

protected:

  Size measure(int) override     { return Size { dp(m_size), dp(m_size) }; }
  void draw(Painter & painter) override;

private:

  Icon    m_icon;
  Role    m_role;
  uint8_t m_size;
};


/** @brief Shows a Picture, centered. It isn't copied: it must live as long as the control */
class Image : public Widget {

public:

  Image(Picture const & picture) : m_picture(&picture) { }

  void setPicture(Picture const & picture);

protected:

  Size measure(int) override     { return Size { m_picture->width, m_picture->height }; }
  void draw(Painter & painter) override;

private:

  Picture const * m_picture;
};


/** @brief Horizontal line */
class Divider : public Widget {
protected:
  Size measure(int width) override;
  void draw(Painter & painter) override;
};


/** @brief A light: on or off */
class Led : public Widget {

public:

  Led(Role role = Role::Ok, bool on = false) : m_role(role), m_on(on) { }

  void setOn(bool value);
  void setRole(Role value)       { m_role = value; invalidate(); }
  void bind(Value<bool> & value);

protected:

  Size measure(int) override     { return Size { dp(18), dp(18) }; }
  void draw(Painter & painter) override;

private:

  Role m_role;
  bool m_on;
};


/** @brief A number in a small colored area. Invisible when it is zero */
class Badge : public Widget {

public:

  Badge(int value = 0, Role role = Role::Danger) : m_value(value), m_role(role) { }

  void setValue(int value);
  void bind(Value<int> & value);

  /** @brief Draws a badge centered in a point, in pixels */
  static void draw(Painter & painter, int cx, int cy, int value, Role role);

protected:

  Size measure(int) override;
  void draw(Painter & painter) override;

private:

  static int width(int value);

  int  m_value;
  Role m_role;
};


/** @brief Shows that something is going on */
class Spinner : public Widget {

public:

  /** @brief size = units */
  Spinner(int size = 32) : m_size(size) { }

protected:

  Size measure(int) override     { return Size { dp(m_size), dp(m_size) }; }
  void draw(Painter & painter) override;
  bool animate(float seconds) override;

private:

  uint8_t m_size;
  bool    m_seen  = false;       // drawn since the last frame: otherwise it stops
  float   m_phase = 0;
};


/** @brief On / off switch. See Button for setChecked(), onChange() and bind() */
class Switch : public Button {
public:
  Switch(bool on = false);
protected:
  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  radius() const override   { return dp(13); }
};


/** @brief A box with a check mark and a text */
class Checkbox : public Button {
public:
  Checkbox(char const * text = "", bool checked = false);
protected:
  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  radius() const override   { return dp(6); }
  void drawText(Painter & painter);
};


/** @brief One of some exclusive options: it is checked when a value is equal to its index. See also RadioGroup */
class Radio : public Checkbox {
public:
  Radio(Value<int> & value, int index, char const * text = "");
protected:
  void draw(Painter & painter) override;
  int  radius() const override   { return dp(13); }
  void clicked() override;
private:
  Value<int> & m_choice;
  int          m_index;
};


/** @brief Column of exclusive options */
class RadioGroup : public Column {

public:

  RadioGroup()                   { m_gap = 2; }

  /** @brief Adds an option: the first one has index 0 */
  Radio & addOption(char const * text);

  int  index() const             { return m_value; }
  void setIndex(int value)       { m_value = value; }

  /** @brief Called at every change */
  void onChange(std::function<void(int)> callback)  { m_value.onChange(std::move(callback)); }

  /** @brief The choice and the value follow each other */
  void bind(Value<int> & value);

private:

  Value<int> m_value = 0;
  int        m_count = 0;
};


/** @brief Small button with round ends. Use setCheckable() for a filter */
class Chip : public Button {
public:
  Chip(char const * text, Icon icon = Icon::None) : Button(text, ButtonStyle::Tonal, icon) { }
protected:
  Size measure(int width) override;
  int  radius() const override   { return m_area.h / 2; }
};


/** @brief Large button with icon, name and state */
class Tile : public Button {

public:

  Tile(char const * text, Icon icon, char const * detail = "") : Button(text, ButtonStyle::Tonal, icon), m_detail(detail) { }

  /** @brief Small text below the name */
  void setDetail(char const * value);

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  radius() const override;

private:

  std::string m_detail;
};


/** @brief Base of the controls that choose one of some items side by side: Segmented, TabBar, NavBar */
class Choice : public Widget {

public:

  /** @brief Adds an item, returns its index */
  int  addItem(char const * text, Icon icon = Icon::None);

  int  count() const             { return m_items.size(); }
  int  index() const             { return m_index; }

  /** @brief Changes the choice without calling onChange() */
  void setIndex(int value, bool animated = true);

  /** @brief Called when the user chooses an item */
  void onChange(std::function<void(int)> callback)  { m_onChange = std::move(callback); }

  /** @brief The choice and the value follow each other */
  void bind(Value<int> & value);

protected:

  struct Item {
    std::string text;
    Icon        icon;
    int         badge;
  };

  int  touchDistance(int x, int y) const override   { return rectDistance(x, y); }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;
  bool animate(float seconds) override;
  bool focusable() const override                   { return true; }
  bool keyPressed(Key key) override;

  int  itemAt(int x) const;
  Area itemArea(float position) const;      // also between two items
  void choose(int value);

  std::vector<Item> m_items;
  int    m_index   = 0;
  int    m_down    = -1;         // pressed item
  bool   m_inside  = false;
  Spring m_shown;

private:

  std::function<void(int)> m_onChange;
  Value<int> *             m_source = nullptr;
};


/** @brief Exclusive options side by side, in one control */
class Segmented : public Choice {
public:
  Segmented(std::initializer_list<char const *> items = { });
protected:
  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  focusRadius() const override;
};


/** @} */


} } // end of namespaces
