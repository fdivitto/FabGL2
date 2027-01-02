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


// User interface of the drum machine. No dependency on the hardware: everything it does is in Studio.
//
// The controls call Studio, then refresh() shows its state again: a control that already shows the right thing isn't drawn

#pragma once


#include <functional>
#include <string>
#include <vector>

#include "views.h"


class Pages {

public:

  // file or folder of the SD card
  struct Entry {
    std::string name;
    bool        folder;
  };

  Pages(Studio & studio) : m_studio(studio) { }

  // mounts the SD card when needed: false = it isn't there
  std::function<bool()> onCard;

  // WAV files and folders, sorted
  std::function<std::vector<Entry>(std::string const & folder)> onFolder;

  // to be called before the first frame
  static void setTheme(ft::App & app);

  void build(ft::App & app);

  // what changes with the music, every 20 ms
  void update();

  void showPatterns();
  void showSave();
  void showSounds();
  void showReset();

private:

  static constexpr int StepsPerPage = 16;
  static constexpr char CardPath[]  = "/sdcard";

  ft::Card & addCard(ft::Box & parent);
  ft::Button & addButton(ft::Box & row, char const * text, std::function<void()> action, ft::ButtonStyle style = ft::ButtonStyle::Tonal);
  ft::Button & addToggle(ft::Box & row, char const * text, std::function<void(bool)> action, std::function<bool()> state);
  ft::Knob & addKnob(ft::Box & row, char const * name, int min, int max, int initial, std::function<void(int)> action, std::function<int()> state,
                     std::function<std::string(int)> text);
  void addPads(ft::Box & parent, int columns, int rows);
  void addMixer(ft::Box & parent);
  void addGrid(ft::Box & parent);
  void addSound(ft::Box & parent);
  void addPattern(ft::Box & parent);
  void addSong(ft::Box & parent);
  void addSetup(ft::Box & parent);

  // after a change made by the user
  void refresh();
  void refreshGrid();
  void refreshSong();
  void setStepsPage(int page);
  void nextRows();
  void songChanged(int selection);
  void hit(int instrument, int velocity);
  void togglePlay();
  void readFolder();
  void ask(char const * title, char const * text, char const * button, std::function<void()> action);
  bool keyDown(ft::KeyPress const & key);
  void keyUp(ft::KeyPress const & key);

  Studio & m_studio;

  ft::App *      m_app      = nullptr;
  ft::Button *   m_play     = nullptr;
  ft::Button *   m_rec      = nullptr;
  PatternName *  m_name     = nullptr;
  ft::Stepper *  m_tempo    = nullptr;
  StatusStrip *  m_status   = nullptr;
  ft::Pads *     m_pads     = nullptr;
  Mixer *        m_mixer    = nullptr;
  ft::StepGrid * m_grid     = nullptr;
  ft::Button *   m_steps    = nullptr;
  ft::Button *   m_rows     = nullptr;
  ft::ListView * m_song     = nullptr;
  ft::Stepper *  m_songPattern = nullptr;
  ft::Value<int> m_page     = 0;
  int            m_pages    = 0;

  // each one shows a part of the state
  std::vector<std::function<void()>> m_controls;

  int            m_stepsPage = 0;
  int            m_songSave  = 0;          // timer
  int            m_songShown = -1;         // playing in the list
  uint32_t       m_keys      = 0;          // pads held by the keyboard
  uint32_t       m_eraseKeys = 0;
  bool           m_eraseKey  = false;
  uint8_t        m_hits[Instruments]  = { };
  uint32_t       m_litEnd[Instruments] = { };     // when the light of an instrument goes off, 0 = it is off

  // folder of the SD card on the screen
  std::string        m_folder = CardPath;
  std::vector<Entry> m_entries;
};
