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


// Controls of the player: header, page selector, time line, piano roll / pattern, mixer strips, live view

#pragma once

#include "engine.h"
#include "widgets.h"


Ink trackInk(int track);


class Label : public Widget {

public:

  Label(fabgl::uiWindow * parent, int x, int y, int w, int h, char const * text)
    : Widget(parent, x, y, w, h), m_text(text) { }

  void paint(Surface & s) override;

private:

  char const * m_text;
};


// text that changes
class TextLine : public Widget {

public:

  using Widget::Widget;

  void set(std::string const & text);
  void paint(Surface & s) override;

private:

  std::string m_text;
};


// title of the song, tempo and position
class Header : public Widget {

public:

  using Widget::Widget;

  void setMessage(std::string const & text);
  void setPlace(int index, int count);
  void tick();
  void paint(Surface & s) override;

private:

  int infoWidth() const { return H >= 44 ? 170 : 112; }

  std::string m_message;
  std::string m_info;
  int         m_index = -1;
  int         m_count = 0;
};


// page selector
class Rail : public Widget {

public:

  using Widget::Widget;

  std::function<void(int)> onSelect;

  void select(int index);
  void paint(Surface & s) override;
  void touchDown(int x, int y) override;

private:

  int m_index = 0;
};


// position in the song: it can be dragged
class Timeline : public Widget {

public:

  using Widget::Widget;

  void tick();
  void paint(Surface & s) override;
  void touchDown(int x, int y) override;
  void touchMove(int x, int y) override;
  void touchUp(int x, int y) override;

private:

  int   knobX(float position) const;
  float shown() const { return m_drag >= 0 ? m_drag : engine.position(); }

  int   m_lastX   = -1;
  int   m_lastSec = -1;
  float m_drag    = -1;
};


// piano roll of a MIDI file, patterns of a module
class SongView : public Widget {

public:

  using Widget::Widget;

  void songChanged();
  void tick();
  void paint(Surface & s) override;
  void touchUp(int x, int y) override;

private:

  // MIDI
  void paintRoll(Surface & s);
  void setWindow();
  int  tickX(uint32_t tick) const;
  // MOD
  void paintPattern(Surface & s);
  int  rowsShown() const;
  int  rowHeight() const   { return (H - TITLE) / rowsShown(); }
  int  channelsShown() const;

  static constexpr int TITLE = 24;

  uint32_t m_start = 0, m_end = 0;       // ticks in the window
  int      m_firstBar = 0;
  int      m_bars     = 4;
  int      m_minKey   = 36, m_maxKey = 84;
  bool     m_drums    = false;
  int      m_playX    = -1;
  int      m_order    = -1;
  int      m_row      = -1;
};


// a track of the mixer
class StripView : public Widget {

public:

  enum { Master = -1, Empty = -2 };

  StripView(fabgl::uiWindow * parent, int x, int y, int w, int h, bool big);

  std::function<void(int)> onInstrument;
  std::function<void(int)> onEffects;
  std::function<void()>    onMaster;
  std::function<void()>    onChange;

  void setTrack(int track);
  void tick();
  void paint(Surface & s) override;
  void touchDown(int x, int y) override;
  void touchMove(int x, int y) override;
  void touchUp(int x, int y) override;
  void doubleTap(int x, int y) override;
  void wheel(int delta) override;

private:

  int  value() const         { return m_track == Master ? engine.masterFader() : engine.fader(m_track); }
  void setValue(int value);
  int  faderY(int value) const { return m_faderY + KNOB / 2 + (100 - value) * (m_faderH - KNOB) / 100; }

  static constexpr int KNOB = 22;

  bool  m_big;
  int   m_track = Empty;
  int   m_nameH, m_buttonY, m_buttonH, m_faderY, m_faderH, m_effectsY, m_effectsH;
  bool  m_name  = false;       // touching the name
  bool  m_fx    = false;       // touching FX
  bool  m_fader = false;       // dragging the fader
  int   m_startY = 0;
  int   m_startValue = 0;
  float m_level = 0;
  int   m_shown = 0;           // pixels of the level
  std::string m_text;
};


// bar and beat in large figures
class BeatView : public Widget {

public:

  using Widget::Widget;

  void tick();
  void paint(Surface & s) override;

private:

  void read(int * bar, int * beat, int * beats) const;

  int m_bar  = -1;
  int m_beat = -1;
};


// lyrics, or the next song
class WordsView : public Widget {

public:

  using Widget::Widget;

  void setNext(std::string const & title) { m_next = title; }
  void tick();
  void paint(Surface & s) override;

private:

  void find(int * line, int * syllable) const;

  std::string m_next;
  int         m_line     = -1;
  int         m_syllable = -1;
};


// parts of the song: a touch jumps there at the end of the bar
class PadsView : public Widget {

public:

  PadsView(fabgl::uiWindow * parent, int x, int y, int w, int h, int rows)
    : Widget(parent, x, y, w, h), m_rows(rows) { }

  void songChanged();
  void tick();
  void paint(Surface & s) override;
  void touchDown(int x, int y) override;

private:

  static constexpr int COLUMNS = 4;

  int  pads() const { return COLUMNS * m_rows; }
  bool paged() const { return (int) engine.sections().size() > pads(); }

  int m_rows;
  int m_page    = 0;
  int m_current = -1;
  int m_pending = -1;
};
