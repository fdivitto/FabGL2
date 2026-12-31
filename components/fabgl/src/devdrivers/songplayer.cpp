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
#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"

#include "fabutils.h"
#include "songplayer.h"


#pragma GCC optimize ("O2")


namespace fabgl {


static uint8_t * allocBig(size_t size)
{
  auto p = (uint8_t *) heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
  return p ? p : (uint8_t *) heap_caps_malloc(size, MALLOC_CAP_8BIT);
}


static uint8_t * loadFile(char const * filename, size_t * size)
{
  auto f = fopen(filename, "rb");
  if (!f)
    return nullptr;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  uint8_t * r = n > 0 ? allocBig(n) : nullptr;
  if (r && fread(r, 1, n, f) != (size_t) n) {
    heap_caps_free(r);
    r = nullptr;
  }
  fclose(f);
  *size = n;
  return r;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// MIDIFile


static uint32_t be32(uint8_t const * p) { return ((uint32_t) p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
static uint32_t be16(uint8_t const * p) { return (p[0] << 8) | p[1]; }


// reads the events of a track
struct MIDITrackReader {
  uint8_t const * pos;
  uint8_t const * end;
  uint32_t        tick    = 0;
  uint8_t         running = 0;

  // last event
  uint8_t         status  = 0;
  uint8_t         meta    = 0;
  uint8_t const * data    = nullptr;
  uint32_t        size    = 0;

  bool variable(uint32_t * value)
  {
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
      if (pos >= end)
        return false;
      uint8_t b = *pos++;
      v = (v << 7) | (b & 0x7f);
      if (!(b & 0x80)) {
        *value = v;
        return true;
      }
    }
    return false;
  }

  // false at the end of the track (also when it's damaged)
  bool next()
  {
    uint32_t delta;
    if (!variable(&delta) || pos >= end)
      return false;
    tick += delta;
    if (*pos & 0x80)
      status = *pos++;
    else if (running)
      status = running;
    else
      return false;
    if (status < 0xF0) {
      running = status;
      size = (status >> 4) == 0xC || (status >> 4) == 0xD ? 1 : 2;
    } else if (status == 0xFF) {
      if (pos >= end)
        return false;
      meta = *pos++;
      if (!variable(&size))
        return false;
    } else if (status == 0xF0 || status == 0xF7) {
      running = 0;
      if (!variable(&size))
        return false;
    } else
      return false;
    if (size > (uint32_t) (end - pos))
      return false;
    data = pos;
    pos += size;
    return !(status == 0xFF && meta == 0x2F);
  }
};


void MIDIFile::close()
{
  heap_caps_free(m_events);
  heap_caps_free(m_texts);
  heap_caps_free(m_data);
  heap_caps_free(m_tempos);
  m_events      = nullptr;
  m_texts       = nullptr;
  m_data        = nullptr;
  m_tempos      = nullptr;
  m_eventsCount = m_textsCount = m_temposCount = m_signaturesCount = m_tracksCount = 0;
  m_lastTick    = 0;
  m_title       = "";
  memset(m_channels, 0, sizeof(m_channels));
}


bool MIDIFile::open(char const * filename)
{
  close();
  size_t size;
  auto   data = loadFile(filename, &size);
  if (!data)
    return false;
  bool r = open(data, size);
  heap_caps_free(data);
  return r;
}


bool MIDIFile::open(uint8_t const * data, size_t size)
{
  close();
  // RIFF container (.rmi)
  if (size > 28 && memcmp(data, "RIFF", 4) == 0 && memcmp(data + 8, "RMID", 4) == 0)
    for (size_t i = 12; i + 4 < size && i < 4096; ++i)
      if (memcmp(data + i, "MThd", 4) == 0) {
        data += i;
        size -= i;
        break;
      }
  if (parse(data, size))
    return true;
  close();
  return false;
}


static bool storedMeta(int type)
{
  return type == MIDIFileText::Text || type == MIDIFileText::Copyright || type == MIDIFileText::TrackName ||
         type == MIDIFileText::Lyric || type == MIDIFileText::Marker;
}


bool MIDIFile::addSignature(uint32_t tick, int beats, int unit)
{
  if (beats == 0 || unit > 6)
    return false;
  auto last = m_signaturesCount ? &m_signatures[m_signaturesCount - 1] : nullptr;
  if (last && last->tick == tick) {
    last->beats = beats;
    last->unit  = unit;
    return true;
  }
  if (m_signaturesCount == MAX_SIGNATURES)
    return false;
  int bar = 0;
  if (last) {
    uint32_t barTicks = imax(1, last->beats * m_division * 4 >> last->unit);
    bar = last->bar + (tick - last->tick + barTicks - 1) / barTicks;
  }
  m_signatures[m_signaturesCount++] = { tick, bar, (uint8_t) beats, (uint8_t) unit };
  return true;
}


bool MIDIFile::parse(uint8_t const * data, size_t size)
{
  if (size < 14 || memcmp(data, "MThd", 4))
    return false;
  uint32_t headerSize = be32(data + 4);
  int      tracks     = be16(data + 10);
  int      division   = be16(data + 12);
  bool     smpte      = division & 0x8000;
  if (smpte)
    m_division = (256 - (division >> 8)) * (division & 0xff);     // ticks per second: a quarter note = 1 second
  else
    m_division = division;
  if (m_division == 0 || tracks == 0 || headerSize < 6 || headerSize > size - 8)
    return false;

  constexpr int MAX_TRACKS = 256;
  auto readers = (MIDITrackReader *) heap_caps_malloc(MAX_TRACKS * sizeof(MIDITrackReader), MALLOC_CAP_8BIT);
  if (!readers)
    return false;
  size_t pos = 8 + headerSize;
  while (pos + 8 <= size && m_tracksCount < tracks && m_tracksCount < MAX_TRACKS) {
    size_t n = be32(data + pos + 4);
    if (n > size - pos - 8)
      n = size - pos - 8;
    if (memcmp(data + pos, "MTrk", 4) == 0) {
      auto & r = readers[m_tracksCount++];
      r = MIDITrackReader();
      r.pos = data + pos + 8;
      r.end = r.pos + n;
    }
    pos += 8 + n;
  }

  // sizes
  int    events = 0, texts = 0, tempos = 1;
  size_t bytes  = 1;
  for (int t = 0; t < m_tracksCount; ++t) {
    auto r = readers[t];
    while (r.next()) {
      if (r.status < 0xF0)
        ++events;
      else if (r.status == 0xF0) {
        ++events;
        bytes += r.size + 2;
      } else if (r.status == 0xFF) {
        if (r.meta == 0x51) {
          ++events;
          ++tempos;
        } else if (storedMeta(r.meta)) {
          ++texts;
          bytes += r.size + 1;
        }
      }
    }
  }
  m_events = (MIDIFileEvent *) allocBig((events + 1) * sizeof(MIDIFileEvent));
  m_texts  = (MIDIFileText *) allocBig((texts + 1) * sizeof(MIDIFileText));
  m_tempos = (Tempo *) allocBig(tempos * sizeof(Tempo));
  m_data   = allocBig(bytes);
  if (events == 0 || !m_events || !m_texts || !m_tempos || !m_data) {
    heap_caps_free(readers);
    return false;
  }

  // merge
  for (int t = 0; t < m_tracksCount; ++t)
    if (!readers[t].next())
      readers[t].status = 0;
  size_t used = 0;
  m_tempos[0]   = { 0, smpte ? 1000000u : 500000u, 0 };
  m_temposCount = 1;
  addSignature(0, 4, 2);
  // channels used by each track, to give the names
  uint16_t trackChannels[MAX_TRACKS] = { };
  while (true) {
    int best = -1;
    for (int t = 0; t < m_tracksCount; ++t)
      if (readers[t].status && (best < 0 || readers[t].tick < readers[best].tick))
        best = t;
    if (best < 0)
      break;
    auto & r = readers[best];
    if (r.status < 0xF0) {
      m_events[m_eventsCount++] = { r.tick, r.status, (uint8_t) (r.data[0] & 127), (uint8_t) (r.size > 1 ? r.data[1] & 127 : 0), 0 };
      if ((r.status >> 4) == 9)
        trackChannels[best] |= 1 << (r.status & 15);
      m_lastTick = r.tick;
    } else if (r.status == 0xF0) {
      m_events[m_eventsCount++] = { r.tick, 0xF0, (uint8_t) (used >> 16), (uint8_t) (used >> 8), (uint8_t) used };
      int n = r.size > 0xffff ? 0xffff : r.size;
      m_data[used++] = n >> 8;
      m_data[used++] = n;
      memcpy(m_data + used, r.data, n);
      used += n;
    } else if (r.status == 0xFF) {
      if (r.meta == 0x51 && r.size >= 3) {
        uint32_t v = (r.data[0] << 16) | (r.data[1] << 8) | r.data[2];
        if (v && !smpte) {
          m_events[m_eventsCount++] = { r.tick, 0xFF, r.data[0], r.data[1], r.data[2] };
          auto & last = m_tempos[m_temposCount - 1];
          float  s    = last.seconds + (float) (r.tick - last.tick) * last.value / m_division * 1e-6f;
          if (last.tick == r.tick)
            last.value = v;
          else
            m_tempos[m_temposCount++] = { r.tick, v, s };
        }
      } else if (r.meta == 0x58 && r.size >= 2)
        addSignature(r.tick, r.data[0], r.data[1]);
      else if (storedMeta(r.meta)) {
        auto text = (char *) m_data + used;
        memcpy(text, r.data, r.size);
        text[r.size] = 0;
        used += r.size + 1;
        m_texts[m_textsCount++] = { r.tick, (MIDIFileText::Type) r.meta, (uint8_t) best, text };
      }
    }
    if (!r.next())
      r.status = 0;
  }
  heap_caps_free(readers);

  // names
  for (int i = 0; i < m_textsCount; ++i) {
    auto & t = m_texts[i];
    if (t.type != MIDIFileText::TrackName || !t.text[0])
      continue;
    if (t.track == 0 && !m_title[0] && strncasecmp(t.text, "control track", 13) && strncasecmp(t.text, "untitled", 8))
      m_title = t.text;
    uint16_t mask = trackChannels[t.track];
    if (mask && (mask & (mask - 1)) == 0) {
      auto & c = m_channels[__builtin_ctz(mask)];
      if (!c.name[0]) {
        strncpy(c.name, t.text, sizeof(c.name) - 1);
        for (auto p = c.name; *p; ++p)
          if ((uint8_t) *p < 32)
            *p = ' ';
      }
    }
  }
  analyze();
  return true;
}


void MIDIFile::analyze()
{
  uint8_t programs[16] = { }, banks[16] = { };
  for (int i = 0; i < 16; ++i) {
    m_channels[i].drums  = i == 9;
    m_channels[i].minKey = 127;
  }
  for (int i = 0; i < m_eventsCount; ++i) {
    auto & e  = m_events[i];
    int    ch = e.status & 15;
    auto & c  = m_channels[ch];
    switch (e.status >> 4) {
      case 0x9:
        if (e.data2) {
          if (c.notes++ == 0) {
            c.program = programs[ch];
            c.bank    = banks[ch];
          }
          c.minKey = e.data1 < c.minKey ? e.data1 : c.minKey;
          c.maxKey = e.data1 > c.maxKey ? e.data1 : c.maxKey;
        }
        break;
      case 0xB:
        if (e.data1 == 0)
          banks[ch] = e.data2;
        break;
      case 0xC:
        programs[ch] = e.data1;
        break;
    }
  }
}


uint8_t const * MIDIFile::sysEx(MIDIFileEvent const & e, int * size) const
{
  auto p = m_data + e.value();
  *size = (p[0] << 8) | p[1];
  return p + 2;
}


int MIDIFile::find(uint32_t tick) const
{
  int a = 0, b = m_eventsCount;
  while (a < b) {
    int m = (a + b) / 2;
    if (m_events[m].tick < tick)
      a = m + 1;
    else
      b = m;
  }
  return a;
}


float MIDIFile::seconds(uint32_t tick) const
{
  int i = m_temposCount - 1;
  while (i > 0 && m_tempos[i].tick > tick)
    --i;
  return m_temposCount ? m_tempos[i].seconds + (float) (tick - m_tempos[i].tick) * m_tempos[i].value / m_division * 1e-6f : 0;
}


uint32_t MIDIFile::tickAt(float seconds) const
{
  if (seconds <= 0 || m_temposCount == 0)
    return 0;
  int i = m_temposCount - 1;
  while (i > 0 && m_tempos[i].seconds > seconds)
    --i;
  uint32_t t = m_tempos[i].tick + (uint32_t) ((seconds - m_tempos[i].seconds) * 1e6f / m_tempos[i].value * m_division + 0.5f);
  return t > m_lastTick ? m_lastTick : t;
}


uint32_t MIDIFile::tempoAt(uint32_t tick) const
{
  int i = m_temposCount - 1;
  while (i > 0 && m_tempos[i].tick > tick)
    --i;
  return m_temposCount ? m_tempos[i].value : 500000;
}


MIDIFile::Signature const & MIDIFile::signatureAt(uint32_t tick) const
{
  int i = m_signaturesCount - 1;
  while (i > 0 && m_signatures[i].tick > tick)
    --i;
  return m_signatures[i];
}


uint32_t MIDIFile::beatTicks(uint32_t tick) const
{
  return imax(1, m_division * 4 >> signatureAt(tick).unit);
}


void MIDIFile::barAt(uint32_t tick, int * bar, int * beat, int * beats) const
{
  auto & s = signatureAt(tick);
  uint32_t b = (tick - s.tick) / imax(1, m_division * 4 >> s.unit);
  *bar  = s.bar + b / s.beats;
  *beat = b % s.beats;
  if (beats)
    *beats = s.beats;
}


uint32_t MIDIFile::barTick(int bar) const
{
  int i = m_signaturesCount - 1;
  while (i > 0 && m_signatures[i].bar > bar)
    --i;
  auto & s = m_signatures[i];
  uint32_t t = s.tick + (bar - s.bar) * (s.beats * m_division * 4 >> s.unit);
  return i + 1 < m_signaturesCount && t > m_signatures[i + 1].tick ? m_signatures[i + 1].tick : t;
}


int MIDIFile::barsCount() const
{
  int bar, beat;
  barAt(m_lastTick, &bar, &beat);
  return bar + 1;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// MIDIPlayer


void MIDIPlayer::setFile(MIDIFile const * file)
{
  m_synth->allSoundsOff();
  m_state     = SongState::Stopped;
  m_file      = file;
  m_loopEnd   = 0;
  m_loopStart = 0;
  m_jumpAt    = 0;
  if (file)
    seekTick(0);
}


void MIDIPlayer::play()
{
  if (!m_file || isPlaying())
    return;
  if (m_state == SongState::Ended)
    seekTick(0);
  if (m_countIn > 0 && m_state != SongState::Paused) {
    int bar, beat, beats;
    m_file->barAt((uint32_t) m_tick, &bar, &beat, &beats);
    m_countLeft = beats * m_countIn;
    m_countBeat = 0;
    m_countTime = 0;
    m_state     = SongState::CountIn;
  } else
    m_state = SongState::Playing;
}


void MIDIPlayer::pause()
{
  if (isPlaying()) {
    m_state = m_state == SongState::CountIn ? SongState::Stopped : SongState::Paused;
    m_synth->allNotesOff();
  }
}


void MIDIPlayer::stop()
{
  m_state  = SongState::Stopped;
  m_jumpAt = 0;
  if (m_file)
    seekTick(0);
}


void MIDIPlayer::seekTick(uint32_t tick)
{
  if (!m_file)
    return;
  if (tick > m_file->lastTick())
    tick = m_file->lastTick();
  m_synth->reset();         // releases the notes too
  m_index = m_file->find(tick);
  for (int i = 0; i < m_index; ++i) {
    auto & e = m_file->event(i);
    int    t = e.status >> 4;
    if (t != 8 && t != 9)
      dispatch(e);
  }
  m_tick   = tick;
  m_tempo  = m_file->tempoAt(tick);
  m_jumpAt = 0;
  uint32_t beat = m_file->beatTicks(tick);
  int b, n;
  m_file->barAt(tick, &b, &n);
  uint32_t t = m_file->barTick(b) + n * beat;
  m_nextBeat = t < tick ? t + beat : t;
  if (m_state == SongState::Ended)
    m_state = SongState::Paused;
}


void MIDIPlayer::jumpAtBar(uint32_t tick)
{
  if (m_state != SongState::Playing) {
    seekTick(tick);
    return;
  }
  int bar, beat;
  m_file->barAt((uint32_t) m_tick, &bar, &beat);
  m_jumpTo = tick;
  m_jumpAt = m_file->barTick(bar + 1);
}


void MIDIPlayer::dispatch(MIDIFileEvent const & e)
{
  if (e.status == 0xFF)
    m_tempo = e.value();
  else if (e.status == 0xF0) {
    int  size;
    auto data = m_file->sysEx(e, &size);
    m_synth->sysEx(data, size);
  } else
    m_synth->message(e.status, e.data1, e.data2);
}


void MIDIPlayer::click(bool strong)
{
  m_clickPhase = 0;
  m_clickStep  = (strong ? 1760.0f : 1175.0f) * 6.2831853f / m_synth->sampleRate();
  m_clickLevel = strong ? 0.35f : 0.22f;
}


void MIDIPlayer::addClick(float * dest)
{
  if (m_clickLevel < 0.001f)
    return;
  for (int i = 0; i < SampleSynth::BLOCK; ++i) {
    dest[i] += sinf(m_clickPhase) * m_clickLevel;
    m_clickPhase += m_clickStep;
    m_clickLevel *= 0.9965f;
  }
}


void MIDIPlayer::advance()
{
  constexpr int BLOCK = SampleSynth::BLOCK;
  float samples = BLOCK;

  if (m_state == SongState::CountIn) {
    m_countTime -= samples;
    if (m_countTime > 0)
      return;
    if (m_countLeft == 0) {
      m_countBeat = 0;
      m_state     = SongState::Playing;
    } else {
      int bar, beat, beats;
      m_file->barAt((uint32_t) m_tick, &bar, &beat, &beats);
      --m_countLeft;
      click(m_countBeat % beats == 0);
      ++m_countBeat;
      m_countTime += (float) m_file->beatTicks((uint32_t) m_tick) / m_file->division() * m_tempo * 1e-6f / m_speed * m_synth->sampleRate();
      return;
    }
  }
  if (m_state != SongState::Playing)
    return;

  while (samples > 0) {
    // ticks for each sample
    double step   = (double) m_file->division() * 1e6 * m_speed / ((double) m_tempo * m_synth->sampleRate());
    double target = m_tick + samples * step;
    // the next point where something happens
    uint32_t stop = 0xffffffff;
    if (m_index < m_file->eventsCount())
      stop = m_file->event(m_index).tick;
    if (m_jumpAt && m_jumpAt < stop)
      stop = m_jumpAt;
    if (m_loopEnd && m_tick <= m_loopEnd && m_loopEnd < stop)
      stop = m_loopEnd;
    if (m_metronome && m_nextBeat < stop)
      stop = m_nextBeat;
    if (stop >= target) {
      m_tick = target;
      break;
    }
    if (stop > m_tick) {
      samples -= (float) ((stop - m_tick) / step);
      m_tick   = stop;
    }
    if (m_jumpAt == stop && m_jumpAt) {
      seekTick(m_jumpTo);
      continue;
    }
    if (m_loopEnd && m_loopEnd == stop) {
      seekTick(m_loopStart);
      continue;
    }
    if (m_nextBeat <= stop) {
      if (m_metronome) {
        int bar, beat;
        m_file->barAt(m_nextBeat, &bar, &beat);
        click(beat == 0);
      }
      while (m_nextBeat <= stop)
        m_nextBeat += m_file->beatTicks(m_nextBeat);
    }
    while (m_index < m_file->eventsCount() && m_file->event(m_index).tick <= stop) {
      auto & e = m_file->event(m_index++);
      dispatch(e);
      if (e.status == 0xFF)
        break;                 // new speed
    }
    if (m_index >= m_file->eventsCount()) {
      m_state = SongState::Ended;
      m_synth->allNotesOff();
      break;
    }
  }
}


void MIDIPlayer::render(int16_t * dest)
{
  float mix[SampleSynth::BLOCK];
  if (m_file)
    advance();
  m_synth->render(mix);
  addClick(mix);
  m_limiter.process(mix, dest, SampleSynth::BLOCK);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// MODPlayer


static const uint8_t SineTable[32] = {
  0, 24, 49, 74, 97, 120, 141, 161, 180, 197, 212, 224, 235, 244, 250, 253,
  255, 253, 250, 244, 235, 224, 212, 197, 180, 161, 141, 120, 97, 74, 49, 24,
};


// C-0 = 0
static int noteFromPeriod(int period)
{
  return period ? (int) lroundf(12.0f + 12.0f * log2f(856.0f / period)) : 0xFF;
}


static int applyFinetune(int period, int finetune)
{
  return finetune ? (int) lroundf(period * exp2f(-finetune / 96.0f)) : period;
}


void MODPlayer::close()
{
  heap_caps_free(m_allocated);
  m_allocated = nullptr;
  m_data      = nullptr;
  m_state     = SongState::Stopped;
  m_title[0]  = 0;
  m_duration  = m_time = 0;
  m_channelsCount = 4;
  m_ordersCount   = 0;
  for (auto & c : m_channels) {
    c.playing = nullptr;
    c.sample  = -1;
  }
}


bool MODPlayer::open(char const * filename)
{
  close();
  m_allocated = loadFile(filename, &m_size);
  m_data      = m_allocated;
  if (m_data && load())
    return true;
  close();
  return false;
}


bool MODPlayer::open(uint8_t const * data, size_t size)
{
  close();
  m_data = data;
  m_size = size;
  if (load())
    return true;
  close();
  return false;
}


static void copyName(char * dest, uint8_t const * src, int size)
{
  for (int i = 0; i < size; ++i)
    dest[i] = src[i] >= 32 && src[i] < 127 ? src[i] : (src[i] ? ' ' : 0);
  dest[size] = 0;
}


bool MODPlayer::load()
{
  if (m_size < 600)
    return false;

  // signature
  m_samplesCount  = 31;
  m_channelsCount = 0;
  if (m_size > 1084) {
    char id[5] = { };
    memcpy(id, m_data + 1080, 4);
    if (!strcmp(id, "M.K.") || !strcmp(id, "M!K!") || !strcmp(id, "FLT4") || !strcmp(id, "N.T.") || !strcmp(id, "M&K!") || !strcmp(id, "4CHN"))
      m_channelsCount = 4;
    else if (!strcmp(id, "OCTA") || !strcmp(id, "CD81") || !strcmp(id, "OKTA"))
      m_channelsCount = 8;
    else if (id[0] >= '1' && id[0] <= '9' && !strcmp(id + 1, "CHN"))
      m_channelsCount = id[0] - '0';
    else if (id[0] >= '1' && id[0] <= '3' && id[1] >= '0' && id[1] <= '9' && id[2] == 'C' && (id[3] == 'H' || id[3] == 'N'))
      m_channelsCount = (id[0] - '0') * 10 + id[1] - '0';
    else if (!strncmp(id, "TDZ", 3) && id[3] >= '1' && id[3] <= '3')
      m_channelsCount = id[3] - '0';
    if (m_channelsCount > MAX_CHANNELS)
      return false;
  }
  if (m_channelsCount == 0) {
    m_samplesCount  = 15;
    m_channelsCount = 4;
  }

  auto header = m_data + 20 + m_samplesCount * 30;
  m_ordersCount = header[0];
  m_orders      = header + 2;
  m_patterns    = m_orders + 128 + (m_samplesCount == 31 ? 4 : 0);
  if (m_ordersCount < 1 || m_ordersCount > 128)
    return false;
  m_patternsCount = 0;
  for (int i = 0; i < 128; ++i)
    if (m_orders[i] < 128 && (i < m_ordersCount || m_samplesCount == 31))
      m_patternsCount = imax(m_patternsCount, m_orders[i] + 1);
  size_t patternSize = ROWS * m_channelsCount * 4;
  size_t pos         = (m_patterns - m_data) + m_patternsCount * patternSize;
  if (pos > m_size)
    return false;

  // modules without signature: anything could be one, so the header must make sense
  if (m_samplesCount == 15)
    for (int i = 0; i < 15; ++i) {
      auto s = m_data + 20 + i * 30;
      if (s[25] > 64 || s[24] > 15 || be16(s + 22) > 0x8000)
        return false;
    }

  copyName(m_title, m_data, 20);
  for (int i = 0; i < m_samplesCount; ++i) {
    auto   s = m_data + 20 + i * 30;
    auto & d = m_samples[i];
    copyName(d.name, s, 22);
    d.length     = be16(s + 22) * 2;
    d.finetune   = s[24] & 15;
    if (d.finetune > 7)
      d.finetune -= 16;
    d.volume     = s[25] > 64 ? 64 : s[25];
    d.loopStart  = be16(s + 26) * (m_samplesCount == 15 ? 1 : 2);
    d.loopLength = be16(s + 28) * 2;
    if (pos + d.length > m_size)
      d.length = pos < m_size ? m_size - pos : 0;       // truncated file
    d.data = (int8_t const *) m_data + pos;
    pos += be16(s + 22) * 2;
    if (d.loopLength <= 2 || d.loopStart >= d.length)
      d.loopLength = 0;
    else if (d.loopStart + d.loopLength > d.length)
      d.loopLength = d.length - d.loopStart;
  }

  // notes outside of the three octaves of ProTracker: wider limits
  m_minPeriod = 113;
  m_maxPeriod = 856;
  for (int p = 0; p < m_patternsCount; ++p)
    for (int r = 0; r < ROWS; ++r)
      for (int c = 0; c < m_channelsCount; ++c) {
        auto x = m_patterns + p * patternSize + (r * m_channelsCount + c) * 4;
        int  v = ((x[0] & 15) << 8) | x[1];
        if (v && (v < 108 || v > 907)) {
          m_minPeriod = 28;
          m_maxPeriod = 3424;
        }
      }

  findDrums();

  // duration
  bool repeat = m_repeat;
  m_repeat = false;
  restart();
  while (!m_atEnd && m_time < 3600) {
    tick();
    m_time += 2.5f / m_BPM;
  }
  m_duration = m_time;
  m_repeat   = repeat;
  restart();
  return true;
}


// 1 = the name of a drum, -1 = the name of another instrument, 0 = it doesn't tell. Names are free texts ("st-01:BassDrum2"),
// often used for messages: the short words count only when they are whole
static int drumName(char const * name)
{
  static char const * const Parts[] = { "drum", "snare", "hihat", "kick", "cymbal", "cowbell", "tambour", "conga", "bongo", "maraca", "shaker",
                                        "timbal", "percus", "handclap", "rimshot", "crash" };
  static char const * const Words[] = { "bd", "sd", "hh", "ch", "oh", "hat", "hats", "tom", "toms", "clap", "claps", "ride", "rim", "clave", "claves", "perc",
                                        "bdrum", "sdrum", "snr", "hhat", "chh", "ohh", "break", "breakbeat" };
  static char const * const Others[] = { "steeldrum", "steel", "bass", "lead", "piano", "string", "organ", "guitar", "synth", "chord", "pad", "brass", "flute" };
  // lower case words, separated by a space. Without the disk name ("st-01:")
  auto colon = strchr(name, ':');
  if (colon && colon - name <= 6)
    name = colon + 1;
  char text[26] = " ", joined[24] = "";
  int  n = 1, j = 0;
  for (auto p = name; *p && n < 24; ++p) {
    char c = *p >= 'A' && *p <= 'Z' ? *p + 32 : *p;
    if (c >= 'a' && c <= 'z')
      text[n++] = joined[j++] = c;
    else if (text[n - 1] != ' ')
      text[n++] = ' ';
  }
  if (text[n - 1] != ' ')
    text[n++] = ' ';
  text[n] = joined[j] = 0;
  if (strstr(joined, "steeldrum"))
    return -1;
  for (auto w : Parts)
    if (strstr(joined, w))
      return 1;
  for (auto w : Words) {
    char word[16];
    snprintf(word, sizeof(word), " %s ", w);
    if (strstr(text, word))
      return 1;
  }
  for (auto w : Others)
    if (strstr(joined, w))
      return -1;
  return 0;
}


void MODPlayer::findDrums()
{
  struct {
    int  notes, lowest, highest, different;
    uint64_t seen;
  } stat[31] = { };
  int8_t last[MAX_CHANNELS];
  memset(last, -1, sizeof(last));
  uint8_t done[128 / 8] = { };
  for (int o = 0; o < m_ordersCount; ++o) {
    int p = m_orders[o];
    if (p >= m_patternsCount || (done[p >> 3] >> (p & 7)) & 1)
      continue;
    done[p >> 3] |= 1 << (p & 7);
    for (int r = 0; r < ROWS; ++r)
      for (int i = 0; i < m_channelsCount; ++i) {
        auto c = cell(p, r, i);
        if (c.sample >= 1 && c.sample <= m_samplesCount)
          last[i] = c.sample - 1;
        // a slide to a note doesn't start it
        if (!c.period || last[i] < 0 || c.effect == 3 || c.effect == 5)
          continue;
        auto & s = stat[last[i]];
        if (s.notes == 0)
          s.lowest = s.highest = c.period;
        s.lowest  = imin(s.lowest, c.period);
        s.highest = imax(s.highest, c.period);
        ++s.notes;
        uint64_t bit = 1ull << (c.note & 63);
        if (!(s.seen & bit)) {
          s.seen |= bit;
          ++s.different;
        }
      }
  }
  m_usedSamples = m_detectedDrums = 0;
  for (int i = 0; i < m_samplesCount; ++i) {
    auto & s = stat[i];
    auto & d = m_samples[i];
    if (s.notes == 0 || d.length <= 2)
      continue;
    m_usedSamples |= 1u << i;
    int  name = drumName(d.name);
    bool drum;
    if (name)
      drum = name > 0 && s.different <= 8;           // more: a melody
    else {
      float seconds = d.length * s.highest / 3546894.6f;
      drum = s.notes >= 3 && s.lowest == s.highest && d.loopLength == 0 && seconds < 3;
    }
    if (drum)
      m_detectedDrums |= 1u << i;
  }
  m_drumSamples = m_detectedDrums;
}


MODCell MODPlayer::cell(int pattern, int row, int channel) const
{
  MODCell c = { };
  c.note = 0xFF;
  if (m_data && pattern < m_patternsCount) {
    auto p = m_patterns + ((pattern * ROWS + row) * m_channelsCount + channel) * 4;
    c.period    = ((p[0] & 15) << 8) | p[1];
    c.sample    = (p[0] & 0xF0) | (p[2] >> 4);
    c.effect    = p[2] & 15;
    c.parameter = p[3];
    c.note      = noteFromPeriod(c.period);
  }
  return c;
}


void MODPlayer::restart()
{
  for (auto & c : m_channels) {
    float gain = c.gain;
    memset((void *) &c, 0, sizeof(c));
    c.sample = -1;
    c.gain   = gain;
  }
  m_order       = 0;
  m_row         = 0;
  m_tickInRow   = 0;
  m_ticksPerRow = 6;
  m_BPM         = 125;
  m_rowRepeat   = 0;
  m_repeating   = false;
  m_nextOrder   = m_nextRow = m_loopTo = -1;
  m_atEnd       = false;
  m_left        = 0;
  m_time        = 0;
  memset(m_visited, 0, sizeof(m_visited));
}


void MODPlayer::play()
{
  if (!m_data || isPlaying())
    return;
  if (m_state == SongState::Ended)
    restart();
  m_state = SongState::Playing;
}


void MODPlayer::pause()
{
  if (isPlaying())
    m_state = SongState::Paused;
}


void MODPlayer::stop()
{
  m_state = SongState::Stopped;
  if (m_data)
    restart();
}


void MODPlayer::setTranspose(int semitones)
{
  m_ratio = exp2f(semitones / 12.0f);
}


// plays without sound from the start: volumes, speeds and samples are the right ones
void MODPlayer::seek(float seconds)
{
  if (!m_data)
    return;
  restart();
  while (m_time < seconds && !m_atEnd) {
    tick();
    moveSamples((int) samplesPerTick());
    m_time += 2.5f / m_BPM;
  }
  if (m_state == SongState::Ended)
    m_state = SongState::Paused;
}


void MODPlayer::setOrder(int order)
{
  if (!m_data)
    return;
  order = iclamp(order, 0, m_ordersCount - 1);
  restart();
  while (m_order < order && !m_atEnd) {
    tick();
    m_time += 2.5f / m_BPM;
  }
  if (m_order != order) {
    // not reached by the song
    m_order     = order;
    m_row       = 0;
    m_tickInRow = 0;
    m_atEnd     = false;
  }
  for (auto & c : m_channels)
    c.playing = nullptr;
  if (m_state == SongState::Ended)
    m_state = SongState::Paused;
}


void MODPlayer::startNote(Channel & c, int period)
{
  c.period = period;
  if (c.sample < 0)
    return;
  auto & s = m_samples[c.sample];
  c.playing  = s.length > 2 ? &s : nullptr;
  c.position = 0;
  c.fraction = 0;
  if (c.vibratoWave < 4)
    c.vibratoPos = 0;
  if (c.tremoloWave < 4)
    c.tremoloPos = 0;
}


void MODPlayer::startRow()
{
  // a row already played: the song repeats from there
  int v = m_order * ROWS + m_row;
  if (m_visited[v >> 3] & (1 << (v & 7)) && m_rowRepeat == 0) {
    if (!m_repeat) {
      m_atEnd = true;
      return;
    }
    memset(m_visited, 0, sizeof(m_visited));
    m_time = 0;
  }
  m_visited[v >> 3] |= 1 << (v & 7);

  int pattern = m_orders[m_order];
  for (int i = 0; i < m_channelsCount; ++i) {
    auto & c = m_channels[i];
    c.cell = cell(pattern, m_row, i);
    auto & e = c.cell;
    int  x   = e.parameter >> 4, y = e.parameter & 15;
    c.delayedPeriod = 0;

    if (e.sample > 0 && e.sample <= m_samplesCount) {
      c.sample   = e.sample - 1;
      c.finetune = m_samples[c.sample].finetune;
      c.volume   = m_samples[c.sample].volume;
    }
    if (e.effect == 0xE && x == 5)
      c.finetune = y > 7 ? y - 16 : y;
    if (e.period) {
      int period = applyFinetune(e.period, c.finetune);
      if (e.effect == 3 || e.effect == 5)
        c.target = period;
      else if (e.effect == 0xE && x == 0xD && y > 0)
        c.delayedPeriod = period;
      else {
        startNote(c, period);
        if (e.effect == 9) {
          if (e.parameter)
            c.offset = e.parameter;
          c.position = c.offset * 256;
          if (c.playing && c.position >= c.playing->length) {
            if (c.playing->loopLength)
              c.position = c.playing->loopStart;
            else
              c.playing = nullptr;
          }
        }
      }
    }

    switch (e.effect) {
      case 0x3:
        if (e.parameter)
          c.portamento = e.parameter;
        break;
      case 0x4:
        if (x)
          c.vibratoSpeed = x;
        if (y)
          c.vibratoDepth = y;
        break;
      case 0x7:
        if (x)
          c.tremoloSpeed = x;
        if (y)
          c.tremoloDepth = y;
        break;
      case 0xB:
        m_nextOrder = e.parameter;
        m_nextRow   = 0;
        break;
      case 0xC:
        c.volume = e.parameter > 64 ? 64 : e.parameter;
        break;
      case 0xD:
        if (m_nextOrder < 0)
          m_nextOrder = m_order + 1;
        m_nextRow = x * 10 + y > 63 ? 0 : x * 10 + y;
        break;
      case 0xE:
        switch (x) {
          case 0x1:
            c.period = imax(m_minPeriod, c.period - y);
            break;
          case 0x2:
            c.period = imin(m_maxPeriod, c.period + y);
            break;
          case 0x4:
            c.vibratoWave = y;
            break;
          case 0x6:
            if (y == 0)
              c.loopRow = m_row;
            else if (c.loopCount == 0) {
              c.loopCount = y;
              m_loopTo    = c.loopRow;
            } else if (--c.loopCount)
              m_loopTo = c.loopRow;
            break;
          case 0x7:
            c.tremoloWave = y;
            break;
          case 0xA:
            c.volume = imin(64, c.volume + y);
            break;
          case 0xB:
            c.volume = imax(0, c.volume - y);
            break;
          case 0xE:
            if (m_rowRepeat == 0)
              m_rowRepeat = y + 1;
            break;
        }
        break;
      case 0xF:
        if (e.parameter >= 32)
          m_BPM = e.parameter;
        else if (e.parameter)
          m_ticksPerRow = e.parameter;
        break;
    }
    c.outPeriod = c.period;
    c.outVolume = c.volume;
  }
}


static int waveform(int wave, int pos)
{
  pos &= 63;
  int v;
  switch (wave & 3) {
    case 0:
      v = SineTable[pos & 31];
      break;
    case 1:
      v = (pos & 31) * 8;
      if (pos >= 32)
        v = 255 - v;
      break;
    default:
      v = 255;
      break;
  }
  return pos < 32 ? v : -v;
}


// ticks after the first one of a row
void MODPlayer::updateEffects(Channel & c)
{
  auto & e = c.cell;
  int    x = e.parameter >> 4, y = e.parameter & 15;
  auto slideVolume = [&]() {
    if (x)
      c.volume = imin(64, c.volume + x);
    else
      c.volume = imax(0, c.volume - y);
  };
  auto portamento = [&]() {
    if (c.target && c.period) {
      if (c.period < c.target)
        c.period = imin(c.target, c.period + c.portamento);
      else
        c.period = imax(c.target, c.period - c.portamento);
      if (c.period == c.target)
        c.target = 0;            // reached
    }
  };
  auto vibrato = [&]() {
    c.outPeriod   = c.period + waveform(c.vibratoWave, c.vibratoPos) * c.vibratoDepth / 128;
    c.vibratoPos += c.vibratoSpeed;
  };
  c.outPeriod = 0;
  c.outVolume = -1;
  switch (e.effect) {
    case 0x0:
      if (e.parameter && c.period) {
        int n = m_tickInRow % 3;
        int s = n == 1 ? x : (n == 2 ? y : 0);
        c.outPeriod = (int) lroundf(c.period * exp2f(-s / 12.0f));
      }
      break;
    case 0x1:
      c.period = imax(m_minPeriod, c.period - e.parameter);
      break;
    case 0x2:
      c.period = imin(m_maxPeriod, c.period + e.parameter);
      break;
    case 0x3:
      portamento();
      break;
    case 0x4:
      vibrato();
      break;
    case 0x5:
      portamento();
      slideVolume();
      break;
    case 0x6:
      vibrato();
      slideVolume();
      break;
    case 0x7:
      c.outVolume   = iclamp(c.volume + waveform(c.tremoloWave, c.tremoloPos) * c.tremoloDepth / 64, 0, 64);
      c.tremoloPos += c.tremoloSpeed;
      break;
    case 0xA:
      slideVolume();
      break;
    case 0xE:
      if (x == 0x9 && y && m_tickInRow % y == 0)
        startNote(c, c.period);
      else if (x == 0xC && m_tickInRow == y)
        c.volume = 0;
      else if (x == 0xD && m_tickInRow == y && c.delayedPeriod)
        startNote(c, c.delayedPeriod);
      break;
  }
  if (c.outPeriod == 0)
    c.outPeriod = c.period;
  if (c.outVolume < 0)
    c.outVolume = c.volume;
}


void MODPlayer::tick()
{
  if (m_tickInRow == 0 && !m_repeating) {
    startRow();
    if (m_atEnd)
      return;
    // note cut or retrigger on the first tick
    for (int i = 0; i < m_channelsCount; ++i)
      if (m_channels[i].cell.effect == 0xE && m_channels[i].cell.parameter == 0xC0)
        m_channels[i].volume = m_channels[i].outVolume = 0;
  } else
    for (int i = 0; i < m_channelsCount; ++i)
      updateEffects(m_channels[i]);

  if (++m_tickInRow < m_ticksPerRow)
    return;
  m_tickInRow = 0;
  m_repeating = m_rowRepeat > 1;
  if (m_repeating) {
    // the row lasts longer: the notes don't start again, but the effects go on
    --m_rowRepeat;
    return;
  }
  m_rowRepeat = 0;
  if (m_loopTo >= 0) {
    // the rows of the loop are played again
    for (int r = m_loopTo; r <= m_row; ++r) {
      int v = m_order * ROWS + r;
      m_visited[v >> 3] &= ~(1 << (v & 7));
    }
    m_row    = m_loopTo;
    m_loopTo = -1;
  } else if (m_nextOrder >= 0 || m_nextRow >= 0) {
    if (m_nextOrder >= 0)
      m_order = m_nextOrder;
    m_row = m_nextRow >= 0 ? m_nextRow : 0;
    for (auto & c : m_channels)
      c.loopRow = c.loopCount = 0;
  } else if (++m_row == ROWS) {
    m_row = 0;
    ++m_order;
    for (auto & c : m_channels)
      c.loopRow = 0;
  }
  m_nextOrder = m_nextRow = -1;
  if (m_order >= m_ordersCount) {
    m_order = 0;
    if (!m_repeat)
      m_atEnd = true;
  }
}


uint32_t MODPlayer::increment(Channel const & c) const
{
  if (c.outPeriod <= 0)
    return 0;
  bool  drum = c.playing && (m_drumSamples >> (c.playing - m_samples)) & 1;
  float r = 3546894.6f * (drum ? 1.0f : m_ratio) / imax(c.outPeriod, 14) / m_sampleRate * 65536.0f;
  return (uint32_t) r;
}


// position after some samples, without playing them
void MODPlayer::moveSamples(int frames)
{
  for (int i = 0; i < m_channelsCount; ++i) {
    auto & c = m_channels[i];
    if (!c.playing)
      continue;
    uint64_t p = c.fraction + (uint64_t) increment(c) * frames;
    c.fraction = p & 0xffff;
    c.position += p >> 16;
    auto & s = *c.playing;
    if (s.loopLength) {
      if (c.position >= s.loopStart + s.loopLength)
        c.position = s.loopStart + (c.position - s.loopStart) % s.loopLength;
    } else if (c.position >= s.length)
      c.playing = nullptr;
  }
}


// frames = up to SampleSynth::BLOCK, offset = position in the block
void MODPlayer::mix(float * dest, int offset, int frames)
{
  bool  solo  = anySolo(m_strips, m_channelsCount);
  float level = 0.62f / 128.0f / sqrtf(m_channelsCount);
  float bus[SampleSynth::BLOCK];
  for (int i = 0; i < m_channelsCount; ++i) {
    auto & c      = m_channels[i];
    auto & strip  = m_strips[i];
    float  target = strip.target(solo) * c.outVolume * (1.0f / 64.0f);
    bool   filter = strip.filter.active();
    if (!c.playing) {
      c.gain = target;
      if (!strip.filter.ringing())
        continue;
    }
    int count = 0;
    if (c.playing)
      count = mixChannel(c, target, level, bus, frames);
    memset(bus + count, 0, (frames - count) * sizeof(float));
    if (filter)
      strip.filter.process(bus, frames, m_sampleRate);
    float peak = 0;
    for (int n = 0; n < frames; ++n) {
      float m = fabsf(bus[n]);
      if (m > peak)
        peak = m;
      dest[n] += bus[n];
    }
    if (peak > strip.level)
      strip.level = peak;
    if (m_effects && (strip.reverb > 0 || strip.chorus > 0))
      m_effects->send(bus, imax(0, strip.reverb), imax(0, strip.chorus), offset, frames);
  }
}


// returns the number of samples made: less than "frames" when the sound ends
int MODPlayer::mixChannel(Channel & c, float target, float level, float * dest, int frames)
{
  // about 1 ms
  float    g    = c.gain;
  float    dg   = (target - g) * (1.0f / 32);
  int      ramp = 32;
  auto &   s    = *c.playing;
  uint32_t inc  = increment(c);
  uint32_t frac = c.fraction, pos = c.position;
  uint32_t end  = s.loopLength ? s.loopStart + s.loopLength : s.length;
  int      n    = 0;
  for (; n < frames; ++n) {
    if (pos >= end) {
      if (!s.loopLength) {
        c.playing = nullptr;
        break;
      }
      pos = s.loopStart + (pos - s.loopStart) % s.loopLength;
    }
    uint32_t p1 = pos + 1;
    int      a  = s.data[pos];
    int      b  = p1 < end ? s.data[p1] : (s.loopLength ? s.data[s.loopStart] : 0);
    dest[n] = (a + (b - a) * (frac * (1.0f / 65536.0f))) * g * level;
    if (ramp) {
      g += dg;
      --ramp;
    }
    frac += inc;
    pos  += frac >> 16;
    frac &= 0xffff;
  }
  c.gain     = g;
  c.fraction = frac;
  c.position = pos;
  return n;
}


void MODPlayer::render(int16_t * dest)
{
  constexpr int BLOCK = SampleSynth::BLOCK;
  float buffer[BLOCK] = { };
  int   pos = 0;
  while (m_state == SongState::Playing && pos < BLOCK) {
    if (m_left < 1.0f) {
      tick();
      if (m_atEnd) {
        m_state = SongState::Ended;
        break;
      }
      m_left += samplesPerTick() / m_speed;
    }
    int n = imin(BLOCK - pos, (int) m_left);
    mix(buffer + pos, pos, n);
    pos    += n;
    m_left -= n;
    m_time += (float) n / m_sampleRate * m_speed;
  }
  if (m_effects)
    m_effects->process(buffer);
  for (int i = 0; i < BLOCK; ++i)
    buffer[i] *= m_volume;
  m_limiter.process(buffer, dest, BLOCK);
}


} // end of namespace
