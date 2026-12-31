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
#include "soundfont.h"


#pragma GCC optimize ("O2")


namespace fabgl {


// the records of the SoundFont files are not aligned
static inline uint16_t rd16(uint8_t const * p) { return p[0] | (p[1] << 8); }
static inline uint32_t rd32(uint8_t const * p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t) p[3] << 24); }


static uint8_t * allocBig(size_t size)
{
  auto p = (uint8_t *) heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
  return p ? p : (uint8_t *) heap_caps_malloc(size, MALLOC_CAP_8BIT);
}


// scales of the compressed samples: steps of 1.5 dB, 8 fractional bits
static constexpr int SCALES = 64;

struct ScaleTables {
  int32_t s8[SCALES];     // peak 127 -> up to 32767
  ScaleTables() {
    for (int i = 0; i < SCALES; ++i) {
      double peak = 32767.0 * pow(2.0, -i / 4.0);
      s8[i]  = (int32_t) lround(peak / 127.0 * 256.0);
    }
  }
};

static ScaleTables const & scaleTables()
{
  static ScaleTables tables;
  return tables;
}


void SFSample::read(uint32_t start, int count, int16_t * dest) const
{
  switch (format) {

    case SFSampleFormat::PCM16:
      memcpy(dest, data + start * 2, count * 2);
      break;

    case SFSampleFormat::Block8:
    {
      auto const & t   = scaleTables().s8;
      auto         src = (int8_t const *) data + start;
      while (count > 0) {
        int     n     = BLOCK - (start & (BLOCK - 1));
        int32_t scale = t[scales[start / BLOCK] & (SCALES - 1)];
        if (n > count)
          n = count;
        start += n;
        count -= n;
        while (n--)
          *dest++ = (*src++ * scale) >> 8;
      }
      break;
    }
  }
}


SoundFont::SoundFont()
{
  scaleTables();
}


SoundFont::~SoundFont()
{
  close();
}


void SoundFont::close()
{
  for (int i = 0; i < m_samplesCount; ++i)
    resetSample(m_samples[i]);
  heap_caps_free(m_samples);
  heap_caps_free(m_pdta);
  if (m_file)
    fclose(m_file);
  m_samples      = nullptr;
  m_pdta         = nullptr;
  m_file         = nullptr;
  m_memory       = nullptr;
  m_samplesCount = 0;
  m_presetsCount = 0;
  m_poolOffset   = m_poolSize = m_pool8Offset = m_scalesOffset = m_pool8Size = m_scalesSize = 0;
  m_name[0]      = 0;
  m_phdr = m_pbag = m_pmod = m_pgen = m_inst = m_ibag = m_imod = m_igen = m_shdr = Chunk();
}


bool SoundFont::open(uint8_t const * data, size_t size)
{
  close();
  m_memory = data;
  m_size   = size;
  if (parse(true))
    return true;
  close();
  return false;
}


bool SoundFont::open(char const * filename)
{
  close();
  m_file = fopen(filename, "rb");
  if (!m_file)
    return false;
  fseek(m_file, 0, SEEK_END);
  m_size = ftell(m_file);
  if (parse(false))
    return true;
  close();
  return false;
}


bool SoundFont::readAt(uint32_t offset, void * dest, size_t size)
{
  if (offset > m_size || size > m_size - offset)
    return false;
  if (m_memory) {
    memcpy(dest, m_memory + offset, size);
    return true;
  }
  return fseek(m_file, offset, SEEK_SET) == 0 && fread(dest, 1, size, m_file) == size;
}


