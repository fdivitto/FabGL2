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
#include <stdlib.h>
#include <stdio.h>

#if defined(ESP_PLATFORM) || defined(FABGL_EMULATED)
  #include "esp_heap_caps.h"
#endif

#include "chordrecognizer.h"


namespace fabgl {


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Chord qualities


#define IV(n) (1 << (n))

struct ChordTypeInfo {
  uint16_t     required;    // notes that make the quality (bit = semitones above the root)
  uint16_t     optional;    // notes of the chord often left out (the fifth, the ninth of a thirteenth...)
  float        prior;       // cost of the quality: simple and common chords win when the notes are the same
  char const * text;
  char const * symbols;
};

static const ChordTypeInfo Types[(int)ChordType::Count] = {
  { IV(0) | IV(4) | IV(7),                   0,             0.0f, "",           ""           },
  { IV(0) | IV(3) | IV(7),                   0,             0.0f, "m",          "-"          },
  { IV(0) | IV(3) | IV(6),                   0,             0.5f, "dim",        "*"          },
  { IV(0) | IV(4) | IV(8),                   0,             0.6f, "aug",        "+"          },
  { IV(0) | IV(2) | IV(7),                   0,             1.0f, "sus2",       "sus2"       },
  { IV(0) | IV(5) | IV(7),                   0,             0.8f, "sus4",       "sus4"       },
  { IV(0) | IV(7),                           0,             1.5f, "5",          "5"          },
  { IV(0) | IV(4) | IV(7) | IV(9),           0,             0.7f, "6",          "6"          },
  { IV(0) | IV(3) | IV(7) | IV(9),           0,             0.8f, "m6",         "-6"         },
  { IV(0) | IV(2) | IV(4) | IV(9),           IV(7),         1.2f, "6/9",        "6/9"        },
  { IV(0) | IV(2) | IV(3) | IV(9),           IV(7),         1.5f, "m6/9",       "-6/9"       },
  { IV(0) | IV(4) | IV(10),                  IV(7),         0.2f, "7",          "7"          },
  { IV(0) | IV(4) | IV(11),                  IV(7),         0.2f, "maj7",       "^7"         },
  { IV(0) | IV(3) | IV(10),                  IV(7),         0.2f, "m7",         "-7"         },
  { IV(0) | IV(3) | IV(11),                  IV(7),         0.8f, "m(maj7)",    "-^7"        },
  { IV(0) | IV(3) | IV(6) | IV(10),          0,             0.3f, "m7(b5)",     "%7"         },
  { IV(0) | IV(3) | IV(6) | IV(9),           0,             0.4f, "dim7",       "*7"         },
  { IV(0) | IV(4) | IV(8) | IV(10),          0,             0.9f, "7(#5)",      "7(#5)"      },
  { IV(0) | IV(4) | IV(8) | IV(11),          0,             1.1f, "maj7(#5)",   "^7(#5)"     },
  { IV(0) | IV(4) | IV(6) | IV(10),          0,             1.1f, "7(b5)",      "7(b5)"      },
  { IV(0) | IV(5) | IV(10),                  IV(7),         0.8f, "7sus4",      "7sus4"      },
  { IV(0) | IV(2) | IV(4),                   IV(7),         0.9f, "add9",       "add9"       },
  { IV(0) | IV(2) | IV(3) | IV(7),           0,             1.0f, "m(add9)",    "-(add9)"    },
  { IV(0) | IV(2) | IV(4) | IV(10),          IV(7),         0.6f, "9",          "9"          },
  { IV(0) | IV(2) | IV(4) | IV(11),          IV(7),         0.6f, "maj9",       "^9"         },
  { IV(0) | IV(2) | IV(3) | IV(10),          IV(7),         0.6f, "m9",         "-9"         },
  { IV(0) | IV(2) | IV(5) | IV(10),          IV(7),         1.1f, "9sus4",      "9sus4"      },
  { IV(0) | IV(1) | IV(4) | IV(10),          IV(7),         0.7f, "7(b9)",      "7(b9)"      },
  { IV(0) | IV(3) | IV(4) | IV(10),          IV(7),         0.8f, "7(#9)",      "7(#9)"      },
  { IV(0) | IV(4) | IV(6) | IV(7) | IV(10),  IV(2),         1.2f, "7(#11)",     "7(#11)"     },
  { IV(0) | IV(4) | IV(6) | IV(7) | IV(11),  IV(2),         1.2f, "maj7(#11)",  "^7(#11)"    },
  { IV(0) | IV(1) | IV(4) | IV(8) | IV(10),  0,             1.2f, "7(b9,b13)",  "7(b9,b13)"  },
  { IV(0) | IV(3) | IV(4) | IV(8) | IV(10),  0,             1.2f, "7(#9,b13)",  "7(#9,b13)"  },
  { IV(0) | IV(1) | IV(4) | IV(9) | IV(10),  IV(7),         1.3f, "13(b9)",     "13(b9)"     },
  { IV(0) | IV(3) | IV(5) | IV(10),          IV(2) | IV(7), 1.0f, "m11",        "-11"        },
  { IV(0) | IV(4) | IV(9) | IV(10),          IV(2) | IV(7), 1.0f, "13",         "13"         },
};


char const * ChordRecognizer::suffix(ChordType type, ChordStyle style)
{
  auto & t = Types[(int)type];
  return style == ChordStyle::Text ? t.text : t.symbols;
}


uint16_t ChordRecognizer::intervals(ChordType type)
{
  return Types[(int)type].required | Types[(int)type].optional;
}


Chord ChordRecognizer::simplify(Chord const & chord)
{
  Chord r;
  if (!chord.valid())
    return r;
  int notes = Types[(int)chord.type].required;
  if ((notes & IV(3)) && !(notes & IV(4)))
    r.type = notes & IV(6) ? ChordType::Diminished : ChordType::Minor;
  else
    r.type = notes & IV(10) ? ChordType::Seven : ChordType::Major;
  r.root = r.bass = chord.root;
  return r;
}


char const * ChordRecognizer::noteName(int pitchClass, bool italian, bool flats)
{
  static char const * const Names[4][12] = {
    { "C",  "C#",  "D",  "D#",  "E",  "F",  "F#",  "G",   "G#",   "A",  "A#",  "B"  },
    { "C",  "Db",  "D",  "Eb",  "E",  "F",  "Gb",  "G",   "Ab",   "A",  "Bb",  "B"  },
    { "DO", "DO#", "RE", "RE#", "MI", "FA", "FA#", "SOL", "SOL#", "LA", "LA#", "SI" },
    { "DO", "REb", "RE", "MIb", "MI", "FA", "SOLb","SOL", "LAb",  "LA", "SIb", "SI" },
  };
  return Names[(italian ? 2 : 0) + (flats ? 1 : 0)][((pitchClass % 12) + 12) % 12];
}


bool ChordRecognizer::usesFlats(Chord const & chord)
{
  // roots on the black keys: Db Eb Ab Bb, F#. Minor and diminished: C#m Ebm F#m G#m Bbm
  int  third = Types[(int)chord.type].required;
  bool minor = (third & IV(3)) && !(third & IV(4));
  switch (chord.root) {
    case 1:  return !minor;
    case 3:  return true;
    case 6:  return false;
    case 8:  return !minor;
    case 10: return true;
    // roots on the white keys, for the bass and the other notes: F and the minor chords of the flat keys use flats
    case 0:  return true;
    case 5:  return true;
    case 7:  return true;
    case 2:  return minor;
    default: return false;
  }
}


void ChordRecognizer::format(Chord const & chord, char * buffer, size_t size, bool italian, ChordStyle style)
{
  if (size == 0)
    return;
  buffer[0] = 0;
  if (!chord.valid())
    return;
  bool flats = usesFlats(chord);
  int  len   = snprintf(buffer, size, "%s%s", noteName(chord.root, italian, flats), suffix(chord.type, style));
  if (chord.bass >= 0 && chord.bass != chord.root && len < (int) size)
    snprintf(buffer + len, size - len, "/%s", noteName(chord.bass, italian, flats));
}


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ChordRecognizer


template <typename T>
static T * allocBuffer(int count, bool fast)
{
  #if defined(ESP_PLATFORM) || defined(FABGL_EMULATED)
  T * r = nullptr;
  // the FFT buffers go to internal RAM only when plenty is left
  if (fast && heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) > count * sizeof(T) + 40000)
    r = (T *) heap_caps_malloc(count * sizeof(T), MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  if (!r)
    r = (T *) heap_caps_malloc(count * sizeof(T), MALLOC_CAP_SPIRAM);
  if (!r)
    r = (T *) heap_caps_malloc(count * sizeof(T), MALLOC_CAP_8BIT);
  #else
  T * r = (T *) malloc(count * sizeof(T));
  #endif
  if (r)
    memset(r, 0, count * sizeof(T));
  return r;
}


template <typename T>
static void freeBuffer(T * & p)
{
  #if defined(ESP_PLATFORM) || defined(FABGL_EMULATED)
  heap_caps_free(p);
  #else
  free(p);
  #endif
  p = nullptr;
}


ChordRecognizer::ChordRecognizer()
  : m_source(ChordSource::Instrument), m_sampleRate(0),
    m_ring(nullptr), m_re(nullptr), m_im(nullptr), m_mag(nullptr), m_cos(nullptr), m_sin(nullptr),
    m_dict(nullptr), m_gram(nullptr), m_bins(nullptr), m_act(nullptr), m_useKey(false)
{
  setThreshold(50);
  reset();
}


ChordRecognizer::~ChordRecognizer()
{
  end();
}


void ChordRecognizer::setThreshold(int value)
{
  value = value < 0 ? 0 : (value > 100 ? 100 : value);
  // RMS of the lowest sound accepted: 4 (0) to 100 (100), 20 at 50
  m_threshold = 4.0f * powf(25.0f, value / 100.0f);
}


void ChordRecognizer::reset()
{
  if (m_ring)
    memset(m_ring, 0, FFTSIZE * sizeof(int16_t));
  if (m_act)
    memset(m_act, 0, NOTES_COUNT * sizeof(float));
  m_position = 0;
  m_hopCount = 0;
  m_onset    = 0;
  m_attack   = 0;
  m_change   = 0;
  m_changePosition = 0;
  m_weakOnset      = false;
  m_strongOnset    = 0;
  m_meanWeight     = 0;
  m_meanChord      = Chord();
  m_previous       = Chord();
  memset(m_noteLevel, 0, sizeof(m_noteLevel));
  memset(m_notePeak, 0, sizeof(m_notePeak));
  memset(m_mean, 0, sizeof(m_mean));
  memset(m_bands, 0, sizeof(m_bands));
  memset(m_lp, 0, sizeof(m_lp));
  memset(m_env, 0, sizeof(m_env));
  m_hp             = 0;
  m_blockEnergy    = 0;
  m_blockCount     = 0;
  m_slowEnergy     = 0;
  m_noise          = 0;
  m_chord          = Chord();
  m_candidate      = Chord();
  m_candidateCount = 0;
  m_missCount      = 0;
  m_candidateStart = 0;
  m_confidence     = 0;
  m_chordStart     = 0;
  m_notes          = 0;
  m_lowestNote     = -1;
  m_active         = false;
  m_level          = 0;
  m_tuning         = 0;
  m_fit            = 0;
  memset(m_chroma, 0, sizeof(m_chroma));
  resetKey();
  m_keyOnset       = 0;
  m_silence        = -1;
  resetSong();
  memset(m_songKey, 0, sizeof(m_songKey));
}


void ChordRecognizer::setSource(ChordSource value)
{
  if (value != m_source) {
    m_source = value;
    reset();
  }
}


void ChordRecognizer::end()
{
  freeBuffer(m_ring);
  freeBuffer(m_re);
  freeBuffer(m_im);
  freeBuffer(m_mag);
  freeBuffer(m_cos);
  freeBuffer(m_sin);
  freeBuffer(m_dict);
  freeBuffer(m_gram);
  freeBuffer(m_bins);
  freeBuffer(m_act);
}


static constexpr float FIRST_BIN_NOTE = 32.0f;

// Parameters found by trying about 200 sets on 1100 chords played by sampled pianos, electric pianos and guitars
static constexpr float COMPRESSION      = 0.45f;   // exponent applied to the amplitude of the partials
static constexpr float PARTIAL_DECAY    = 0.76f;   // amplitude of a partial of the templates over the previous one
static constexpr float WEAK_FUNDAMENTAL = 0.30f;   // fundamental of the second template of the low notes
static constexpr float SPARSITY         = 0.12f;   // cost of using a note, over the best match
static constexpr int   FUNDAMENTAL_NOTE = 42;      // from this note the fundamental must be heard...
static constexpr float FUNDAMENTAL_MIN  = 0.11f;   // ...with this (compressed) amplitude at least
static constexpr float ABSENT           = 0.09f;   // activation of a note surely absent
static constexpr float PRESENT          = 0.48f;   // activation of a note surely present
static constexpr float BASS_LEVEL       = 0.21f;   // activation of the lowest note
// detectChange(), found with legato chords of organs, strings and voices (synthesized), checked on other instruments
static constexpr int   CHANGE_LENGTH    = 3072;    // samples of the spectra compared
static constexpr int   CHANGE_NOTE      = 45;      // first semitone compared
static constexpr float CHANGE_BESIDE    = 0.2f;    // weight of the semitones beside
static constexpr float CHANGE_MIN       = 0.12f;   // share of new partials that makes a new chord
static constexpr int   CHANGE_DELAY     = 2048;    // samples from the start of the notes to the analysis that finds them
// held chords, found with 1300 chords of 6 seconds (synthesized), checked on other ones
static constexpr float STRONG_ATTACK    = 3.0f;    // energy ratio of a sure attack: the beats of two strings make up to 3
static constexpr float NOTE_RISE        = 1.5f;    // how much a note must be louder than before to be a new one...
static constexpr float NOTE_MIN         = 0.05f;   // ...and its lowest level, over the strongest note
static constexpr float PEAK_SECONDS     = 1.5f;    // time constant of m_notePeak
static constexpr float MEAN_SECONDS     = 0.6f;    // time constant of the weights of m_mean: the start of the chord counts more
static constexpr float HOLD_SECONDS     = 0.7f;    // after this time from the attack the chord is held
#ifndef TUNE
static constexpr float KEY_COST = 3.0f, KEY_DOMINANT = 0.75f, KEY_TONIC = 0.3f, KEY_MEMORY = 0.75f, KEY_SHARPNESS = 3.0f;
static constexpr int KEY_CONFIDENCE = 65;
#endif
static constexpr int   KEY_SECONDS      = 10;      // the key is forgotten after this silence
static constexpr float MIN_FIT          = 0.70f;   // share of the partials explained by the notes: 0.77 to 0.92 for
                                                   // chords, below 0.66 for voices
static constexpr float MIN_TUNING_FIT   = 0.55f;   // how much the partials must agree on the tuning (0 to 1) to follow it:
                                                   // about 0.8 for chords, 0.3 for background noise and mains hum


// adds a partial to the 3 bins per semitone grid: triangle 2 bins wide on each side (tolerates 1/3 semitone)
static void addPartial(float * bins, int count, float note, float amplitude)
{
  float pos = (note - FIRST_BIN_NOTE) * 3.0f;
  int   c   = (int) floorf(pos);
  for (int i = c - 1; i <= c + 2; ++i) {
    float w = 1.0f - fabsf(i - pos) * 0.5f;
    if (i >= 0 && i < count && w > 0)
      bins[i] += amplitude * w;
  }
}


bool ChordRecognizer::begin(int sampleRate)
{
  end();
  m_sampleRate = sampleRate;
  m_ring = allocBuffer<int16_t>(FFTSIZE, false);
  m_re   = allocBuffer<float>(FFTSIZE / 2 + 1, true);
  m_im   = allocBuffer<float>(FFTSIZE / 2 + 1, true);
  m_mag  = allocBuffer<float>(FFTSIZE / 2 + 1, false);
  m_cos  = allocBuffer<float>(FFTSIZE / 2, false);
  m_sin  = allocBuffer<float>(FFTSIZE / 2, false);
  m_dict = allocBuffer<float>(TEMPLATES * BINS, false);
  m_gram = allocBuffer<float>(TEMPLATES * TEMPLATES, false);
  m_bins = allocBuffer<float>(BINS, false);
  m_act  = allocBuffer<float>(NOTES_COUNT, false);
  if (!m_ring || !m_re || !m_im || !m_mag || !m_cos || !m_sin || !m_dict || !m_gram || !m_bins || !m_act) {
    end();
    return false;
  }

  for (int i = 0; i < FFTSIZE / 2; ++i) {
    m_cos[i] = cosf(2.0f * (float)M_PI * i / FFTSIZE);
    m_sin[i] = sinf(2.0f * (float)M_PI * i / FFTSIZE);
  }

  // partials of a piano note: decreasing amplitudes (after the compression of findPartials()), slightly sharp
  // (stiff strings). The low notes have a second template with a weak fundamental: soundboards and small microphones
  // often give it 20 dB below the second partial
  for (int t = 0; t < TEMPLATES; ++t) {
    float * d    = m_dict + t * BINS;
    bool    weak = t >= NOTES_COUNT;
    int     note = FIRST_NOTE + (weak ? t - NOTES_COUNT : t);
    float   amp  = 1.0f;
    float   B    = 0.0003f;
    for (int h = 1; h <= 10; ++h) {
      addPartial(d, BINS, note + 12.0f * log2f(h * sqrtf(1.0f + B * h * h)), h == 1 && weak ? WEAK_FUNDAMENTAL : amp);
      amp *= PARTIAL_DECAY;
    }
    float e = 0;
    for (int i = 0; i < BINS; ++i)
      e += d[i] * d[i];
    e = e > 0 ? 1.0f / sqrtf(e) : 0;
    for (int i = 0; i < BINS; ++i)
      d[i] *= e;
  }
  for (int a = 0; a < TEMPLATES; ++a)
    for (int b = 0; b <= a; ++b) {
      float s = 0;
      for (int i = 0; i < BINS; ++i)
        s += m_dict[a * BINS + i] * m_dict[b * BINS + i];
      m_gram[a * TEMPLATES + b] = m_gram[b * TEMPLATES + a] = s;
    }

  reset();
  return true;
}


bool ChordRecognizer::write(int16_t const * samples, int count)
{
  if (!m_ring)
    return false;
  bool analyzed = false;
  while (count > 0) {
    int n = count < HOP - m_hopCount ? count : HOP - m_hopCount;
    detectOnset(samples, n);
    for (int i = 0; i < n; ++i)
      m_ring[(m_position + i) & (FFTSIZE - 1)] = samples[i];
    m_position += n;
    m_hopCount += n;
    samples    += n;
    count      -= n;
    if (m_hopCount == HOP) {
      m_hopCount = 0;
      analyze();
      analyzed = true;
    }
  }
  return analyzed;
}


// follows the energy between about 80 Hz and 1200 Hz (metronome clicks are above) in blocks of 8 ms: an attack is a
// block much louder than the previous ones
void ChordRecognizer::detectOnset(int16_t const * samples, int count)
{
  float k  = 1.0f - expf(-2.0f * (float)M_PI * 1200.0f / m_sampleRate);
  float kh = 1.0f - expf(-2.0f * (float)M_PI * 80.0f / m_sampleRate);
  for (int i = 0; i < count; ++i) {
    m_hp += (samples[i] - m_hp) * kh;
    float v = samples[i] - m_hp;
    for (auto & s : m_lp) {
      s += (v - s) * k;
      v = s;
    }
    m_blockEnergy += v * v;
    if (++m_blockCount == BLOCK) {
      float e = m_blockEnergy / BLOCK;
      m_blockEnergy = 0;
      m_blockCount  = 0;
      // mean of the last 2 blocks against the mean of the 6 before
      float recent = (e + m_env[0]) * 0.5f;
      float before = 0;
      for (int j = 1; j < 7; ++j)
        before += m_env[j];
      before /= 6.0f;
      memmove(m_env + 1, m_env, 7 * sizeof(float));
      m_env[0] = e;
      int64_t pos = m_position + i;
      if (recent > before * 2.0f && recent > m_threshold * m_threshold && pos - m_attack > m_sampleRate / 10) {
        bool weak = recent < before * STRONG_ATTACK;
        if (weak && !m_weakOnset)
          m_strongOnset = m_onset;
        m_weakOnset = weak;
        m_onset = m_attack = pos - 2 * BLOCK > 0 ? pos - 2 * BLOCK : 0;
      }
      m_slowEnergy += (e - m_slowEnergy) * 0.1f;
    }
  }
}


// Notes played legato on an organ or with strings: the level doesn't change, but new partials appear. Compares the
// spectrum of the last 192 ms with the ones before: when enough of it is new, that is the start of the chord, like an
// attack. The notes of a piano that fade don't make new partials
void ChordRecognizer::detectChange()
{
  spectrum(CHANGE_LENGTH);
  memmove(m_bands[1], m_bands[0], (CHANGEHOPS - 1) * sizeof(m_bands[0]));
  float * now = m_bands[0];
  float binHz = (float) m_sampleRate / FFTSIZE;
  float maxV  = 0;
  float edge  = 440.0f * exp2f((CHANGE_NOTE - 0.5f + m_tuning - 69) / 12.0f) / binHz;
  for (int i = 0; i < CHANGEBANDS; ++i) {
    float next = edge * 1.0594631f;
    float v = 0;
    for (int k = (int) edge; k < (int) next || k == (int) edge; ++k)
      v = fmaxf(v, m_mag[k]);
    now[i] = v;
    maxV   = fmaxf(maxV, v);
    edge   = next;
  }
  float sum = 1e-6f, fresh = 0;
  for (int i = 0; i < CHANGEBANDS; ++i) {
    now[i] = now[i] > maxV * 0.01f ? sqrtf(now[i]) : 0;
    // the analyses that don't share samples with this one. Also the semitones beside: vibrato
    float old = 0;
    for (int h = CHANGE_LENGTH / HOP; h < CHANGEHOPS; ++h)
      for (int j = i > 0 ? i - 1 : 0; j <= i + 1 && j < CHANGEBANDS; ++j)
        old = fmaxf(old, j == i ? m_bands[h][j] : m_bands[h][j] * CHANGE_BESIDE);
    sum   += now[i];
    fresh += fmaxf(0, now[i] - old);
  }
  fresh /= sum;

  if (m_change > 0 && m_position - m_changePosition > CHANGEHOPS * HOP)
    m_change = 0;
  // an attack has already told it, and more precisely
  if (m_position - m_attack < CHANGE_LENGTH + CHANGEHOPS * HOP)
    return;
  if (fresh > CHANGE_MIN && fresh > m_change) {
    if (m_change == 0)
      m_changePosition = m_position;
    if (!m_weakOnset)
      m_strongOnset = m_onset;
    m_weakOnset = true;
    m_change = fresh;
    m_onset  = m_position - CHANGE_DELAY;
  }
}


// FFT of the last "length" samples (Hann window, zero padding): magnitudes in m_mag
void ChordRecognizer::spectrum(int length)
{
  constexpr int N = FFTSIZE / 2;

  // real samples as N complex numbers, in bit reversed order
  int bits = 0;
  while ((1 << bits) < N)
    ++bits;
  // Hann window computed with a rotation
  float ca = 1.0f, sa = 0.0f;
  float cd = cosf(2.0f * (float)M_PI / length), sd = sinf(2.0f * (float)M_PI / length);
  int64_t start = m_position - length;
  memset(m_re, 0, N * sizeof(float));
  memset(m_im, 0, N * sizeof(float));
  for (int i = 0; i < length; ++i) {
    float v = m_ring[(start + i) & (FFTSIZE - 1)] * (0.5f - 0.5f * ca);
    float t = ca * cd - sa * sd;
    sa = sa * cd + ca * sd;
    ca = t;
    int k = i >> 1;
    int r = 0;
    for (int b = 0, x = k; b < bits; ++b, x >>= 1)
      r = (r << 1) | (x & 1);
    if (i & 1)
      m_im[r] = v;
    else
      m_re[r] = v;
  }

  for (int size = 2; size <= N; size <<= 1) {
    int half = size >> 1;
    int step = FFTSIZE / size;
    for (int j = 0; j < half; ++j) {
      float wr = m_cos[j * step], wi = -m_sin[j * step];
      for (int a = j; a < N; a += size) {
        int   b  = a + half;
        float tr = m_re[b] * wr - m_im[b] * wi;
        float ti = m_re[b] * wi + m_im[b] * wr;
        m_re[b] = m_re[a] - tr;
        m_im[b] = m_im[a] - ti;
        m_re[a] += tr;
        m_im[a] += ti;
      }
    }
  }

  // spectrum of the real signal. Scale: a sine of amplitude A gives A
  float scale = 4.0f / length;
  m_mag[0] = 0;
  for (int k = 1; k < N; ++k) {
    float ar = 0.5f * (m_re[k] + m_re[N - k]), ai = 0.5f * (m_im[k] - m_im[N - k]);
    float br = 0.5f * (m_im[k] + m_im[N - k]), bi = 0.5f * (m_re[N - k] - m_re[k]);
    float wr = m_cos[k], wi = -m_sin[k];
    float r  = ar + br * wr - bi * wi;
    float i  = ai + br * wi + bi * wr;
    m_mag[k] = sqrtf(r * r + i * i) * scale;
  }
}


// peaks of the spectrum -> m_bins (compressed amplitudes, 3 bins per semitone)
void ChordRecognizer::findPartials()
{
  memset(m_bins, 0, BINS * sizeof(float));
  float binHz = (float) m_sampleRate / FFTSIZE;
  int   first = (int) (50.0f / binHz);
  int   last  = (int) (2800.0f / binHz);       // the clicks of a metronome are above

  float maxMag = 0;
  for (int k = first; k < last; ++k)
    if (m_mag[k] > maxMag)
      maxMag = m_mag[k];
  if (maxMag <= 0)
    return;

  float devSin = 0, devCos = 0, devSum = 0;
  float mean = 0;      // local mean of the spectrum, about 1/3 octave
  for (int k = first; k < last; ++k) {
    int   w = k / 8 + 8;
    mean += (m_mag[k + 2] - mean) / w;
    float m = m_mag[k];
    if (m < m_mag[k - 1] || m <= m_mag[k + 1] || m < m_mag[k - 2] || m < m_mag[k + 2])
      continue;
    // below 46 dB from the strongest partial: noise and side lobes
    if (m < maxMag * 0.005f || m < mean * 1.5f)
      continue;
    // parabolic interpolation of the logarithm
    float a = logf(m_mag[k - 1] + 1e-9f), b = logf(m + 1e-9f), c = logf(m_mag[k + 1] + 1e-9f);
    float d = a - 2.0f * b + c;
    float p = d < 0 ? 0.5f * (a - c) / d : 0;
    float note = 69.0f + 12.0f * log2f((k + p) * binHz / 440.0f);
    float amp  = powf(m / maxMag, COMPRESSION);
    if (note < 90) {
      float t = 2.0f * (float)M_PI * (note - floorf(note));
      devSum += amp;
      devSin += amp * sinf(t);
      devCos += amp * cosf(t);
    }
    addPartial(m_bins, BINS, note - m_tuning, amp);
  }

  // the tuning of the instrument is followed slowly. Not the one of the noise before the first chord: the harmonics of
  // the mains hum (50 Hz) are 35 cents sharp, and the chord would not fit the notes until the tuning comes back
  if (devSum > 0 && sqrtf(devSin * devSin + devCos * devCos) > devSum * MIN_TUNING_FIT) {
    float t = atan2f(devSin, devCos) / (2.0f * (float)M_PI);
    float d = t - m_tuning;
    if (d > 0.5f)
      d -= 1.0f;
    if (d < -0.5f)
      d += 1.0f;
    m_tuning += d * 0.05f;
    if (m_tuning > 0.5f)
      m_tuning -= 1.0f;
    if (m_tuning < -0.5f)
      m_tuning += 1.0f;
  }
}


// non negative least squares (coordinate descent): m_bins as a sum of the notes of m_dict
void ChordRecognizer::findNotes()
{
  float b[TEMPLATES];
  float maxB = 0;
  for (int t = 0; t < TEMPLATES; ++t) {
    // a real note has its fundamental, also when weak. Without it the "note" is made of partials of other notes an
    // octave or a twelfth above. Not required for the lowest notes, out of reach for small microphones
    int n = t < NOTES_COUNT ? t : t - NOTES_COUNT;
    if (FIRST_NOTE + n >= FUNDAMENTAL_NOTE) {
      float * f = m_bins + (FIRST_NOTE + n - (int) FIRST_BIN_NOTE) * 3;
      if (fmaxf(f[0], fmaxf(f[-1], f[1])) < FUNDAMENTAL_MIN) {
        b[t] = -1e9f;
        continue;
      }
    }
    float   s = 0;
    float * d = m_dict + t * BINS;
    for (int i = 0; i < BINS; ++i)
      s += d[i] * m_bins[i];
    b[t] = s;
    if (s > maxB)
      maxB = s;
  }
  // sparsity: a note must explain something the others don't
  float lambda = maxB * SPARSITY;
  float x[TEMPLATES] = { };
  float g[TEMPLATES] = { };       // gram * x
  for (int iter = 0; iter < 40; ++iter) {
    float change = 0;
    for (int n = 0; n < TEMPLATES; ++n) {
      float v = x[n] + b[n] - lambda - g[n];
      if (v < 0)
        v = 0;
      float dx = v - x[n];
      if (dx != 0) {
        x[n] = v;
        float * row = m_gram + n * TEMPLATES;
        for (int j = 0; j < TEMPLATES; ++j)
          g[j] += dx * row[j];
        change += fabsf(dx);
      }
    }
    if (change < maxB * 0.001f)
      break;
  }
  // share of the partials explained by the notes: low for voices and noises
  float energy = 0, residual = 0;
  for (int i = 0; i < BINS; ++i)
    energy += m_bins[i] * m_bins[i];
  residual = energy;
  for (int t = 0; t < TEMPLATES; ++t)
    if (x[t] > 0)
      residual += x[t] * (g[t] - 2.0f * b[t]);
  m_fit = energy > 0 ? 1.0f - residual / energy : 0;

  for (int t = NOTES_COUNT; t < TEMPLATES; ++t)
    x[t - NOTES_COUNT] += x[t];

  // the high notes also collect the upper partials of the others: they count less and less from G5
  constexpr int HIGH = 79 - FIRST_NOTE;
  for (int n = HIGH; n < NOTES_COUNT; ++n)
    x[n] *= n < HIGH + 10 ? 1.0f - (n - HIGH) * 0.09f : 0.1f;

  float maxX = 0;
  for (int n = 0; n < NOTES_COUNT; ++n)
    if (x[n] > maxX)
      maxX = x[n];

  // a weak note an octave below a stronger one, under all the others, is a ghost made of the partials of two notes
  for (int n = 0; FIRST_NOTE + n < FUNDAMENTAL_NOTE; ++n)
    if (x[n] > maxX * 0.1f) {
      if (x[n] < maxX * 0.55f && x[n + 12] > x[n] * 1.2f)
        x[n] = 0;
      break;
    }

  m_notes      = 0;
  m_lowestNote = -1;
  memset(m_chroma, 0, sizeof(m_chroma));
  if (maxX <= 0 || (m_fit < MIN_FIT && m_source == ChordSource::Instrument)) {
    memset(m_act, 0, NOTES_COUNT * sizeof(float));
    return;
  }
  for (int n = 0; n < NOTES_COUNT; ++n) {
    float v = x[n] / maxX;
    m_act[n] = v;
    int pc = (FIRST_NOTE + n) % 12;
    if (v > m_chroma[pc])
      m_chroma[pc] = v;
    if (v > 0.3f)
      m_notes |= 1ULL << n;
    if (v > BASS_LEVEL && m_lowestNote < 0)
      m_lowestNote = FIRST_NOTE + n;
  }
}


// C7(#9): easily heard in place of Cm, because the major third is an overtone of the root
static bool bothThirds(ChordType type)
{
  return (Types[(int)type].required & (IV(3) | IV(4))) == (IV(3) | IV(4));
}


// how far a chord is from a key: 0 = made of its notes, 1 = foreign
static float keyDistance(int root, ChordType type, int key)
{
  bool minor = key >= 12;
  int  tonic = key % 12;
  // major scale, or natural and harmonic minor
  int  scale = minor ? IV(0) | IV(2) | IV(3) | IV(5) | IV(7) | IV(8) | IV(10) | IV(11)
                     : IV(0) | IV(2) | IV(4) | IV(5) | IV(7) | IV(9) | IV(11);
  // with the fifth, also when the chord can leave it out or raises it: otherwise a foreign triad would be nearer with a
  // seventh added or with another fifth
  int  notes = Types[(int)type].required | (Types[(int)type].optional & IV(7));
  if ((notes & IV(4)) && (notes & IV(8)))
    notes |= IV(7);
  notes <<= (root - tonic + 12) % 12;
  notes = (notes | (notes >> 12)) & 0xfff;
  int  out = __builtin_popcount(notes & ~scale);
  if (out == 0)
    return 0;
  // the major chords and the sevenths used as dominant of another degree, or as its substitute, are common in every key (not
  // the ones with both thirds: usually a minor chord with a strong overtone)
  bool dominant = (Types[(int)type].required & (IV(3) | IV(4) | IV(8) | IV(11))) == IV(4);
  // C7(#9) for Cm is nearly always an overtone when the major third is foreign
  return fminf(1.0f, out * (bothThirds(type) ? 1.0f : 0.5f)) * (dominant ? KEY_DOMINANT : 1.0f);
}


// a new chord begins: the previous one tells something about the key
void ChordRecognizer::followKey()
{
  if (m_useKey && m_chord.valid() && m_confidence >= KEY_CONFIDENCE && !(m_chord == m_keyChord) && !bothThirds(m_chord.type)) {
    m_keyChord = m_chord;
    float best = -1e9f;
    for (int k = 0; k < 24; ++k) {
      float d = keyDistance(m_chord.root, m_chord.type, k);
      // the chords on the tonic and on the dominant tell a relative key from the other
      int degree = (m_chord.root - k % 12 + 12) % 12;
      bool minorThird = (Types[(int)m_chord.type].required & IV(3)) != 0;
      float tonic = degree == 0 && minorThird == (k >= 12) ? KEY_TONIC : 0;
      m_keyScore[k] = m_keyScore[k] * KEY_MEMORY - d + tonic;
      best = fmaxf(best, m_keyScore[k]);
    }
    float share[24];     // probability of each key
    float sum = 0;
    for (int k = 0; k < 24; ++k)
      sum += share[k] = expf((m_keyScore[k] - best) * KEY_SHARPNESS);
    float entropy = 0;
    for (int k = 0; k < 24; ++k) {
      share[k] /= sum;
      if (share[k] > 1e-6f)
        entropy -= share[k] * logf(share[k]);
    }
    float weight = sqrtf(fmaxf(0, 1.0f - entropy / logf(24.0f)));     // 0 = unknown key, 1 = sure
    for (int t = 0; t < (int)ChordType::Count; ++t)
      for (int root = 0; root < 12; ++root) {
        float d = 0;
        for (int k = 0; k < 24; ++k)
          if (share[k] > 0.01f)
            d += share[k] * keyDistance(root, (ChordType) t, k);
        m_keyCost[t][root] = (uint8_t) lroundf(fminf(1.0f, d * weight) * 255.0f);
      }
  }
}


// best chord for the notes found
Chord ChordRecognizer::classify(int * confidence)
{
  *confidence = 0;
  Chord best;
  if (m_lowestNote < 0)
    return best;

  // cost of saying that a note of the chord is not heard, and that a note heard is not in the chord
  float missing[12], extra[12];
  int   count = 0;
  for (int i = 0; i < 12; ++i) {
    float p = (m_chroma[i] - ABSENT) / (PRESENT - ABSENT);
    p = p < 0.02f ? 0.02f : (p > 0.98f ? 0.98f : p);
    missing[i] = -logf(p);
    extra[i]   = -logf(1.0f - p);
    if (p > 0.5f)
      ++count;
  }
  if (count < 2)
    return best;

  int   bass     = m_lowestNote % 12;
  float bestCost = 1e9f;
  float bestKey  = 0;
  for (int root = 0; root < 12; ++root)
    for (int t = 0; t < (int) ChordType::Count; ++t) {
      auto & info = Types[t];
      // the key only decides when two chords are almost equally likely: its cost is small
      float key = m_useKey ? m_keyCost[t][root] * (KEY_COST / 255.0f) : 0;
      float cost = info.prior + key;
      for (int i = 0; i < 12 && cost < bestCost; ++i) {
        int pc = (root + i) % 12;
        if (info.required & (1 << i))
          cost += missing[pc];
        else if (info.optional & (1 << i))
          cost += missing[pc] < extra[pc] ? 0 : 0.15f;
        else
          cost += extra[pc];
      }
      if (bass != root) {
        if ((info.required | info.optional) & (1 << ((bass - root + 12) % 12)))
          cost += 1.6f;     // inversion
        else
          cost += 1.0f;     // foreign bass: it already costs as an extra note
      }
      if (cost < bestCost) {
        bestCost  = cost;
        bestKey   = key;
        best.root = root;
        best.type = (ChordType) t;
        best.bass = bass;
      }
    }

  bestCost -= bestKey;     // what is heard
  if (bestCost > 6.0f)
    return Chord();
  int c = (int) (100.0f - bestCost * 12.0f);
  *confidence = c < 5 ? 5 : (c > 100 ? 100 : c);
  return best;
}


// level of the fundamental of each note in the last spectrum
void ChordRecognizer::findLevels()
{
  float bin = 440.0f * exp2f((FIRST_NOTE - 0.4f + m_tuning - 69) / 12.0f) * FFTSIZE / m_sampleRate;
  for (int n = 0; n < NOTES_COUNT; ++n) {
    float v = 0;
    for (int i = (int) lroundf(bin); i <= (int) lroundf(bin * 1.0473f); ++i)     // 0.8 semitones
      v = fmaxf(v, m_mag[i]);
    m_noteLevel[n] = v;
    bin *= 1.0594631f;
  }
}


// Tells a new note from the beats of the strings already sounding, that look like a weak attack: a note louder than it has
// been in this chord
bool ChordRecognizer::noteAdded(int length)
{
  float loudest = 0;
  for (float v : m_noteLevel)
    loudest = fmaxf(loudest, v);
  for (int n = 0; n < NOTES_COUNT; ++n) {
    if (m_noteLevel[n] < loudest * NOTE_MIN)
      continue;
    // a short spectrum doesn't separate the low notes: compares also with the ones beside
    float hz    = 440.0f * exp2f((FIRST_NOTE + n - 69) / 12.0f);
    int   width = (int) ceilf(12.0f * log2f(1.0f + 2.0f * m_sampleRate / length / hz));
    float old   = m_notePeak[n];
    for (int i = n - width; i <= n + width; ++i)
      if (i >= 0 && i < NOTES_COUNT && i != n)
        old = fmaxf(old, abs(i - n) == width ? m_notePeak[i] * 0.5f : m_notePeak[i]);
    if (m_noteLevel[n] > old * NOTE_RISE)
      return true;
  }
  return false;
}


// chord made by the notes heard from the attack: the first ones, when nothing has faded yet, count more
Chord ChordRecognizer::classifyMean(int length)
{
  if (m_lowestNote >= 0) {
    float w = (float) length / FFTSIZE * expf(-(float) (m_position - m_onset) / m_sampleRate / MEAN_SECONDS);
    m_meanWeight += w;
    for (int n = 0; n < NOTES_COUNT; ++n)
      m_mean[n] += (m_act[n] - m_mean[n]) * w / m_meanWeight;
  }
  float loudest = 0;
  for (float v : m_mean)
    loudest = fmaxf(loudest, v);
  if (loudest <= 0)
    return Chord();

  float chroma[12];
  memcpy(chroma, m_chroma, sizeof(chroma));
  int lowest = m_lowestNote;
  memset(m_chroma, 0, sizeof(m_chroma));
  m_lowestNote = -1;
  for (int n = 0; n < NOTES_COUNT; ++n) {
    float v  = m_mean[n] / loudest;
    int   pc = (FIRST_NOTE + n) % 12;
    m_chroma[pc] = fmaxf(m_chroma[pc], v);
    if (v > BASS_LEVEL && m_lowestNote < 0)
      m_lowestNote = FIRST_NOTE + n;
  }
  int   confidence;
  Chord r = classify(&confidence);
  memcpy(m_chroma, chroma, sizeof(chroma));
  m_lowestNote = lowest;
  return r;
}


void ChordRecognizer::updateChord(Chord const & candidate, int confidence, int length)
{
  if (candidate == m_chord) {
    m_candidateCount = 0;
    m_missCount      = 0;
    m_candidate      = Chord();
    m_confidence     = confidence;
    return;
  }

  if (!candidate.valid()) {
    m_candidateCount = 0;
    m_candidate      = Chord();
    if (m_chord.valid() && ++m_missCount >= 6) {
      followKey();
      m_chord = Chord();
    }
    return;
  }

  // the notes of a held chord fade at different speeds, and the overtones of the low ones may last more than the notes:
  // without a new attack the chord is still the current one
  if (m_chord.valid() && m_chordStart == m_onset && m_position - m_onset > m_sampleRate * HOLD_SECONDS) {
    auto notesOf = [](Chord const & c) {
      int n = c.valid() ? intervals(c.type) << c.root : 0;
      return (n | (n >> 12)) & 0xfff;
    };
    int  added = notesOf(candidate) & ~notesOf(m_chord);
    bool accept;
    if (candidate.root == m_chord.root && bothThirds(candidate.type) != bothThirds(m_chord.type))
      accept = bothThirds(m_chord.type);     // Cm -> C7(#9) is an overtone, C7(#9) -> Cm a correction
    else if (added == 0)
      accept = m_position - m_onset <= m_sampleRate && candidate == m_meanChord;
    else
      // a note added to the previous chord may hide the others for a while
      accept = candidate == m_meanChord || (added & ~notesOf(m_previous)) == 0;
    if (!accept) {
      m_candidateCount = 0;
      m_missCount      = 0;
      m_candidate      = Chord();
      return;
    }
  }

  if (candidate != m_candidate) {
    m_candidate      = candidate;
    m_candidateCount = 1;
    m_candidateStart = m_onset;
  } else
    ++m_candidateCount;

  // right after an attack two equal results are enough. Later the notes are fading: a different chord without a new
  // attack must last longer
  int64_t sinceOnset = m_position - m_onset;
  int     needed     = sinceOnset < m_sampleRate ? 2 : 6;
  if (length < 4000)
    needed = 3;
  if (m_candidateCount >= needed) {
    m_chord          = candidate;
    m_confidence     = confidence;
    m_chordStart     = m_candidateStart;
    m_candidate      = Chord();
    m_candidateCount = 0;
    m_missCount      = 0;
  }
}


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ChordSource::Song

// Parameters found with a random search on 40 recordings of 20 synthesized songs (drums, bass, chords, pad, melody, sung
// voice), checked on other 40 of 20 different songs
static constexpr float SONG_COMPRESSION = 0.151f;   // exponent applied to the activations: loud melody notes count less
static constexpr float SONG_BASS_NOTE   = 48.4f;     // MIDI note between the bass and the other instruments
static constexpr float SONG_TOP_NOTE    = 67.1f;   // the notes above count less and less
static constexpr float SONG_WEIGHTS[4]  = { 0.718f, 0.668f, 0.691f, 0.352f };   // root, third, fifth, seventh heard
static constexpr float SONG_FOREIGN     = 0.311f;   // cost of the notes that are not in the chord
static constexpr float SONG_BASS        = 0.149f;   // root heard in the bass...
static constexpr float SONG_BASS_FIFTH  = 0.284f;   // ...and fifth
static constexpr float SONG_KEY         = 0.289f;   // rarest note of the chord heard in the last seconds
static constexpr float SONG_KEY_SECONDS = 8.72f;
static constexpr float SONG_CHANGE      = 0.823f;   // cost of a change of chord
static constexpr float SONG_NONE        = 0.32f;    // score of "no chord": the best chord gives 0.42 to 0.8 in songs, up to
                                                        // 0.25 with speech

struct SongType { ChordType type; int8_t notes[4]; float cost; };

static const SongType SongTypes[] = {
  { ChordType::Major,          { 0, 4, 7, -1 }, 0        },
  { ChordType::Minor,          { 0, 3, 7, -1 }, 0        },
  { ChordType::Seven,          { 0, 4, 7, 10 }, 0.324f },
  { ChordType::MajorSeven,     { 0, 4, 7, 11 }, 0.309f },
  { ChordType::MinorSeven,     { 0, 3, 7, 10 }, 0.324f },
  { ChordType::Diminished,     { 0, 3, 6, -1 }, 0.177f },
  { ChordType::Sus4,           { 0, 5, 7, -1 }, 0.193f },
  { ChordType::HalfDiminished, { 0, 3, 6, 10 }, 0.108f },
};


void ChordRecognizer::resetKey()
{
  memset(m_keyScore, 0, sizeof(m_keyScore));
  memset(m_keyCost, 0, sizeof(m_keyCost));
  m_keyChord = Chord();
}


void ChordRecognizer::resetSong()
{
  for (int i = 0; i <= SONGCHORDS; ++i) {
    m_songScore[i] = 0;
    m_songStart[i] = m_position;
  }
}


// Viterbi algorithm, one step: every chord either continues or takes the place of the best one, paying SONG_CHANGE
void ChordRecognizer::followSong()
{
  float notes[12] = { }, bass[12] = { };
  float sum = 1e-6f, maxBass = 1e-6f;
  for (int n = 0; n < NOTES_COUNT; ++n)
    if (m_act[n] > 0) {
      int   note = FIRST_NOTE + n;
      int   pc   = note % 12;
      float v    = powf(m_act[n], SONG_COMPRESSION);
      float low  = 1.0f / (1.0f + expf((note - SONG_BASS_NOTE) * 0.5f));
      float high = note > SONG_TOP_NOTE ? fmaxf(0, 1.0f - (note - SONG_TOP_NOTE) / 14.0f) : 1.0f;
      notes[pc] += v * high * (1.0f - 0.5f * low);
      bass[pc]  += v * low;
    }
  for (int i = 0; i < 12; ++i) {
    sum    += notes[i];
    maxBass = fmaxf(maxBass, bass[i]);
  }
  float decay  = expf(-(float) HOP / m_sampleRate / SONG_KEY_SECONDS);
  float maxKey = 1e-6f;
  for (int i = 0; i < 12; ++i) {
    notes[i]    /= sum;
    bass[i]     /= maxBass;
    m_songKey[i] = m_songKey[i] * decay + notes[i] * (1.0f - decay);
    maxKey       = fmaxf(maxKey, m_songKey[i]);
  }

  int best = 0;
  for (int c = 0; c <= SONGCHORDS; ++c) {
    // the best score is always 0
    if (m_songScore[c] < -SONG_CHANGE) {
      m_songScore[c] = -SONG_CHANGE;
      m_songStart[c] = m_position;
    }
    if (c == SONGCHORDS)
      m_songScore[c] += SONG_NONE;
    else {
      auto & t    = SongTypes[c % SONGTYPES];
      int    root = c / SONGTYPES;
      float  in = 0, score = 0, rarest = maxKey * 0.5f;
      for (int i = 0; i < 4 && t.notes[i] >= 0; ++i) {
        int pc  = (root + t.notes[i]) % 12;
        in     += notes[pc];
        score  += notes[pc] * SONG_WEIGHTS[i];
        rarest  = fminf(rarest, m_songKey[pc]);
      }
      score += SONG_BASS * (bass[root] + SONG_BASS_FIFTH * bass[(root + t.notes[2]) % 12]);
      score += SONG_KEY * rarest / maxKey - SONG_FOREIGN * (1.0f - in) - t.cost;
      m_songScore[c] += score;
    }
    if (m_songScore[c] > m_songScore[best])
      best = c;
  }
  // confidence: distance from the best chord with another root
  float top = m_songScore[best], second = top - SONG_CHANGE;
  for (int c = 0; c <= SONGCHORDS; ++c) {
    if (c / SONGTYPES != best / SONGTYPES)
      second = fmaxf(second, m_songScore[c]);
    m_songScore[c] -= top;
  }

  if (best == SONGCHORDS) {
    m_chord      = Chord();
    m_confidence = 0;
    return;
  }
  Chord chord;
  chord.root = chord.bass = best / SONGTYPES;
  chord.type   = SongTypes[best % SONGTYPES].type;
  m_chord      = chord;
  m_confidence = 30 + (int) (70.0f * (top - second) / SONG_CHANGE);
  // the spectrum tells the sound of a quarter of second ago
  int64_t start = m_songStart[best] - FFTSIZE / 2;
  m_chordStart  = start > 0 ? start : 0;
}


void ChordRecognizer::analyze()
{
  // level of the last blocks
  float rms = sqrtf(m_slowEnergy);
  int   lev = rms > 1 ? (int) (20.0f * log10f(rms) * 100.0f / 78.0f) : 0;
  m_level   = lev > 100 ? 100 : lev;
  // background noise: falls quickly, grows very slowly
  if (m_noise == 0)
    m_noise = rms < m_threshold ? rms : m_threshold;     // first time: it may be already a note
  else if (rms < m_noise)
    m_noise = rms;
  else
    m_noise *= 1.002f;
  if (m_noise < 1.0f)
    m_noise = 1.0f;     // digital silence

  bool wasActive = m_active;
  m_active = rms > m_threshold * (wasActive ? 0.7f : 1.0f) && rms > m_noise * (wasActive ? 1.5f : 2.0f);
  if (m_active)
    m_silence = -1;
  else if (m_silence < 0)
    m_silence = m_position;
  else if (m_position - m_silence > (int64_t) KEY_SECONDS * m_sampleRate)
    resetKey();
  if (!m_active) {
    m_notes = 0;
    resetSong();
    updateChord(Chord(), 0, 0);
    return;
  }

  if (m_source == ChordSource::Song) {
    // drums and voices have an attack at every moment: always the whole buffer
    spectrum(FFTSIZE);
    findPartials();
    findNotes();
    followSong();
    return;
  }

  detectChange();

  int64_t since  = m_position - m_onset;
  int     length = since > FFTSIZE ? FFTSIZE : (int) since;
  // too early after the attack: keep the previous result
  if (length < m_sampleRate / 6)
    return;

  spectrum(length);
  findPartials();
  findNotes();
  findLevels();
  if (m_weakOnset) {
    m_weakOnset = false;
    if (!noteAdded(length)) {
      m_onset = m_strongOnset;     // no new note: the chord is still the same
      return;
    }
  }
  if (m_onset != m_keyOnset) {
    m_keyOnset = m_onset;
    followKey();
    m_previous   = m_chord;
    m_meanWeight = 0;
    memset(m_mean, 0, sizeof(m_mean));
    memset(m_notePeak, 0, sizeof(m_notePeak));
  }
  float decay = expf(-(float) HOP / m_sampleRate / PEAK_SECONDS);
  for (int n = 0; n < NOTES_COUNT; ++n)
    m_notePeak[n] = fmaxf(m_notePeak[n] * decay, m_noteLevel[n]);

  m_meanChord = classifyMean(length);
  int   confidence;
  Chord c = classify(&confidence);
  updateChord(c, confidence, length);
}


} // namespace fabgl
