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
 * @brief FabTouch: lists, charts, calendar
 */


#include <stdint.h>
#include <functional>
#include <string>
#include <vector>

#include "ftwidget.h"
#include "ftvalue.h"


namespace fabgl {
namespace touch {


/** @addtogroup touch
 *  @{ */


/** @brief Content of a row of a ListView */
struct ListRow {
  std::string text;
  std::string detail;            /**< Second line, smaller */
  std::string value;             /**< At the right */
  Icon        icon    = Icon::None;
  Role        color   = Role::Accent;    /**< Of the icon */
  Icon        end     = Icon::None;      /**< At the right, for example Icon::Forward */
  bool        checked = false;
  bool        header  = false;   /**< Title of a group: it can't be chosen */
};


/**
 * @brief A list that scrolls, with any number of rows
 *
 * The rows are not controls: a function gives the content of the ones on the screen, when they are needed. 100000 rows use
 * the same memory as 10. A long list can also be moved quickly with its scroll bar.
 *
 * Example:
 *
 *     auto & list = page.add<ListView>();
 *     list.setGrow(1);
 *     list.setRows(files.size(), [] (int i, ListRow & row) {
 *       row.text   = files[i].name;
 *       row.detail = files[i].size;
 *       row.icon   = Icon::Music;
 *     });
 *     list.onSelect([] (int i) { play(files[i]); });
 */
class ListView : public Scroll {

public:

  /** @brief rowHeight = height of every row, in units */
  ListView(int rowHeight = 46) : m_height(rowHeight)     { }

  /** @brief Number of rows and function that fills them: the row it receives is empty */
  void setRows(int count, std::function<void(int index, ListRow & row)> fill);

  /** @brief Changes the number of rows, and asks again for their content */
  void setCount(int count);
  int  count() const             { return m_count; }

  /** @brief Asks again for the content of the rows on the screen */
  void refresh();

  /** @brief Asks again for the content of a row */
  void refresh(int index);

  /** @brief Draws the rows instead of the list, over its background. area = the row, coordinates of the painter */
  void onDrawRow(std::function<void(int index, Painter & painter, Area const & area)> callback);

  /** @brief A row has been touched */
  void onSelect(std::function<void(int index)> callback)    { m_onSelect = std::move(callback); }

  /** @brief Long press on a row, or right mouse button */
  void onHold(std::function<void(int index)> callback);

  /** @brief Action made by moving a row to the left, for example Icon::Trash and Role::Danger */
  void onSwipeRow(Icon icon, Role color, std::function<void(int index)> callback);

  /** @brief Row shown as chosen, -1 = none */
  void setSelection(int index);
  int  selection() const         { return m_selection; }

  /** @brief A touch also changes selection() */
  void setSelectable(bool value) { m_selectable = value; }

  /** @brief Text shown while the list is moved with the scroll bar. Without it: first letter of the row */
  void setIndex(std::function<std::string(int index)> function)   { m_index = std::move(function); }

  /** @brief Height of the list when it doesn't take the free space (default 5) */
  void setVisibleRows(int value) { m_visibleRows = value; requestLayout(); }

  /** @brief Color behind the rows: Role::Background (default), or Role::Card when the list is in a Card */
  void setBackground(Role value) { m_back = value; invalidate(); }

  /** @brief Scrolls as much as needed to see a row, also just after changing the rows or making the list visible */
  void showRow(int index, bool animated = true);

protected:

