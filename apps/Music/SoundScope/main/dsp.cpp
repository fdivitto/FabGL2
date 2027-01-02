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
#include <stdlib.h>
#include <string.h>

#include <algorithm>

#if __has_include("esp_heap_caps.h")
  #include "esp_heap_caps.h"
#endif

#include "dsp.h"


float * allocateFloats(int count, [[maybe_unused]] bool fast)
{
  #if __has_include("esp_heap_caps.h")
  if (fast) {
    auto r = (float *) heap_caps_calloc(count, sizeof(float), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (r)
      return r;
  }
  return (float *) heap_caps_calloc(count, sizeof(float), MALLOC_CAP_SPIRAM);
  #else
  return (float *) calloc(count, sizeof(float));
  #endif
}


static float decibel(float power)
{
  return power > 1e-14f ? 10.0f * log10f(power) : Spectrum::FLOOR;
}


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// RealFFT


bool RealFFT::begin(int maxSize, bool fast)
{
  // half turn of sine and cosine in the same table
  m_maxSize = maxSize;
  m_table   = allocateFloats(maxSize * 3 / 4 + 1, fast);
  if (m_table)
    for (int i = 0; i <= maxSize * 3 / 4; ++i)
      m_table[i] = sinf(2.0f * (float) M_PI * i / maxSize);
  return m_table != nullptr;
}


void RealFFT::transform(float * x, int size) const
{
  // complex FFT of half size: the even samples are the real parts
  int n = size / 2;
  for (int i = 1, j = 0; i < n; ++i) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1)
      j ^= bit;
    j ^= bit;
    if (i < j) {
      std::swap(x[2 * i], x[2 * j]);
      std::swap(x[2 * i + 1], x[2 * j + 1]);
    }
  }
  // first two stages together: no multiplications
  for (int i = 0; i < 2 * n; i += 8) {
    float * p = x + i;
    float ar = p[0] + p[2], ai = p[1] + p[3], br = p[0] - p[2], bi = p[1] - p[3];
    float cr = p[4] + p[6], ci = p[5] + p[7], dr = p[4] - p[6], di = p[5] - p[7];
    p[0] = ar + cr;  p[1] = ai + ci;
    p[4] = ar - cr;  p[5] = ai - ci;
    p[2] = br + di;  p[3] = bi - dr;
    p[6] = br - di;  p[7] = bi + dr;
  }
  for (int len = 8; len <= n; len *= 2) {
    int half = len / 2, step = m_maxSize / len;
    for (int i = 0; i < n; i += len) {
      float * a = x + 2 * i;
      float * b = a + len;
      for (int k = 0, t = 0; k < half; ++k, t += step, a += 2, b += 2) {
        float c  = cosine(t), s = sine(t);
        float br = b[0] * c + b[1] * s;
        float bi = b[1] * c - b[0] * s;
        b[0] = a[0] - br;  b[1] = a[1] - bi;
        a[0] += br;        a[1] += bi;
      }
    }
  }
  // spectrum of the real signal
  int step = m_maxSize / size;
  float r0 = x[0], i0 = x[1];
  x[0] = r0 + i0;
  x[1] = r0 - i0;
  for (int k = 1; k <= n / 2; ++k) {
    float * a = x + 2 * k;
    float * b = x + 2 * (n - k);
    float c = cosine(k * step), s = sine(k * step);
    float er = 0.5f * (a[0] + b[0]), ei = 0.5f * (a[1] - b[1]);
    float dr = 0.5f * (a[1] + b[1]), di = 0.5f * (b[0] - a[0]);
    float tr = dr * c + di * s, ti = di * c - dr * s;
    a[0] = er + tr;  a[1] = ei + ti;
    b[0] = er - tr;  b[1] = ti - ei;
  }
}


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Spectrum


// noise bandwidth of the Hann window, in bins
static constexpr float HANN_BANDWIDTH = 1.5f;


