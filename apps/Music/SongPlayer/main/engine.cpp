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
#include <stddef.h>
#include <string.h>
#include <sys/stat.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "engine.h"
#include "songs.h"

using fabgl::MIDIFileText;
using fabgl::SampleSynth;
using fabgl::SFSampleFormat;
using fabgl::SongState;
using fabgl::iclamp;


static char const * TAG = "engine";

static char const * MixFolder = "/SD/SongPlayer";


Engine engine;


////////////////////////////////////////////////////////////////////////////////////////////////////
// task


bool Engine::begin(int sampleRate, int voices)
{
  m_mutex = xSemaphoreCreateRecursiveMutex();
  if (!m_included.open(IncludedBank, IncludedBankSize) || !m_synth.begin(sampleRate, voices))
    return false;
  m_synth.setFont(&m_included);
  m_mod.begin(sampleRate);
  m_mod.setEffects(&m_synth.effects());    // MIDI files and modules don't play together
  defaultMix();

  // the sound is prepared here in blocks and played by the generator: 60-90 ms of delay
  if (!m_stream.begin(2048))
    return false;
  m_generator = new fabgl::SoundGenerator(sampleRate);
  #if FABGL_HAS_DAC
  m_generator->setOversampling(16);        // 16 bit resolution on the 8 bit DAC
  #endif
  m_generator->setVolume(127);
  m_stream.setVolume(127);
  m_generator->attach(&m_stream);
  m_stream.enable(true);
  static const int16_t Silence[SampleSynth::BLOCK] = { };
  for (int i = 0; i < 2048 - SampleSynth::BLOCK; i += SampleSynth::BLOCK)
    m_stream.write(Silence, SampleSynth::BLOCK);
  m_generator->play(true);

  // the core that doesn't draw the picture
  return xTaskCreatePinnedToCore(&taskFunc, "engine", 4096, this, 12, nullptr, fabgl::CoreUsage::quietCore()) == pdPASS;
}