  Size measure(int width) override;
  int  contentHeight(int width) override         { (void) width; return m_count * rowHeight(); }
  void layout() override;
  void draw(Painter & painter) override;
  void drawOver(Painter & painter) override;
  bool animate(float seconds) override;
  bool plain() const override                    { return !m_fast; }
  int  touchDistance(int x, int y) const override  { return rectDistance(x, y) ? -1 : 0; }
  Drag dragKind() const override                 { return m_fast ? Drag::Vertical : m_onSwipe ? Drag::Horizontal : Drag::None; }
  bool dragging() const override                 { return m_fast || m_swiping; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;
  bool focusable() const override                { return true; }
  bool keyPressed(Key key) override;
  void hoverChanged() override                   { }

private:

  struct Slot {
    int     index = -1;
    ListRow row;
  };

  int  rowHeight() const         { return dp(m_height); }
  int  rowAt(int y) const;
  ListRow const & row(int index);
  Area rowArea(int index) const  { return Area(0, index * rowHeight() - position(), m_area.w, rowHeight()); }
  void drawRow(Painter & painter, Area const & area, int index);
  void choose(int index);
  void fastTo(int y);

  int      m_height;
  int      m_count       = 0;
  int      m_visibleRows = 5;
  int      m_selection   = -1;
  int      m_current     = 0;    // row of the keyboard
  bool     m_selectable  = false;
  bool     m_fast        = false;        // moved with the scroll bar
  bool     m_swiping     = false;
  bool     m_leaving     = false;        // the moved row goes out
  Role     m_back        = Role::Background;
  Icon     m_swipeIcon   = Icon::None;
  Role     m_swipeColor  = Role::Danger;
  int      m_pressed     = -1;   // row under the finger
  int      m_held        = -1;   // the last one
  int      m_hot         = -1;   // row with the light
  float    m_time        = 0;
  int      m_startX      = 0;
  int      m_moved       = -1;   // row moved to the left
  Spring   m_offset;
  std::vector<Slot> m_slots;     // rows on the screen, used again for the next ones
  std::function<void(int, ListRow &)>              m_fill;
  std::function<void(int, Painter &, Area const &)> m_onDrawRow;
  std::function<void(int)>                         m_onSelect;
  std::function<void(int)>                         m_onHold;
  std::function<void(int)>                         m_onSwipe;
  std::function<std::string(int)>                  m_index;
};


/** @brief How the values of a ChartSeries are drawn */
enum class ChartStyle : uint8_t { Line, Area, Bars };


class Chart;


/** @brief Values of a Chart. See Chart::addSeries() */
class ChartSeries {

public:

  /** @brief Adds a value at the end. The oldest one leaves when there are more than the points of the chart */
  void push(float value);

  /** @brief Replaces all the values. On the TFT displays they change gradually */
  void set(std::vector<float> values);

  void clear()                               { set({ }); }

  int   count() const                        { return m_values.size(); }
  float at(int index) const                  { return m_values[(m_first + index) % m_values.size()]; }

private:

  friend class Chart;

  ChartSeries(Chart & chart, char const * name, Role color, ChartStyle style) : m_chart(chart), m_name(name), m_color(color), m_style(style) { }

  Chart &            m_chart;
  std::string        m_name;
  Role               m_color;
  ChartStyle         m_style;
  std::vector<float> m_values;
  std::vector<float> m_old;      // before set()
  int                m_first = 0;
};


/**
 * @brief Chart with lines, areas and bars
 *
 * A finger on the chart shows the values of that point.
 *
 * Example, a chart that moves:
 *
 *     auto & chart = page.add<Chart>(60);
 *     auto & temperature = chart.addSeries("Temperature");
 *     app.every(1000, [&] { temperature.push(readSensor()); });
 */
class Chart : public Widget {

public:

  /** @brief points = values along the chart: with more of them the oldest leave. 0 = as many as the values */
  Chart(int points = 0) : m_points(points)       { }
  ~Chart();

  ChartSeries & addSeries(char const * name = "", Role color = Role::Accent, ChartStyle style = ChartStyle::Line);

  /** @brief Fixed limits of the vertical axis. Without it they follow the values */
  void setRange(float min, float max);

  /** @brief printf() format of the numbers (default "%g") */
  void setFormat(char const * format)            { m_format = format; update(true); }

  /** @brief Texts below the points. When there isn't enough room some are not shown */
  void setLabels(std::vector<std::string> labels);

  /** @brief False: only the values, without numbers and lines */
  void setAxes(bool value)                       { m_axes = value; update(true); }

  /** @brief Color behind the chart: Role::Card (default) or Role::Background */
  void setBackground(Role value)                 { m_back = value; invalidate(); }

protected:

  friend class ChartSeries;

  Size measure(int width) override               { return Size { width, dp(150) }; }
  void layout() override                         { update(true); }
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override  { return rectDistance(x, y) ? -1 : 0; }
  Drag dragKind() const override                 { return Drag::Horizontal; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override              { pressed(x, y); }
  void released(int, int) override               { canceled(); }
  void canceled() override;
  bool animate(float seconds) override;

private:

  bool isVisibleNow() const;     // a change of the values may be animated
  void update(bool all);         // limits and margins. all = something around the plot has changed
  int  columns() const;
  int  column(ChartSeries const & s, int index) const;
  float columnX(int column) const;
  float value(ChartSeries const & s, int index) const;     // during a change
  float valueY(float value) const;
  void drawArea(Painter & painter, ChartSeries const & s);
  void drawLine(Painter & painter, ChartSeries const & s);
  void drawBars(Painter & painter, ChartSeries const & s, int index, int count);
  std::string format(float value) const;

  std::vector<ChartSeries *> m_series;
  std::vector<std::string>   m_labels;
  std::string m_format  = "%g";
  int         m_points;
  bool        m_fixed   = false;
  bool        m_axes    = true;
  Role        m_back    = Role::Card;
  float       m_min     = 0, m_max = 1;          // fixed limits
  float       m_low     = 0, m_high = 1, m_step = 1;       // in use
  Area        m_plot;
  int         m_touched = -1;    // column under the finger
  float       m_change  = 1;     // 0..1
};


/** @brief A day */
struct Date {
  int16_t year  = 2027;
  uint8_t month = 1;             // 1..12
  uint8_t day   = 1;             // 1..31

