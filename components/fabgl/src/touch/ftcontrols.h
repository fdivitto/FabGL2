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
 * @brief FabTouch controls
 */


#include <functional>
#include <string>

#include "ftwidget.h"
#include "ftvalue.h"


namespace fabgl {
namespace touch {


/** @addtogroup touch
 *  @{ */


/** @brief Styles of a Label */
enum class TextStyle : uint8_t {
  Body,
  Small,      /**< Small and dimmed */
  Strong,     /**< Semibold */
  Title,
  Huge,       /**< Large number: digits and : . , + - % / ° only */
};


/** @brief One line of text */
class Label : public Widget {

public:

  Label(char const * text = "", TextStyle style = TextStyle::Body, Align align = Align::Left)
    : m_text(text), m_style(style), m_align(align) { }

  void setText(char const * value);
  char const * text() const      { return m_text.c_str(); }

  /** @brief Shows a value, now and every time it changes. format = printf() format */
  void bind(Value<int> & value, char const * format = "%d");
  void bind(Value<float> & value, char const * format = "%.1f");
  void bind(Value<std::string> & value);

  /** @brief Shows the text made by a function from a value of any kind: std::string function(T value) */
  template <typename T, typename F>
  void bindWith(Value<T> & value, F function)
  {
    auto show = [this, &value, function] { setText(std::string(function(value.get())).c_str()); };
    value.listen(this, show);
    show();
  }

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;

private:

  Font const & font() const;

  std::string m_text;
  TextStyle   m_style;
  Align       m_align;
};


/** @brief Styles of a Button */
enum class ButtonStyle : uint8_t {
  Filled,     /**< Main action: accent color */
  Tonal,      /**< Other actions: neutral color */
  Outline,    /**< Border only */
  Plain,      /**< No background until pressed */
};


/** @brief A button with a text, an icon or both. It can keep its state (setCheckable()) */
class Button : public Widget {

public:

  Button(char const * text = "", ButtonStyle style = ButtonStyle::Filled, Icon icon = Icon::None)
    : m_text(text), m_style(style), m_icon(icon) { }

  Button(Icon icon, ButtonStyle style = ButtonStyle::Tonal)
    : m_style(style), m_icon(icon) { }

  void setText(char const * value);

  /** @brief Changes the icon */
  void setIcon(Icon value)       { if (m_icon != value) { m_icon = value; invalidate(); } }

  /** @brief Uses another color instead of the accent one. Example: Role::Danger for a button that deletes something */
  void setRole(Role value)       { if (m_role != value) { m_role = value; invalidate(); } }

  /** @brief Called when the finger leaves the button (or the left mouse button is released on it) */
  void onClick(std::function<void()> callback)      { m_onClick = std::move(callback); }

  /**
   * @brief Called as soon as the button is touched, for the commands that must be in time: play, stop...
   *
   * The finger can't change its mind: where the page scrolls, the command is given also when the finger wanted to move the page.
   */
  void onPress(std::function<void()> callback)      { m_onPress = std::move(callback); }

  /** @brief A checkable button changes its state at every click: when checked it has the accent color */
  void setCheckable(bool value)  { m_checkable = value; }

  void setChecked(bool value);
  bool checked() const           { return m_checked; }

  /** @brief As if the user had pressed it */
  void toggle()                  { clicked(); }

  /** @brief Called when the user changes the state of a checkable button */
  void onChange(std::function<void(bool)> callback) { m_onChange = std::move(callback); }

  /** @brief Makes the button checkable: its state and the value follow each other */
  void bind(Value<bool> & value);

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override   { return rectDistance(x, y); }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;
  bool animate(float seconds) override;
  bool focusable() const override                   { return true; }
  bool keyPressed(Key key) override;
  void keyReleased(Key key) override;
  int  focusRadius() const override;

  // the user has pressed and released it
  virtual void clicked();

  virtual int  radius() const;

  RGB565 accent() const;         // colors of setRole()
  RGB565 onAccent() const;
  void setDown(bool value);

