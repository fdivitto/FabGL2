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


#include <math.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"

#include "listener.h"


static const char * TAG = "SoundScope";


Listener::Listener()
  : m_soundGenerator(SAMPLERATE),
    m_envelope()
{
}


bool Listener::begin()
{
  m_buffer   = (int16_t *) heap_caps_calloc(BUFFER_SIZE, sizeof(int16_t), MALLOC_CAP_SPIRAM);
  m_input    = (int16_t *) heap_caps_calloc(Spectrum::MAXSIZE, sizeof(int16_t), MALLOC_CAP_SPIRAM);
  m_heard    = (Heard *) heap_caps_calloc(1, sizeof(Heard), MALLOC_CAP_SPIRAM);
  m_work     = (Heard *) heap_caps_calloc(1, sizeof(Heard), MALLOC_CAP_SPIRAM);
  m_shown    = (Heard *) heap_caps_calloc(1, sizeof(Heard), MALLOC_CAP_SPIRAM);
  m_holdTime = (float *) heap_caps_calloc(Spectrum::MAXCOLUMNS + Spectrum::MAXBANDS, sizeof(float), MALLOC_CAP_SPIRAM);
  m_fftWork  = allocateFloats(Spectrum::FASTSIZE, true);
  m_mutex    = xSemaphoreCreateMutex();
  if (!m_buffer || !m_input || !m_heard || !m_work || !m_shown || !m_holdTime || !m_mutex || !m_fftWork ||
      !m_fft.begin(Spectrum::FASTSIZE, true) || !m_spectrum.begin(&m_fft, m_fftWork, SAMPLERATE) || !m_pitch.begin(&m_fft, m_fftWork, SAMPLERATE)) {
    ESP_LOGE(TAG, "not enough memory");
    return false;
  }

  // the sound generator only gives the clocks to the codec: nothing is played
  if (!m_microphone.begin(&m_soundGenerator)) {
    ESP_LOGW(TAG, "no microphone");
    return false;
  }
  if (!signalPresent()) {
    m_microphone.end();
    ESP_LOGW(TAG, "no microphone connected");
    return false;
  }
  m_ready = true;
  // the DMA buffers contain 21 ms of sound: the capture can't wait for the display
  xTaskCreatePinnedToCore(captureTask, "capture", 3072, this, 15, nullptr, CoreUsage::quietCore());
  xTaskCreatePinnedToCore(analysisTask, "analysis", 6144, this, 2, nullptr, CoreUsage::quietCore());
  return true;
}


// an I2S microphone may not be connected (Freenove FNK0115): its data line reads always the same value
bool Listener::signalPresent()
{
  if (fabgl::MicrophoneConfig::board().type != fabgl::MicrophoneType::I2S)
    return true;
  static int16_t buf[256];
  int changes = 0;
  for (int i = 0; i < 64; ++i) {
    int n = m_microphone.read(buf, 256);
    for (int j = 1; j < n; ++j)
      if (buf[j] != buf[0])
        ++changes;
  }
  return changes > 100;
}


void Listener::setGain(int value)
{
  // 6 dB steps, the first ones are only for very loud sounds
  static const uint8_t Gains[5] = { 34, 50, 67, 84, 100 };
  m_microphone.setGain(Gains[fabgl::iclamp(value, 0, 4)]);
}


void Listener::setAnalysis(Analysis value, int columns)
{
  m_columns  = fabgl::iclamp(columns, 0, Spectrum::MAXCOLUMNS);
  m_analysis = value;
}


Heard const * Listener::heard()
{
  if (!m_ready)
    return nullptr;
  xSemaphoreTake(m_mutex, portMAX_DELAY);
  bool isNew = m_heard->serial != m_shown->serial;
  if (isNew)
    *m_shown = *m_heard;
  xSemaphoreGive(m_mutex);
  return isNew ? m_shown : nullptr;
}


void Listener::samples(int16_t * dest, int count) const
{
  uint32_t end = m_position;
  if (!m_buffer) {
    memset(dest, 0, count * sizeof(int16_t));
    return;
  }
  uint32_t from  = (end - count) & (BUFFER_SIZE - 1);
  int      first = fabgl::imin(count, BUFFER_SIZE - from);
  memcpy(dest, m_buffer + from, first * sizeof(int16_t));
  memcpy(dest + first, m_buffer, (count - first) * sizeof(int16_t));
}


void Listener::envelope(Envelope * dest, int count) const
{
  uint32_t end = m_envelopePos;
  for (int i = 0; i < count; ++i)
    dest[i] = m_envelope[(end - count + i) & (ENVELOPE_SIZE - 1)];
}


