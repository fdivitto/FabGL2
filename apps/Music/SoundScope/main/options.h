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


#include "texts.h"


enum SpectrumMode { ViewBars, ViewLine, ViewBoth, ViewSonogram, ViewCascade, ViewHarmonics, SpectrumModes };
enum TunerMode    { TunerSynth, TunerGuitar, TunerBass, TunerModes };
enum WaveMode     { ViewScope, ViewEnvelope, ViewPhase, WaveModes };


static constexpr int   FFTSizes[]        = { 4096, 8192, 16384 };
static constexpr int   PerOctave[]       = { 1, 3, 6, 12 };
static constexpr float Responses[]       = { 0.05f, 0.3f, 1.0f };        // the last two are near "fast" and "slow" of the sound level meters
static constexpr int   Ranges[]          = { 60, 80, 100 };
static constexpr float TimeDivs[]        = { 0.1f, 0.2f, 0.5f, 1, 2, 5, 10, 20 };    // milliseconds
static constexpr int   EnvelopeSeconds[] = { 1, 2, 5, 10 };
static constexpr int   Gains[]           = { 0, 1, 2, 5, 10, 20, 50, 100, 200 };     // 0 = automatic


struct Options {
  int language   = 0;
  int italian    = 0;     // names of the notes
  int gain       = 4;     // microphone
  int response   = 0;
  int resolution = 1;
  int octave     = 1;
  int weighting  = 0;
  int peakHold   = 1;
  int range      = 1;
  int fixedTop   = 0;     // 0 = follows the sound, 1 = 0 dB
  int reference  = 440;   // A4
  int spectrum   = ViewBars;
  int tuner      = TunerSynth;
  int wave       = ViewScope;
  int timeDiv    = 4;
  int seconds    = 2;
  int linear     = 0;     // envelope
  int delay      = 1;     // phase: eighths of a period - 1
  int waveGain   = 0;
};

extern Options options;


inline char const * tr(T text)
{
  return Texts[(int) text][options.language];
}


inline char const * tr(T first, int index)
{
  return tr((T) ((int) first + index));
}
