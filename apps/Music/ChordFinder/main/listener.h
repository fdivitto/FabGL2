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

// Microphone, chord recognizer (in its own task) and metronome

#pragma once

#include <stdint.h>

#include "fabgl.h"

using fabgl::Chord;
using fabgl::ChordRecognizer;
using fabgl::ChordStyle;


// Metronome: a short high tone on every beat. It is above the notes used by ChordRecognizer, that doesn't hear it.
// The beats are counted by the sound generator, sample by sample
class Metronome : public WaveformGenerator {

public:

  void start(int bpm, int beatsPerBar, int group);
  void stop()                      { m_running = false; }

  // plays one tone, to hear the volume
  void click();
  void setSound(bool value)        { m_sound = value; }

  // beats played, the last one included (0 = none yet)
  int beats() const                { return m_beats; }

  // time of the first beat at the speaker, in microseconds (esp_timer)
  int64_t startTime() const        { return m_startTime; }

  void setFrequency(int value)     { }
  int getSample();
  int getSample16();

private:

  void prepare();

  static constexpr int CLICKLEN = 480;    // 30 ms at 16 KHz

  int16_t          m_click[3][CLICKLEN];  // normal beat, accent of a group, first beat of the bar
  bool             m_prepared = false;
  volatile bool    m_running = false;
  volatile bool    m_sound   = true;
  int              m_beatsPerBar = 4;
  int              m_group       = 4;
  uint32_t         m_beatLen     = 0;     // samples per beat, 24.8
  uint32_t         m_pos         = 0;     // samples to the next beat, 24.8
  volatile int     m_beats       = 0;
  int              m_clickPos    = CLICKLEN;
  int              m_clickKind   = 0;
  volatile int64_t m_startTime   = 0;
};


// what is heard now
struct Heard {
  Chord    chord;
  int64_t  chordTime;       // time of the attack of the chord, in microseconds (esp_timer)
  uint64_t notes;           // bit N = MIDI note ChordRecognizer::FIRST_NOTE + N
  int      confidence;
  int      level;
  bool     active;
  float    tuning;
};


class Listener {

public:

  static constexpr int SAMPLERATE = 16000;

  Listener();

  // false = no microphone, or no memory
  bool begin();

  bool ready() const { return m_ready; }

  // the external microphone of the Freenove FNK0115 uses the pins of the SD card
  bool usesCardPins() const { return m_ready && fabgl::MicrophoneConfig::board().type == fabgl::MicrophoneType::I2S; }

  Heard heard();

  void setSensitivity(int value);         // 0..4
  void setMetronomeVolume(int value);     // 0..4
  void setSource(fabgl::ChordSource value);
  void setUseKey(bool value);             // see ChordRecognizer::setUseKey()
  void forgetKey();                       // another piece begins

  Metronome metronome;

private:

  static void task(void * arg);
  bool signalPresent();

  fabgl::SoundGenerator  m_soundGenerator;
  fabgl::Microphone      m_microphone;
  ChordRecognizer        m_recognizer;
  portMUX_TYPE           m_mux;
  Heard                  m_heard;
  volatile int           m_sensitivity;
  volatile fabgl::ChordSource m_source;
  volatile bool          m_useKey;
  volatile bool          m_forgetKey;
  volatile bool          m_ready;
};
