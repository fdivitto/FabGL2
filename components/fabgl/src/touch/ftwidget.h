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
 * @brief FabTouch: base class of the controls and containers
 */


#include <stdint.h>
#include <functional>
#include <string>
#include <utility>

#include "ftrender.h"


namespace fabgl {
namespace touch {


/** @addtogroup touch
 *  @{ */


class App;
class Scroll;
class Pager;
class TextField;


/** @brief Roles of the colors of a theme */
enum class Role : uint8_t {
  Background,
  Card,
  Raised,       /**< Neutral buttons, lines of the sliders */
  Text,
  Dim,          /**< Secondary text, disabled controls */
  Accent,
  Accent2,      /**< Other end of the gradients */
  OnAccent,     /**< Text over the accent color */
  Border,       /**< Line around the cards (see Theme::border) */
  Knob,         /**< Inside of the knobs of the sliders */
  Ok,           /**< Green */
  Warning,      /**< Yellow or orange */
  Danger,       /**< Red */
  Count
};


/** @brief Size in pixels */
struct Size {
  int w;
  int h;
};


/** @brief Movements of the finger that a control keeps for itself: the others may scroll the page */
enum class Drag : uint8_t { None, Horizontal, Vertical, Any };


/** @brief Position of a widget in the space that its container gives it */
enum class Place : uint8_t {
  Fill,      /**< It takes all the space. With a size set by setSize(): centered */
  Start,     /**< Natural size, at the left or at the top */
  Center,
  End,
};


/** @brief Position of the children of a Row or of a Column when nobody takes the free space */
enum class Justify : uint8_t { Start, Center, End, Between };


/** @brief Keys used to move among the controls, and to edit a text. The characters go to App::type() */
enum class Key : uint8_t {
  Tab, BackTab, Left, Right, Up, Down, Enter, Escape, PageUp, PageDown, Home, End,
  Backspace, Delete, SelectAll, Cut, Copy, Paste,      // only for the field being edited
  Space, Character, F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,     // only for App::onKey()
};


/** @brief A key pressed on a real keyboard, see App::onKey() */
struct KeyPress {
  Key  key;
  char text[5] = "";       /**< Key::Character: the character (UTF-8). With CTRL or ALT too: "a", "1" */
  bool shift    = false;
  bool ctrl     = false;
  bool alt      = false;   /**< Left ALT. The characters typed with AltGr have only their text */
  bool repeated = false;   /**< The key is being held */
  int8_t digit  = -1;      /**< Key of a digit, 0..9, also with SHIFT: on some keyboards the digits need it, on the others it writes something else */

  /** @brief True when it is this character, without CTRL and ALT */
  bool is(char c) const    { return key == Key::Character && !ctrl && !alt && text[0] == c && !text[1]; }
};


/** @brief Direction of a swipe */
enum class Swipe : uint8_t { Left, Right, Up, Down };


/** @brief A value that reaches its target like a mass on a spring: changing the target keeps the current speed */
struct Spring {
  float value  = 0;
  float target = 0;
  float speed  = 0;

  Spring(float initial = 0) : value(initial), target(initial) { }

  /** @brief Goes to a value at once */
  void jump(float v)             { value = target = v; speed = 0; }

  /**
   * @brief Advances, returns false when it has arrived
   *
   * @param seconds Time passed
   * @param precision Distance from the target considered arrived
   * @param rate Larger is quicker (about 4 / rate seconds)
   * @param damping 1 = doesn't go beyond the target, less = it bounces
   */
  bool step(float seconds, float precision = .01f, float rate = 20, float damping = .8f);
};


/**
 * @brief Base class of everything on the screen
 *
 * A widget belongs to its parent, which creates it with add() and deletes it. Positions are relative to the parent.
 * Sizes set by the application are in units (dp()): 1 pixel on a 480x320 display, more on the larger ones.
 * All the methods must be called from the task of App::run() (from other tasks: App::post()).
 */
class Widget {

public:

  Widget() { }
  virtual ~Widget();

  Widget(Widget const &) = delete;
  void operator=(Widget const &) = delete;

