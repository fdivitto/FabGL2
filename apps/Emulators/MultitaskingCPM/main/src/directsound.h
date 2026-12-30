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


#pragma once


#include "fabgl.h"


#if !FABGL_HAS_DAC


// Replaces the DAC on the boards without it (ESP32-S3): plays the values written by the CPU to the sound port.
// The programs time the samples with software delays, so the duration of each value is given in clock cycles of a CPU
// running at CLOCK Hz: the pitch doesn't depend on the real speed of the emulation.
class DirectSound : public fabgl::WaveformGenerator {

public:

  static constexpr int CLOCK = 3580000;

  DirectSound();

  // "cycles" is the cycles counter of the CPU. Waits when it is too much ahead of the sound
  void write(uint8_t value, uint32_t cycles);

  void setFrequency(int value) { }
  int getSample()              { return getSample16() >> 8; }
  int getSample16();

private:

  static constexpr int SIZE     = 2048;             // samples, power of two
  static constexpr int MAXAHEAD = 1024;             // samples
  static constexpr int LEAD     = 512;              // samples of silence before a new sound
  static constexpr int MAXGAP   = CLOCK / 10;       // cycles: longer pauses start a new sound

  void put(int16_t value);

  int16_t         m_ring[SIZE];
  volatile uint32_t m_head;
  volatile uint32_t m_tail;
  int             m_idle;           // samples played with the ring empty
  int             m_last;           // last sample played
  int             m_level;          // current value
  uint32_t        m_lastCycles;
  int             m_periodRest;     // cycles * sample rate accumulated in the current sample
  int64_t         m_acc;
};


// sound output shared by all the sessions (their terminals and the sound port)
fabgl::SoundGenerator * sharedSoundGenerator();
DirectSound *           sharedDirectSound();


#endif