bool Spectrum::begin(RealFFT const * fft, float * work, int sampleRate)
{
  m_fft        = fft;
  m_work       = work;
  m_sampleRate = sampleRate;
  m_window     = allocateFloats(MAXSIZE / 2 + 1, false);
  m_largeWork  = allocateFloats(MAXSIZE, false);
  m_power      = allocateFloats(MAXSIZE / 2 + 1, false);
  if (!m_window || !m_largeWork || !m_power || !m_largeFFT.begin(MAXSIZE, false))
    return false;
  setSize(8192);
  return true;
}


void Spectrum::setSize(int size)
{
  if (size == m_size)
    return;
  m_size    = size;
  m_restart = true;
  // half of the window: it is symmetric. A sine at the maximum level has power 1
  for (int i = 0; i <= size / 2; ++i)
    m_window[i] = (0.5f - 0.5f * cosf(2.0f * (float) M_PI * i / size)) * 4.0f / size / 32768.0f;
}


void Spectrum::add(int16_t const * samples, float keep)
{
  int  half  = m_size / 2;
  bool large = m_size > FASTSIZE;
  auto x     = large ? m_largeWork : m_work;
  for (int i = 0; i < half; ++i) {
    x[i]        = samples[i] * m_window[i];
    x[half + i] = samples[half + i] * m_window[half - i];
  }
  (large ? &m_largeFFT : m_fft)->transform(x, m_size);
  if (m_restart)
    keep = 0;
  m_restart = false;
  for (int k = 0; k < half; ++k) {
    float p = x[2 * k] * x[2 * k] + x[2 * k + 1] * x[2 * k + 1];
    m_power[k] = p + (m_power[k] - p) * keep;
  }
  m_power[0]    = 0;
  m_power[half] = 0;
}


float Spectrum::columnFrequency(float column, int count)
{
  return FMIN * powf(FMAX / FMIN, column / (count - 1));
}


float Spectrum::frequencyColumn(float frequency, int count)
{
  return logf(frequency / FMIN) / logf(FMAX / FMIN) * (count - 1);
}


// IEC 61672
float Spectrum::weight(float f) const
{
  if (m_weighting == Weighting::Z)
    return 0;
  float f2 = f * f;
  float c  = 12194.0f * 12194.0f * f2 / ((f2 + 20.6f * 20.6f) * (f2 + 12194.0f * 12194.0f));
  if (m_weighting == Weighting::C)
    return 20.0f * log10f(c) + 0.06f;
  return 20.0f * log10f(c * f2 / sqrtf((f2 + 107.7f * 107.7f) * (f2 + 737.9f * 737.9f))) + 2.0f;
}


void Spectrum::curve(float * dB, int count) const
{
  float toBin = (float) m_size / m_sampleRate;
  float ratio = powf(FMAX / FMIN, 0.5f / (count - 1));     // half column
  int   last  = m_size / 2 - 1;
  for (int c = 0; c < count; ++c) {
    float f  = columnFrequency(c, count);
    int   b1 = (int) ceilf(f / ratio * toBin), b2 = (int) floorf(f * ratio * toBin);
    float v;
    if (b2 > b1) {
      // many bins in a column: the highest one
      float p = 0;
      for (int b = b1; b <= b2 && b <= last; ++b)
        p = fmaxf(p, m_power[b]);
      v = decibel(p);
    } else {
      // many columns in a bin: curve through the bins (Catmull-Rom)
      float pos = f * toBin;
      int   b   = (int) pos;
      float t   = pos - b;
      float y0  = decibel(m_power[b > 0 ? b - 1 : 0]), y1 = decibel(m_power[b]);
      float y2  = decibel(m_power[std::min(b + 1, last)]), y3 = decibel(m_power[std::min(b + 2, last)]);
      if (b <= 1)
        y0 = y1 = b == 0 ? y2 : y1;                        // the bin 0 is not valid
      v = y1 + 0.5f * t * (y2 - y0 + t * (2 * y0 - 5 * y1 + 4 * y2 - y3 + t * (3 * (y1 - y2) + y3 - y0)));
      v = fminf(v, fmaxf(y1, y2) + 1.5f);
    }
    dB[c] = fmaxf(v + weight(f), FLOOR);
  }
}


