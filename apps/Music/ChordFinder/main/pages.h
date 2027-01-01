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


// Pages of the user interface. They don't know the hardware: also a test on a computer can use them

#pragma once


#include <functional>
#include <vector>

#include "heard.h"
#include "storage.h"
#include "views.h"


// What the pages need from the sound
class Player {

public:

  virtual ~Player() { }

  virtual void startMetronome(int bpm, Meter const & meter) = 0;
  virtual void stopMetronome() = 0;
  virtual void click() = 0;              // to hear the volume

  // beats played, and time of the first one
  virtual int     beats() = 0;
  virtual int64_t startTime() = 0;

  // microseconds, the same clock of Heard
  virtual int64_t now() = 0;

  // false when the microphone uses the pins of the SD card
  virtual bool cardFree() = 0;
};


class Pages {

public:

  enum Tab { Live, Record, Songs, Settings };

  Pages(Storage & storage, Player & player) : m_storage(storage), m_player(player) { }

  // the user has changed an option
  std::function<void()> onOptions;

  // to be called before the first frame
  static void setTheme(ft::App & app);

  // shown while the application starts
  static void showSplash(ft::App & app);

  // reads the saved songs, to be called before build()
  void loadSongs();

  void build(ft::App & app, Tab tab = Live);

  // what is heard now, every 40 ms. Returns true when a different chord begins
  bool update(Heard const & heard, bool ready);

  fabgl::Chord const & current() const    { return m_current; }

  bool recording() const                  { return m_recording; }

  ft::NavView & view()                    { return *m_view; }

private:

  // a song on the screen, with its commands
  struct ScorePage {
    ft::Column * box     = nullptr;
    ft::Label *  title   = nullptr;
    ft::Label *  details = nullptr;
    ScoreView *  score   = nullptr;
    ft::Button * save    = nullptr;       // only for a new recording
    Song         song;                    // bars = 0: none
  };

  void buildLive(ft::Page & page);
  void buildRecord(ft::Page & page);
  void buildSongs(ft::Page & page);
  void buildSettings(ft::Page & page);
  void buildRecording(ft::Page & page);
  void buildScore(ft::Page & page, ScorePage & s);

  void changed();
  void updateChords();

  void tapTempo();
  void startRecording();
  void stopRecording();
  void recordingTick(Heard const & heard, bool begins);

  void showRecord();                      // the last recording, or the settings of a new one
  void showSongs();                       // the song opened, or the list
  void showScore(ScorePage & s);
  void updateTitle(ScorePage & s);
  void openSong(int index);
  bool saveSong(ScorePage & s);
  void exportSong(ScorePage & s);
  void deleteSong(ScorePage & s);
  void removeSong(ScorePage & s);
  void newRecording();

  Storage &     m_storage;
  Player &      m_player;

  ft::App *     m_app     = nullptr;
  ft::NavView * m_view    = nullptr;

  StatusBar *   m_status  = nullptr;
  ChordCard *   m_card    = nullptr;
  History *     m_history = nullptr;
  NotesView *   m_notes   = nullptr;

  ft::Column *  m_setup   = nullptr;
  TempoView *   m_tempo   = nullptr;
  ScorePage     m_recorded;

  ft::Column *  m_recordingPage = nullptr;      // instead of m_view
  BeatBar *     m_beats         = nullptr;
  ChordCard *   m_recordingCard = nullptr;
  ScoreView *   m_recordingView = nullptr;

  SongList *    m_list    = nullptr;
  ScorePage     m_opened;

  std::vector<SongInfo>     m_songs;
  std::vector<fabgl::Chord> m_chords;       // last ones
  std::vector<int64_t>      m_taps;
  fabgl::Chord              m_current;
  int64_t                   m_currentTime = 0;
  int                       m_statusCount = 0;
  bool                      m_ready       = true;
  bool                      m_recording   = false;
  int                       m_countIn     = 0;    // beats
  int                       m_lastBeat    = 0;
};