bool SoundFont::parse(bool inMemory)
{
  uint8_t h[12];
  if (!readAt(0, h, 12) || memcmp(h, "RIFF", 4) || memcmp(h + 8, "sfbk", 4))
    return false;

  uint32_t pos = 12;
  uint32_t pdtaOffset = 0, pdtaSize = 0;
  while (pos + 12 <= m_size && readAt(pos, h, 12)) {
    uint32_t size = rd32(h + 4);
    if (size > m_size - pos - 8)
      size = m_size - pos - 8;          // truncated file: the last samples are missing
    if (memcmp(h, "LIST", 4) == 0 && size >= 4) {
      if (memcmp(h + 8, "pdta", 4) == 0) {
        pdtaOffset = pos + 12;
        pdtaSize   = size - 4;
      } else {
        // INFO, sdta
        uint32_t sub = pos + 12, end = pos + 8 + size;
        uint8_t  c[8];
        while (sub + 8 <= end && readAt(sub, c, 8)) {
          uint32_t csize = rd32(c + 4);
          if (csize > end - sub - 8)
            csize = end - sub - 8;
          if (memcmp(c, "smpl", 4) == 0) {
            m_poolOffset = sub + 8;
            m_poolSize   = csize / 2;
          } else if (memcmp(c, "sb08", 4) == 0) {
            m_pool8Offset = sub + 8;
            m_pool8Size   = csize;
          } else if (memcmp(c, "sbsc", 4) == 0) {
            m_scalesOffset = sub + 8;
            m_scalesSize   = csize;
          } else if (memcmp(c, "INAM", 4) == 0) {
            size_t n = csize < sizeof(m_name) - 1 ? csize : sizeof(m_name) - 1;
            readAt(sub + 8, m_name, n);
            m_name[n] = 0;
          }
          sub += 8 + csize + (csize & 1);
        }
      }
    }
    pos += 8 + size + (size & 1);
  }
  if (pdtaSize < 8)
    return false;

  uint8_t const * pdta;
  if (inMemory)
    pdta = m_memory + pdtaOffset;
  else {
    m_pdta = allocBig(pdtaSize);
    if (!m_pdta || !readAt(pdtaOffset, m_pdta, pdtaSize))
      return false;
    pdta = m_pdta;
  }

  struct { char const * id; Chunk * chunk; int size; } const table[] = {
    { "phdr", &m_phdr, 38 }, { "pbag", &m_pbag, 4 }, { "pmod", &m_pmod, 10 }, { "pgen", &m_pgen, 4 },
    { "inst", &m_inst, 22 }, { "ibag", &m_ibag, 4 }, { "imod", &m_imod, 10 }, { "igen", &m_igen, 4 },
    { "shdr", &m_shdr, 46 },
  };
  for (uint32_t p = 0; p + 8 <= pdtaSize; ) {
    uint32_t size = rd32(pdta + p + 4);
    if (size > pdtaSize - p - 8)
      return false;
    for (auto & t : table)
      if (memcmp(pdta + p, t.id, 4) == 0) {
        t.chunk->data  = pdta + p + 8;
        t.chunk->count = size / t.size;
      }
    p += 8 + size + (size & 1);
  }
  // the last record of every list is a terminator
  if (m_phdr.count < 2 || m_pbag.count < 2 || m_inst.count < 2 || m_ibag.count < 2 || m_shdr.count < 2 || !m_pgen.data || !m_igen.data)
    return false;
  if (!parseSamples())
    return false;
  m_presetsCount = m_phdr.count - 1;
  return true;
}


