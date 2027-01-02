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


// The synthesizer as the user interface sees it: a sound (Preset) and the notes. No dependency on the display.
// All the methods are called by one task only, the one of the user interface

#pragma once


#include "devdrivers/soundgen.h"

#include "presets.h"


// the presets: factory sounds, replaced by the saved ones
class Bank {

public:

  virtual ~Bank() { }

  // writes items[index] in the permanent memory
  virtual bool save(int index) = 0;

  Preset items[PRESETS_COUNT];
};


class Player {

public:

  Player(fabgl::PolySynth & synth) : m_synth(synth) { }

  // changes only the parameters that are different from the previous sound
  void setSound(Preset const & value);
  Preset const & sound() const            { return m_sound; }

  // notes of the keyboard on the screen (fingers, mouse, real keyboard)
  void play(int note, bool on);

  // notes of the MIDI keyboard. The same note may be held on both
  void playMIDI(int note, bool on);
  void allMIDIOff();
  bool isMIDIDown(int note) const         { return m_midi[note & 127]; }

  void allNotesOff()                      { m_synth.allNotesOff(); }

  int  voices()                           { return m_synth.voicesCount(); }

  // 0 = silent, 1 = playing, 2 = releasing
  int  voiceState(int index);

  // level in dB of a frequency after the filter
  float response(float frequency)         { return m_synth.filter().responseDB(frequency); }

private:

  void applyEnvelope(fabgl::ADSREnvelope & envelope, int attack, int decay, int sustain, int release);

  fabgl::PolySynth & m_synth;
  Preset             m_sound { };
  bool               m_ready = false;     // setSound() has been called
  bool               m_keys[128] = { };
  bool               m_midi[128] = { };
};
