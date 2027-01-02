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


// The drum machine as the user interface sees it: patterns, song, kits, sounds of the user, recording. No dependency on the display.
// All the methods are called by one task only, the one of the user interface

#pragma once


#include <string>
#include <vector>

#include "devdrivers/drummachine.h"


static constexpr int Instruments = fabgl::DrumMachine::INSTRUMENTS;
static constexpr int Patterns    = 64;       // the factory patterns are the first ones


struct InstrumentInfo {
  char const * name;
  char const * padText;     // on the pads, lines separated by \n
  char const * shortName;   // below the faders
  char const * file;        // name of the file in the folder of a kit (<file>.wav)
  uint8_t      choke;       // choke group
  int8_t       level;       // initial level
};

extern InstrumentInfo const InstrumentList[Instruments];


// kit, as it is saved
struct KitSettings {
  int8_t   level[Instruments];
  int8_t   tune[Instruments];      // semitones
  int8_t   decay[Instruments];     // 0..100
  uint16_t mute;                   // bit mask
  int8_t   volume;                 // 0..100
  int8_t   metronome;
};


// song, as it is saved
struct SongData {
  static constexpr int MaxLength = fabgl::DrumMachine::MAX_SONG_STEPS;
  uint8_t length;
  uint8_t steps[MaxLength];        // patterns
};


// What is kept when the power goes off. The patterns are the ones of the Studio, written in place
class Store {

public:

  static constexpr int PathSize = 96;

  virtual ~Store() { }

  virtual bool savePattern(int index) = 0;
  virtual void restorePattern(int index) = 0;      // the saved one, or the factory one
  virtual bool saveSong(SongData const & song) = 0;
  // paths = files of the sounds loaded by the user, empty = sound of the kit
  virtual bool saveKit(KitSettings const & settings, int kit, std::string const * paths) = 0;
  virtual void clear() = 0;                        // everything goes back to the factory data
};


class Studio {

public:

  Studio(fabgl::DrumMachine & drums, Store & store);
  ~Studio();

  // --- start: the patterns and what has been saved are already here (see Store), then start() once

  static void loadFactoryPattern(fabgl::DrumPattern & pattern, int index);
  static KitSettings defaultKit();

  void start(KitSettings const & settings, int kit, SongData const * song, std::string const * paths);

  // --- patterns

  fabgl::DrumPattern patterns[Patterns];

  int  index() const                      { return m_index; }
  fabgl::DrumPattern & pattern()          { return patterns[m_index]; }
  bool modified(int index) const          { return m_modified[index]; }
  void setModified()                      { m_modified[m_index] = true; }

  // while another one is playing, it starts at its end
  void selectPattern(int index, bool queue = true);
  void setStep(int step, int instrument, int velocity);
  void setLength(int value);
  void setTempo(int value);
  void setSwing(int value);
  void clearPattern();
  // to another place: the original goes back to its saved version. It saves the kit too
  bool savePattern(int place, std::string const & name);

  // --- kit

  static int kits();
  static char const * kitName(int index);

  int  kit() const                        { return m_kit; }
  void selectKit(int index);

  int  selected() const                   { return m_selected; }
  void select(int instrument)             { m_selected = instrument; }

  // sound of an instrument: "TR-808  420 ms", or the name of the file
  std::string soundName(int instrument);
  bool isUserSound(int instrument) const  { return !m_paths[instrument].empty(); }
  void restoreKitSound(int instrument);

  // empty = loaded, else the reason
  std::string loadSound(int instrument, std::string const & path);
  // every file with the name of an instrument. Text to be shown
  std::string loadKitFolder(std::string const & folder);

  void setVolume(int value);              // 0..100
  int  volume() const                     { return m_volume; }

  bool saveKit();

  // --- transport

  bool playing()                          { return m_drums.playing(); }
  void play();
  void stop();
  void setRecord(bool value);
  bool record() const                     { return m_record; }
  void setMetronome(bool value)           { m_drums.setMetronome(value); }
  bool metronome()                        { return m_drums.metronome(); }

  // a hit, recorded when recording and playing
  void hit(int instrument, int velocity = 2);
  // the hits of these instruments are removed while the pattern plays, when recording
  void setErase(uint32_t mask);
  uint32_t erase() const                  { return m_erase; }

  // --- song

  SongData const & song() const           { return m_song; }
  bool songMode() const                   { return m_songMode; }
  void setSongMode(bool value);
  void insertInSong(int position, int pattern);
  void replaceInSong(int position, int pattern);
  void removeFromSong(int position);
  void clearSong();
  bool saveSong()                         { return m_store.saveSong(m_song); }

  // ---

  // the song, or a pattern that was waiting, changes the selected pattern. To be called often
  void update();

  // "Song 03/12 - Rec"
  std::string status();

  void factoryReset();

  fabgl::DrumMachine & drums()            { return m_drums; }

private:

  fabgl::DrumSample * kitSound(int instrument)   { return m_kitSounds[m_kit * Instruments + instrument]; }
  void applyKit(KitSettings const & settings);
  void applySong();
  void setFactorySong();

  fabgl::DrumMachine & m_drums;
  Store &              m_store;

  int                  m_index    = 0;
  int                  m_selected = 0;
  int                  m_kit      = 0;
  int                  m_volume   = 80;
  bool                 m_record   = false;
  bool                 m_songMode = false;
  uint32_t             m_erase    = 0;
  bool                 m_modified[Patterns] = { };
  SongData             m_song { };
  std::vector<fabgl::DrumSample *> m_kitSounds;
  fabgl::DrumSample    m_userSounds[Instruments];
  std::string          m_paths[Instruments];
};