bool SoundFont::parseSamples()
{
  int count = m_shdr.count - 1;
  m_samples = (SFSample *) allocBig(count * sizeof(SFSample));
  if (!m_samples)
    return false;
  memset((void *) m_samples, 0, count * sizeof(SFSample));
  m_samplesCount = count;

  for (int i = 0; i < count; ++i) {
    auto & s = m_samples[i];
    auto   r = m_shdr.data + i * 46;
    uint32_t start = rd32(r + 20), end = rd32(r + 24), ls = rd32(r + 28), le = rd32(r + 32);
    int      type  = rd16(r + 44);
    bool     packed = type & 0x4000;     // compressed sample of our banks

    s.rate       = rd32(r + 36);
    s.rootKey    = r[40] > 127 ? 60 : r[40];
    s.correction = (int8_t) r[41];
    s.right      = !packed && (type & 0x7fff) == 2;
    s.left       = (type & 15) == 4;
    s.fileStart  = start;

    if (type & 0x8000 || (type & 0x10 && !packed) || end <= start || s.rate < 400 || s.rate > 200000)
      continue;                          // sample in ROM, or compressed with Vorbis (.sf3), or empty
    if (!packed && (!m_poolOffset || end > m_poolSize))
      continue;
    s.length    = end - start;
    s.loopStart = ls >= start && ls <= end ? ls - start : 0;
    s.loopEnd   = le >= start && le <= end ? le - start : 0;

    if (packed) {
      uint32_t scales = rd32(r + 16), count = (s.length + SFSample::BLOCK - 1) / SFSample::BLOCK;
      if (!m_memory || !m_pool8Offset || !m_scalesOffset || end > m_pool8Size || scales > m_scalesSize || count > m_scalesSize - scales) {
        s.length = 0;                    // compressed banks are only for the flash
        continue;
      }
      // every sample starts at a multiple of 32. The name ends with the decay of the loop and the position of the scales
      s.format       = SFSampleFormat::Block8;
      s.loopDecay    = rd16(r + 12) * (1.0f / 1048576.0f);
      s.loopDecayMax = rd16(r + 14) * 0.01f;
      s.scales       = m_memory + m_scalesOffset + scales;
      s.data         = m_memory + m_pool8Offset + start;
    } else if (m_memory)
      s.data = m_memory + m_poolOffset + start * 2;
  }
  return true;
}


void SoundFont::resetSample(SFSample & s)
{
  if (s.allocated) {
    s.data = nullptr;
    heap_caps_free(s.allocated);
    s.allocated = nullptr;
    s.scales    = nullptr;
  }
}


int SoundFont::findPreset(int bank, int program) const
{
  for (int i = 0; i < m_presetsCount; ++i) {
    auto r = m_phdr.data + i * 38;
    if (rd16(r + 20) == program && rd16(r + 22) == bank)
      return i;
  }
  return -1;
}


void SoundFont::presetName(int preset, char * dest) const
{
  if (preset < 0 || preset >= m_presetsCount) {
    dest[0] = 0;
    return;
  }
  memcpy(dest, m_phdr.data + preset * 38, 20);
  dest[20] = 0;
}


// true for the generators that can't be in a preset
static bool instrumentOnly(int g)
{
  switch (g) {
    case SFGenStartOffset: case SFGenEndOffset: case SFGenStartLoopOffset: case SFGenEndLoopOffset:
    case SFGenStartOffsetCoarse: case SFGenEndOffsetCoarse: case SFGenStartLoopOffsetCoarse: case SFGenEndLoopOffsetCoarse:
    case SFGenKeyNum: case SFGenVelocity: case SFGenSampleModes: case SFGenExclusiveClass: case SFGenRootKey:
      return true;
    default:
      return false;
  }
}


// Ranges and link of the generators from "first" to "last". The values go to "gen" (nullptr = only the ranges)
int SoundFont::zoneGenerators(Chunk const & gens, int first, int last, int32_t * gen, bool add, int * keyRange, int * velRange, int * link)
{
  if (last > gens.count)
    last = gens.count;
  for (int i = first; i < last; ++i) {
    auto r = gens.data + i * 4;
    int  g = rd16(r);
    int  v = rd16(r + 2);
    if (g == SFGenKeyRange)
      *keyRange = v;
    else if (g == SFGenVelRange)
      *velRange = v;
    else if (g == SFGenInstrument || g == SFGenSampleID)
      *link = v;
    else if (gen && g < SFGenCount) {
      if (!add)
        gen[g] = (int16_t) v;
      else if (!instrumentOnly(g))
        gen[g] += (int16_t) v;
    }
  }
  return 0;
}


static bool inRange(int range, int value)
{
  return value >= (range & 0xff) && value <= (range >> 8);
}