  /** @brief Creates a child. Example: auto & button = page.add<Button>("Save"); */
  template <typename T, typename... Args>
  T & add(Args &&... args)
  {
    auto w = new T(std::forward<Args>(args)...);
    content().append(w);
    return *w;
  }

  /**
   * @brief Removes the widget from its parent and deletes it
   *
   * It is deleted before the next frame: a callback may remove the control that is calling it.
   */
  void remove();

  /** @brief Removes all the children */
  void clear();

  /** @brief Share of the free space of the parent taken by this widget (0 = its natural size) */
  void setGrow(int value);

  /** @brief Fixed size in units, 0 = natural size */
  void setSize(int width, int height);

  /** @brief Cells taken in a Grid */
  void setSpan(int columns, int rows = 1);

  /** @brief Position in the space given by the container (default Place::Fill) */
  void setPlace(Place horizontal, Place vertical);

  void setVisible(bool value);
  bool visible() const           { return m_visible; }

  /** @brief A disabled control is dimmed and doesn't receive the input. It includes the children */
  void setEnabled(bool value);
  bool enabled() const           { return m_enabled; }

  /** @brief False when the widget or one of its containers is disabled */
  bool active() const;

  /** @brief A tap anywhere on the widget that isn't on a control inside it. It makes touchable also a Card or a Label */
  void onTap(std::function<void()> callback);

  /** @brief Second tap within 0.3 seconds (the first one has already called onTap() and onClick()) */
  void onDoubleTap(std::function<void()> callback);

  /** @brief The finger stays still for half a second, or right mouse button. Then the control under it isn't clicked */
  void onLongPress(std::function<void()> callback);

  /** @brief Quick movement of the finger, where no control and no scrolling container uses it */
  void onSwipe(std::function<void(Swipe)> callback);

  /** @brief Text shown when the mouse stays over the control, or with a long press when onLongPress() is not used */
  void setTooltip(char const * text);

  /** @brief Position in the parent, in pixels */
  Area const & area() const      { return m_area; }

  /** @brief Position on the screen, in pixels */
  Area screenArea() const;

  Widget * parent() const        { return m_parent; }
  Widget * next() const          { return m_next; }
  bool     hasChildren() const   { return m_child != nullptr; }

  /** @brief Draws the widget again at the next frame */
  void invalidate();

  /** @brief Draws a part of the widget again (coordinates of the widget) */
  void invalidate(Area const & a);


protected:

  friend class App;
  friend class Box;
  friend class Grid;
  friend class Scroll;
  friend class Flow;
  friend class Stack;
  friend class ValueBase;
  friend class Pager;
  friend class Layer;
  friend class Panel;
  friend class Expander;
  friend class SettingsRow;
  friend class KeyboardLayer;

  // where add() puts the children: some widgets have a part made for them
  virtual Widget & content()                     { return *this; }

  // natural size when "width" pixels are available
  virtual Size measure(int width) = 0;

  // positions the children inside m_area (size already set)
  virtual void layout()                          { }

  virtual void draw(Painter & painter)           { (void) painter; }

  // drawn after the children
  virtual void drawOver(Painter & painter)       { (void) painter; }

  // distance in pixels of a point from the sensitive part: 0 = inside, negative = doesn't receive the touch
  virtual int  touchDistance(int x, int y) const { (void) x; (void) y; return -1; }

  virtual Drag dragKind() const                  { return Drag::None; }

  // true when the finger is moving the control: the page doesn't scroll
  virtual bool dragging() const                  { return false; }

  // what to do with the finger already on the control when another one arrives: true = the first one is released
  // (a keyboard), false = the second one is ignored
  virtual bool nextFinger() const                { return false; }

  // true: every finger works the control (a piano). App::finger() tells which one is calling pressed(), moved(), released().
  // canceled() is for all of them
  virtual bool manyFingers() const               { return false; }

  // a touch here doesn't end the editing of a text
  virtual bool keepsEditing() const              { return false; }

  // finger events (coordinates of the widget)
  virtual void pressed(int x, int y)             { (void) x; (void) y; }
  virtual void moved(int x, int y)               { (void) x; (void) y; }
  virtual void released(int x, int y)            { (void) x; (void) y; }
  virtual void canceled()                        { }

