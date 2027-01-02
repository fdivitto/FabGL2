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
 * @brief FabTouch controls for musical applications: piano keyboard, drum pads, step grid
 */


#include "ftwidget.h"


namespace fabgl {
namespace touch {


/** @addtogroup touch
 *  @{ */


/**
 * @brief Keyboard of a piano: every finger plays its key, and slides to the other ones
 *
 * The application can also press the keys, for example the ones of a real keyboard: a note plays while somebody holds it.
 *
 * Example:
 *
 *     auto & piano = page.add<Piano>(25, 60);       // two octaves from C4
 *     piano.setGrow(1);
 *     piano.onNote([] (int note, bool on) {
 *       if (on)
 *         synth.noteOn(note);
 *       else
 *         synth.noteOff(note);
 *     });
 */
class Piano : public Widget {

public:

  /**
   * @param keys Number of keys, black ones included. The first and the last should be white
   * @param note MIDI note of the first key (60 = C4)
   */
  Piano(int keys = 25, int note = 60);

  /** @brief MIDI note of the first key. The notes that are playing are released */
  void setNote(int value);
  int  note() const              { return m_note; }

  int  keys() const              { return m_state.size(); }

  /** @brief Texts on the keys, from the first one: for example the keys of the computer that play them. Empty = no text */
  void setLabels(std::vector<std::string> labels)   { m_labels = std::move(labels); invalidate(); }

  /** @brief Names of the white keys: "C4"... (default true) */
  void setNames(bool value)      { m_names = value; invalidate(); }

  /** @brief Called when a note starts (true) and when it ends (false) */
  void onNote(std::function<void(int note, bool on)> callback)   { m_onNote = std::move(callback); }

  /**
   * @brief Presses a key, as a finger does. Nothing happens if this source already holds it
   *
   * @param note MIDI note. The ones that are not on the keyboard are ignored
   * @param source Who presses it, 0..3: the note ends when nobody holds it
   */
  void press(int note, int source = 0)              { hold(note - m_note, 1 << source, true); }
  void release(int note, int source = 0)            { hold(note - m_note, 1 << source, false); }

  /** @brief Releases all the keys */
  void releaseAll();

  bool isDown(int note) const;

  /** @brief Shows a key as pressed without calling onNote(): for the notes played by somebody else */
  void setLit(int note, bool value)                 { hold(note - m_note, Lit, value); }

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override   { return rectDistance(x, y) ? -1 : 0; }
  Drag dragKind() const override                    { return Drag::Any; }
  bool dragging() const override                    { return true; }
  bool manyFingers() const override                 { return true; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override                 { pressed(x, y); }
  void released(int x, int y) override;
  void canceled() override;

private:

  static constexpr uint8_t Lit    = 0x80;
  static constexpr uint8_t Finger = 0x10;       // the other finger is the next bit

  bool isBlack(int key) const;
  Area keyArea(int key) const;
  int  keyAt(int x, int y) const;
  void hold(int key, int source, bool on);
  void slide(int finger, int key);
  void drawKey(Painter & painter, int key);

  int                      m_note;
  int                      m_whites;
  bool                     m_names = true;
  int                      m_finger[2] = { -1, -1 };      // key of each finger
  std::vector<uint8_t>     m_state;                       // who holds each key
  std::vector<std::string> m_labels;
  std::function<void(int, bool)> m_onNote;
};


/**
 * @brief Pads to be played with the fingers, as soon as they are touched
 *
 * Example:
 *
 *     auto & pads = page.add<Pads>(4, 2);
 *     pads.setGrow(1);
 *     pads.setText(0, "Bass");
 *     pads.setText(1, "Closed\nhat");
 *     pads.onPress([] (int pad) { drums.trigger(pad); });
 */
class Pads : public Widget {

public:

  Pads(int columns, int rows = 1);

  int  count() const             { return m_pads.size(); }

  /** @brief Text of a pad, in the middle. "\n" = next line */
  void setText(int pad, char const * text);

  /** @brief Small text in a corner: for example the key of the computer that plays the pad */
  void setLabel(int pad, char const * text);

  /** @brief Called when a finger touches a pad */
  void onPress(std::function<void(int pad)> callback)     { m_onPress = std::move(callback); }

  /** @brief Called when nobody presses it any more */
  void onRelease(std::function<void(int pad)> callback)   { m_onRelease = std::move(callback); }

  /** @brief Presses a pad, as a finger does, until release() */
  void press(int pad)                               { hold(pad, Key, true); }
  void release(int pad)                             { hold(pad, Key, false); }

  bool isDown(int pad) const                        { return m_pads[pad].state & (Key | Finger | Finger << 1); }

  /** @brief Lights a pad without pressing it: its sound has been played by somebody else */
  void setLit(int pad, bool value)                  { change(pad, Lit, value); }

  /** @brief A pad that doesn't play, drawn with less contrast. It can be pressed */
  void setMuted(int pad, bool value)                { change(pad, Muted, value); }