// value of a modulator source (0..1 or -1..1). Only velocity and key are known when a note starts
static bool modulatorSource(int source, int key, int velocity, float * value)
{
  int index = source & 0x7f;
  if (source & 0x80)
    return false;
  if (index == 0) {
    *value = 1.0f;
    return true;
  }
  if (index != 2 && index != 3)
    return false;
  int   v = index == 2 ? velocity : key;
  if (source & 0x100)
    v = 127 - v;                   // from maximum to minimum
  bool  bipolar = source & 0x200;
  int   type    = source >> 10;
  float x = v / 128.0f;
  auto concave = [](float x) { return x >= 1.0f ? 1.0f : fminf(1.0f, -40.0f / 96.0f * log10f(1.0f - x)); };
  switch (type) {
    case 1:   // concave
      x = concave(v / 127.0f);
      break;
    case 2:   // convex
      x = 1.0f - concave(1.0f - v / 127.0f);
      break;
    case 3:   // switch
      x = v >= 64 ? 1.0f : 0.0f;
      break;
  }
  *value = bipolar ? 2.0f * x - 1.0f : x;
  return true;
}


// Adds to the generators the modulators that depend on the velocity and on the key. A modulator of the zone replaces the
// identical one of the global zone, and both replace the default one
void SoundFont::zoneModulators(Chunk const & mods, Chunk const & bags, int globalZone, int zone, int key, int velocity, int32_t * gen, bool * velToAttenuation)
{
  if (!mods.data)
    return;
  auto first = [&](int z) { return (int) rd16(bags.data + z * 4 + 2); };
  auto last  = [&](int z) { return imin(rd16(bags.data + z * 4 + 6), mods.count); };
  auto same  = [&](uint8_t const * a, uint8_t const * b) { return memcmp(a, b, 4) == 0 && memcmp(a + 6, b + 6, 4) == 0; };
  for (int z : { globalZone, zone }) {
    if (z < 0)
      continue;
    for (int i = first(z); i < last(z); ++i) {
      auto  r      = mods.data + i * 10;
      int   source = rd16(r);
      int   dest   = rd16(r + 2);
      int   amount = (int16_t) rd16(r + 4);
      float a, b;
      if (dest >= SFGenCount || dest == SFGenInstrument || dest == SFGenSampleID || (source & 0xff) == 0)
        continue;
      if (dest == SFGenAttenuation && source == 0x0502 && velToAttenuation)
        *velToAttenuation = true;
      bool replaced = false;
      if (z == globalZone)
        for (int j = first(zone); j < last(zone); ++j)
          replaced = replaced || same(r, mods.data + j * 10);
      if (!replaced && modulatorSource(source, key, velocity, &a) && modulatorSource(rd16(r + 6), key, velocity, &b)) {
        float v = amount * a * b;
        // the attenuations of the banks count 0.4 times (see SampleSynth): not the ones of the modulators
        gen[dest] += (int) lroundf(dest == SFGenAttenuation ? v * 2.5f : v);
      }
    }
  }
}


static const struct { uint8_t gen; int16_t value; } DefaultGenerators[] = {
  { SFGenFilterFc, 13500 },
  { SFGenDelayModLFO, -12000 }, { SFGenDelayVibLFO, -12000 },
  { SFGenDelayModEnv, -12000 }, { SFGenAttackModEnv, -12000 }, { SFGenHoldModEnv, -12000 }, { SFGenDecayModEnv, -12000 }, { SFGenReleaseModEnv, -12000 },
  { SFGenDelayVolEnv, -12000 }, { SFGenAttackVolEnv, -12000 }, { SFGenHoldVolEnv, -12000 }, { SFGenDecayVolEnv, -12000 }, { SFGenReleaseVolEnv, -12000 },
  { SFGenKeyNum, -1 }, { SFGenVelocity, -1 }, { SFGenScaleTuning, 100 }, { SFGenRootKey, -1 },
};