int Spectrum::firstBand(int perOctave)
{
  return (int) ceilf(log2f(FMIN * 0.98f / 1000.0f) * perOctave);
}


int Spectrum::bandsCount(int perOctave)
{
  return (int) floorf(log2f(FMAX * 1.02f / 1000.0f) * perOctave) - firstBand(perOctave) + 1;
}


float Spectrum::bandCenter(int band, int perOctave)
{
  return 1000.0f * exp2f((float) (firstBand(perOctave) + band) / perOctave);
}


float Spectrum::energy(float bin1, float bin2) const
{
  // the bin b covers from b - 0.5 to b + 0.5
  bin1 = fmaxf(bin1 + 0.5f, 1.0f);
  bin2 = fminf(bin2 + 0.5f, m_size / 2);
  if (bin2 <= bin1)
    return 0;
  int   b1 = (int) bin1, b2 = (int) bin2;
  if (b1 == b2)
    return m_power[b1] * (bin2 - bin1) / HANN_BANDWIDTH;
  float p = m_power[b1] * (b1 + 1 - bin1);
  for (int b = b1 + 1; b < b2; ++b)
    p += m_power[b];
  if (b2 < m_size / 2)
    p += m_power[b2] * (bin2 - b2);
  return p / HANN_BANDWIDTH;
}


int Spectrum::bands(float * dB, int perOctave) const
{
  int   count = bandsCount(perOctave);
  float toBin = (float) m_size / m_sampleRate;
  float edge  = exp2f(0.5f / perOctave);
  for (int i = 0; i < count; ++i) {
    float f = bandCenter(i, perOctave);
    dB[i] = fmaxf(decibel(energy(f / edge * toBin, f * edge * toBin)) + weight(f), FLOOR);
  }
  return count;
}


void Spectrum::peak(float * frequency, float * dB) const
{
  float toHz = (float) m_sampleRate / m_size;
  int   from = std::max(2, (int) (FMIN / toHz)), to = std::min(m_size / 2 - 2, (int) (FMAX / toHz));
  int   best = from;
  float bestValue = -1000;
  // the weighting counts too
  float highest = 0;
  for (int b = from; b <= to; ++b)
    highest = fmaxf(highest, m_power[b]);
  for (int b = from; b <= to; ++b)
    if (m_power[b] >= m_power[b - 1] && m_power[b] > m_power[b + 1] && (m_weighting != Weighting::Z || m_power[b] == highest)) {
      float v = decibel(m_power[b]) + weight(b * toHz);
      if (v > bestValue) {
        bestValue = v;
        best      = b;
      }
    }
  float a = decibel(m_power[best - 1]), b = decibel(m_power[best]), c = decibel(m_power[best + 1]);
  float d = a - 2 * b + c;
  float x = d < 0 ? 0.5f * (a - c) / d : 0;
  *frequency = (best + x) * toHz;
  *dB        = b - 0.25f * (a - c) * x + weight(*frequency);
}


float Spectrum::harmonics(float fundamental, float * dB, int count) const
{
  float toBin = (float) m_size / m_sampleRate;
  float sum = 0, first = 0;
  for (int i = 0; i < count; ++i) {
    float bin = fundamental * (i + 1) * toBin;
    float p   = 0;
    if (bin < m_size / 2 - 4) {
      // the partials of the strings are a bit higher than the multiples: looks for the real peak
      float half = fminf(2.5f, fundamental * toBin * 0.5f);
      int   b1   = (int) roundf(bin - 0.5f), b2 = (int) roundf(bin * (1.0f + 0.0006f * i) + 0.5f);
      int   best = b1;
      for (int b = b1; b <= b2 && b < m_size / 2; ++b)
        if (m_power[b] > m_power[best])
          best = b;
      p = energy(best - half, best + half);
    }
    dB[i] = decibel(p);
    if (i == 0)
      first = p;
    else
      sum += p;
  }
  return first > 0 ? sqrtf(sum / first) : 0;
}


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// PitchDetector