void Engine::taskFunc(void * arg)
{
  auto    e = (Engine *) arg;
  int16_t block[SampleSynth::BLOCK];
  int64_t busy  = 0;
  int     count = 0;
  int     blocks = e->m_synth.sampleRate() / 4 / SampleSynth::BLOCK;      // the load is measured 4 times each second
  while (true) {
    int64_t t = esp_timer_get_time();
    {
      Lock lock(e);
      if (e->m_song)
        e->m_song->render(block);
      else
        e->m_synth.render(block);
    }
    int peak = 0;
    for (auto v : block)
      peak = fabgl::imax(peak, abs(v));
    if (peak > e->m_level * 32768.0f)
      e->m_level = peak / 32768.0f;
    busy += esp_timer_get_time() - t;
    if (++count == blocks) {
      e->m_load = (int) (busy * e->m_synth.sampleRate() / ((int64_t) blocks * SampleSynth::BLOCK * 10000));
      busy  = 0;
      count = 0;
    }
    e->m_stream.write(block, SampleSynth::BLOCK);
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// bank


bool Engine::bankProgress(void * context, int percent)
{
  auto e = (Engine *) context;
  if (e->onProgress)
    e->onProgress(percent);
  return true;
}


bool Engine::setBank(std::string const & path)
{
  m_error = "";
  if (path == m_bankPath)
    return true;
  auto song = m_path;
  unload();
  {
    Lock lock(this);
    m_synth.allSoundsOff();
    m_synth.setFont(&m_included);
  }
  delete m_bank;
  m_bank = nullptr;
  m_bankPath.clear();
  bool ok = true;
  if (!path.empty()) {
    m_bank = new fabgl::SoundFont;
    ok     = m_bank->open(path.c_str());
    if (ok)
      m_bankPath = path;
    else {
      delete m_bank;
      m_bank = nullptr;
    }
  }
  if (!song.empty())
    load(song);
  if (!ok)
    m_error = "Not a valid SoundFont file";
  return ok;
}


std::string Engine::bankName() const
{
  return m_bank ? songTitle(m_bankPath) : "MuseScore General (reduced)";
}


// loads from the SD card the samples needed by the song. What doesn't fit is played with the included bank
bool Engine::prepareBank(bool freeOthers)
{
  if (!m_bank || !isMIDI())
    return true;
  int program[16] = { }, bank[16] = { };
  m_bank->clearWanted();
  for (int i = 0; i < m_file.eventsCount(); ++i) {
    auto & e  = m_file.event(i);
    int    ch = e.status & 15;
    switch (e.status >> 4) {
      case 0xC:
        program[ch] = e.data1;
        break;
      case 0xB:
        if (e.data1 == 0)
          bank[ch] = e.data2;
        break;
      case 9:
        if (e.data2) {
          int p = m_mix.program[ch] >= 0 ? m_mix.program[ch] : program[ch];
          m_bank->want(SampleSynth::choosePreset(m_bank, m_synth.isDrums(ch) || m_file.channel(ch).drums, bank[ch], p), e.data1, e.data2);
        }
        break;
    }
  }
  size_t room   = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  room          = room > 300 * 1024 ? room - 300 * 1024 : 0;
  auto   format = m_bank->wantedSize(SFSampleFormat::PCM16) < room ? SFSampleFormat::PCM16 : SFSampleFormat::Block8;
  bool   ok     = m_bank->loadWanted(format, freeOthers, bankProgress, this);
  ESP_LOGI(TAG, "bank: %u KB of samples%s", (unsigned) (m_bank->wantedSize(format) / 1024), ok ? "" : ", not all loaded");
  return ok;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// song


void Engine::unload()
{
  saveMix();
  {
    Lock lock(this);
    if (m_song)
      m_song->stop();
    m_song = nullptr;
    m_synth.allSoundsOff();
    m_midi.setFile(nullptr);
    m_midi.setLoop(0, 0);
  }
  m_file.close();
  m_mod.close();
  m_path.clear();
  m_title.clear();
  m_details.clear();
  m_tracks.clear();
  m_sections.clear();
  m_lyrics.clear();
}


bool Engine::load(std::string const & path)
{
  unload();
  m_error = "";
  auto inc    = includedSong(path);
  bool module = isModule(path);
  bool ok;
  if (inc)
    ok = module ? m_mod.open(inc->data, inc->size) : m_file.open(inc->data, inc->size);
  else
    ok = module ? m_mod.open(path.c_str()) : m_file.open(path.c_str());
  if (!ok) {
    struct stat st;
    m_error = !inc && stat(path.c_str(), &st) != 0 ? "The file is missing" : (module ? "Not a valid module" : "Not a valid MIDI file");
    return false;
  }

  m_path  = path;
  m_title = songTitle(path);
  loadMix();
  char txt[80];
  if (module) {
    for (int i = 0; i < m_mod.tracks(); ++i) {
      snprintf(txt, sizeof(txt), "Channel %d", i + 1);
      m_tracks.push_back({ i, txt });
    }
    int step = (m_mod.ordersCount() + 15) / 16;
    for (int i = 0; i < m_mod.ordersCount(); i += step) {
      snprintf(txt, sizeof(txt), "Position %d", i + 1);
      m_sections.push_back({ txt, (uint32_t) i });
    }
    snprintf(txt, sizeof(txt), "MOD · %d channels · %d positions", m_mod.tracks(), m_mod.ordersCount());
  } else {
    prepareMIDI();
    snprintf(txt, sizeof(txt), "MIDI · %d track%s · %d bars", (int) m_tracks.size(), m_tracks.size() == 1 ? "" : "s", m_file.barsCount());
  }
  m_details = inc ? std::string(inc->author) + " · " + txt : txt;

  {
    Lock lock(this);
    m_song = module ? (fabgl::SongPlayer *) &m_mod : &m_midi;
    if (!module)
      m_midi.setFile(&m_file);
    applyMix();
    m_song->stop();
  }
  if (m_bank) {
    vTaskDelay(pdMS_TO_TICKS(30));         // no voice uses the old samples any more
    if (!prepareBank(true))
      m_error = "Not enough memory: some sounds come from the included bank";
    Lock lock(this);
    m_synth.setFont(m_bank, &m_included);
  }
  return true;
}


void Engine::prepareMIDI()
{
  for (int i = 0; i < 16; ++i) {
    auto & c = m_file.channel(i);
    if (c.notes)
      m_tracks.push_back({ i, cleanText(c.name) });
  }
  for (int i = 0; i < m_file.textsCount(); ++i) {
    auto & t = m_file.text(i);
    if (t.type == MIDIFileText::Marker) {
      auto name = cleanText(t.text);
      if (!name.empty())
        m_sections.push_back({ name, t.tick });
    }
  }
  if (m_sections.size() < 2) {
    // no markers: a part every 4, 8, 16... bars
    m_sections.clear();
    int bars = m_file.barsCount(), step = 4;
    while (bars / step > 16)
      step *= 2;
    for (int b = 0; b < bars; b += step) {
      char txt[16];
      snprintf(txt, sizeof(txt), "Bar %d", b + 1);
      m_sections.push_back({ txt, m_file.barTick(b) });
    }
  }
  prepareLyrics();
}


// The lyrics of a karaoke file are Text events ("\" = new page, "/" = new line), else Lyric events
void Engine::prepareLyrics()
{
  int lyrics = 0, texts = 0;
  for (int i = 0; i < m_file.textsCount(); ++i) {
    auto & t = m_file.text(i);
    lyrics += t.type == MIDIFileText::Lyric;
    texts  += t.type == MIDIFileText::Text && t.tick > 0 && t.text[0] != '@';
  }
  auto type = lyrics >= 4 || texts < 16 ? MIDIFileText::Lyric : MIDIFileText::Text;
  bool newLine  = true;
  int  length   = 0;
  uint32_t last = 0;
  for (int i = 0; i < m_file.textsCount(); ++i) {
    auto & t = m_file.text(i);
    if (t.type != type || t.text[0] == '@' || (type == MIDIFileText::Text && t.tick == 0))
      continue;
    auto p = t.text;
    if (*p == '\\' || *p == '/') {
      newLine = true;
      ++p;
    }
    // the spaces at the ends separate the words
    std::string text = cleanText(p);
    bool before = *p == ' ', after = false, end = false;
    for (auto q = p; *q; ++q) {
      after = *q == ' ' || *q == '\r' || *q == '\n';
      end |= *q == '\r' || *q == '\n';
    }
    if (length > 44 || (length > 24 && before) || t.tick - last > (uint32_t) m_file.division() * 6)
      newLine = true;
    if (!text.empty()) {
      if (newLine) {
        m_lyrics.push_back({ t.tick, { } });
        length = 0;
      } else if (before)
        text = " " + text;
      if (after)
        text += " ";
      // syllables written with a final hyphen
      m_lyrics.back().syllables.push_back({ t.tick, text });
      length += text.size();
      // a phrase ends with a sign
      char sign = text.find_last_not_of(' ') == std::string::npos ? 0 : text[text.find_last_not_of(' ')];
      newLine = length > 14 && strchr(",.;:!?", sign) && sign;
      last    = t.tick;
    }
    newLine |= end;
  }
  if (m_lyrics.size() < 2)
    m_lyrics.clear();
}


int Engine::currentSection() const
{
  uint32_t pos = isMIDI() ? m_midi.tick() : m_mod.order();
  int      r   = -1;
  for (int i = 0; i < (int) m_sections.size(); ++i)
    if (m_sections[i].tick <= pos)
      r = i;
  return r;
}


void Engine::jumpToSection(int index)
{
  if (!m_song || index < 0 || index >= (int) m_sections.size())
    return;
  Lock lock(this);
  if (isMIDI()) {
    // a jump out of the repeated part ends the repetition
    if (m_midi.loopEnd() && (m_sections[index].tick < m_midi.loopStart() || m_sections[index].tick >= m_midi.loopEnd()))
      m_midi.setLoop(0, 0);
    m_pendingSection = index;
    m_midi.jumpAtBar(m_sections[index].tick);
  } else
    m_mod.setOrder(m_sections[index].tick);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// transport


void Engine::play()
{
  Lock lock(this);
  if (m_song)
    m_song->play();
}


void Engine::pause()
{
  Lock lock(this);
  if (m_song)
    m_song->pause();
}


void Engine::stop()
{
  Lock lock(this);
  if (m_song)
    m_song->stop();
}


void Engine::seek(float seconds)
{
  Lock lock(this);
  if (m_song)
    m_song->seek(fminf(fmaxf(seconds, 0), duration()));
}


void Engine::seekTick(uint32_t tick)
{
  Lock lock(this);
  if (isMIDI())
    m_midi.seekTick(tick);
}


void Engine::moveBars(int count)
{
  if (!isMIDI()) {
    seek(position() + count * 4);
    return;
  }
  Lock lock(this);
  int bar, beat;
  m_file.barAt(m_midi.tick(), &bar, &beat);
  if (count < 0 && beat > 0)
    ++count;                               // first to the start of this bar
  m_midi.seekTick(m_file.barTick(iclamp(bar + count, 0, m_file.barsCount() - 1)));
}


void Engine::panic()
{
  Lock lock(this);
  m_synth.allSoundsOff();
}


void Engine::setLoop(uint32_t start, uint32_t end)
{
  Lock lock(this);
  m_midi.setLoop(start, end);
}


void Engine::setMetronome(bool value)
{
  Lock lock(this);
  m_midi.setMetronome(value);
}


void Engine::setCountIn(int bars)
{
  Lock lock(this);
  m_midi.setCountIn(bars);
}


void Engine::setRepeat(bool value)
{
  Lock lock(this);
  m_mod.setRepeat(value);
}


float Engine::tempo() const
{
  if (isMIDI())
    return m_midi.tempo();
  // MOD: 4 rows for each beat
  return isMOD() ? m_mod.tempoBPM() * 6.0f / m_mod.speedTicks() * m_mix.speed / 100 : 0;
}


void Engine::setSpeedPercent(int value)
{
  m_mix.speed = iclamp(value, 25, 200);
  changed();
  applyMix();
}


void Engine::setTranspose(int value)
{
  m_mix.transpose = iclamp(value, -24, 24);
  changed();
  applyMix();
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// mixer


// 0 = silence, 75 = 0 dB, 100 = +6 dB
float Engine::faderDecibel(int value)
{
  static const int8_t Points[][2] = { { 1, -60 }, { 10, -42 }, { 25, -26 }, { 50, -11 }, { 75, 0 }, { 100, 6 } };
  if (value <= 0)
    return -100;
  for (int i = 1; i < 6; ++i)
    if (value <= Points[i][0]) {
      float t = (float) (value - Points[i - 1][0]) / (Points[i][0] - Points[i - 1][0]);
      return Points[i - 1][1] + t * (Points[i][1] - Points[i - 1][1]);
    }
  return 6;
}


float Engine::faderGain(int value)
{
  return value <= 0 ? 0 : powf(10.0f, faderDecibel(value) / 20);
}


void Engine::setFader(int track, int value)
{
  int i = m_tracks[track].index;
  m_mix.fader[i]       = iclamp(value, 0, 100);
  m_song->strip(i).gain = faderGain(m_mix.fader[i]);
  changed();
}


void Engine::toggleMute(int track)
{
  auto & s = strip(track);
  s.mute = !s.mute;
  uint32_t mask = 1u << m_tracks[track].index;
  m_mix.mutes = s.mute ? m_mix.mutes | mask : m_mix.mutes & ~mask;
  changed();
}


void Engine::toggleSolo(int track)
{
  auto & s = strip(track);
  s.solo = !s.solo;
}


bool Engine::anyMuteOrSolo()
{
  for (int i = 0; i < (int) m_tracks.size(); ++i)
    if (strip(i).mute || strip(i).solo)
      return true;
  return false;
}


void Engine::clearMuteAndSolo()
{
  for (int i = 0; i < (int) m_tracks.size(); ++i) {
    strip(i).mute = false;
    strip(i).solo = false;
  }
  m_mix.mutes = 0;
  changed();
}


void Engine::resetMix()
{
  defaultMix();
  applyMix();
  changed();
  if (m_bank)
    prepareBank(false);                    // the samples in use must stay
}


void Engine::setMasterFader(int value)
{
  m_master = iclamp(value, 0, 100);
  // the limiter of the synthesizer handles what is over the full scale
  float gain = faderGain(m_master);
  Lock lock(this);
  m_synth.setVolume(gain);
  m_mod.setVolume(gain);
}


float Engine::takeMasterLevel()
{
  float r = m_level;
  m_level = 0;
  return r;
}


bool Engine::isDrums(int track) const
{
  return isMIDI() && m_synth.isDrums(m_tracks[track].index);
}


std::string Engine::programName(bool drums, int program)
{
  auto font = m_bank ? m_bank : &m_included;
  int  p    = font->findPreset(drums ? fabgl::SoundFont::DRUM_BANK : 0, program);
  if (p < 0)
    return "";
  char name[24];
  font->presetName(p, name);
  return cleanText(name);
}


std::string Engine::instrumentName(int track)
{
  int i = m_tracks[track].index;
  if (isMOD()) {
    int s = m_mod.channelSample(i);
    return s >= 0 ? cleanText(m_mod.sampleName(s)) : "";
  }
  auto font = m_bank ? m_bank : &m_included;
  // before the start: the first instrument of the channel
  bool drums   = m_synth.isDrums(i);
  int  program = m_mix.program[i] >= 0 ? m_mix.program[i] : m_synth.program(i);
  if (m_mix.program[i] < 0 && m_midi.tick() == 0 && !isPlaying())
    program = m_file.channel(i).program;
  int p = SampleSynth::choosePreset(font, drums, 0, program);
  if (p < 0)
    return "";
  char name[24];
  font->presetName(p, name);
  return cleanText(name);
}


void Engine::setInstrument(int track, int program)
{
  int i = m_tracks[track].index;
  m_mix.program[i] = program;
  {
    Lock lock(this);
    m_synth.setProgramOverride(i, program);
  }
  changed();
  if (m_bank)
    prepareBank(false);                    // the samples in use must stay
}


void Engine::toggleDrumSample(int sample)
{
  m_mix.drums    = m_mod.drumSamples() ^ (1u << sample);
  m_mix.ownDrums = 1;
  m_mod.setDrumSamples(m_mix.drums);
  changed();
}


void Engine::setAutomaticDrums()
{
  m_mix.drums = m_mix.ownDrums = 0;
  m_mod.setDrumSamples(m_mod.detectedDrumSamples());
  changed();
}


float Engine::cutoffFrequency(int value)
{
  return 50.0f * exp2f(value * 0.08f);     // 50 Hz .. 12.8 kHz
}


float Engine::resonanceQ(int value)
{
  return 0.7071f * exp2f(value * 0.035f);  // 0.7 .. 8
}


void Engine::applyEffects(int index)
{
  auto & e = m_mix.effects[index];
  auto & s = m_song->strip(index);
  s.reverb = e.reverb < 0 ? -1 : (e.reverb * 127 + 50) / 100;
  s.chorus = e.chorus < 0 ? -1 : (e.chorus * 127 + 50) / 100;
  s.filter.set((fabgl::TrackFilterType) e.filter, cutoffFrequency(e.cutoff > 100 ? 50 : e.cutoff), resonanceQ(e.resonance));
}


void Engine::setEffects(int track, TrackEffects const & value)
{
  int i = m_tracks[track].index;
  if (m_mix.effects[i] == value)
    return;
  m_mix.effects[i] = value;
  applyEffects(i);
  changed();
}


int Engine::reverbSend(int track) const
{
  int v = effects(track).reverb;
  return v >= 0 ? v : (isMIDI() ? (m_synth.reverbSend(m_tracks[track].index) * 100 + 63) / 127 : 0);
}


int Engine::chorusSend(int track) const
{
  int v = effects(track).chorus;
  return v >= 0 ? v : (isMIDI() ? (m_synth.chorusSend(m_tracks[track].index) * 100 + 63) / 127 : 0);
}


void Engine::setReverb(int percent)
{
  Lock lock(this);
  m_synth.setReverb(percent / 100.0f);
}


void Engine::setChorus(int percent)
{
  Lock lock(this);
  m_synth.setChorus(percent / 100.0f);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// settings of the song


void Engine::defaultMix()
{
  m_mix = Mix();
  m_mix.version = MIX_VERSION;
  m_mix.speed   = 100;
  memset(m_mix.fader, 75, sizeof(m_mix.fader));
  memset(m_mix.program, -1, sizeof(m_mix.program));
}


void Engine::applyMix()
{
  Lock lock(this);
  if (!m_song)
    return;
  m_song->setSpeed(m_mix.speed / 100.0f);
  m_synth.setTranspose(m_mix.transpose);
  m_mod.setTranspose(m_mix.transpose);
  m_mod.setDrumSamples(m_mix.ownDrums ? m_mix.drums : m_mod.detectedDrumSamples());
  for (int i = 0; i < m_song->tracks(); ++i) {
    auto & s = m_song->strip(i);
    s.gain = faderGain(m_mix.fader[i]);
    s.mute = (m_mix.mutes >> i) & 1;
    s.solo = false;
    applyEffects(i);
  }
  for (int i = 0; i < 16; ++i)
    m_synth.setProgramOverride(i, isMIDI() ? m_mix.program[i] : -1);
}


// name made from the path of the song (FNV-1a)
std::string Engine::mixFile() const
{
  uint32_t h = 2166136261u;
  for (uint8_t c : m_path)
    h = (h ^ c) * 16777619u;
  char txt[16];
  snprintf(txt, sizeof(txt), "%08x", (unsigned) h);
  return txt;
}


// the settings of the included songs are in the NVS, the others in the SD card
void Engine::loadMix()
{
  defaultMix();
  // the first versions didn't have "drums" and "effects": they keep the default values
  Mix  mix = m_mix;
  static_assert(offsetof(Mix, drums) == 56 && offsetof(Mix, effects) == 60, "the settings already saved can't be read");
  auto valid = [](size_t size) { return size == sizeof(Mix) || size == offsetof(Mix, effects) || size == offsetof(Mix, drums); };
  bool ok = false;
  if (includedSong(m_path)) {
    fabgl::Preferences prefs;
    prefs.begin("songmix", true);
    ok = valid(prefs.getBytes(mixFile().c_str(), &mix, sizeof(mix)));
  } else if (auto f = fopen((std::string(MixFolder) + "/" + mixFile() + ".mix").c_str(), "rb")) {
    ok = valid(fread(&mix, 1, sizeof(mix), f));
    fclose(f);
  }
  if (ok && mix.version == MIX_VERSION) {
    mix.speed     = iclamp(mix.speed, 25, 200);
    mix.transpose = iclamp(mix.transpose, -24, 24);
    for (auto & f : mix.fader)
      f = f > 100 ? 100 : f;
    for (auto & e : mix.effects) {
      e.reverb    = iclamp(e.reverb, -1, 100);
      e.chorus    = iclamp(e.chorus, -1, 100);
      e.filter    = e.filter > 2 ? 0 : e.filter;
      e.cutoff    = e.cutoff > 100 ? TrackEffects::UNSET : e.cutoff;
      e.resonance = e.resonance > 100 ? 100 : e.resonance;
    }
    m_mix = mix;
  }
  m_mixChanged = false;
}


void Engine::saveMix()
{
  if (!m_mixChanged || m_path.empty())
    return;
  m_mixChanged = false;
  bool ok;
  if (includedSong(m_path)) {
    fabgl::Preferences prefs;
    prefs.begin("songmix");
    ok = prefs.putBytes(mixFile().c_str(), &m_mix, sizeof(m_mix));
  } else {
    mkdir(MixFolder, 0777);
    auto f = fopen((std::string(MixFolder) + "/" + mixFile() + ".mix").c_str(), "wb");
    ok = f && fwrite(&m_mix, 1, sizeof(m_mix), f) == sizeof(m_mix);
    if (f)
      ok = fclose(f) == 0 && ok;
  }
  if (!ok)
    ESP_LOGW(TAG, "the settings of the song can't be saved");
}
