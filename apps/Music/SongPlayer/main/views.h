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


// Controls of SongPlayer. They don't depend on the hardware

#pragma once

#include <stdint.h>

#include <functional>
#include <string>
#include <vector>

#include "touch/fabtouch.h"


namespace ft = fabgl::touch;


// color of a track
ft::RGB565 trackColor(int track);

// background of what is chosen: a darker accent color
ft::RGB565 chosenColor();

// the colors above, for App::setExtraColors()
std::vector<uint32_t> extraColors();


// A button that shows a state decided by the application
class StateButton : public ft::Button {

public:

  StateButton(char const * text, ft::Icon icon = ft::Icon::None)
    : Button(text, ft::ButtonStyle::Tonal, icon) { setCheckable(true); }

  // role = color when it is on
  void set(char const * text, bool on, ft::Role role = ft::Role::Accent);

  ft::Role role() const { return m_role; }

protected:

  ft::Size measure(int width) override;
  void clicked() override;
};


// Title of the song and, at the right, tempo and position
class Header : public ft::Widget {

public:

  void setSong(std::string const & title, std::string const & details);

  // in red instead of the details, "" = none
  void setMessage(std::string const & text);

  void setInfo(std::string const & text);

protected:

  ft::Size measure(int width) override;
  void draw(ft::Painter & painter) override;

private:

  int infoWidth() const { return dp(112); }

  std::string m_title;
  std::string m_details;
  std::string m_message;
  std::string m_info;
};


// The pages, at the left. It answers when it is touched
class Rail : public ft::Widget {

public:

  std::function<void(int)> onSelect;

  void select(int index);

protected:

  ft::Size measure(int width) override;
  void draw(ft::Painter & painter) override;
  int  touchDistance(int x, int y) const override { return rectDistance(x, y); }
  void pressed(int x, int y) override;

private:

  static constexpr int Count = 5;

  ft::Area item(int index) const { return ft::Area(0, index * m_area.h / Count, m_area.w, (index + 1) * m_area.h / Count - index * m_area.h / Count); }

  int m_index = 0;
};


// Position in the song: it can be moved with the finger
class Timeline : public ft::Widget {

public:

  std::function<void(float)> onSeek;

  // seconds. marks = start of the parts
  void setSong(float duration, std::vector<float> const & marks);

  // repeated part, to = 0: none
  void setLoop(float from, float to);

  void setPosition(float seconds);

protected:

  ft::Size measure(int width) override;
  void draw(ft::Painter & painter) override;
  int  touchDistance(int x, int y) const override { return rectDistance(x, y); }
  ft::Drag dragKind() const override              { return ft::Drag::Any; }
  bool dragging() const override                  { return m_drag >= 0; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;

private:

  float shown() const             { return m_drag >= 0 ? m_drag : m_position; }
  int   knobX(float seconds) const;
  int   lineY() const             { return m_area.h * 7 / 10; }
  void  update();                 // draws again what changed

  float m_duration = 0;
  float m_position = 0;
  float m_drag     = -1;
  float m_loopFrom = 0;
  float m_loopTo   = 0;
  std::vector<float> m_marks;
  int   m_lastX    = -1;
  int   m_lastSec  = -1;
};


// - Name + : a touch on the value goes back to the original one
class ValueStepper : public ft::Widget {

public:

  ValueStepper(char const * name, bool repeat = true) : m_name(name), m_repeat(repeat) { }

  std::function<void(int)> onStep;
  std::function<void()>    onReset;

  void setText(std::string const & text);

protected:

  ft::Size measure(int width) override;
  void draw(ft::Painter & painter) override;
  int  touchDistance(int x, int y) const override { return rectDistance(x, y); }
  void pressed(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;
  bool wheelTurned(int steps) override;
  bool animate(float seconds) override;
  bool focusable() const override                 { return true; }
  bool keyPressed(ft::Key key) override;
  int  focusRadius() const override;

private:

  void step(int direction);

  char const * m_name;
  bool         m_repeat;
  std::string  m_text;
  int          m_side = 0;         // button held
  float        m_time = 0;         // seconds to the next step
};


// MIDI: notes of some bars. MOD: rows of the pattern. A touch moves the song there
class SongView : public ft::Widget {

public:

  std::function<void(int)> onMute;     // title of a channel of a module

  // reads the song of the engine
  void songChanged();

  // the song can't be read: it is being loaded
  void clear();

  // the repeated part or the silent tracks have changed
  void update()                   { invalidate(); }

  void tick();

protected:

  ft::Size measure(int width) override;
  void layout() override;
  void draw(ft::Painter & painter) override;
  int  touchDistance(int x, int y) const override { return rectDistance(x, y); }
  void released(int x, int y) override;

private:

  enum class Kind { None, MIDI, MOD };

  struct Note {
    int16_t x, y, w;
    uint8_t h;
    uint8_t track;
  };

  void setWindow(bool always);
  void findNotes();
  int  tickX(uint32_t tick) const;
  int  keyY(int key) const;
  int  drumsHeight() const        { return m_drums ? m_area.h / 6 : 0; }
  int  topHeight() const          { return dp(18); }
  uint32_t offTracks() const;
  void drawRoll(ft::Painter & painter);
  void drawPattern(ft::Painter & painter);

  // pattern
  int  rowsShown() const          { return (m_area.h - dp(22)) / dp(15) >= 16 ? 16 : 8; }
  int  rowHeight() const          { return (m_area.h - dp(22)) / rowsShown(); }
  int  channelsShown() const;
  int  columnWidth() const        { return (m_area.w - dp(32)) / channelsShown(); }

  Kind     m_kind     = Kind::None;
  int      m_minKey   = 48;
  int      m_maxKey   = 72;
  bool     m_drums    = false;
  int      m_bars     = 2;
  int      m_firstBar = -1;
  uint32_t m_start    = 0;             // ticks
  uint32_t m_end      = 0;
  int      m_playX    = -1;
  int      m_order    = -1;
  int      m_row      = -1;
  uint32_t m_off      = 0;             // silent tracks, as drawn
  std::vector<Note> m_notes;
};


struct SongRow {
  std::string path;
  std::string title;
  bool        folder;
};


// The songs of a source, with buttons at the right of each row
class SongList : public ft::ListView {

public:

  static constexpr int RowHeight = 46;

  SongList();

  // zone = button at the right, from the last one. -1 = the song
  std::function<void(int row, int zone)> onRow;

  std::vector<SongRow> rows;

  // state of the rows, set by the application before update()
  struct State {
    bool        numbered = false;      // set list
    bool        editing  = false;      // buttons to move and remove
    int         playing  = -1;         // row of the song in use
    int         confirm  = -1;         // row that asks for another touch
    std::vector<bool> inList;          // already in the set list
  } state;

  std::string emptyText;

  void update();

protected:

  void draw(ft::Painter & painter) override;
  void pressed(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;

private:

  int  zones(int row) const;
  int  zoneWidth() const          { return dp(42); }
  void drawSong(int row, ft::Painter & painter, ft::Area const & area);
  void setDown(int row);

  int m_zone = -1;
  int m_down = -1;
};


// A list of texts: a touch chooses one
class ChoiceList : public ft::ListView {

public:

  static constexpr int RowHeight = 42;

  // strong = the chosen one has the accent color
  ChoiceList(bool strong = true);

  std::function<void(int row)> onChoose;

  std::vector<std::string> rows;
  int                      chosen = -1;

  void update();

protected:

  void draw(ft::Painter & painter) override;

private:

  bool m_strong;
};


struct SampleRow {
  int         sample;
  std::string name;
  bool        drum;
};


// The samples of a module: notes or drums
class SampleList : public ft::ListView {

public:

  SampleList();

  std::function<void(int row)> onChoose;

  std::vector<SampleRow> rows;

  void update();
};


// Volume, mute and solo of a track, or the master volume. What it shows is read by tick(): a song may be loading while it is drawn
class Strip : public ft::Widget {

public:

  enum { Master = -1, Empty = -2 };

  Strip();

  std::function<void(int)> onInstrument;
  std::function<void(int)> onEffects;
  std::function<void()>    onMaster;
  std::function<void()>    onChange;       // mute or solo

  void setTrack(int track);
  int  track() const              { return m_track; }
  void tick();

protected:

