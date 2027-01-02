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


// Results of the analysis, and what the pages need from the sound: no dependency on the hardware

#pragma once


#include <stdint.h>

#include "dsp.h"


// what the visible page needs
enum class Analysis {
  Idle,          // only the level
  Curve,         // curve and bands
  Harmonics,     // pitch and harmonics
  Pitch,
};


struct Heard {
  uint32_t serial;                          // changes at every analysis

  // Analysis::Curve
  int      columns;
  float    curve[Spectrum::MAXCOLUMNS];     // dB
  float    curveHold[Spectrum::MAXCOLUMNS];
  int      bands;
  int      perOctave;
  float    band[Spectrum::MAXBANDS];
  float    bandHold[Spectrum::MAXBANDS];
  float    peakFrequency;
  float    peakLevel;

  // Analysis::Harmonics
  float    harmonics[Spectrum::HARMONICS];
  float    distortion;

  // Analysis::Harmonics and Analysis::Pitch
  float    pitch;                           // Hz, 0 = none
};


struct Envelope {
  uint16_t peak;
  uint16_t rms;
};


class Sound {

public:

  static constexpr int SAMPLERATE    = 48000;
  static constexpr int ENVELOPE_RATE = 100;         // values per second
  static constexpr int ENVELOPE_SIZE = 1024;

  virtual ~Sound() { }

  // false = no microphone
  virtual bool ready() const = 0;

  // the new results, nullptr when there are none. They remain valid until the next ones
  virtual Heard const * heard() = 0;

  // what to do. "columns" = points of the curve
  virtual void setAnalysis(Analysis value, int columns = 0) = 0;

  // while held the last sound remains in memory, and can be analyzed in other ways
  virtual void hold(bool value) = 0;
  virtual bool held() const = 0;

  // the last samples
  virtual void samples(int16_t * dest, int count) const = 0;

  // the last values, the newest at the end
  virtual void envelope(Envelope * dest, int count) const = 0;

  // highest sample since the last call, 0..32768
  virtual int level() = 0;
};