int SoundFont::regions(int preset, int key, int velocity, SFRegion * regions, int maxRegions)
{
  if (preset < 0 || preset >= m_presetsCount)
    return 0;
  int count     = 0;
  int firstZone = rd16(m_phdr.data + preset * 38 + 24);
  int lastZone  = rd16(m_phdr.data + (preset + 1) * 38 + 24);
  if (lastZone >= m_pbag.count)
    lastZone = m_pbag.count - 1;

  int globalPZone = -1;
  for (int pz = firstZone; pz < lastZone; ++pz) {
    auto pbag = m_pbag.data + pz * 4;
    int  keyRange = 0x7f00, velRange = 0x7f00, instrument = -1;
    if (globalPZone >= 0)
      zoneGenerators(m_pgen, rd16(m_pbag.data + globalPZone * 4), rd16(m_pbag.data + globalPZone * 4 + 4), nullptr, false, &keyRange, &velRange, &instrument);
    zoneGenerators(m_pgen, rd16(pbag), rd16(pbag + 4), nullptr, false, &keyRange, &velRange, &instrument);
    if (instrument < 0) {
      if (pz == firstZone)
        globalPZone = pz;
      continue;
    }
    if (!inRange(keyRange, key) || !inRange(velRange, velocity) || instrument >= m_inst.count - 1)
      continue;

    int firstIZone = rd16(m_inst.data + instrument * 22 + 20);
    int lastIZone  = rd16(m_inst.data + (instrument + 1) * 22 + 20);
    if (lastIZone >= m_ibag.count)
      lastIZone = m_ibag.count - 1;
    int globalIZone = -1;
    for (int iz = firstIZone; iz < lastIZone; ++iz) {
      auto ibag = m_ibag.data + iz * 4;
      int  ikey = 0x7f00, ivel = 0x7f00, sampleID = -1;
      if (globalIZone >= 0)
        zoneGenerators(m_igen, rd16(m_ibag.data + globalIZone * 4), rd16(m_ibag.data + globalIZone * 4 + 4), nullptr, false, &ikey, &ivel, &sampleID);
      zoneGenerators(m_igen, rd16(ibag), rd16(ibag + 4), nullptr, false, &ikey, &ivel, &sampleID);
      if (sampleID < 0) {
        if (iz == firstIZone)
          globalIZone = iz;
        continue;
      }
      if (!inRange(ikey, key) || !inRange(ivel, velocity) || sampleID >= m_samplesCount)
        continue;
      auto & sample = m_samples[sampleID];
      if (sample.length == 0 || sample.right)
        continue;
      if (count == maxRegions)
        return count;

      auto & region = regions[count++];
      region.sample = &sample;
      auto gen = region.gen;
      memset(gen, 0, sizeof(region.gen));
      for (auto & d : DefaultGenerators)
        gen[d.gen] = d.value;
      int  dummy;
      bool velToAttenuation = false;
      if (globalIZone >= 0)
        zoneGenerators(m_igen, rd16(m_ibag.data + globalIZone * 4), rd16(m_ibag.data + globalIZone * 4 + 4), gen, false, &dummy, &dummy, &dummy);
      zoneGenerators(m_igen, rd16(ibag), rd16(ibag + 4), gen, false, &dummy, &dummy, &dummy);
      if (globalPZone >= 0)
        // the zone replaces the generators of the global zone: only the ones it doesn't have are added
        for (int g = rd16(m_pbag.data + globalPZone * 4); g < rd16(m_pbag.data + globalPZone * 4 + 4) && g < m_pgen.count; ++g) {
          bool found = false;
          for (int j = rd16(pbag); j < rd16(pbag + 4) && j < m_pgen.count; ++j)
            found = found || rd16(m_pgen.data + j * 4) == rd16(m_pgen.data + g * 4);
          if (!found)
            zoneGenerators(m_pgen, g, g + 1, gen, true, &dummy, &dummy, &dummy);
        }
      zoneGenerators(m_pgen, rd16(pbag), rd16(pbag + 4), gen, true, &dummy, &dummy, &dummy);
      zoneModulators(m_imod, m_ibag, globalIZone, iz, key, velocity, gen, &velToAttenuation);
      zoneModulators(m_pmod, m_pbag, globalPZone, pz, key, velocity, gen, nullptr);
      if (!velToAttenuation) {
        float a;
        modulatorSource(0x0502, key, velocity, &a);
        gen[SFGenAttenuation] += (int) lroundf(960.0f * a * 2.5f);
      }
    }
  }
  return count;
}