bool PitchDetector::begin(RealFFT const * fft, float * work, int sampleRate)
{
  m_fft        = fft;
  m_work       = work;
  m_sampleRate = sampleRate;
  m_nsdf       = allocateFloats(LAGS, true);
  return m_nsdf != nullptr;
}


float PitchDetector::peakAt(int lag, float * value) const
{
  float a = m_nsdf[lag - 1], b = m_nsdf[lag], c = m_nsdf[lag + 1];
  float d = a - 2 * b + c;
  float x = d < 0 ? 0.5f * (a - c) / d : 0;
  if (value)
    *value = b - 0.25f * (a - c) * x;
  return lag + x;
}


// highest point near a lag (in samples), at the full sample rate
float PitchDetector::exactLag(int16_t const * samples, float mean, float lag) const
{
  static constexpr int RANGE = 2, POINTS = 2 * RANGE + 1;
  int   first = (int) lroundf(lag) - RANGE;
  int   count = WINDOW - (first + POINTS);
  float v[POINTS];
  if (first < 1)
    return lag;
  for (int k = 0; k < POINTS; ++k) {
    auto  b  = samples + first + k;
    float xy = 0, e = 0;
    for (int i = 0; i < count; ++i) {
      float p = samples[i] - mean, q = b[i] - mean;
      xy += p * q;
      e  += p * p + q * q;
    }
    v[k] = e > 0 ? 2 * xy / e : 0;
  }
  int top = 0;
  for (int k = 1; k < POINTS; ++k)
    if (v[k] > v[top])
      top = k;
  if (top == 0 || top == POINTS - 1)
    return lag;
  float d = v[top - 1] - 2 * v[top] + v[top + 1];
  return first + top + (d < 0 ? 0.5f * (v[top - 1] - v[top + 1]) / d : 0);
}


// two high pass filters at 60 Hz: the hum of the mains, stronger than the last part of a note, would move the result. The
// lowest notes are heard anyway with their harmonics
static void removeHum(int16_t * samples, int preroll, int count, int sampleRate)
{
  float k = expf(-2.0f * (float) M_PI * 60.0f / sampleRate);
  float peak = 1, scale = 1;
  // the first pass only measures the peak: the result uses all the 16 bits
  for (int pass = 0; pass < 2; ++pass) {
    float x1 = samples[0], y1 = 0, z1 = 0;
    for (int i = 0; i < preroll + count; ++i) {
      float x = samples[i];
      float y = k * (y1 + x - x1);
      float z = k * (z1 + y - y1);
      x1 = x;
      y1 = y;
      z1 = z;
      if (i < preroll)
        continue;
      if (pass == 0)
        peak = fmaxf(peak, fabsf(z));
      else
        samples[i] = (int16_t) lrintf(z * scale);
    }
    scale = 32000.0f / peak;
  }
}