  std::string m_text;
  ButtonStyle m_style;
  Icon        m_icon;
  bool        m_checkable = false;
  bool        m_checked   = false;
  bool        m_down      = false;
  float       m_press     = 0;       // 0..1, animated
  float       m_check     = 0;
  Role        m_role      = Role::Accent;
  std::function<void()>     m_onClick;
  std::function<void()>     m_onPress;
  std::function<void(bool)> m_onChange;
  Value<bool> *             m_source = nullptr;
};


/** @brief Value between two integers: common part of Slider and ArcSlider */
class ValueControl : public Widget {

public:

  int  value() const             { return m_value; }

  /** @brief Changes the value without calling onChange() */
  void setValue(int value, bool animated = true);

  void setRange(int min, int max);

  /** @brief The value changes in steps (default 1), from the minimum. With the keyboard: one step, or 1/50 of the range */
  void setStep(int value)        { m_step = value > 0 ? value : 1; }

  /** @brief The control and the value follow each other */
  void bind(Value<int> & value);

  /** @brief Called at every change made by the user */
  void onChange(std::function<void(int)> callback)  { m_onChange = std::move(callback); }

protected:

  ValueControl(int min, int max, int value) : m_min(min), m_max(max), m_value(value), m_shown((float) value) { }

  bool  dragging() const override                   { return m_dragging; }
  void  pressed(int x, int y) override;
  void  released(int x, int y) override;
  void  canceled() override;
  bool  animate(float seconds) override;
  bool  focusable() const override                  { return true; }
  bool  keyPressed(Key key) override;
  void  hoverChanged() override                     { startAnimation(); }

  // the part shown changed from a position to another one (0..1)
  virtual void positionChanged(float from, float to) = 0;

  void  userValue(float position);
  float position() const;        // 0..1, as shown (animated)

  int   m_min;
  int   m_max;
  int   m_value;
  int   m_step     = 1;
  Spring m_shown;
  float m_press    = 0;          // 0..1, animated
  bool  m_down     = false;
  bool  m_dragging = false;

  void  changeByUser(int value);

  std::function<void(int)> m_onChange;
  Value<int> *             m_source = nullptr;
};


/** @brief Horizontal slider */
class Slider : public ValueControl {

public:

  Slider(int min = 0, int max = 100, int value = 0) : Slider(min, max, value, false) { }

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override   { return rectDistance(x, y); }
  Drag dragKind() const override                    { return m_vertical ? Drag::Vertical : Drag::Horizontal; }
  bool keyPressed(Key key) override;
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void positionChanged(float from, float to) override;

  Slider(int min, int max, int value, bool vertical) : ValueControl(min, max, value), m_vertical(vertical) { }

private:

  int   margin() const           { return dp(15); }   // space for the enlarged knob
  int   length() const           { return m_vertical ? m_area.h : m_area.w; }
  float knobAt(float position) const;
  float positionAt(int along) const;

  bool  m_vertical;
  int   m_start  = 0;
  int   m_offset = 0;            // finger to knob
};


/** @brief Vertical slider: the maximum is at the top */
class VSlider : public Slider {
public:
  VSlider(int min = 0, int max = 100, int value = 0) : Slider(min, max, value, true) { }
};


/** @brief Slider on an arc of 270 degrees, with the value in the middle */
class ArcSlider : public ValueControl {

public:

  ArcSlider(int min = 0, int max = 100, int value = 0) : ValueControl(min, max, value) { }

  /**
   * @brief Sets how the value is written
   *
   * @param format printf() format of a double
   * @param scale The value is multiplied by this number
   *
   * Example, tenths of a degree: arc.setFormat("%.1f°", 0.1);
   */
  void setFormat(char const * format, float scale = 1);

  /** @brief Small text above the value */
  void setCaption(char const * value);

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override;
  Drag dragKind() const override                    { return Drag::Any; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void positionChanged(float from, float to) override;

private:

  struct Geometry { float cx, cy, radius, thickness, knob; };
  Geometry geometry() const;
  Area textArea() const;
  void follow(int x, int y);

  static constexpr float Start = 135;
  static constexpr float Sweep = 270;

  std::string m_format = "%.0f";
  std::string m_caption;
  float       m_scale = 1;
};


/** @} */


} } // end of namespaces
