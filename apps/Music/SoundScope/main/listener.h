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


// Microphone and analysis of the sound, each in its own task

#pragma once

#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "fabgl.h"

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


class Listener {

public:

  static constexpr int SAMPLERATE     = 48000;
  static constexpr int ENVELOPE_RATE  = 100;        // values per second
  static constexpr int ENVELOPE_SIZE  = 1024;
  static constexpr int BUFFER_SIZE    = 65536;      // samples kept, power of 2

  Listener();

  // false = no microphone, or no memory
  bool begin();

  bool ready() const { return m_ready; }

  // copies the last results. False when they are not new
  bool heard(Heard * result);

  // what to do. "columns" = points of the curve
  void setAnalysis(Analysis value, int columns = 0);

  // while held the last sound remains in memory, and can be analyzed in other ways
  void hold(bool value)            { m_hold = value; }
  bool held() const                { return m_hold; }

  void setGain(int value);                     // 0..4
  void setFFTSize(int value)       { m_fftSize = value; }
  void setBands(int perOctave)     { m_perOctave = perOctave; }
  void setResponse(float seconds)  { m_response = seconds; }
  void setWeighting(Weighting value) { m_weighting = value; }

  // the last samples. "position" receives the number of the sample after the last one
  void samples(int16_t * dest, int count, uint32_t * position = nullptr) const;

  // the last values, the newest at the end
  void envelope(Envelope * dest, int count) const;
  uint32_t envelopePosition() const { return m_envelopePos; }

  // highest sample since the last call, 0..32768
  int level();

  // microseconds of the last analysis
  int analysisTime() const { return m_analysisTime; }

private:

  static void captureTask(void * arg);
  static void analysisTask(void * arg);
  bool signalPresent();
  void analyze(Analysis analysis, float seconds);

  fabgl::SoundGenerator  m_soundGenerator;
  fabgl::Microphone      m_microphone;
  RealFFT                m_fft;
  float *                m_fftWork     = nullptr;
  Spectrum               m_spectrum;
  PitchDetector          m_pitch;

  int16_t *              m_buffer      = nullptr;
  int16_t *              m_input       = nullptr;     // of the analysis
  volatile uint32_t      m_position    = 0;
  Envelope               m_envelope[ENVELOPE_SIZE];
  volatile uint32_t      m_envelopePos = 0;
  volatile int           m_level       = 0;

  SemaphoreHandle_t      m_mutex       = nullptr;
  Heard *                m_heard       = nullptr;     // shared
  Heard *                m_work        = nullptr;     // of the analysis
  uint32_t               m_lastSerial  = 0;
  float *                m_holdTime    = nullptr;     // seconds from the maximum: curve, then bands

  volatile Analysis      m_analysis    = Analysis::Idle;
  volatile int           m_columns     = 0;
  volatile int           m_fftSize     = 8192;
  volatile int           m_perOctave   = 3;
  volatile float         m_response    = 0.1f;
  volatile Weighting     m_weighting   = Weighting::Z;
  volatile bool          m_hold        = false;
  volatile bool          m_ready       = false;
  volatile int           m_analysisTime = 0;
};