float PitchDetector::detect(int16_t * samples, float * clarity)
{
  static constexpr int N = 2 * HALF;
  *clarity = 0;
  removeHum(samples, PREROLL, WINDOW, m_sampleRate);
  samples += PREROLL;

  float mean = 0;
  for (int i = 0; i < WINDOW; ++i)
    mean += samples[i];
  mean /= WINDOW;

  // half sample rate, with a half band filter
  static const float H0 = 0.5f, H1 = 0.30396f, H3 = -0.05910f, H5 = 0.00514f;
  float total = 0;
  for (int i = 0; i < HALF; ++i) {
    int   j = std::min(std::max(2 * i, 5), WINDOW - 6);
    auto  x = samples + j;
    float v = x[0] * H0 + (x[-1] + x[1]) * H1 + (x[-3] + x[3]) * H3 + (x[-5] + x[5]) * H5;
    m_work[i] = (v - mean) / 32768.0f;
    total += m_work[i] * m_work[i];
  }
  if (total < 1e-9f)
    return 0;
  memset(m_work + HALF, 0, HALF * sizeof(float));

  // energy of the two parts that are compared at each lag
  float energy = 2 * total;
  for (int lag = 0; lag < LAGS; ++lag) {
    m_nsdf[lag] = energy;
    float a = m_work[lag], b = m_work[HALF - 1 - lag];
    energy -= a * a + b * b;
  }

  // autocorrelation: the power spectrum is even, so a second forward transform is the same as the inverse one
  m_fft->transform(m_work, N);
  float p0 = m_work[0] * m_work[0], pn = m_work[1] * m_work[1];
  for (int k = 1; k < N / 2; ++k)
    m_work[k] = m_work[2 * k] * m_work[2 * k] + m_work[2 * k + 1] * m_work[2 * k + 1];
  m_work[0]     = p0;
  m_work[N / 2] = pn;
  for (int k = 1; k < N / 2; ++k)
    m_work[N - k] = m_work[k];
  m_fft->transform(m_work, N);
  for (int lag = 1; lag < LAGS; ++lag)
    m_nsdf[lag] = m_nsdf[lag] > 1e-9f ? 2.0f * m_work[2 * lag] / N / m_nsdf[lag] : 0;
  m_nsdf[0] = 1;

  // highest point of each positive lobe; the first one almost as high as the best is the period
  static constexpr int MAXPEAKS = 200;
  int16_t peaks[MAXPEAKS];
  int     count = 0;
  float   best  = 0;
  int     lag   = 1;
  while (lag < MAXLAG && m_nsdf[lag] > 0)
    ++lag;
  while (lag < MAXLAG && count < MAXPEAKS) {
    while (lag < MAXLAG && m_nsdf[lag] <= 0)
      ++lag;
    int top = lag;
    while (lag < MAXLAG && m_nsdf[lag] > 0) {
      if (m_nsdf[lag] > m_nsdf[top])
        top = lag;
      ++lag;
    }
    if (top >= MINLAG && top < MAXLAG - 1) {
      float v;
      peakAt(top, &v);
      best = fmaxf(best, v);
      peaks[count++] = top;
    }
  }
  float period = 0, value = 0;
  for (int i = 0; i < count; ++i) {
    float v;
    float p = peakAt(peaks[i], &v);
    if (v > 0.88f * best) {
      period = p;
      value  = v;
      break;
    }
  }
  if (period == 0)
    return 0;

  // the error on a repetition M periods away is divided by M
  for (int m = 2; ; ) {
    int center = (int) lroundf(period * m);
    int range  = std::max(1, (int) (period * 0.12f));
    if (center + range + 1 >= LAGS)
      break;
    int top = center;
    for (int i = center - range; i <= center + range; ++i)
      if (m_nsdf[i] > m_nsdf[top])
        top = i;
    if (m_nsdf[top] < 0.8f * value || m_nsdf[top] < m_nsdf[top - 1] || m_nsdf[top] < m_nsdf[top + 1])
      break;
    period = peakAt(top, nullptr) / m;
    int next = std::min(m * 2, (int) ((LAGS - 3) / (period * 1.12f)));
    if (next <= m)
      break;
    m = next;
  }
  // the farthest repetition found
  int   m   = std::max(1, (int) ((LAGS - 3) / (period * 1.12f)));
  float lag2 = exactLag(samples, mean, 2 * period * m) / m;
  *clarity = fminf(value, 1.0f);
  return m_sampleRate / lag2;
}
