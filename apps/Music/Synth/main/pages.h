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


// User interface of the synthesizer. No dependency on the hardware: presets and sound are behind Bank and Player.
//
// The sound is a Preset (m_sound): a control writes its field and calls changed(), which gives the sound to the synthesizer and
// updates the graphs. Choosing a preset writes all the fields and then every control reads its own again

#pragma once


#include <functional>
#include <vector>

#include "views.h"


class Pages {

public:

  static constexpr int PianoKeys  = 25;      // two octaves and the last C
  static constexpr int LowestNote  = 24;     // first key of the keyboard
  static constexpr int HighestNote = 84;

  Pages(Player & player, Bank & bank) : m_player(player), m_bank(bank) { }

  // 0..127
  std::function<void(int)> onVolume;

  // to be called before the first frame
  static void setTheme(ft::App & app);

  void build(ft::App & app);

  // state of the voices and of the MIDI connection, every 40 ms
  void update(bool connected);

  // notes of the MIDI keyboard
  void midiNote(int note, bool on);
  void midiAllOff();

  void selectPreset(int index);
  int  preset() const                     { return m_index; }
  Preset const & sound() const            { return m_sound; }
  void changeOctave(int delta);

  void showPresets();
  void showSave();

private:

  // the value of a control in the sound
  template <typename F> WheelKnob & addKnob(ft::Box & row, char const * name, int min, int max, int initial, F field, std::function<std::string(int)> text);

  ft::Card & addCard(ft::Grid & parent, int columns);
  ft::Row & addTitle(ft::Card & card, char const * text);
  ft::Row & addKnobs(ft::Card & card);

  void addOscillator(ft::Grid & parent, int columns);
  void addLFO(ft::Grid & parent, int columns);
  void addEnvelope(ft::Grid & parent, int columns, bool filter);
  void addFilter(ft::Grid & parent, int columns);
  void addArpeggiator(ft::Grid & parent, int columns);
  void addSetup(ft::Grid & parent);

  void setSound(Preset const & value);
  void changed();
  void updateName();
  void updateMIDIKeys();
  bool keyDown(ft::KeyPress const & key);

  Player & m_player;
  Bank &   m_bank;
  Preset   m_sound { };
  int      m_index  = 0;
  int      m_volume = 100;
  bool     m_connected = false;

  ft::App *     m_app    = nullptr;
  PresetName *  m_name   = nullptr;
  ft::Piano *   m_piano  = nullptr;
  StatusStrip * m_status = nullptr;
  ft::Label *   m_midi   = nullptr;
  ft::Value<int> m_page  = 0;

  // each control reads its value from the sound, or its graph is made again
  std::vector<std::function<void()>> m_controls;
  std::vector<std::function<void()>> m_graphs;
};
