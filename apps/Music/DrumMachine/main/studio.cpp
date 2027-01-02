/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2027 Fabrizio Di Vittorio.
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


#include <algorithm>
#include <ctype.h>
#include <string.h>
#include <sys/stat.h>

#include "studio.h"
#include "kit.h"
#include "patterns.h"


using fabgl::DrumMachine;
using fabgl::DrumPattern;
using fabgl::DrumSample;
using fabgl::DrumSampleError;


static constexpr int MaxSoundLength = KIT_SAMPLE_RATE * 4;       // sounds of the user: at most 4 seconds


InstrumentInfo const InstrumentList[Instruments] = {
  { "Bass",     "Bass",         "BD", "kick",       0, 90 },
  { "Snare",    "Snare",        "SD", "snare",      0, 85 },
  { "Rimshot",  "Rim",          "RS", "rimshot",    0, 70 },
  { "Claps",    "Claps",        "CP", "clap",       0, 75 },
  { "Cl hat",   "Closed\nhat",  "CH", "closedhat",  1, 62 },
  { "Op hat",   "Open\nhat",    "OH", "openhat",    1, 62 },
  { "Crash",    "Crash",        "CR", "crash",      0, 68 },
  { "Ride",     "Ride",         "RD", "ride",       0, 62 },
  { "Tom hi",   "Hi\ntom",      "HT", "tomhi",      0, 75 },
  { "Tom mid",  "Mid\ntom",     "MT", "tommid",     0, 75 },
  { "Tom lo",   "Lo\ntom",      "LT", "tomlo",      0, 78 },
  { "Conga hi", "Hi\nconga",    "HC", "congahi",    0, 70 },
  { "Conga lo", "Lo\nconga",    "LC", "congalo",    0, 70 },
  { "Cowbell",  "Cow\nbell",    "CB", "cowbell",    0, 58 },
  { "Tamb",     "Tamb",         "TB", "tambourine", 0, 60 },
  { "Cabasa",   "Cabasa",       "CA", "cabasa",     0, 60 },
};


static char const * errorText(DrumSampleError error)
{
  switch (error) {
    case DrumSampleError::OpenFailed:    return "the file can't be opened";
    case DrumSampleError::InvalidFormat: return "not a valid WAV file";
    case DrumSampleError::Unsupported:   return "unsupported kind of WAV file";
    case DrumSampleError::OutOfMemory:   return "not enough memory";
    case DrumSampleError::ReadError:     return "read error";
    default:                             return "";
  }
}