  // mouse wheel over the widget, steps > 0 = towards the user. false: for the page that contains it
  virtual bool wheelTurned(int steps)            { (void) steps; return false; }

  // called at every frame after startAnimation(), until it returns false
  virtual bool animate(float seconds)            { (void) seconds; return false; }

  // pixels drawn beyond the area of the widget, not more than App::spread()
  virtual int  overflow() const                  { return 0; }

  // false: the children may draw beyond the area of the widget
  virtual bool clipsChildren() const             { return true; }

  // keyboard: a control that can have the focus receives the keys. It returns true when it has used one
  virtual bool focusable() const                 { return m_gestures && m_gestures->tap; }
  virtual bool keyPressed(Key key);
  virtual void keyReleased(Key key)              { (void) key; }

  // radius of the line around the control with the focus
  virtual int  focusRadius() const;

  // the mouse pointer entered or left the control (m_hovered)
  virtual void hoverChanged()                    { invalidate(); }

  virtual Scroll * asScroll()                    { return nullptr; }
  virtual Pager *  asPager()                     { return nullptr; }
  virtual TextField * asTextField()              { return nullptr; }

  // vertical displacement of the children
  virtual int  childrenOffset() const            { return 0; }

  void append(Widget * w);
  void startAnimation();
  void requestLayout();
  Size measured(int width);      // measure() with the sizes set by the application
  int  rectDistance(int x, int y) const;
  void place(Area const & a);    // new position, drawn again only if it changed
  void placeIn(Area const & cell);          // place() and layout() following setPlace()
  bool isInside(Widget const * w) const;    // w is this widget or one of its containers
  bool shown() const;            // visible, and its containers too

  static int dp(float units);
  static App & app();

  Widget * m_parent  = nullptr;
  Widget * m_child   = nullptr;      // first child
  Widget * m_next    = nullptr;
  Area     m_area;
  int16_t  m_fixedW  = 0;            // units
  int16_t  m_fixedH  = 0;
  uint8_t  m_grow    = 0;
  uint8_t  m_spanX   = 1;
  uint8_t  m_spanY   = 1;
  bool     m_visible   : 1 = true;
  bool     m_enabled   : 1 = true;
  bool     m_animating : 1 = false;
  bool     m_hovered   : 1 = false;
  bool     m_bound     : 1 = false;      // a Value may have functions of this widget
  Place    m_placeX    : 2 = Place::Fill;
  Place    m_placeY    : 2 = Place::Fill;

private:

  struct Gestures {
    std::function<void()>      tap;
    std::function<void()>      doubleTap;
    std::function<void()>      longPress;
    std::function<void(Swipe)> swipe;
    std::string                tip;
  };

  Gestures & gestures();
  void spreadInvalid(Area r);

  Gestures * m_gestures = nullptr;       // allocated only for the widgets that use them

  void drawTree(Painter & painter);
};


/** @brief Children side by side (Row) or one below the other (Column) */
class Box : public Widget {

public:

  /** @brief Space between the children, in units (default 8) */
  void setGap(int value)         { m_gap = value; requestLayout(); }

  /** @brief Space around the children, in units (default 0) */
  void setPadding(int value)     { m_padding = value; requestLayout(); }

  /** @brief Position of the children when nobody takes the free space with setGrow() */
  void setJustify(Justify value) { m_justify = value; requestLayout(); }

protected:

  Box(bool row) : m_row(row) { }

  Size measure(int width) override;
  void layout() override;
  bool clipsChildren() const override  { return false; }

  bool    m_row;
  Justify m_justify = Justify::Start;
  uint8_t m_gap     = 8;
  uint8_t m_padding = 0;
};


/** @brief Children side by side. See Box */
class Row : public Box {
public:
  Row() : Box(true) { }
};


/** @brief Children one below the other. See Box */
class Column : public Box {
public:
  Column() : Box(false) { }
};


/** @brief Empty space that pushes away the other children of a Row or of a Column */
class Spacer : public Widget {
public:
  Spacer(int grow = 1)           { m_grow = grow; }
protected:
  Size measure(int) override     { return Size { 0, 0 }; }
};


/** @brief Children side by side with their natural size, on more rows when the width is not enough */
class Flow : public Widget {

public:

  void setGap(int value)         { m_gap = value; requestLayout(); }

protected:

  Size measure(int width) override;
  void layout() override;
  bool clipsChildren() const override  { return false; }

private:

  // calls place(child, area) and returns the total size
  template <typename F> Size arrange(int width, F place);

  uint8_t m_gap = 8;
};


/** @brief Children one over the other: the last one is on top. See setPlace() */
class Stack : public Widget {
protected:
  Size measure(int width) override;
  void layout() override;
  bool clipsChildren() const override  { return false; }
};


/** @brief Children in cells with the same width. Rows are as tall as their tallest child (and share the free height) */
class Grid : public Widget {

public:

  /** @brief columns = 1..8 */
  Grid(int columns) : m_columns(columns) { }

  void setColumns(int value)     { m_columns = value; m_minWidth = 0; requestLayout(); }

  /** @brief As many columns as they fit, at least "width" units wide */
  void setAutoColumns(int width) { m_minWidth = width; requestLayout(); }
  void setGap(int value)         { m_gap = value; requestLayout(); }

protected:

  Size measure(int width) override;
  void layout() override;
  bool clipsChildren() const override  { return false; }

private:

  static constexpr int MaxRows = 32;

  void chooseColumns(int width);

  // calls place(child, column, row) and returns the number of rows
  template <typename F> int arrange(F place);
  int rowHeights(int width, int * heights);

  uint8_t m_columns;
  uint8_t m_gap      = 8;
  int16_t m_minWidth = 0;
};


/** @brief Column of controls on a raised background */
class Card : public Box {
public:
  Card() : Box(false) { m_padding = 10; }
protected:
  void draw(Painter & painter) override;
  int  overflow() const override;
  bool clipsChildren() const override  { return true; }

  friend class Panel;
  static void drawCard(Painter & painter, Area const & area, Role back);
  static int  shadowSize();
};


/** @brief Column that scrolls with the finger when it is taller than its area */
class Scroll : public Box {

public:

  Scroll() : Box(false) { }

  /** @brief Scrolled pixels */
  int  position() const          { return m_shown; }

  /** @brief Scrolls to a position, in pixels */
  void scrollTo(int y, bool animated = true);

  /** @brief Scrolls as much as needed to see a widget inside it */
  void reveal(Widget const & widget);

  /** @brief Largest position */
  int  maxPosition() const       { return m_content > viewHeight() ? m_content - viewHeight() : 0; }

  /** @brief Visible height: less than the area while a keyboard covers a part of it */
  int  viewHeight() const        { return m_area.h > m_inset ? m_area.h - m_inset : 0; }

protected:

  friend class App;

  void layout() override;
  void drawOver(Painter & painter) override;
  bool animate(float seconds) override;
  Scroll * asScroll() override   { return this; }
  int  childrenOffset() const override { return -m_shown; }
  bool clipsChildren() const override  { return true; }

  // height of what scrolls
  virtual int contentHeight(int width) { return measure(width).h; }

  // true when everything in its area moves together: then a display may move its rows
  virtual bool plain() const     { return false; }

  // finger
  bool moving() const            { return m_state == State::Free || m_state == State::Target; }
  void hold();
  void dragBy(int dy);
  void drop(float speed);
  void wheel(int dy);
  Area thumb() const;

  // row to show after the next layout, -1 = none (ListView::showRow())
  int  m_rowToShow = -1;

private:

  enum class State : uint8_t { Idle, Held, Free, Target };

  void setPosition(float value);
  void setInset(int value);      // pixels covered by the keyboard, at the bottom

  float   m_position = 0;
  float   m_speed    = 0;        // pixels per second
  float   m_target   = 0;
  float   m_bar      = 0;        // opacity of the scroll bar, 0..1
  float   m_barTime  = 0;
  int     m_shown    = 0;
  int     m_content  = 0;
  int     m_inset    = 0;
  Area    m_drawnThumb;          // scroll bar on the screen
  State   m_state    = State::Idle;
};


/** @brief A whole screen of controls, on the background of the theme */
class Page : public Scroll {
public:
  Page() { m_padding = 10; }
protected:
  void draw(Painter & painter) override;
  bool plain() const override    { return true; }
};


/** @} */


} } // end of namespaces
