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


// Controls made for this application, in addition to the ones of FabTouch.
// What they show is arranged when it changes: draw() is called for each strip of the screen

#pragma once


#include <string>
#include <vector>

#include "touch/fabtouch.h"

#include "chordtext.h"
#include "options.h"
#include "song.h"

namespace ft = fabgl::touch;


// microphone state, level and tuning
class StatusBar : public ft::Widget {

public:

  void update(bool ready, int level, bool active, float tuning);

protected:

  ft::Size measure(int width) override    { return { width, dp(28) }; }
  void draw(ft::Painter & painter) override;

private:

  static constexpr int BARS = 24;

  ft::Area barsArea() const;

  bool m_ready = true;
  int  m_level = 0;
  int  m_cents = 0;
};


// the chord, as large as possible, and its notes
class ChordCard : public ft::Widget {

public:

  // recording = without the notes
  ChordCard(bool recording = false) : m_recording(recording) { }

  void set(fabgl::Chord const & chord, bool sounding);

  // the options have changed
  void update();

protected:

  ft::Size measure(int width) override    { return { m_recording ? dp(80) : width, dp(96) }; }
  void layout() override                  { arrange(); }
  void draw(ft::Painter & painter) override;

private:

  struct Note {
    char    name[8];
    int16_t x;
  };

  void arrange();
  int  notesHeight() const                { return m_recording ? 0 : dp(32); }

  bool const        m_recording;

  fabgl::Chord      m_chord;
  bool              m_sounding = false;
  ChordText         m_text;
  int               m_noteSize = ChordText::S22;
  std::vector<Note> m_notes;
};


// last chords, the newest at the right
class History : public ft::Widget {

public:

  // the chords belong to the application
  History(std::vector<fabgl::Chord> const & chords) : m_chords(chords) { }

  void update();

protected:

  ft::Size measure(int width) override    { return { width, dp(36) }; }
  void layout() override                  { arrange(); }
  void draw(ft::Painter & painter) override;

private:

  struct Item {
    ChordText text;
    int16_t   x;
    int16_t   w;
  };

  void arrange();

  std::vector<fabgl::Chord> const & m_chords;
  std::vector<Item>                 m_items;     // from the newest
};


// notes heard, A1 to C7
class NotesView : public ft::Widget {

public:

  // bit N = MIDI note ChordRecognizer::FIRST_NOTE + N. bass = note of the bass of the chord, 0..11, or -1
  void set(uint64_t notes, int bass);

protected:

  ft::Size measure(int width) override    { return { width, dp(60) }; }
  void draw(ft::Painter & painter) override;

private:

  ft::Area keyArea(int key) const;
  int      bassKey() const;

  uint64_t m_notes = 0;
  int      m_bass  = -1;
};


// two ways to write the chords: FabTouch hasn't the musical signs
class SymbolsChoice : public ft::Segmented {

public:

  SymbolsChoice();

protected:

  void draw(ft::Painter & painter) override;
};


// beats per minute: buttons at the sides, or the finger moved on the number
class TempoView : public ft::Stepper {

public:

  TempoView(int bpm) : Stepper(30, 240, bpm) { }

protected:

  ft::Size measure(int) override             { return { dp(150), dp(84) }; }
  void draw(ft::Painter & painter) override;
  ft::Drag dragKind() const override         { return ft::Drag::Horizontal; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;

private:

  int m_lit   = 0;      // -1, +1 = button held
  int m_lastX = 0;
};


// Play and Stop: large icon, text below
class BigButton : public ft::Button {

public:

  BigButton(char const * text, ft::Icon icon) : Button(text, ft::ButtonStyle::Filled, icon) { }

protected:

  ft::Size measure(int) override             { return { dp(80), dp(84) }; }
  void draw(ft::Painter & painter) override;
};


// beats of the bar and number of the bar
class BeatBar : public ft::Widget {

public:

  // bar = 0: the bar before the first one
  void set(int beat, int bar);

protected:

  ft::Size measure(int width) override       { return { width, dp(36) }; }
  void draw(ft::Painter & painter) override;

private:

  int m_beat = -1;
  int m_bar  = 0;
};


// the bars with their chords. Every row of the list has two or four bars
class ScoreView : public ft::ListView {

public:

  ScoreView();

  // nullptr = none. recording = it follows setBeat()
  void setSong(Song const * song, bool recording = false);

  // the song or the options have changed. beat = nothing has changed before it
  void update(int beat = 0);

  // while recording: the beat being played
  void setBeat(int beat);

protected:

  void layout() override;

private:

  struct Bar {
    int16_t                 x, w;
    std::vector<ChordText>  names;
    std::vector<int16_t>    places;
  };

  struct RowCache {
    int              row = -1;
    std::vector<Bar> bars;
  };

  int  barsCount() const;
  int  barsPerRow() const;
  void updateRows();
  void drawBars(int row, ft::Painter & painter, ft::Area const & area);
  RowCache const & arranged(int row, ft::Area const & area);

  Song const *          m_source    = nullptr;
  Song                  m_song;               // as it is shown
  bool                  m_recording = false;
  bool                  m_follow    = false;  // the last row must become visible
  int                   m_beat      = -1;
  int                   m_perRow    = 4;
  std::vector<RowCache> m_cache;
};


// what the list of the songs shows
struct SongInfo {
  int                       number, bpm, meter, bars;
  std::vector<fabgl::Chord> chords;           // the first ones

  SongInfo(Song const & song);
};


class SongList : public ft::ListView {

public:

  // the songs belong to the application
  SongList(std::vector<SongInfo> const & songs);

  // the songs or the options have changed
  void update();

protected:

  void layout() override;
  void draw(ft::Painter & painter) override;

private:

  struct Cache {
    int                    row = -1;
    std::vector<ChordText> names;
  };

  void drawSong(int row, ft::Painter & painter, ft::Area const & area);

  std::vector<SongInfo> const & m_songs;
  std::vector<Cache>            m_cache;
};


// "4/4 · 90 bpm · 12 bars"
std::string songDetails(int meter, int bpm, int bars);