int Listener::level()
{
  int r = m_level;
  m_level = 0;
  return r;
}


void Listener::captureTask(void * arg)
{
  auto me = (Listener *) arg;
  static int16_t buf[240];
  int   count = 0, peak = 0;
  float sum = 0;
  while (true) {
    int n = me->m_microphone.read(buf, 240);
    if (n <= 0) {
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    uint32_t pos = me->m_position;
    bool held = me->m_hold;
    int  high = 0;
    for (int i = 0; i < n; ++i) {
      int s = buf[i], a = abs(s);
      if (a > high)
        high = a;
      if (held)
        continue;
      me->m_buffer[(pos + i) & (BUFFER_SIZE - 1)] = s;
      if (a > peak)
        peak = a;
      sum += (float) s * s;
      if (++count == SAMPLERATE / ENVELOPE_RATE) {
        me->m_envelope[me->m_envelopePos & (ENVELOPE_SIZE - 1)] = { (uint16_t) peak, (uint16_t) sqrtf(sum / count) };
        me->m_envelopePos = me->m_envelopePos + 1;
        count = peak = 0;
        sum = 0;
      }
    }
    if (!held)
      me->m_position = pos + n;
    if (high > me->m_level)
      me->m_level = high;
  }
}


// maximum of a level: still for a second, then it falls
static void follow(float * hold, float * time, float const * value, int count, float seconds)
{
  for (int i = 0; i < count; ++i) {
    time[i] += seconds;
    if (time[i] > 1.0f)
      hold[i] -= 25.0f * seconds;
    if (value[i] >= hold[i]) {
      hold[i] = value[i];
      time[i] = 0;
    }
  }
}


void Listener::analyze(Analysis analysis, float seconds)
{
  auto & w = *m_work;
  bool needsPitch    = analysis == Analysis::Harmonics || analysis == Analysis::Pitch;
  bool needsSpectrum = analysis == Analysis::Harmonics || analysis == Analysis::Curve;

  if (needsPitch) {
    samples(m_input, PitchDetector::PREROLL + PitchDetector::WINDOW);
    float clarity;
    float f = m_pitch.detect(m_input, &clarity);
    w.pitch = clarity > 0.88f && f >= 25.0f ? f : 0;
  }

  if (needsSpectrum) {
    m_spectrum.setSize(m_fftSize);
    m_spectrum.setWeighting(analysis == Analysis::Curve ? m_weighting : Weighting::Z);
    samples(m_input, m_spectrum.size());
    m_spectrum.add(m_input, expf(-seconds / m_response));
  }

  if (analysis == Analysis::Curve) {
    int columns   = m_columns;
    int perOctave = m_perOctave;
    bool restart  = columns != w.columns || perOctave != w.perOctave;
    if (columns > 1)
      m_spectrum.curve(w.curve, columns);
    w.columns   = columns;
    w.bands     = m_spectrum.bands(w.band, perOctave);
    w.perOctave = perOctave;
    if (restart) {
      memcpy(w.curveHold, w.curve, sizeof(w.curve));
      memcpy(w.bandHold, w.band, sizeof(w.band));
    }
    follow(w.curveHold, m_holdTime, w.curve, columns, seconds);
    follow(w.bandHold, m_holdTime + Spectrum::MAXCOLUMNS, w.band, w.bands, seconds);
    m_spectrum.peak(&w.peakFrequency, &w.peakLevel);
  } else if (analysis == Analysis::Harmonics && w.pitch > 0)
    w.distortion = m_spectrum.harmonics(w.pitch, w.harmonics, Spectrum::HARMONICS);
}


void Listener::analysisTask(void * arg)
{
  auto me = (Listener *) arg;
  static constexpr int PERIOD_US = 40000;
  int64_t last = esp_timer_get_time();
  while (true) {
    int64_t now = esp_timer_get_time();
    if (me->m_analysis == Analysis::Idle || now - last < PERIOD_US) {
      vTaskDelay(pdMS_TO_TICKS(me->m_analysis == Analysis::Idle ? 20 : 2));
      continue;
    }
    float seconds = fminf((now - last) * 1e-6f, 0.5f);
    last = now;
    me->analyze(me->m_analysis, seconds);
    me->m_analysisTime = esp_timer_get_time() - now;
    xSemaphoreTake(me->m_mutex, portMAX_DELAY);
    ++me->m_work->serial;
    *me->m_heard = *me->m_work;
    xSemaphoreGive(me->m_mutex);
  }
}
