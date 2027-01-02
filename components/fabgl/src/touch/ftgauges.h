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
 * @brief FabTouch: controls for numbers, times, dates and colors
 */


#include <vector>

#include "ftcontrols.h"


namespace fabgl {
namespace touch {


/** @addtogroup touch
 *  @{ */


/** @brief Slider with two knobs: an interval of values */
class RangeSlider : public Widget {

public:

  RangeSlider(int min = 0, int max = 100, int low = 25, int high = 75);

  int  low() const               { return m_value[0]; }
  int  high() const              { return m_value[1]; }

  /** @brief Changes the interval without calling onChange() */
  void setValues(int low, int high);

  void onChange(std::function<void(int low, int high)> callback)  { m_onChange = std::move(callback); }

  /** @brief The ends of the interval and the two values follow each other */
  void bind(Value<int> & low, Value<int> & high);

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override   { return rectDistance(x, y); }
  Drag dragKind() const override                    { return Drag::Horizontal; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;
  bool animate(float seconds) override;
  bool focusable() const override                   { return true; }
  bool keyPressed(Key key) override;
  void hoverChanged() override                      { startAnimation(); }

private:

  float knobX(int i) const;
  void  userValue(int i, int value);

  int    m_min, m_max;
  int    m_value[2];
  Spring m_shown[2];
  float  m_press[2] = { };
  int    m_active   = 0;         // last knob moved
  int    m_offset   = 0;
  bool   m_down     = false;
  std::function<void(int, int)> m_onChange;
  Value<int> *                  m_source[2] = { };
};


/**
 * @brief Round knob, like the ones of an audio device
 *
 * The finger moves it up / right and down / left from any point. Two taps: back to the initial value.
 */
class Knob : public ValueControl {

public:

  Knob(int min = 0, int max = 100, int value = 0) : ValueControl(min, max, value), m_default(value) { }

  /** @brief Value set by two taps */
  void setDefault(int value)     { m_default = value; }

  /** @brief Small text above the knob */
  void setCaption(char const * value)               { m_caption = value; requestLayout(); invalidate(); }

  /** @brief Shows the value below the knob, with the text given by this function */
  void onText(std::function<std::string(int)> callback)  { m_onText = std::move(callback); requestLayout(); invalidate(); }

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override   { return rectDistance(x, y); }
  Drag dragKind() const override                    { return Drag::Any; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void positionChanged(float, float) override       { invalidate(); }
  int  focusRadius() const override;

private:

  Area     discArea() const;     // without the texts

  std::string m_caption;
  std::function<std::string(int)> m_onText;
  int      m_default;
  int      m_startX = 0, m_startY = 0;
  float    m_startPosition = 0;
  uint32_t m_tapTime = 0;
};


/** @brief Number with the buttons - and +. They repeat while they are held */
class Stepper : public ValueControl {

public:

  Stepper(int min = 0, int max = 100, int value = 0) : ValueControl(min, max, value) { }

  /** @brief printf() format of an int */
  void setFormat(char const * value)                { m_format = value; m_onText = nullptr; invalidate(); }

  /** @brief Function that gives the text of a value, in place of the format: the value can be the index of a list */
  void onText(std::function<std::string(int)> callback)  { m_onText = std::move(callback); invalidate(); }

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override   { return rectDistance(x, y); }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;
  bool animate(float seconds) override;
  void positionChanged(float, float) override       { invalidate(); }
  int  focusRadius() const override;

private:

  void step();

  std::function<std::string(int)> m_onText;
  std::string m_format = "%d";
  int   m_side   = 0;            // -1, +1 = button held
  float m_repeat = 0;            // seconds to the next step
  bool  m_stepped = false;
};


/** @brief Base of the controls that only show a value */
class Indicator : public Widget {

public:

  int  value() const             { return m_value; }
  void setValue(int value, bool animated = true);
  void setRange(int min, int max);

  /** @brief Follows a value */
  void bind(Value<int> & value);

protected:

  Indicator(int min, int max, int value) : m_min(min), m_max(max), m_value(value), m_shown((float) value) { }

  bool  animate(float seconds) override;
  float position() const;        // 0..1, as shown

  // the part shown changed
  virtual void positionChanged(float from, float to) { (void) from; (void) to; invalidate(); }

  int    m_min;
  int    m_max;
  int    m_value;
  Spring m_shown;
};


/** @brief Progress bar */
class Progress : public Indicator {

public:

  Progress(int min = 0, int max = 100, int value = 0) : Indicator(min, max, value) { }

  /** @brief A piece that goes back and forth: something is going on, its duration is not known */
  void setIndeterminate(bool value);

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  bool animate(float seconds) override;
  void positionChanged(float from, float to) override;

private:

  bool  m_indeterminate = false;
  bool  m_seen  = false;
  float m_phase = 0;
};


/** @brief Progress on a ring, with the value in the middle */
class ProgressRing : public Indicator {

public:

  ProgressRing(int min = 0, int max = 100, int value = 0) : Indicator(min, max, value) { }

  /** @brief printf() format of an int */
  void setFormat(char const * value)                { m_format = value; invalidate(); }

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  void positionChanged(float from, float to) override;

private:

  std::string m_format = "%d%%";
};


/** @brief Instrument with a needle and colored zones */
class Gauge : public Indicator {

public:

  Gauge(int min = 0, int max = 100, int value = 0) : Indicator(min, max, value) { }

  /** @brief The zones from the minimum: each one ends at a value. Example: gauge.addZone(70, Role::Ok); */
  void addZone(int end, Role role)                  { m_zones.push_back({ end, role }); invalidate(); }

