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


// Signal processing: no dependency on the hardware

#pragma once

#include <stdint.h>


// memory for "count" values. "fast" = internal memory, when there is enough: the external one is much slower for the FFT
float * allocateFloats(int count, bool fast);


// FFT of real signals, for all the sizes up to the one of begin()
class RealFFT {

public:

  bool begin(int maxSize, bool fast);

  // size = power of 2. In place: x[0] = bin 0, x[1] = bin size / 2, x[2 * k] and x[2 * k + 1] = real and imaginary part of
  // the bin k
  void transform(float * x, int size) const;

private:

  float cosine(int i) const { return m_table[i + m_maxSize / 4]; }     // i / m_maxSize of a turn
  float sine(int i) const   { return m_table[i]; }

  float * m_table   = nullptr;
  int     m_maxSize = 0;
};


enum class Weighting { Z, A, C };


// Spectrum: averaged power of the bins, curve on a logarithmic frequency axis, fractions of octave, harmonics.
// Levels in dB: 0 = sine wave at the maximum level
class Spectrum {

public:

  static constexpr int   MAXSIZE      = 16384;
  static constexpr int   FASTSIZE     = 8192;         // up to this size in internal memory
  static constexpr int   MAXCOLUMNS   = 800;
  static constexpr int   MAXBANDS     = 128;
  static constexpr int   HARMONICS    = 16;
  static constexpr float FMIN         = 20.0f;
  static constexpr float FMAX         = 20000.0f;
  static constexpr float FLOOR        = -140.0f;

  // "fft" and "work" have FASTSIZE elements, shared with PitchDetector
  bool begin(RealFFT const * fft, float * work, int sampleRate);

  // the averages restart when the size changes
  void setSize(int size);
  int  size() const { return m_size; }

  void setWeighting(Weighting value) { m_weighting = value; }

  // adds "size" samples to the average. "keep" = weight of the previous average, 0..1
  void add(int16_t const * samples, float keep);

  // level of the "count" points of a curve from FMIN to FMAX
  void curve(float * dB, int count) const;

  // bands of 1/perOctave of octave. Returns the number of bands
  int bands(float * dB, int perOctave) const;
  static int   bandsCount(int perOctave);
  static float bandCenter(int band, int perOctave);

  // frequency and level of the highest peak
  void peak(float * frequency, float * dB) const;

  // levels of the harmonics of a note. Returns the total harmonic distortion (1 = 100%)
  float harmonics(float fundamental, float * dB, int count) const;

  static float columnFrequency(float column, int count);
  static float frequencyColumn(float frequency, int count);

private:

  static int firstBand(int perOctave);

  float weight(float frequency) const;            // dB
  float energy(float bin1, float bin2) const;     // power between two positions, in bins

  RealFFT const * m_fft        = nullptr;
  RealFFT         m_largeFFT;
  int             m_sampleRate = 0;
  int             m_size       = 0;
  bool            m_restart    = true;
  Weighting       m_weighting  = Weighting::Z;
  float *         m_window     = nullptr;
  float *         m_work       = nullptr;
  float *         m_largeWork  = nullptr;
  float *         m_power      = nullptr;
};


// Pitch of a single note: autocorrelation normalized as in the McLeod method, at half the sample rate. The period is then
// measured again on the farthest repetition of the wave, with all the samples: it is many times more precise
class PitchDetector {

public:

  static constexpr int WINDOW  = 8192;
  static constexpr int PREROLL = 2048;          // for the filter

  // "fft" and "work" have WINDOW elements
  bool begin(RealFFT const * fft, float * work, int sampleRate);

  // frequency in Hz, 0 = no note. "samples" = PREROLL + WINDOW samples, they are changed. "clarity": 0..1
  float detect(int16_t * samples, float * clarity);

private:

  static constexpr int HALF   = WINDOW / 2;
  static constexpr int LAGS   = HALF / 2;
  static constexpr int MAXLAG = 1000;           // 24 Hz
  static constexpr int MINLAG = 5;              // 4800 Hz

  float peakAt(int lag, float * value) const;   // parabola on 3 points
  float exactLag(int16_t const * samples, float mean, float lag) const;

  RealFFT const * m_fft        = nullptr;
  int             m_sampleRate = 0;
  float *         m_work       = nullptr;
  float *         m_nsdf       = nullptr;
};
