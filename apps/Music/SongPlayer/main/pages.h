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


// The pages of SongPlayer, and what its commands do. They don't depend on the hardware

#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <vector>

#include "engine.h"
#include "options.h"
#include "songs.h"
#include "views.h"


class Pages {

public:

  // the last ones are opened by the others
  enum Tab { Songs, Player, Mixer, Live, Setup, TabsCount, Instrument = TabsCount, Effects, Samples, Bank, PagesCount };

  enum Source { Included, Card, List };

  static constexpr int TickMS = 40;

  Pages(Options & options, SetList & setList) : m_options(options), m_setList(setList) { }

  // runs a function in a task of its own, false if it can't. Used to load the sounds from the SD card
  std::function<bool(std::function<void()>)> background;

  // free internal memory in KB, shown in the Setup page
  std::function<int()> freeMemory;

  // to be called before the first frame
  static void setTheme(ft::App & app);

  // shown while the application starts
  static void showSplash(ft::App & app);

  // opens the last song too
  void build(ft::App & app);

  // to be called every TickMS
  void tick();

private:

  void buildSongs(ft::Column & page);
  void buildPlayer(ft::Column & page);
  void buildMixer(ft::Column & page);
  void buildInstrument(ft::Column & page);
  void buildEffects(ft::Column & page);
  void buildSamples(ft::Column & page);
  void buildLive(ft::Column & page);
  void buildSetup(ft::Column & page);
  void buildBank(ft::Column & page);
  void buildTransport(ft::Row & row);
  void showPage(int tab);
  bool key(ft::KeyPress const & press);

  // transport
  void togglePlay();
  void stop();
  void previous();
  void next()                       { move(1); }
  void move(int step);
  void updateTransport();
  void updatePosition();

  // song
  void openSong(std::string const & path, bool play, int index = -1);      // index = position in m_queue
  void openFirst(std::string const & path);
  void songOpened(bool ok);
  void load(bool slow, std::function<bool()> work, std::function<void(bool)> done);
  void songChanged();
  void songEnded();
  void updateHeader();

  // list of the songs
  void setSource(int source);
  void fillRows();
  void folderUp();
  void showCurrentRow();
  void updateRows();
  void updateEdit();
  void tapSong(int row, int zone);
  void setListChanged();
  bool queueIsList() const;
  bool includedQueue() const;

  // player
  void stepLoop();
  void loopSection();
  void updateLoop();
  void updateSteppers();
  void toggleClick();
  void updateClick();
  void applyOptions();
  void toggleTrack(int track, bool solo);

  // mixer
  void moveStrips(int step);
  void updateStrips();
  void updateAllOn();
  void confirmReset();
  void chooseInstrument(int track);
  void fillPrograms();
  void setInstrument(int program);
  void updateInstrument();
  void showEffects(int track);
  void changeEffects(TrackEffects const & value);
  void updateEffects();
  bool hasTrack() const             { return engine.loaded() && m_track < (int) engine.tracks().size(); }
  std::string trackTitle(int track) const;
  void chooseSamples(int track);
  void updateSamples();

  // setup
  void updateSetup();
  void updateState();
  void chooseBank();
  void setBank(std::string const & path);

  void saveLater()                  { m_saveIn = 50; }

  Options &      m_options;
  SetList &      m_setList;
  ft::App *      m_app       = nullptr;

  Header *       m_header    = nullptr;
  Rail *         m_rail      = nullptr;
  ft::Column *   m_pages[PagesCount] = { };
  int            m_tab       = Songs;
  StateButton *  m_play      = nullptr;
  Timeline *     m_timeline  = nullptr;

  ft::Segmented * m_sources  = nullptr;
  StateButton *  m_edit      = nullptr;
  SongList *     m_songs     = nullptr;
  std::string    m_folder    = SDPath;
  bool           m_editing   = false;
  int            m_confirm   = -1;
  int            m_confirmIn = 0;

  SongView *     m_view      = nullptr;
  ValueStepper * m_tempo     = nullptr;
  ValueStepper * m_key       = nullptr;
  StateButton *  m_loop      = nullptr;
  StateButton *  m_click[2]  = { };     // Player and Live
  int            m_loopA     = -1;      // first bar
  uint32_t       m_loopWas   = 0;

  std::vector<Strip *> m_strips;        // the last one is the master
  int            m_first     = 0;       // track of the first strip
  StateButton *  m_move[2]   = { };
  StateButton *  m_allOn     = nullptr;
  int            m_track     = 0;       // of the pages opened by the mixer

  ft::Label *    m_trackName = nullptr;
  StateButton *  m_original  = nullptr;
  ChoiceList *   m_families  = nullptr;
  ChoiceList *   m_programs  = nullptr;
  std::vector<int> m_programList;
  int            m_family    = 0;

  ft::Label *    m_fxName    = nullptr;
  StateButton *  m_fxMove[2] = { };
  StateButton *  m_fxOriginal = nullptr;
  NamedSlider *  m_reverb    = nullptr;
  NamedSlider *  m_chorus    = nullptr;
  NamedSlider *  m_cutoff    = nullptr;
  NamedSlider *  m_resonance = nullptr;
  ft::Segmented * m_filter   = nullptr;

  StateButton *  m_autoDrums = nullptr;
  SampleList *   m_samples   = nullptr;

  BeatView *     m_beat      = nullptr;
  WordsView *    m_words     = nullptr;
  PadsView *     m_pads      = nullptr;
  StateButton *  m_loopPart  = nullptr;
  StateButton *  m_countIn   = nullptr;

  StateButton *  m_bankName  = nullptr;
  ft::Segmented * m_atEnd    = nullptr;
  ft::Segmented * m_countBars = nullptr;
  ValueStepper * m_allReverb = nullptr;
  ValueStepper * m_allChorus = nullptr;
  ft::Label *    m_state     = nullptr;
  uint32_t       m_gaps      = 0;
  ChoiceList *   m_banks     = nullptr;
  std::vector<std::string> m_bankList;

  std::vector<std::string> m_queue;     // songs played one after the other
  int            m_index     = -1;
  std::string    m_message;
  int            m_endTicks  = 0;
  int            m_ticks     = 0;
  int            m_saveIn    = 0;

  // song being loaded by another task: nobody else may use the engine
  bool             m_loading  = false;
  std::string      m_nextPath;
  bool             m_nextPlay = false;
  std::function<bool()>     m_work;
  std::function<void(bool)> m_done;
  ft::Dialog *     m_dialog   = nullptr;
  ft::Progress *   m_progress = nullptr;
  std::atomic<int> m_percent  = 0;
  std::atomic<int> m_loaded   = 0;      // 1 = loaded, -1 = error
};