  /** @brief How the value is written: format of a double, multiplied by scale */
  void setFormat(char const * format, float scale = 1);

  /** @brief Small text below the value */
  void setCaption(char const * value)               { m_caption = value; invalidate(); }

  /** @brief Number of intervals between the marks (default 10) */
  void setTicks(int value)                          { m_ticks = value; invalidate(); }

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  void positionChanged(float from, float to) override;

private:

  struct Zone { int end; Role role; };

  static constexpr float Start = 150;
  static constexpr float Sweep = 240;

  void geometry(float * r, float * cx, float * cy) const;

  std::vector<Zone> m_zones;
  std::string m_format = "%.0f";
  std::string m_caption;
  float       m_scale  = 1;
  uint8_t     m_ticks  = 10;
};


/** @brief Level of a sound: a row (or a column) of lights, with the peak of the last second */
class LevelMeter : public Indicator {

public:

  LevelMeter(bool vertical = false, int min = 0, int max = 100) : Indicator(min, max, min), m_vertical(vertical) { }

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  bool animate(float seconds) override;

private:

  int count() const;

  bool  m_vertical;
  float m_level = 0;             // 0..1
  float m_peak  = 0;
  float m_hold  = 0;             // seconds before the peak falls
};


/** @brief A wheel of items moved by the finger: the one in the middle is the value (0 = first) */
class Roller : public ValueControl {

public:

  Roller(std::vector<std::string> items);

  /** @brief Items made by a function: count = their number */
  Roller(int count, std::function<std::string(int)> item);

  /** @brief After the last item there is the first one */
  void setCyclic(bool value)     { m_cyclic = value; invalidate(); }

  /** @brief Rows on the screen: 3 (default) or 5 */
  void setRows(int value)        { m_rows = value; requestLayout(); }

  int  count() const             { return m_max + 1; }
  void setCount(int value);

  /** @brief Chooses an item without calling onChange() */
  void select(int value, bool animated = true);

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override   { return rectDistance(x, y); }
  Drag dragKind() const override                    { return Drag::Vertical; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;
  bool animate(float seconds) override;
  bool keyPressed(Key key) override;
  void positionChanged(float, float) override       { invalidate(); }
  int  focusRadius() const override;

private:

  int  rowHeight() const         { return dp(32); }
  int  wrap(int value) const;
  void settle(float position);   // goes to the nearest item and chooses it
  void goTo(int value);          // by the shortest way

  std::vector<std::string>        m_items;
  std::function<std::string(int)> m_item;
  bool    m_cyclic = false;
  uint8_t m_rows   = 3;
  float   m_target = 0;          // without limits when it is cyclic
  float   m_last   = 0;
  float   m_speed  = 0;          // items per second
  int     m_y      = 0;
  int     m_startY = 0;
  int     m_width  = 0;          // largest item, calculated once
};


/** @brief Hours and minutes. The value is the number of minutes from midnight */
class TimePicker : public Row {

public:

  TimePicker(int hour = 0, int minute = 0);

  int  hour() const              { return m_hour->value(); }
  int  minute() const            { return m_minute->value(); }
  void setTime(int hour, int minute);

  void onChange(std::function<void(int hour, int minute)> callback)  { m_onChange = std::move(callback); }

  /** @brief The time and a number of minutes (0..1439) follow each other */
  void bind(Value<int> & minutes);

private:

  void changed();

  Roller * m_hour;
  Roller * m_minute;
  std::function<void(int, int)> m_onChange;
  Value<int> *                  m_source = nullptr;
};


/** @brief Day, month and year */
class DatePicker : public Row {

public:

  /** @brief Years that can be chosen: firstYear..lastYear */
  DatePicker(int year, int month, int day, int firstYear = 2000, int lastYear = 2099);

  int  year() const              { return m_year->value() + m_firstYear; }
  int  month() const             { return m_month->value() + 1; }       // 1..12
  int  day() const               { return m_day->value() + 1; }
  void setDate(int year, int month, int day);

  void onChange(std::function<void(int year, int month, int day)> callback)  { m_onChange = std::move(callback); }

  /** @brief Names of the twelve months, for every picker made later. The array must not be deleted */
  static void setMonthNames(char const * const * names)   { s_months = names; }
  static char const * const * monthNames()                { return s_months; }

  static int daysOf(int year, int month);

private:

  void changed();

  static char const * const * s_months;

  int      m_firstYear;
  Roller * m_day;
  Roller * m_month;
  Roller * m_year;
  std::function<void(int, int, int)> m_onChange;
};


/** @brief Choice of a color: a square for saturation and brightness, a bar for the hue. On a VGA the colors are approximated */
class ColorPicker : public Widget {

public:

  ColorPicker(uint32_t color = 0xff0000);
  ~ColorPicker();

  /** @brief 0xRRGGBB */
  uint32_t color() const;
  void     setColor(uint32_t value);

  void onChange(std::function<void(uint32_t)> callback)   { m_onChange = std::move(callback); }

  /** @brief The color and the value (0xRRGGBB) follow each other */
  void bind(Value<uint32_t> & value);

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override   { return rectDistance(x, y); }
  Drag dragKind() const override                    { return Drag::Any; }
  bool dragging() const override                    { return m_part != 0; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override                          { m_part = 0; }

private:

  Area square() const;
  Area bar() const;
  Area sample() const;

  float m_hue = 0;               // 0..360
  float m_saturation = 1;
  float m_brightness = 1;
  int   m_part = 0;              // 1 = square, 2 = bar
  std::function<void(uint32_t)> m_onChange;
  Value<uint32_t> *             m_source = nullptr;
};


/** @} */


} } // end of namespaces