  /** @brief Pad with a line around it, -1 = none */
  void setSelection(int pad);
  int  selection() const         { return m_selection; }

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override   { return rectDistance(x, y) ? -1 : 0; }
  Drag dragKind() const override                    { return Drag::Any; }
  bool dragging() const override                    { return true; }
  bool manyFingers() const override                 { return true; }
  void pressed(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;

private:

  static constexpr uint8_t Lit    = 1;
  static constexpr uint8_t Muted  = 2;
  static constexpr uint8_t Key    = 4;
  static constexpr uint8_t Finger = 8;          // the other finger is the next bit

  struct Pad {
    std::string text;
    std::string label;
    uint8_t     state = 0;
  };

  Area padArea(int pad) const;
  void change(int pad, int bits, bool on);
  void hold(int pad, int source, bool on);
  void drawPad(Painter & painter, int pad);

  int              m_columns;
  int              m_rows;
  int              m_selection = -1;
  int              m_finger[2] = { -1, -1 };      // pad of each finger
  std::vector<Pad> m_pads;
  std::function<void(int)> m_onPress;
  std::function<void(int)> m_onRelease;
};


/**
 * @brief Grid of a step sequencer: a row for each instrument, a column for each step
 *
 * A cell has a value: 0 = empty, 1 = soft, 2 = normal, 3 = accent. A tap fills an empty cell (normal) or clears a full one, and the
 * finger that slides does the same to the other cells of the row. A long press, the right mouse button and the mouse wheel change the
 * value of a cell.
 *
 * Example:
 *
 *     auto & grid = page.add<StepGrid>(16, 16);
 *     grid.setGrow(1);
 *     grid.setVisibleRows(0, 8);                 // larger cells, for the fingers
 *     grid.setLabel(0, "Bass");
 *     grid.onChange([] (int row, int column, int value) { pattern.set(column, row, value); });
 *     app.every(20, [&grid] { grid.setPlayhead(drums.step()); });
 */
class StepGrid : public Widget {

public:

  StepGrid(int rows = 16, int columns = 16);

  int  rows() const              { return m_rows.size(); }
  int  columns() const           { return m_columns; }

  /** @brief Name of a row, at its left */
  void setLabel(int row, char const * text);

  /** @brief Changes a cell without calling onChange() */
  void setValue(int row, int column, int value);
  int  value(int row, int column) const             { return m_cells[row * m_columns + column]; }

  /** @brief Called when the user changes a cell */
  void onChange(std::function<void(int row, int column, int value)> callback)   { m_onChange = std::move(callback); }

  /** @brief Called when the name of a row is touched */
  void onLabel(std::function<void(int row)> callback)     { m_onLabel = std::move(callback); }

  /** @brief Long press on the name of a row, or right mouse button */
  void onLabelHold(std::function<void(int row)> callback) { m_onLabelHold = std::move(callback); }

  /** @brief Column being played, -1 = none */
  void setPlayhead(int column);
  int  playhead() const          { return m_playhead; }

  /** @brief Columns in use, from the left: the others are empty and can't be touched */
  void setActiveColumns(int value);
  int  activeColumns() const     { return m_active; }

  /** @brief Number written above the first column (default 1) */
  void setFirstNumber(int value);

  /** @brief Rows shown: fewer rows are taller. The values of the others don't change */
  void setVisibleRows(int first, int count);
  int  firstRow() const          { return m_first; }
  int  visibleRows() const       { return m_shown; }

  /** @brief Row with its name in the accent color, -1 = none */
  void setSelection(int row);
  int  selection() const         { return m_selection; }

  /** @brief A row that doesn't play, drawn with less contrast */
  void setMuted(int row, bool value);

  /** @brief Small light beside the name of the row */
  void setLit(int row, bool value);

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override   { return rectDistance(x, y) ? -1 : 0; }
  Drag dragKind() const override                    { return Drag::Any; }
  bool dragging() const override                    { return m_row >= 0; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;
  bool wheelTurned(int steps) override;

private:

  struct Row {
    std::string label;
    bool        muted = false;
    bool        lit   = false;
  };

  int  labelWidth() const        { return dp(58); }
  int  headerHeight() const      { return dp(14); }
  Area rowArea(int row) const;               // the whole row
  Area cellArea(int row, int column) const;
  Area columnArea(int column) const;         // with its number
  bool cellAt(int x, int y, int & row, int & column) const;        // column -1 = name of the row
  void changeByUser(int row, int column, int value);
  void paintTo(int column);
  void held();

  int                  m_columns;
  int                  m_active;
  int                  m_number    = 1;
  int                  m_playhead  = -1;
  int                  m_selection = -1;
  int                  m_first     = 0;
  int                  m_shown;
  std::vector<Row>     m_rows;
  std::vector<uint8_t> m_cells;

  // finger
  int                  m_row     = -1;       // row being changed, -1 = none
  int                  m_column  = 0;
  int                  m_paint   = 0;        // value given to the cells
  bool                 m_clears  = false;    // the cell is cleared when the finger leaves it

  std::function<void(int, int, int)> m_onChange;
  std::function<void(int)>           m_onLabel;
  std::function<void(int)>           m_onLabelHold;
};


/** @} */


} } // end of namespaces