  ft::Size measure(int width) override;
  void layout() override;
  void draw(ft::Painter & painter) override;
  int  touchDistance(int x, int y) const override { return m_track == Empty ? -1 : rectDistance(x, y); }
  ft::Drag dragKind() const override              { return ft::Drag::Any; }
  bool dragging() const override                  { return m_part == Part::Fader; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;
  bool wheelTurned(int steps) override;
  bool focusable() const override                 { return m_track != Empty; }
  bool keyPressed(ft::Key key) override;
  void hoverChanged() override                    { }

private:

  enum class Part { None, Name, Mute, Solo, Fader, Effects };

  int  value() const              { return m_value; }
  void setValue(int value);
  int  faderY(int value) const    { return m_faderY + knob() / 2 + (100 - value) * (m_faderH - knob()) / 100; }
  int  knob() const               { return dp(20); }
  int  meterX() const             { return m_area.w - dp(15); }
  int  meterWidth() const         { return dp(8); }
  void splitName();
  void invalidateFader();
  void invalidateButtons()        { invalidate(ft::Area(0, m_buttonY, m_area.w, m_buttonH)); }
  ft::Area effectsArea() const    { return ft::Area(dp(3), m_effectsY, m_area.w - 2 * dp(3), m_effectsH); }

  int   m_track = Empty;
  Part  m_part  = Part::None;
  Part  m_last  = Part::None;      // for the double tap
  int   m_startY     = 0;
  int   m_startValue = 0;

  // what is shown
  int   m_value = 0;
  bool  m_mute  = false;
  bool  m_solo  = false;
  bool  m_own   = false;           // effects different from the ones of the song
  int   m_number = 0;
  std::string m_text;
  std::string m_line[2];
  ft::Font const * m_nameFont = nullptr;
  float m_level = 0;
  int   m_meter = 0;               // pixels

  int   m_nameH = 0, m_buttonY = 0, m_buttonH = 0, m_faderY = 0, m_faderH = 1, m_effectsY = 0, m_effectsH = 0;
  bool  m_tall  = false;           // the volume in dB has its own place
};


// Slider with name and value. It moves with the finger, without jumping where it has been touched
class NamedSlider : public ft::Widget {

public:

  NamedSlider(char const * name);

  std::function<void(int)> onChange;
  std::function<void()>    onReset;        // double tap

  // own = false: value of the song, in another color
  void set(int value, std::string const & text, bool own = true);

protected:

  ft::Size measure(int width) override;
  void draw(ft::Painter & painter) override;
  int  touchDistance(int x, int y) const override { return rectDistance(x, y); }
  ft::Drag dragKind() const override              { return ft::Drag::Any; }
  bool dragging() const override                  { return m_drag; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;
  bool wheelTurned(int steps) override;
  bool focusable() const override                 { return true; }
  bool keyPressed(ft::Key key) override;
  int  focusRadius() const override               { return dp(8); }
  void hoverChanged() override                    { }

private:

  int  left() const               { return m_area.w * 24 / 100 + dp(11); }
  int  right() const              { return m_area.w - m_area.w * 21 / 100 - dp(11); }
  void change(int value);

  char const * m_name;
  std::string  m_text;
  int          m_value = 0;
  bool         m_own   = true;
  bool         m_drag  = false;
  int          m_startX     = 0;
  int          m_startValue = 0;
};


// Bar and beat in large figures
class BeatView : public ft::Widget {

public:

  void tick();

protected:

  ft::Size measure(int width) override;
  void draw(ft::Painter & painter) override;

private:

  int  m_bar     = 0;              // -1 = count-in
  int  m_beat    = 0;
  int  m_beats   = 4;
  bool m_playing = false;
};


// Lyrics, or the next song
class WordsView : public ft::Widget {

public:

  void songChanged(std::string const & next);
  void tick();

protected:

  ft::Size measure(int width) override;
  void layout() override          { prepare(); }
  void draw(ft::Painter & painter) override;

private:

  struct Piece {
    int         x;
    std::string text;
  };

  void prepare();

  std::string        m_next;
  int                m_line     = -1;
  int                m_syllable = -1;
  bool               m_words    = false;     // lyrics, else the next song
  std::vector<Piece> m_lines[3];
  ft::Font const *   m_font     = nullptr;
};


// Parts of the song: a touch jumps there at the end of the bar
class PadsView : public ft::Widget {

public:

  PadsView(int rows) : m_rows(rows) { }

  void songChanged();
  void tick();

protected:

  ft::Size measure(int width) override;
  void draw(ft::Painter & painter) override;
  int  touchDistance(int x, int y) const override { return rectDistance(x, y); }
  void pressed(int x, int y) override;
  void hoverChanged() override                    { }

private:

  static constexpr int Columns = 4;

  int  pads() const               { return Columns * m_rows; }
  bool paged() const              { return (int) m_names.size() > pads(); }
  int  perPage() const            { return paged() ? pads() - 1 : pads(); }
  ft::Area pad(int index) const;

  int m_rows;
  int m_page    = 0;
  int m_current = -1;
  int m_pending = -1;
  std::vector<std::string> m_names;
};