  bool operator==(Date const & d) const          { return number() == d.number(); }
  bool operator!=(Date const & d) const          { return number() != d.number(); }
  bool operator<(Date const & d) const           { return number() < d.number(); }

  /** @brief 0 = Monday ... 6 = Sunday */
  int weekday() const;

  /** @brief The day after "days" days (negative = before) */
  Date plus(int days) const;

private:
  int number() const                             { return year * 512 + month * 32 + day; }
};


/**
 * @brief A month of a calendar, to choose a day or a period
 *
 * The arrows and a horizontal movement of the finger change the month, a touch on the title shows the months of the year.
 * The names of the months are the ones of DatePicker::setMonthNames().
 */
class Calendar : public Widget {

public:

  Calendar(Date const & date = Date());

  Date const & date() const                      { return m_date; }

  /** @brief Changes the day without calling onSelect() */
  void setDate(Date const & value);

  /** @brief Day with a line around */
  void setToday(Date const & value)              { m_today = value; m_hasToday = true; invalidate(); }

  /** @brief Choice of a period: first day, then last day */
  void setPeriodMode(bool value)                 { m_periods = value; m_end = m_date; invalidate(); }

  /** @brief Last day of the period. The first one is date() */
  Date const & endDate() const                   { return m_end; }
  void setPeriod(Date const & first, Date const & last);

  /** @brief Days that can be chosen */
  void setLimits(Date const & first, Date const & last)  { m_first = first; m_last = last; invalidate(); }

  /** @brief Shows a dot below some days: the function returns its color, or Role::Count = no dot */
  void setMarks(std::function<Role(Date const &)> function)  { m_marks = std::move(function); invalidate(); }

  /** @brief First day of the week: 0 = Monday (default), 6 = Sunday */
  void setFirstWeekday(int value)                { m_firstWeekday = value; invalidate(); }

  /** @brief Shows a month without changing the day */
  void showMonth(int year, int month);

  /** @brief Called when the user chooses a day. In the period mode also at the last one: see endDate() */
  void onSelect(std::function<void(Date const &)> callback)  { m_onSelect = std::move(callback); }

  /** @brief The day and the value follow each other */
  void bind(Value<Date> & value);

  /** @brief Names of the seven days from Monday, for every calendar. The array must not be deleted */
  static void setDayNames(char const * const * names)        { s_days = names; }

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override  { return rectDistance(x, y) ? -1 : 0; }
  Drag dragKind() const override                 { return Drag::Horizontal; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;
  bool focusable() const override                { return true; }
  bool keyPressed(Key key) override;

private:

  static constexpr int Previous = -2, Next = -3, Title = -4, Nothing = -1;

  int  headerHeight() const                      { return dp(36); }
  int  namesHeight() const                       { return dp(20); }
  int  partAt(int x, int y) const;               // cell, or one of the constants
  Area partArea(int part) const;
  Date cellDate(int cell) const;
  bool allowed(Date const & d) const             { return !(d < m_first) && !(m_last < d); }
  void drawDay(Painter & painter, int cell);
  void move(int months);
  void choose(Date const & d);

  static char const * const * s_days;

  Date     m_date, m_end, m_today, m_cursor;
  Date     m_first = { 1900, 1, 1 }, m_last = { 2999, 12, 31 };
  int16_t  m_year;
  uint8_t  m_month;
  uint8_t  m_firstWeekday = 0;
  bool     m_hasToday = false;
  bool     m_periods  = false;
  bool     m_choosingEnd = false;
  bool     m_months   = false;   // the months of the year are shown
  int      m_part     = Nothing; // under the finger
  int      m_startX   = 0;
  std::function<Role(Date const &)>  m_marks;
  std::function<void(Date const &)>  m_onSelect;
  Value<Date> *                      m_source = nullptr;
};


/** @} */


} } // end of namespaces