void SoundFont::clearWanted()
{
  for (int i = 0; i < m_samplesCount; ++i)
    m_samples[i].wanted = false;
}


void SoundFont::want(int preset, int key, int velocity)
{
  if (m_memory)
    return;
  SFRegion r[MAX_REGIONS];
  int n = regions(preset, key, velocity, r);
  for (int i = 0; i < n; ++i)
    r[i].sample->wanted = true;
}


static size_t sampleSize(SFSample const & s, SFSampleFormat format)
{
  return format == SFSampleFormat::PCM16 ? s.length * 2 : s.length + s.length / SFSample::BLOCK + 1;
}


size_t SoundFont::wantedSize(SFSampleFormat format) const
{
  size_t r = 0;
  for (int i = 0; i < m_samplesCount; ++i)
    if (m_samples[i].wanted)
      r += sampleSize(m_samples[i], format);
  return r;
}


bool SoundFont::loadSample(SFSample & s, SFSampleFormat format)
{
  auto mem = allocBig(sampleSize(s, format) + 4);
  if (!mem)
    return false;
  bool     ok     = true;
  uint32_t offset = m_poolOffset + s.fileStart * 2;
  if (format == SFSampleFormat::PCM16) {
    ok = readAt(offset, mem, s.length * 2);
    s.scales = nullptr;
  } else {
    // 8 bit with a scale for each block
    auto     scales = mem + s.length;
    auto &   table  = scaleTables().s8;
    constexpr int COUNT = 1024;
    auto     buffer = (int16_t *) heap_caps_malloc(COUNT * 2, MALLOC_CAP_8BIT);
    ok = buffer != nullptr;
    for (uint32_t pos = 0; ok && pos < s.length; pos += COUNT) {
      int n = s.length - pos < COUNT ? s.length - pos : COUNT;
      ok = readAt(offset + pos * 2, buffer, n * 2);
      for (int b = 0; ok && b < n; b += SFSample::BLOCK) {
        int m    = n - b < SFSample::BLOCK ? n - b : SFSample::BLOCK;
        int peak = 0;
        for (int i = 0; i < m; ++i) {
          int a = buffer[b + i] < 0 ? -buffer[b + i] : buffer[b + i];
          peak = a > peak ? a : peak;
        }
        int e = 0;
        while (e < SCALES - 1 && (table[e + 1] * 127) >> 8 >= peak)
          ++e;
        scales[(pos + b) / SFSample::BLOCK] = e;
        float k = 256.0f / table[e];
        for (int i = 0; i < m; ++i) {
          int v = (int) lroundf(buffer[b + i] * k);
          mem[pos + b + i] = (int8_t) (v > 127 ? 127 : (v < -127 ? -127 : v));
        }
      }
    }
    heap_caps_free(buffer);
    s.scales = scales;
  }
  if (!ok) {
    heap_caps_free(mem);
    return false;
  }
  s.format    = format;
  s.allocated = mem;
  __sync_synchronize();
  s.data      = mem;
  return true;
}


bool SoundFont::loadWanted(SFSampleFormat format, bool freeOthers, bool (*progress)(void * context, int percent), void * context)
{
  if (m_memory)
    return true;
  if (freeOthers)
    for (int i = 0; i < m_samplesCount; ++i)
      if (!m_samples[i].wanted || m_samples[i].format != format)
        resetSample(m_samples[i]);
  size_t total = wantedSize(format), done = 0;
  bool   ok    = true;
  for (int i = 0; i < m_samplesCount; ++i) {
    auto & s = m_samples[i];
    if (!s.wanted)
      continue;
    if (!s.data && !loadSample(s, format))
      ok = false;
    done += sampleSize(s, format);
    if (progress && !progress(context, (int) (done * 100ull / total)))
      return false;
  }
  return ok;
}


} // end of namespace
