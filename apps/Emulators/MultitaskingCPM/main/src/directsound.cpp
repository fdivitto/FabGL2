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


#include "directsound.h"


#if !FABGL_HAS_DAC


#pragma GCC optimize ("O2")


DirectSound::DirectSound()
  : m_head(0),
    m_tail(0),
    m_idle(0),
    m_last(0),
    m_level(0),
    m_lastCycles(0),
    m_periodRest(0),
    m_acc(0)
{
  setVolume(127);
}


void DirectSound::put(int16_t value)
{
  // too much ahead? wait
  while (m_head - m_tail >= MAXAHEAD)
    vTaskDelay(1);
  m_ring[m_head & (SIZE - 1)] = value;
  m_head = m_head + 1;
}


void DirectSound::write(uint8_t value, uint32_t cycles)
{
  uint32_t elapsed = cycles - m_lastCycles;
  m_lastCycles = cycles;

  if (elapsed >= MAXGAP || !enabled()) {
    // new sound
    m_acc        = 0;
    m_periodRest = 0;
    for (int i = 0; i < LEAD; ++i)
      put(0);
    enable(true);
  } else {
    // the previous value lasted "elapsed" cycles: each sample is the mean of the values written in its period
    int rate = sampleRate();
    int64_t t = (int64_t) elapsed * rate;     // a sample lasts CLOCK of these units
    while (t > 0) {
      int d = (int) fabgl::tmin<int64_t>(t, CLOCK - m_periodRest);
      m_acc        += (int64_t) m_level * d;
      m_periodRest += d;
      t            -= d;
      if (m_periodRest == CLOCK) {
        put(m_acc / CLOCK);
        m_acc        = 0;
        m_periodRest = 0;
      }
    }
  }
  m_level = ((int) value - 128) * 256;
}


// called by the task of the sound generator
int DirectSound::getSample16()
{
  if (m_tail != m_head) {
    m_last = m_ring[m_tail & (SIZE - 1)];
    m_tail = m_tail + 1;
    m_idle = 0;
  } else {
    // no data: goes slowly to zero, then stops
    m_last -= m_last / 64;
    if (++m_idle > sampleRate() / 4) {
      m_last = 0;
      enable(false);
    }
  }
  return m_last * volume() / 127;
}


fabgl::SoundGenerator * sharedSoundGenerator()
{
  static fabgl::SoundGenerator soundGenerator;
  return &soundGenerator;
}


DirectSound * sharedDirectSound()
{
  static DirectSound * directSound = nullptr;
  if (!directSound) {
    directSound = new DirectSound;
    sharedSoundGenerator()->attach(directSound);
    sharedSoundGenerator()->play(true);
  }
  return directSound;
}


#endif