static int limit(int value, int min, int max)
{
  return std::min(std::max(value, min), max);
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Start


Studio::Studio(DrumMachine & drums, Store & store)
  : m_drums(drums), m_store(store)
{
  for (int i = 0; i < Patterns; ++i)
    loadFactoryPattern(patterns[i], i);
  setFactorySong();
}


Studio::~Studio()
{
  m_drums.stop();
  for (int i = 0; i < Instruments; ++i)
    m_drums.setSample(i, nullptr);
  for (auto s : m_kitSounds)
    delete s;
}


void Studio::loadFactoryPattern(DrumPattern & pattern, int index)
{
  pattern.clear();
  if (index >= FACTORY_PATTERNS) {
    pattern.setName("EMPTY");
    return;
  }
  auto const & f = FactoryPatterns[index];
  pattern.setName(f.name);
  pattern.tempo  = f.tempo;
  pattern.swing  = f.swing;
  pattern.length = f.length;
  for (auto row = f.rows; row->instrument >= 0; ++row)
    pattern.setRow(row->instrument, row->steps);
}


KitSettings Studio::defaultKit()
{
  KitSettings k;
  for (int i = 0; i < Instruments; ++i) {
    k.level[i] = InstrumentList[i].level;
    k.tune[i]  = 0;
    k.decay[i] = 100;
  }
  k.mute      = 0;
  k.volume    = 80;
  k.metronome = 0;
  return k;
}


void Studio::start(KitSettings const & settings, int kit, SongData const * song, std::string const * paths)
{
  for (int k = 0; k < FACTORY_KITS; ++k)
    for (int i = 0; i < Instruments; ++i)
      m_kitSounds.push_back(new DrumSample(FactoryKits[k].sounds[i].data, FactoryKits[k].sounds[i].length, KIT_SAMPLE_RATE));
  m_kit = limit(kit, 0, FACTORY_KITS - 1);
  for (int i = 0; i < Instruments; ++i) {
    m_drums.setSample(i, kitSound(i));
    m_drums.setChokeGroup(i, InstrumentList[i].choke);
  }
  applyKit(settings);
  if (song && song->length <= SongData::MaxLength)
    m_song = *song;
  applySong();
  // a file that isn't there now (no SD card) is still the sound of its instrument the next time
  for (int i = 0; paths && i < Instruments; ++i) {
    m_paths[i] = paths[i];
    if (!paths[i].empty() && m_userSounds[i].loadWAV(paths[i].c_str(), KIT_SAMPLE_RATE, MaxSoundLength) == DrumSampleError::None)
      m_drums.setSample(i, &m_userSounds[i]);
  }
  selectPattern(0, false);
}


void Studio::applyKit(KitSettings const & k)
{
  for (int i = 0; i < Instruments; ++i) {
    m_drums.setLevel(i, k.level[i]);
    m_drums.setTune(i, limit(k.tune[i], -12, 12) * 100);
    m_drums.setDecay(i, k.decay[i]);
    m_drums.setMute(i, k.mute & (1 << i));
  }
  setVolume(k.volume);
  setMetronome(k.metronome);
}


void Studio::factoryReset()
{
  stop();
  setRecord(false);
  setSongMode(false);
  m_store.clear();
  for (int i = 0; i < Patterns; ++i) {
    loadFactoryPattern(patterns[i], i);
    m_modified[i] = false;
  }
  setFactorySong();
  applySong();
  m_kit = 0;
  for (int i = 0; i < Instruments; ++i) {
    m_drums.setSample(i, kitSound(i));
    m_userSounds[i].clear();
    m_paths[i].clear();
  }
  applyKit(defaultKit());
  selectPattern(0, false);
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Patterns


void Studio::selectPattern(int index, bool queue)
{
  m_index = (index + Patterns) % Patterns;
  if (m_songMode)
    return;
  if (queue && m_drums.playing())
    m_drums.queuePattern(&pattern());
  else
    m_drums.setPattern(&pattern());
}


void Studio::setStep(int step, int instrument, int velocity)
{
  pattern().set(step, instrument, velocity);
  setModified();
}


void Studio::setLength(int value)
{
  value = limit(value, 1, DrumPattern::MAX_STEPS);
  if (value != pattern().length) {
    pattern().length = value;
    setModified();
  }
}


void Studio::setTempo(int value)
{
  value = limit(value, DrumMachine::MIN_TEMPO, DrumMachine::MAX_TEMPO);
  if (value == pattern().tempo)
    return;
  pattern().tempo = value;
  if (m_drums.pattern() == &pattern())
    m_drums.setTempo(value);
  setModified();
}


void Studio::setSwing(int value)
{
  value = limit(value, 50, 75);
  if (value == pattern().swing)
    return;
  pattern().swing = value;
  if (m_drums.pattern() == &pattern())
    m_drums.setSwing(value);
  setModified();
}


void Studio::clearPattern()
{
  pattern().clearSteps();
  setModified();
}


bool Studio::savePattern(int place, std::string const & name)
{
  // upper case, no spaces at the end
  std::string n;
  for (char c : name)
    if (n.size() < DrumPattern::NAME_LENGTH && c >= ' ')
      n += toupper(c);
  while (!n.empty() && n.back() == ' ')
    n.pop_back();
  int from = m_index;
  DrumPattern p = pattern();
  p.setName(n.empty() ? "NONAME" : n.c_str());
  patterns[place] = p;
  bool saved = m_store.savePattern(place);
  saved = saveKit() && saved;
  m_modified[place] = false;
  if (place != from) {
    m_store.restorePattern(from);
    m_modified[from] = false;
    selectPattern(place);
  }
  return saved;
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Kit


int Studio::kits()
{
  return FACTORY_KITS;
}


char const * Studio::kitName(int index)
{
  return FactoryKits[index].name;
}


// the sounds of the user stay
void Studio::selectKit(int index)
{
  m_kit = (index + FACTORY_KITS) % FACTORY_KITS;
  for (int i = 0; i < Instruments; ++i)
    if (m_drums.sample(i) != &m_userSounds[i])
      m_drums.setSample(i, kitSound(i));
}


std::string Studio::soundName(int i)
{
  auto sample = m_drums.sample(i);
  std::string name = kitName(m_kit);
  if (sample == &m_userSounds[i])
    name = m_paths[i].substr(m_paths[i].rfind('/') + 1);
  else if (isUserSound(i))
    name = "file not found, " + name;
  return name + "  " + std::to_string(sample ? sample->durationMS() : 0) + " ms";
}


void Studio::restoreKitSound(int i)
{
  m_drums.setSample(i, kitSound(i));
  m_userSounds[i].clear();
  m_paths[i].clear();
}


std::string Studio::loadSound(int i, std::string const & path)
{
  if (path.size() >= Store::PathSize)
    return "the name of the folder is too long";
  // the instrument plays the sound of the kit while its own is replaced
  restoreKitSound(i);
  auto error = m_userSounds[i].loadWAV(path.c_str(), KIT_SAMPLE_RATE, MaxSoundLength);
  if (error == DrumSampleError::None) {
    m_drums.setSample(i, &m_userSounds[i]);
    m_paths[i] = path;
  }
  return errorText(error);
}


std::string Studio::loadKitFolder(std::string const & folder)
{
  int loaded = 0;
  std::string error;
  for (int i = 0; i < Instruments; ++i) {
    auto path = folder + "/" + InstrumentList[i].file + ".wav";
    struct stat st;
    if (stat(path.c_str(), &st) != 0)
      continue;
    auto e = loadSound(i, path);
    if (e.empty())
      ++loaded;
    else
      error = std::string(InstrumentList[i].file) + ".wav: " + e;
  }
  if (!loaded && error.empty())
    return "No files of a kit here: kick.wav, snare.wav...";
  auto text = std::to_string(loaded) + (loaded == 1 ? " sound loaded" : " sounds loaded");
  return error.empty() ? text : text + ". " + error;
}


void Studio::setVolume(int value)
{
  m_volume = limit(value, 0, 100);
  m_drums.channel().setVolume(m_volume * 127 / 100);
}


bool Studio::saveKit()
{
  KitSettings k;
  k.mute = 0;
  for (int i = 0; i < Instruments; ++i) {
    k.level[i] = m_drums.level(i);
    k.tune[i]  = m_drums.tune(i) / 100;
    k.decay[i] = m_drums.decay(i);
    if (m_drums.mute(i))
      k.mute |= 1 << i;
  }
  k.volume    = m_volume;
  k.metronome = metronome();
  return m_store.saveKit(k, m_kit, m_paths);
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Transport


void Studio::play()
{
  m_drums.setErase(m_erase = 0);
  if (m_songMode && m_song.length > 0)
    m_drums.playSong(0);
  else {
    m_drums.setPattern(&pattern());
    m_drums.play();
  }
}


void Studio::stop()
{
  m_erase = 0;
  m_drums.stop();
  m_drums.setPattern(&pattern());
}


void Studio::setRecord(bool value)
{
  m_record = value;
  if (!value)
    setErase(0);
}


void Studio::setErase(uint32_t mask)
{
  m_erase = m_record && m_drums.playing() ? mask : 0;
  m_drums.setErase(m_erase);
}


void Studio::hit(int instrument, int velocity)
{
  if (m_record && m_drums.playing()) {
    if (m_drums.recordHit(instrument, velocity) >= 0 && m_drums.pattern() == &pattern())
      setModified();
  } else
    m_drums.trigger(instrument, velocity);
}


void Studio::update()
{
  // pattern mode: one that was waiting has started. Song mode: the next one of the song
  auto p = m_drums.pattern();
  if (m_drums.playing() && p && p != &pattern() && (m_songMode ? m_drums.playingSong() : !m_drums.queuedPattern()))
    m_index = p - patterns;
}


std::string Studio::status()
{
  std::string r;
  char text[32];
  auto add = [&] (char const * s) { r += (r.empty() ? "" : " \u00b7 ") + std::string(s); };
  if (m_drums.playingSong()) {
    snprintf(text, sizeof(text), "Song %02d/%02d", m_drums.songPosition() + 1, m_song.length);
    add(text);
  } else if (auto next = m_drums.queuedPattern()) {
    snprintf(text, sizeof(text), "Next %02d", (int) (next - patterns) + 1);
    add(text);
  } else if (m_songMode)
    add("Song mode");
  if (m_record)
    add(m_erase ? "Erase" : "Rec");
  return r;
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Song


void Studio::setFactorySong()
{
  m_song.length = sizeof(FactorySong);
  memcpy(m_song.steps, FactorySong, sizeof(FactorySong));
}


// it may be playing
void Studio::applySong()
{
  DrumPattern * list[SongData::MaxLength];
  for (int i = 0; i < m_song.length; ++i)
    list[i] = &patterns[m_song.steps[i] % Patterns];
  if (!m_song.length)
    setSongMode(false);
  m_drums.setSong(list, m_song.length, true);
}


void Studio::setSongMode(bool value)
{
  value = value && m_song.length > 0;
  if (value == m_songMode)
    return;
  if (m_drums.playing())
    stop();
  m_songMode = value;
  if (!value)
    m_drums.setPattern(&pattern());
}


void Studio::insertInSong(int position, int pattern)
{
  if (m_song.length >= SongData::MaxLength)
    return;
  position = limit(position, 0, m_song.length);
  memmove(m_song.steps + position + 1, m_song.steps + position, m_song.length - position);
  m_song.steps[position] = pattern;
  ++m_song.length;
  applySong();
}


void Studio::replaceInSong(int position, int pattern)
{
  if (position >= 0 && position < m_song.length) {
    m_song.steps[position] = pattern;
    applySong();
  }
}


void Studio::removeFromSong(int position)
{
  if (position >= 0 && position < m_song.length) {
    memmove(m_song.steps + position, m_song.steps + position + 1, m_song.length - position - 1);
    --m_song.length;
    applySong();
  }
}


void Studio::clearSong()
{
  m_song.length = 0;
  applySong();
}
