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

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_log.h"

#include "listener.h"


static const char * TAG = "ChordFinder";

// delay between the generation of a sample and the speaker (DMA buffers of SoundGenerator: 4 x 256 samples).
// Checked on the FNK0104 with its own microphone: the click is heard 2 ms after its time
static constexpr int OUTPUT_LATENCY_US = 64000;


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Metronome


void Metronome::prepare()
{
  if (m_prepared)
    return;
  m_prepared = true;
  constexpr int rate = Listener::SAMPLERATE;
  static const float Freq[3] = { 3300, 3700, 4200 };
  static const float Gain[3] = { 0.55f, 0.75f, 1.0f };
  for (int k = 0; k < 3; ++k)
    for (int i = 0; i < CLICKLEN; ++i) {
      float t = (float) i / rate;
      // attack of 1 ms: a sharp edge would spread on the frequencies of the notes
      float a = fminf(1.0f, t * 1000.0f) * expf(-t * 150.0f) * (1.0f - (float) i / CLICKLEN);
      m_click[k][i] = (int16_t) (32000.0f * Gain[k] * a * sinf(2.0f * (float) M_PI * Freq[k] * t));
    }
}


void Metronome::click()
{
  prepare();
  m_clickKind = 2;
  m_clickPos  = 0;
}


void Metronome::start(int bpm, int beatsPerBar, int group)
{
  constexpr int rate = Listener::SAMPLERATE;
  m_running = false;
  prepare();
  m_beatsPerBar = beatsPerBar;
  m_group       = group;
  m_beatLen     = (uint32_t) ((uint64_t) rate * 60 * 256 / bpm);
  m_pos         = rate * 256 / 5;     // the first beat after 200 ms
  m_beats       = 0;
  m_clickPos    = CLICKLEN;
  m_running     = true;
}


// called by the sound task (ESP32-S3) or by the sound interrupt (FabGL Emulator): integers only
int Metronome::getSample16()
{
  if (m_running) {
    if (m_pos < 256) {
      int beat = m_beats;
      if (beat == 0)
        m_startTime = esp_timer_get_time() + OUTPUT_LATENCY_US;
      int inBar   = beat % m_beatsPerBar;
      m_clickKind = inBar == 0 ? 2 : (inBar % m_group == 0 ? 1 : 0);
      m_clickPos  = 0;
      m_beats     = beat + 1;
      m_pos      += m_beatLen;
    }
    m_pos -= 256;
  }
  if (m_clickPos >= CLICKLEN)
    return 0;
  int s = m_click[m_clickKind][m_clickPos++];
  return m_sound ? s * volume() / 127 : 0;
}


int Metronome::getSample()
{
  return getSample16() / 256;
}


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Listener


Listener::Listener()
  : m_soundGenerator(SAMPLERATE),
    m_mux(portMUX_INITIALIZER_UNLOCKED),
    m_heard(),
    m_sensitivity(2),
    m_source(fabgl::ChordSource::Instrument),
    m_useKey(false),
    m_forgetKey(false),
    m_ready(false)
{
}


bool Listener::begin()
{
  if (!m_recognizer.begin(SAMPLERATE)) {
    ESP_LOGE(TAG, "not enough memory");
    return false;
  }

  // the microphone of the codec shares the I2S clocks with the output: before play()
  bool mic = m_microphone.begin(&m_soundGenerator);

  m_soundGenerator.setVolume(127);
  m_soundGenerator.attach(&metronome);
  metronome.enable(true);
  m_soundGenerator.play(true);

  if (mic && !signalPresent()) {
    m_microphone.end();
    mic = false;
  }
  if (!mic) {
    ESP_LOGW(TAG, "no microphone");
    return false;
  }
  m_ready = true;
  xTaskCreatePinnedToCore(task, "listener", 6144, this, 2, nullptr, CoreUsage::quietCore());
  return true;
}


// an I2S microphone may not be connected (Freenove FNK0115): its data line reads always the same value
bool Listener::signalPresent()
{
  if (fabgl::MicrophoneConfig::board().type != fabgl::MicrophoneType::I2S)
    return true;
  static int16_t buf[256];
  int changes = 0;
  for (int i = 0; i < 32; ++i) {
    int n = m_microphone.read(buf, 256);
    for (int j = 1; j < n; ++j)
      if (buf[j] != buf[0])
        ++changes;
  }
  return changes > 100;
}


void Listener::setSource(fabgl::ChordSource value)
{
  m_source = value;
}


void Listener::setUseKey(bool value)
{
  m_useKey = value;
}


void Listener::forgetKey()
{
  m_forgetKey = true;
}


void Listener::setSensitivity(int value)
{
  m_sensitivity = fabgl::iclamp(value, 0, 4);
}


void Listener::setMetronomeVolume(int value)
{
  static const uint8_t Volumes[5] = { 0, 12, 30, 64, 127 };
  value = fabgl::iclamp(value, 0, 4);
  metronome.setSound(value > 0);
  metronome.setVolume(Volumes[value]);
}


Heard Listener::heard()
{
  portENTER_CRITICAL(&m_mux);
  auto r = m_heard;
  portEXIT_CRITICAL(&m_mux);
  return r;
}


void Listener::task(void * arg)
{
  auto me = (Listener *) arg;
  auto & rec = me->m_recognizer;
  static int16_t buf[256];
  int     sensitivity = -1;
  int64_t timeOffset  = INT64_MAX;     // esp_timer time of the sample 0
  while (true) {
    int n = me->m_microphone.read(buf, 256);
    if (n <= 0) {
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    if (sensitivity != me->m_sensitivity) {
      sensitivity = me->m_sensitivity;
      rec.setThreshold(100 - sensitivity * 25);
    }
    if (rec.source() != me->m_source) {
      rec.setSource(me->m_source);     // the samples are counted again from 0
      timeOffset = INT64_MAX;
    }
    rec.setUseKey(me->m_useKey);
    if (me->m_forgetKey) {
      me->m_forgetKey = false;
      rec.resetKey();
    }
    int64_t now = esp_timer_get_time();
    bool analyzed = rec.write(buf, n);

    // a sample can't arrive before its time: the smallest delay seen is the right one. It grows slowly to follow the
    // drift, and restarts after lost samples
    int64_t offset = now - rec.position() * 1000000 / SAMPLERATE;
    if (offset < timeOffset || offset > timeOffset + 300000)
      timeOffset = offset;
    else
      timeOffset += 2;

    if (analyzed) {
      Heard h;
      h.chord      = rec.chord();
      h.chordTime  = timeOffset + rec.chordStart() * 1000000 / SAMPLERATE;
      h.notes      = rec.notes();
      h.confidence = rec.confidence();
      h.level      = rec.level();
      h.active     = rec.active();
      h.tuning     = rec.tuning();
      portENTER_CRITICAL(&me->m_mux);
      me->m_heard = h;
      portEXIT_CRITICAL(&me->m_mux);
    }
  }
}
