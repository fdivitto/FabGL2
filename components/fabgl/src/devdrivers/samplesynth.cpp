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

#include "esp_heap_caps.h"

#include "fabutils.h"
#include "samplesynth.h"


#pragma GCC optimize ("O2")


namespace fabgl {


////////////////////////////////////////////////////////////////////////////////////////////////////
// PeakLimiter


void PeakLimiter::process(float const * src, int16_t * dest, int count)
{
  float peak = 0;
  for (int i = 0; i < count; ++i) {
    float a = fabsf(src[i]);
    if (a > peak)
      peak = a;
  }
  constexpr float CEILING = 0.97f;
  float next = m_gain + (1.0f - m_gain) * 0.01f;
  if (peak * next > CEILING)
    next = CEILING / peak;
  // lowering: the new gain applies to the whole block, raising: ramp
  float g  = next < m_gain ? next : m_gain;
  float dg = (next - g) / count;
  // when the gain drops the first samples go from the old one to the new one
  float old  = m_gain - next;
  float fade = old > 0 ? old : 0;
  float df   = fade / 16;
  for (int i = 0; i < count; ++i) {
    float v = src[i] * (g + (i < 16 ? fade : 0)) * 32767.0f;
    fade -= df;
    g    += dg;
    dest[i] = v > 32767.0f ? 32767 : (v < -32767.0f ? -32767 : (int16_t) v);
  }
  m_gain = next;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// TrackFilter


void TrackFilter::set(TrackFilterType type, float frequency, float Q)
{
  m_frequency = frequency < 20.0f ? 20.0f : frequency;
  m_Q         = Q < 0.5f ? 0.5f : Q;
  m_type      = type;
}


void TrackFilter::update(int sampleRate)
{
  float f = exp2f(m_log);
  if (f > sampleRate * 0.45f)
    f = sampleRate * 0.45f;
  // state variable filter: unlike a biquad, the sound has no jumps when the frequency changes
  float g = tanf(3.1415927f * f / sampleRate);
  m_k  = 1.0f / m_res;
  m_a1 = 1.0f / (1.0f + g * (g + m_k));
  m_a2 = g * m_a1;
  m_a3 = g * m_a2;
}


void TrackFilter::process(float * samples, int count, int sampleRate)
{
  auto  type = m_type;
  float log  = log2f(m_frequency), res = m_Q;
  if (m_wet == 0 && type != m_current) {
    m_current = type;
    m_z1 = 0;
    m_z2 = samples[0];                 // as if this level had always been there: no jump at the start
    if (type != TrackFilterType::Off) {
      m_log = log;
      m_res = res;
      update(sampleRate);
    }
  }
  if (m_current == TrackFilterType::Off)
    return;

  bool  low = m_current == TrackFilterType::LowPass;
  float k = m_k, a1 = m_a1, a2 = m_a2, a3 = m_a3, z1 = m_z1, z2 = m_z2;

  // the values reach the new ones in some blocks
  bool moving = m_log != log || m_res != res;
  if (moving) {
    float d = (log - m_log) * 0.25f;
    m_log += d > 0.25f ? 0.25f : (d < -0.25f ? -0.25f : d);
    m_res += (res - m_res) * 0.25f;
    if (fabsf(m_log - log) < 0.002f && fabsf(m_res - res) < 0.002f) {
      m_log = log;
      m_res = res;
    }
    update(sampleRate);
  }

  if (moving || m_wet < 1.0f || type != m_current) {
    // something is changing. About 10 ms from the original sound to the filtered one
    float wet  = m_wet;
    float step = type == m_current ? 1.0f / 256 : -1.0f / 256;
    float n    = 1.0f / count;
    float dk = (m_k - k) * n, d1 = (m_a1 - a1) * n, d2 = (m_a2 - a2) * n, d3 = (m_a3 - a3) * n;
    for (int i = 0; i < count; ++i) {
      k  += dk;
      a1 += d1;
      a2 += d2;
      a3 += d3;
      float x  = samples[i];
      float v3 = x - z2;
      float v1 = a1 * z1 + a2 * v3;
      float v2 = z2 + a2 * z1 + a3 * v3;
      z1 = 2.0f * v1 - z1;
      z2 = 2.0f * v2 - z2;
      float y = low ? v2 : x - k * v1 - v2;
      wet += step;
      wet = wet > 1.0f ? 1.0f : (wet < 0 ? 0 : wet);
      samples[i] = x + (y - x) * wet;
    }
    m_wet = wet;
  } else {
    // output = c0 * x + c1 * v1 + c2 * v2
    float c0 = low ? 0.0f : 1.0f, c1 = low ? 0.0f : -k, c2 = low ? 1.0f : -1.0f;
    for (int i = 0; i < count; ++i) {
      float x  = samples[i];
      float v3 = x - z2;
      float v1 = a1 * z1 + a2 * v3;
      float v2 = z2 + a2 * z1 + a3 * v3;
      z1 = 2.0f * v1 - z1;
      z2 = 2.0f * v2 - z2;
      samples[i] = c0 * x + c1 * v1 + c2 * v2;
    }
  }
  // under -100 dB: silence
  m_ringing = fabsf(z1) > 1e-5f || fabsf(z2) > 1e-5f;
  m_z1 = m_ringing ? z1 : 0;
  m_z2 = m_ringing ? z2 : 0;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// SendEffects


bool SendEffects::begin(int sampleRate)
{
  static const int CombTimes[COMBS]        = { 1116, 1188, 1277, 1356, 1422, 1557 };       // at 44100 Hz
  static const int AllpassTimes[ALLPASSES] = { 556, 441, 341 };
  end();
  int total = CHORUS;
  for (int i = 0; i < COMBS; ++i)
    total += m_comb[i].size = CombTimes[i] * sampleRate / 44100;
  for (int i = 0; i < ALLPASSES; ++i)
    total += m_allpass[i].size = AllpassTimes[i] * sampleRate / 44100;
  m_memory = (float *) heap_caps_calloc(total, sizeof(float), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!m_memory)
    return false;
  auto p = m_memory;
  m_chorus = p;
  p += CHORUS;
  for (auto & c : m_comb) {
    c.data = p;
    c.pos  = 0;
    c.low  = 0;
    p += c.size;
  }
  for (auto & a : m_allpass) {
    a.data = p;
    a.pos  = 0;
    p += a.size;
  }
  m_sampleRate  = sampleRate;
  m_chorusPos   = 0;
  m_chorusPhase = 0;
  m_chorusStep  = 0.6f * BLOCK / sampleRate;
  m_silence     = 1 << 20;
  m_used        = false;
  memset(m_reverbIn, 0, sizeof(m_reverbIn));
  memset(m_chorusIn, 0, sizeof(m_chorusIn));
  return true;
}


void SendEffects::end()
{
  heap_caps_free(m_memory);
  m_memory = nullptr;
}


void SendEffects::send(float const * samples, int reverb, int chorus, int offset, int count)
{
  float r = reverb * m_reverbAmount * (1.0f / 127.0f);
  if (r > 0) {
    m_used = true;
    auto dest = m_reverbIn + offset;
    for (int i = 0; i < count; ++i)
      dest[i] += samples[i] * r;
  }
  float h = chorus * m_chorusAmount * (1.0f / 127.0f);
  if (h > 0) {
    m_used = true;
    auto dest = m_chorusIn + offset;
    for (int i = 0; i < count; ++i)
      dest[i] += samples[i] * h;
  }
}


void SendEffects::process(float * dest)
{
  if (!m_memory)
    return;
  // the effects go on until their tail ends (about 3 seconds)
  m_silence = m_used ? 0 : m_silence + 1;
  if (m_silence < 3 * m_sampleRate / BLOCK) {
    processChorus(dest);
    processReverb(dest);
  }
  if (m_used) {
    memset(m_reverbIn, 0, sizeof(m_reverbIn));
    memset(m_chorusIn, 0, sizeof(m_chorusIn));
    m_used = false;
  }
}


void SendEffects::processReverb(float * out)
{
  constexpr float FEEDBACK = 0.82f;
  constexpr float DAMP     = 0.32f;
  float wet[BLOCK] = { };
  auto  in = m_reverbIn;
  for (auto & c : m_comb) {
    float   low  = c.low;
    int     pos  = c.pos;
    auto    data = c.data;
    int     size = c.size;
    for (int i = 0; i < BLOCK; ++i) {
      float y = data[pos];
      low = y + (low - y) * DAMP;
      data[pos] = in[i] + low * FEEDBACK;
      if (++pos == size)
        pos = 0;
      wet[i] += y;
    }
    c.low = low;
    c.pos = pos;
  }
  for (auto & a : m_allpass) {
    int  pos  = a.pos;
    auto data = a.data;
    int  size = a.size;
    for (int i = 0; i < BLOCK; ++i) {
      float y = data[pos];
      float x = wet[i];
      data[pos] = x + y * 0.5f;
      if (++pos == size)
        pos = 0;
      wet[i] = y - x;
    }
    a.pos = pos;
  }
  for (int i = 0; i < BLOCK; ++i)
    out[i] += wet[i] * 0.11f;
}


void SendEffects::processChorus(float * out)
{
  // delay from 5 to 13 milliseconds
  auto  tri = [](float p) { return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p; };
  float k   = 0.5f / (m_chorusStep / 0.6f);          // blocks in half a second
  float ms  = k * BLOCK / 500.0f;                    // samples in a millisecond
  float d0  = (9.0f + 4.0f * tri(m_chorusPhase)) * ms;
  m_chorusPhase += m_chorusStep;
  if (m_chorusPhase >= 1.0f)
    m_chorusPhase -= 1.0f;
  float d1  = (9.0f + 4.0f * tri(m_chorusPhase)) * ms;
  float dd  = (d1 - d0) / BLOCK;
  int   pos = m_chorusPos;
  for (int i = 0; i < BLOCK; ++i) {
    m_chorus[pos] = m_chorusIn[i];
    int   n = (int) d0;
    float f = d0 - n;
    float a = m_chorus[(pos - n) & (CHORUS - 1)];
    float b = m_chorus[(pos - n - 1) & (CHORUS - 1)];
    out[i] += a + (b - a) * f;
    pos = (pos + 1) & (CHORUS - 1);
    d0 += dd;
  }
  m_chorusPos = pos;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// SampleSynth


// more voices than the maximum: the stolen ones need the time to fade
static constexpr int   EXTRA_VOICES = 8;

// highest speed of a sample (three octaves above the original pitch)
static constexpr int   MAX_RATIO    = 8;
static constexpr int   BUFFER_SIZE  = SampleSynth::BLOCK * MAX_RATIO + 8;

// a voice at full level: leaves room for the polyphony
static constexpr float VOICE_GAIN   = 0.35f / 32768.0f;

static constexpr float SILENCE_DB   = 90.0f;


// interpolation between 4 samples: 256 positions. Coefficients with 14 fractional bits
struct InterpolationTable {
  int16_t c[256][4];
  InterpolationTable() {
    for (int i = 0; i < 256; ++i) {
      double x = i / 256.0;
      double v[4] = { x * (-0.5 + x * (1.0 - 0.5 * x)), 1.0 + x * x * (1.5 * x - 2.5), x * (0.5 + x * (2.0 - 1.5 * x)), 0.5 * x * x * (x - 1.0) };
      for (int j = 0; j < 4; ++j)
        c[i][j] = (int16_t) lround(v[j] * 16384.0);
    }
  }
};

static InterpolationTable const s_interpolation;


static inline float fastExp2(float x)
{
  // enough for pitches and volumes: error below 0.02 cents
  int   n = (int) floorf(x);
  float f = x - n;
  float m = 1.0f + f * (0.693147f + f * (0.240226f + f * (0.0555041f + f * (0.00961813f + f * 0.00133336f))));
  union { float f; int32_t i; } u;
  u.f = m;
  u.i += n << 23;
  return u.f;
}


// dB of attenuation -> linear
static inline float attenuation(float dB)
{
  return dB >= 120.0f ? 0.0f : fastExp2(dB * -0.166096f);
}


SampleSynth::SampleSynth()
{
  for (int i = 0; i < CHANNELS; ++i) {
    m_channels[i].override    = -1;
    m_channels[i].currentGain = 0;
    m_channels[i].voices      = 0;
  }
  reset();
}


SampleSynth::~SampleSynth()
{
  end();
}


bool SampleSynth::begin(int sampleRate, int voices)
{
  end();
  m_sampleRate  = sampleRate;
  m_voices      = (Voice *) heap_caps_calloc(voices + EXTRA_VOICES, sizeof(Voice), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  m_buffer      = (int16_t *) heap_caps_malloc(BUFFER_SIZE * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!m_voices || !m_buffer || !m_effects.begin(sampleRate)) {
    end();
    return false;
  }
  m_voicesCount = voices;
  m_maxVoices   = voices;
  return true;
}


void SampleSynth::end()
{
  heap_caps_free(m_voices);
  heap_caps_free(m_buffer);
  m_effects.end();
  m_voices      = nullptr;
  m_buffer      = nullptr;
  m_voicesCount = 0;
  m_active      = 0;
}


void SampleSynth::setFont(SoundFont * font, SoundFont * fallback)
{
  if (m_voices)
    for (int i = 0; i < m_voicesCount + EXTRA_VOICES; ++i)
      m_voices[i].active = false;
  m_font     = font;
  m_fallback = fallback;
}


void SampleSynth::resetChannel(Channel & c, int index)
{
  c.program    = 0;
  c.bank       = 0;
  c.volume     = 100;
  c.expression = 127;
  c.modulation = 0;
  c.reverb     = 40;
  c.chorus     = 0;
  c.drums      = index == 9;
  c.sustain    = false;
  c.rpn[0]     = c.rpn[1] = 127;
  c.bend       = 0;
  c.bendRange  = 2;
  c.tune       = 0;
  updateGain(c);
}


void SampleSynth::reset()
{
  allNotesOff();
  for (int i = 0; i < CHANNELS; ++i)
    resetChannel(m_channels[i], i);
  m_midiVolume = 1.0f;
}


void SampleSynth::updateGain(Channel & c)
{
  // 40 log10(value / 127) dB
  float v = c.volume * c.expression * (1.0f / (127.0f * 127.0f));
  c.gain = v * v;
}


void SampleSynth::message(uint8_t status, uint8_t data1, uint8_t data2)
{
  int channel = status & 15;
  switch (status >> 4) {
    case 0x8:
      noteOff(channel, data1);
      break;
    case 0x9:
      if (data2)
        noteOn(channel, data1, data2);
      else
        noteOff(channel, data1);
      break;
    case 0xB:
      controlChange(channel, data1, data2);
      break;
    case 0xC:
      programChange(channel, data1);
      break;
    case 0xE:
      pitchBend(channel, data1 | (data2 << 7));
      break;
  }
}


void SampleSynth::sysEx(uint8_t const * d, int size)
{
  // GM: 7E xx 09 01/03, GS: 41 xx 42 12 40 00 7F 00, XG: 43 xx 4C 00 00 7E 00
  if (size >= 4 && d[0] == 0x7E && d[2] == 0x09)
    reset();
  else if (size >= 8 && d[0] == 0x43 && d[2] == 0x4C && d[3] == 0 && d[4] == 0 && d[5] == 0x7E)
    reset();
  else if (size >= 9 && d[0] == 0x41 && d[2] == 0x42 && d[3] == 0x12 && d[4] == 0x40) {
    if (d[5] == 0 && d[6] == 0x7F)
      reset();
    else if ((d[5] & 0xF0) == 0x10 && d[6] == 0x15) {
      // drum part: 0 = channel 10, 1..9 = channels 1..9, 10..15 = channels 11..16
      int part    = d[5] & 15;
      int channel = part == 0 ? 9 : (part < 10 ? part - 1 : part);
      m_channels[channel].drums = d[7] != 0;
    }
  } else if (size >= 6 && d[0] == 0x7F && d[2] == 0x04 && d[3] == 0x01)
    m_midiVolume = (d[5] & 127) / 127.0f;
}


void SampleSynth::programChange(int channel, int program)
{
  m_channels[channel].program = program & 127;
}


void SampleSynth::setProgramOverride(int channel, int program)
{
  m_channels[channel].override = program;
}


void SampleSynth::pitchBend(int channel, int value)
{
  m_channels[channel].bend = (value - 8192) / 8192.0f;
}


void SampleSynth::controlChange(int channel, int control, int value)
{
  auto & c = m_channels[channel];
  switch (control) {
    case 0:
      c.bank = value;
      break;
    case 1:
      c.modulation = value;
      break;
    case 6:
      if (c.rpn[1] == 0) {
        if (c.rpn[0] == 0)
          c.bendRange = value;
        else if (c.rpn[0] == 1)
          c.tune = floorf(c.tune) + (value - 64) / 64.0f;
        else if (c.rpn[0] == 2)
          c.tune = value - 64;
      }
      break;
    case 7:
      c.volume = value;
      updateGain(c);
      break;
    case 11:
      c.expression = value;
      updateGain(c);
      break;
    case 64:
      c.sustain = value >= 64;
      if (!c.sustain && m_voices)
        for (int i = 0; i < m_voicesCount + EXTRA_VOICES; ++i) {
          auto & v = m_voices[i];
          if (v.active && v.held && v.channel == channel)
            releaseVoice(v);
        }
      break;
    case 91:
      c.reverb = value;
      break;
    case 93:
      c.chorus = value;
      break;
    case 98:
    case 99:
      c.rpn[0] = c.rpn[1] = 127;     // NRPN: not used
      break;
    case 100:
      c.rpn[0] = value;
      break;
    case 101:
      c.rpn[1] = value;
      break;
    case 120:
      if (m_voices)
        for (int i = 0; i < m_voicesCount + EXTRA_VOICES; ++i)
          if (m_voices[i].channel == channel)
            m_voices[i].killed = true;
      break;
    case 121:
      c.modulation = 0;
      c.expression = 127;
      c.bend       = 0;
      c.rpn[0]     = c.rpn[1] = 127;
      controlChange(channel, 64, 0);
      updateGain(c);
      break;
    case 123:
    case 124:
    case 125:
    case 126:
    case 127:
      allNotesOff(channel);
      break;
  }
}


void SampleSynth::allNotesOff(int channel)
{
  if (!m_voices)
    return;
  for (int i = 0; i < m_voicesCount + EXTRA_VOICES; ++i) {
    auto & v = m_voices[i];
    if (v.active && (channel < 0 || v.channel == channel))
      releaseVoice(v);
  }
}


void SampleSynth::allSoundsOff()
{
  if (m_voices)
    for (int i = 0; i < m_voicesCount + EXTRA_VOICES; ++i)
      m_voices[i].killed = true;
}


int SampleSynth::choosePreset(SoundFont * font, bool drums, int bank, int program)
{
  if (drums) {
    int p = font->findPreset(SoundFont::DRUM_BANK, program);
    if (p < 0)
      p = font->findPreset(SoundFont::DRUM_BANK, program & ~7);     // GS: variation of a kit
    return p >= 0 ? p : font->findPreset(SoundFont::DRUM_BANK, 0);
  }
  int p = font->findPreset(bank, program);
  return p >= 0 || bank == 0 ? p : font->findPreset(0, program);
}


void SampleSynth::noteOn(int channel, int key, int velocity)
{
  if (!m_voices || !m_font)
    return;
  auto & c = m_channels[channel];

  // the same key again: the old note goes to the release
  for (int i = 0; i < m_voicesCount + EXTRA_VOICES; ++i) {
    auto & v = m_voices[i];
    if (v.active && v.channel == channel && v.key == key && v.stage < Release && !c.drums)
      releaseVoice(v);
  }

  int sounding = key + (c.drums ? 0 : m_transpose);
  if (sounding < 0 || sounding > 127)
    return;
  static SFRegion regions[SoundFont::MAX_REGIONS];     // about 2 KB: too much for the stack
  for (auto font : { m_font, m_fallback }) {
    if (!font)
      continue;
    int preset = choosePreset(font, c.drums, c.override >= 0 ? 0 : c.bank, program(channel));
    int count  = font->regions(preset, sounding, velocity, regions);
    int ready  = 0;
    for (int i = 0; i < count; ++i)
      ready += regions[i].sample->data != nullptr;
    if (count == 0 || ready < count)
      continue;
    // exclusive class: closed hi-hat stops the open one
    for (int i = 0; i < count; ++i) {
      int x = regions[i].gen[SFGenExclusiveClass];
      if (x)
        for (int j = 0; j < m_voicesCount + EXTRA_VOICES; ++j)
          if (m_voices[j].active && m_voices[j].channel == channel && m_voices[j].exclusive == x)
            m_voices[j].killed = true;
    }
    for (int i = 0; i < count; ++i)
      startVoice(channel, key, regions[i]);
    break;
  }
}


void SampleSynth::noteOff(int channel, int key)
{
  if (!m_voices)
    return;
  auto & c = m_channels[channel];
  for (int i = 0; i < m_voicesCount + EXTRA_VOICES; ++i) {
    auto & v = m_voices[i];
    if (v.active && v.channel == channel && v.key == key && v.stage < Release) {
      if (c.sustain)
        v.held = true;
      else
        releaseVoice(v);
    }
  }
}


static float timecentsToSeconds(int tc)
{
  return tc <= -12000 ? 0.0f : fastExp2((tc > 8000 ? 8000 : tc) / 1200.0f);
}


// change for each block, to cover "range" in the given time
float SampleSynth::timeToStep(int timecents, float range)
{
  float seconds = timecentsToSeconds(timecents);
  float blocks  = seconds * m_sampleRate / BLOCK;
  return blocks < 1.0f ? range : range / blocks;
}


void SampleSynth::startVoice(int channel, int key, SFRegion const & region)
{
  // free voice, or the quietest one already stolen
  Voice * voice    = nullptr;
  Voice * quietest = nullptr;
  int     active   = 0;
  for (int i = 0; i < m_voicesCount + EXTRA_VOICES; ++i) {
    auto & v = m_voices[i];
    if (!v.active) {
      if (!voice)
        voice = &v;
    } else if (!v.killed) {
      ++active;
      // released notes first, then the lowest volume; a note just started has no volume yet
      auto weight = [](Voice const & v) { return v.lastGain + (v.stage < Release ? 0.1f * VOICE_GAIN : 0) + (v.stage <= Attack ? VOICE_GAIN : 0); };
      if (!quietest || weight(v) < weight(*quietest))
        quietest = &v;
    }
  }
  if (active >= m_maxVoices && quietest)
    quietest->killed = true;
  if (!voice) {
    voice = quietest;
    if (!voice)
      return;
  }

  auto & v   = *voice;
  auto   gen = region.gen;
  auto   s   = region.sample;

  v.sample     = s;
  v.channel    = channel;
  v.key        = key;
  v.exclusive  = gen[SFGenExclusiveClass];
  v.held       = false;
  v.killed     = false;
  v.order      = ++m_order;

  int32_t start = gen[SFGenStartOffset]     + gen[SFGenStartOffsetCoarse] * 32768;
  int32_t end   = gen[SFGenEndOffset]       + gen[SFGenEndOffsetCoarse] * 32768 + (int32_t) s->length;
  int32_t ls    = gen[SFGenStartLoopOffset] + gen[SFGenStartLoopOffsetCoarse] * 32768 + (int32_t) s->loopStart;
  int32_t le    = gen[SFGenEndLoopOffset]   + gen[SFGenEndLoopOffsetCoarse] * 32768 + (int32_t) s->loopEnd;
  end   = end < 1 || end > (int32_t) s->length ? s->length : end;
  start = start < 0 || start >= end ? 0 : start;
  v.position  = start;
  v.fraction  = 0;
  v.end       = end;
  v.loopStart = ls;
  v.loopEnd   = le;
  v.loop      = gen[SFGenSampleModes] & 3;
  if (v.loop == 2 || ls < 0 || le > (int32_t) s->length || le - ls < 8)
    v.loop = 0;

  int   sounding = gen[SFGenKeyNum] >= 0 ? gen[SFGenKeyNum] : key + (m_channels[channel].drums ? 0 : m_transpose);
  int   root     = gen[SFGenRootKey] >= 0 ? gen[SFGenRootKey] : s->rootKey;
  v.pitch     = (sounding - root) * gen[SFGenScaleTuning] * 0.01f + gen[SFGenCoarseTune] + (gen[SFGenFineTune] + s->correction) * 0.01f;
  v.baseRatio = 65536.0f * s->rate / m_sampleRate;
  v.lastPitch = -1000;

  // the attenuation counts 0.4 times: the hardware of the first SoundFonts did so, and the banks are made for it
  float dB = gen[SFGenAttenuation] * 0.04f;
  v.amplitude = VOICE_GAIN * attenuation(dB < 0 ? 0 : dB);
  v.loopLevel = 0;
  v.lastGain  = 0;
  // mono output: the sum of the two channels, 1 at the center and 0.707 at the sides. The missing half of a stereo recording
  // would be about the same
  float pan   = iclamp(gen[SFGenPan], -500, 500) * (0.7853982f / 500.0f);
  v.amplitude *= cosf(pan) * (s->left ? 2.0f : 1.0f);

  int keyOffset = 60 - sounding;
  auto samples  = [&](int timecents) { return (int32_t) (timecentsToSeconds(timecents) * m_sampleRate); };
  v.stage       = Delay;
  v.level       = 0;
  v.delay       = samples(gen[SFGenDelayVolEnv]);
  v.attackStep  = timeToStep(gen[SFGenAttackVolEnv], 1.0f);
  v.hold        = samples(gen[SFGenHoldVolEnv] + gen[SFGenKeyToVolEnvHold] * keyOffset);
  v.decayStep   = timeToStep(gen[SFGenDecayVolEnv] + gen[SFGenKeyToVolEnvDecay] * keyOffset, 100.0f);
  v.sustain     = gen[SFGenSustainVolEnv] < 0 ? 0 : gen[SFGenSustainVolEnv] * 0.1f;
  v.releaseStep = timeToStep(gen[SFGenReleaseVolEnv], 100.0f);
  if (v.releaseStep > 50.0f)
    v.releaseStep = 50.0f;           // no clicks

  v.modStage       = Delay;
  v.modLevel       = 0;
  v.modDelay       = samples(gen[SFGenDelayModEnv]);
  v.modAttackStep  = timeToStep(gen[SFGenAttackModEnv], 1.0f);
  v.modHold        = samples(gen[SFGenHoldModEnv] + gen[SFGenKeyToModEnvHold] * keyOffset);
  v.modDecayStep   = timeToStep(gen[SFGenDecayModEnv] + gen[SFGenKeyToModEnvDecay] * keyOffset, 1.0f);
  v.modSustain     = 1.0f - gen[SFGenSustainModEnv] * 0.001f;
  if (v.modSustain < 0)
    v.modSustain = 0;
  v.modReleaseStep = timeToStep(gen[SFGenReleaseModEnv], 1.0f);

  float blockTime = (float) BLOCK / m_sampleRate;
  v.modLFOPhase = v.vibLFOPhase = 0;
  v.modLFODelay = samples(gen[SFGenDelayModLFO]);
  v.vibLFODelay = samples(gen[SFGenDelayVibLFO]);
  v.modLFOStep  = 8.176f * fastExp2(gen[SFGenFreqModLFO] / 1200.0f) * blockTime;
  v.vibLFOStep  = 8.176f * fastExp2(gen[SFGenFreqVibLFO] / 1200.0f) * blockTime;

  v.modLFOToPitch  = gen[SFGenModLFOToPitch] * 0.01f;
  v.vibLFOToPitch  = gen[SFGenVibLFOToPitch] * 0.01f;
  v.modEnvToPitch  = gen[SFGenModEnvToPitch] * 0.01f;
  v.modLFOToFilter = gen[SFGenModLFOToFilterFc];
  v.modEnvToFilter = gen[SFGenModEnvToFilterFc];
  v.modLFOToVolume = gen[SFGenModLFOToVolume] * 0.1f;

  v.cutoff     = gen[SFGenFilterFc];
  v.lastCutoff = -1;
  // as in the hardware: no resonance when Q is 0, and the gain is lowered by half of it
  float q      = gen[SFGenFilterQ] * 0.1f;
  v.q          = fastExp2((q - 3.01f) * 0.166096f);
  if (q > 0)
    v.amplitude *= attenuation(q * 0.5f);
  v.filter     = v.cutoff < 13400 || v.modLFOToFilter != 0 || v.modEnvToFilter != 0;
  v.z1 = v.z2  = 0;

  v.active = true;
}


void SampleSynth::releaseVoice(Voice & v)
{
  v.held = false;
  if (v.stage >= Release)
    return;
  if (v.stage <= Attack) {
    // from the linear level to dB
    v.level = v.stage == Delay || v.level <= 0.0001f ? SILENCE_DB : -20.0f * log10f(v.level);
  }
  if (v.modStage == Attack)
    v.modLevel = v.modLevel > 0.004f ? 1.0f + 0.41667f * log10f(v.modLevel) : 0;
  v.stage    = Release;
  v.modStage = Release;
}


void SampleSynth::setFilter(Voice & v, float cents)
{
  float hz  = 8.176f * fastExp2(cents / 1200.0f);
  float max = m_sampleRate * 0.45f;
  if (hz > max)
    hz = max;
  float w     = 6.2831853f * hz / m_sampleRate;
  float cw    = cosf(w);
  float alpha = sinf(w) / (2.0f * v.q);
  float k     = 1.0f / (1.0f + alpha);
  v.b1 = (1.0f - cw) * k;
  v.b0 = v.b1 * 0.5f;
  v.a1 = -2.0f * cw * k;
  v.a2 = (1.0f - alpha) * k;
}


// Copies to m_buffer the next samples of the voice, following the loop. Returns how many are valid (the others are zero)
int SampleSynth::fetch(Voice & v, int count)
{
  uint32_t pos   = v.position;
  bool     loop  = v.loop == 1 || (v.loop == 3 && v.stage < Release);
  uint32_t limit = loop ? v.loopEnd : v.end;
  int16_t * dest = m_buffer;
  int      left  = count;
  while (left > 0) {
    if (pos >= limit) {
      if (!loop)
        break;
      pos = v.loopStart + (pos - v.loopEnd) % (v.loopEnd - v.loopStart);
    }
    int n = limit - pos < (uint32_t) left ? limit - pos : left;
    v.sample->read(pos, n, dest);
    dest += n;
    pos  += n;
    left -= n;
  }
  if (left > 0)
    memset(dest, 0, left * sizeof(int16_t));
  return count - left;
}


// Adds BLOCK samples of a voice to "dest". Returns false when the voice has ended
bool SampleSynth::renderVoice(Voice & v, float * dest)
{
  auto & c = m_channels[v.channel];

  // modulation envelope
  switch (v.modStage) {
    case Delay:
      v.modDelay -= BLOCK;
      if (v.modDelay <= 0)
        v.modStage = Attack;
      break;
    case Attack:
      v.modLevel += v.modAttackStep;
      if (v.modLevel >= 1.0f) {
        v.modLevel = 1.0f;
        v.modStage = Hold;
      }
      break;
    case Hold:
      v.modHold -= BLOCK;
      if (v.modHold <= 0)
        v.modStage = Decay;
      break;
    case Decay:
      v.modLevel -= v.modDecayStep;
      if (v.modLevel <= v.modSustain) {
        v.modLevel = v.modSustain;
        v.modStage = Sustain;
      }
      break;
    case Release:
      v.modLevel -= v.modReleaseStep;
      if (v.modLevel < 0)
        v.modLevel = 0;
      break;
    default:
      break;
  }

  // the attack is convex
  float modEnv = v.modLevel;
  if (v.modStage == Attack)
    modEnv = modEnv > 0.004f ? 1.0f + 0.41667f * log10f(modEnv) : 0;

  // LFO: triangles
  auto lfo = [](int32_t & delay, float & phase, float step) {
    if (delay > 0) {
      delay -= BLOCK;
      return 0.0f;
    }
    phase += step;
    if (phase >= 1.0f)
      phase -= 1.0f;
    return phase < 0.25f ? 4.0f * phase : (phase < 0.75f ? 2.0f - 4.0f * phase : 4.0f * phase - 4.0f);
  };
  float modLFO = lfo(v.modLFODelay, v.modLFOPhase, v.modLFOStep);
  float vibLFO = lfo(v.vibLFODelay, v.vibLFOPhase, v.vibLFOStep);

  // volume envelope
  float gain;
  switch (v.stage) {
    case Delay:
      if (v.delay >= BLOCK) {
        v.delay -= BLOCK;
        return true;
      }
      v.stage = Attack;
      [[fallthrough]];
    case Attack:
      v.level += v.attackStep;
      if (v.level >= 1.0f) {
        if (v.attackStep >= 1.0f)
          v.lastGain = -1;               // immediate attack: no ramp, the drums would be softened
        v.level = 0;
        v.stage = Hold;
        gain    = 1.0f;
      } else
        gain = v.level;
      break;
    case Hold:
      v.hold -= BLOCK;
      if (v.hold <= 0)
        v.stage = Decay;
      gain = 1.0f;
      break;
    case Decay:
      v.level += v.decayStep;
      if (v.level >= v.sustain) {
        v.level = v.sustain;
        v.stage = Sustain;
      }
      gain = attenuation(v.level);
      break;
    case Release:
      v.level += v.releaseStep;
      [[fallthrough]];
    default:
      gain = attenuation(v.level);
      break;
  }
  bool ended = v.killed || (v.stage > Hold && v.level >= SILENCE_DB);
  if (v.modLFOToVolume != 0)
    gain *= attenuation(v.modLFOToVolume * modLFO);
  if (v.loopLevel > 0)
    gain *= attenuation(v.loopLevel);
  gain *= v.amplitude;
  if (ended)
    gain = 0;
  if (v.lastGain < 0)
    v.lastGain = gain;

  // pitch
  float pitch = v.pitch + c.bend * c.bendRange + c.tune
              + (v.vibLFOToPitch + c.modulation * (0.5f / 127.0f)) * vibLFO
              + v.modLFOToPitch * modLFO
              + v.modEnvToPitch * modEnv;
  if (pitch != v.lastPitch) {
    v.lastPitch = pitch;
    float r = v.baseRatio * fastExp2(pitch * (1.0f / 12.0f));
    v.increment = r > (MAX_RATIO * 65536.0f - 1) ? MAX_RATIO * 65536 - 1 : (uint32_t) r;
  }

  // samples
  uint32_t frac  = v.fraction;
  uint32_t inc   = v.increment;
  uint32_t next  = frac + inc * BLOCK;
  int      steps = next >> 16;

  float g  = v.lastGain;
  float dg = (gain - g) * (1.0f / BLOCK);

  if (g != 0 || gain != 0) {
    int valid = fetch(v, steps + 4);
    if (valid == 0)
      return false;
    if (v.filter) {
      float cutoff = v.cutoff + v.modLFOToFilter * modLFO + v.modEnvToFilter * modEnv;
      if (cutoff < 1500)
        cutoff = 1500;
      if (fabsf(cutoff - v.lastCutoff) > 5.0f) {
        v.lastCutoff = cutoff;
        setFilter(v, cutoff);
      }
      float b0 = v.b0, b1 = v.b1, a1 = v.a1, a2 = v.a2, z1 = v.z1, z2 = v.z2;
      for (int i = 0; i < BLOCK; ++i) {
        int16_t const * s = m_buffer + (frac >> 16);
        int16_t const * k = s_interpolation.c[(frac >> 8) & 255];
        float x = (float) ((s[0] * k[0] + s[1] * k[1] + s[2] * k[2] + s[3] * k[3]) >> 14);
        frac += inc;
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b0 * x - a2 * y;
        dest[i] += y * g;
        g += dg;
      }
      v.z1 = z1;
      v.z2 = z2;
    } else {
      for (int i = 0; i < BLOCK; ++i) {
        int16_t const * s = m_buffer + (frac >> 16);
        int16_t const * k = s_interpolation.c[(frac >> 8) & 255];
        float x = (float) ((s[0] * k[0] + s[1] * k[1] + s[2] * k[2] + s[3] * k[3]) >> 14);
        frac += inc;
        dest[i] += x * g;
        g += dg;
      }
    }
  }
  v.lastGain = gain;
  v.fraction = next & 0xffff;
  v.position += steps;
  bool loop = v.loop == 1 || (v.loop == 3 && v.stage < Release);
  if (loop) {
    // the loop of a shortened sample doesn't fade by itself
    if (v.sample->loopDecay > 0 && v.position >= v.loopStart && v.loopLevel < v.sample->loopDecayMax)
      v.loopLevel += v.sample->loopDecay * steps;
    if (v.position >= v.loopEnd)
      v.position = v.loopStart + (v.position - v.loopEnd) % (v.loopEnd - v.loopStart);
  } else if (v.position >= v.end)
    return false;
  return !ended;
}


void SampleSynth::render(float * dest)
{
  memset(dest, 0, BLOCK * sizeof(float));
  if (!m_voices)
    return;

  float bus[BLOCK];

  // the voices of each channel are linked
  int total = m_voicesCount + EXTRA_VOICES;
  int counts[CHANNELS] = { };
  for (int i = 0; i < total; ++i)
    if (m_voices[i].active)
      ++counts[m_voices[i].channel];

  bool  solo   = anySolo(m_strips, CHANNELS);
  float volume = m_volume * m_midiVolume * m_midiVolume;
  int   active = 0;
  for (int ch = 0; ch < CHANNELS; ++ch) {
    auto & c      = m_channels[ch];
    auto & strip  = m_strips[ch];
    float  target = strip.target(solo) * c.gain;
    // 10 ms
    float  gain   = c.currentGain + (target - c.currentGain) * 0.25f;
    if (fabsf(gain - target) < 0.0005f)
      gain = target;
    c.voices = counts[ch];
    if (counts[ch] == 0 && !strip.filter.ringing()) {
      c.currentGain = target;
      continue;
    }
    memset(bus, 0, sizeof(bus));
    int left = counts[ch], alive = 0;
    for (int i = 0; i < total && left; ++i) {
      auto & v = m_voices[i];
      if (!v.active || v.channel != ch)
        continue;
      --left;
      if (renderVoice(v, bus))
        ++alive;
      else
        v.active = false;
    }
    c.voices = alive;
    active  += alive;
    if (strip.filter.active())
      strip.filter.process(bus, BLOCK, m_sampleRate);
    float g    = c.currentGain;
    float dg   = (gain - g) * (1.0f / BLOCK);
    float peak = 0;
    c.currentGain = gain;
    if (g == 0 && gain == 0)
      continue;
    for (int i = 0; i < BLOCK; ++i) {
      float x = bus[i] * g;
      g += dg;
      bus[i] = x;
      float a = fabsf(x);
      if (a > peak)
        peak = a;
      dest[i] += x;
    }
    if (peak > strip.level)
      strip.level = peak;
    int reverb = strip.reverb, chorus = strip.chorus;
    m_effects.send(bus, reverb < 0 ? c.reverb : reverb, chorus < 0 ? c.chorus : chorus);
  }
  m_active = active;
  m_effects.process(dest);
  for (int i = 0; i < BLOCK; ++i)
    dest[i] *= volume;
}


void SampleSynth::render(int16_t * dest)
{
  float mix[BLOCK];
  render(mix);
  m_limiter.process(mix, dest, BLOCK);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// StreamGenerator


StreamGenerator::~StreamGenerator()
{
  heap_caps_free(m_queue);
}


bool StreamGenerator::begin(int samples)
{
  heap_caps_free(m_queue);
  m_queue = (int16_t *) heap_caps_calloc(samples, sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  m_mask  = samples - 1;
  m_read    = 0;
  m_written = 0;
  return m_queue != nullptr;
}


void StreamGenerator::write(int16_t const * samples, int count)
{
  while (count > 0) {
    int room = m_mask + 1 - queued();
    if (room <= 0 || (room < count && room < (int) (m_mask + 1) / 4)) {
      vTaskDelay(1);
      continue;
    }
    int n = room < count ? room : count;
    count -= n;
    uint32_t w = m_written;
    while (n--)
      m_queue[w++ & m_mask] = *samples++;
    m_written = w;
  }
}


int IRAM_ATTR StreamGenerator::getSample16()
{
  if (!enabled())
    return 0;
  uint32_t r = m_read;
  if (r == m_written) {
    m_underruns = m_underruns + 1;
    return 0;
  }
  int s = m_queue[r & m_mask];
  m_read = r + 1;
  return s * volume() / 127;
}


int StreamGenerator::getSample()
{
  return (getSample16() + 128) >> 8;
}


} // end of namespace
