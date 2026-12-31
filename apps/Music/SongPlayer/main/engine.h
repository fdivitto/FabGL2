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


// Sound engine: the loaded song, the synthesizer and the task that renders the sound

#pragma once

#include <stdint.h>

#include <functional>
#include <string>
#include <vector>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "fabgl.h"
#include "devdrivers/songplayer.h"


// when a song ends
enum class AtEnd { Stop, Cue, Next, Repeat };       // Cue = loads the next song without starting it


struct Track {
  int         index;         // MIDI channel or MOD channel
  std::string name;          // from the song
};


// a part of the song that can be reached with a touch
struct Section {
  std::string name;
  uint32_t    tick;          // MOD: position in the list of the patterns
};


struct LyricSyllable {
  uint32_t    tick;
  std::string text;
};


struct LyricLine {
  uint32_t                   tick;
  std::vector<LyricSyllable> syllables;
};


// effects of a track
struct TrackEffects {
  int8_t  reverb    = -1;      // sent to the reverb and to the chorus, 0..100. -1 = as asked by the song
  int8_t  chorus    = -1;
  uint8_t filter    = 0;       // fabgl::TrackFilterType
  uint8_t cutoff    = UNSET;   // 0..100
  uint8_t resonance = 0;       // 0..100

  static constexpr uint8_t UNSET = 255;

  bool operator==(TrackEffects const &) const = default;
};


class Engine {

public:

  // progress of the loading, 0..100
  std::function<void(int)> onProgress;

  bool begin(int sampleRate, int voices);

  //// bank ////

  // "" = the included one. Loads the current song again
  bool setBank(std::string const & path);
  std::string const & bankPath() const { return m_bankPath; }
  std::string bankName() const;

  //// song ////

  // false = error(). A song loaded with some problem: true, and error() isn't empty
  bool load(std::string const & path);
  char const * error() const           { return m_error; }
  bool loaded() const                  { return m_song != nullptr; }
  bool isMIDI() const                  { return m_song == &m_midi; }
  bool isMOD() const                   { return m_song == &m_mod; }
  std::string const & path() const     { return m_path; }
  std::string title() const            { return m_title; }
  std::string const & details() const  { return m_details; }

  fabgl::MIDIFile const & file() const  { return m_file; }
  fabgl::MODPlayer const & mod() const  { return m_mod; }
  std::vector<Track> const & tracks() const     { return m_tracks; }
  std::vector<Section> const & sections() const { return m_sections; }
  std::vector<LyricLine> const & lyrics() const { return m_lyrics; }

  int  currentSection() const;
  int  pendingSection() const           { return m_midi.isJumpPending() ? m_pendingSection : -1; }

  // MIDI: at the next bar
  void jumpToSection(int index);

  //// transport ////

  void play();
  void pause();
  void stop();
  bool isPlaying() const                { return m_song && m_song->isPlaying(); }
  fabgl::SongState state() const        { return m_song ? m_song->state() : fabgl::SongState::Stopped; }
  float position() const                { return m_song ? m_song->position() : 0; }
  float duration() const                { return m_song ? m_song->duration() : 0; }
  uint32_t tick() const                 { return isMIDI() ? m_midi.tick() : 0; }
  void seek(float seconds);
  void seekTick(uint32_t tick);
  void moveBars(int count);
  void panic();

  // MIDI: part repeated, in ticks (end = 0: none)
  void setLoop(uint32_t start, uint32_t end);
  uint32_t loopStart() const            { return m_midi.loopStart(); }
  uint32_t loopEnd() const              { return m_midi.loopEnd(); }

  void setMetronome(bool value);
  void setCountIn(int bars);
  void setRepeat(bool value);              // MOD
  int  countInBeat() const              { return m_midi.countInBeat(); }

  // current tempo in beats for minute
  float tempo() const;
  int  speedPercent() const             { return m_mix.speed; }
  void setSpeedPercent(int value);
  int  transpose() const                { return m_mix.transpose; }
  void setTranspose(int value);

  //// mixer: "track" is an index of tracks() ////

  fabgl::MixerStrip & strip(int track)  { return m_song->strip(m_tracks[track].index); }
  int  fader(int track) const           { return m_mix.fader[m_tracks[track].index]; }       // 0..100
  void setFader(int track, int value);
  void toggleMute(int track);
  void toggleSolo(int track);
  bool anyMuteOrSolo();
  void clearMuteAndSolo();

  // back to the levels, instruments, tempo and key written in the song
  void resetMix();

  static float faderGain(int value);
  static float faderDecibel(int value);     // under -90 = silence

  int  masterFader() const              { return m_master; }
  void setMasterFader(int value);
  float takeMasterLevel();

  // MOD: samples not transposed. automatic = the ones found by MODPlayer
  fabgl::MODPlayer const & module() const { return m_mod; }
  bool isDrumSample(int sample) const   { return (m_mod.drumSamples() >> sample) & 1; }
  bool automaticDrums() const           { return !m_mix.ownDrums; }
  void toggleDrumSample(int sample);
  void setAutomaticDrums();

  // effects of a track
  TrackEffects const & effects(int track) const { return m_mix.effects[m_tracks[track].index]; }
  void setEffects(int track, TrackEffects const & value);
  bool ownEffects(int track) const      { return !(effects(track) == TrackEffects()); }
  int  reverbSend(int track) const;        // in use, 0..100
  int  chorusSend(int track) const;

  static float cutoffFrequency(int value); // Hz
  static float resonanceQ(int value);

  std::string instrumentName(int track);
  bool isDrums(int track) const;

  // instrument chosen instead of the one of the song: -1 = the one of the song
  int  instrument(int track) const      { return m_mix.program[m_tracks[track].index]; }
  void setInstrument(int track, int program);
  int  currentProgram(int track)        { return m_synth.program(m_tracks[track].index); }

  // name of a program in the current bank, "" = missing
  std::string programName(bool drums, int program);

  //// sound ////

  void setReverb(int percent);
  void setChorus(int percent);
  int  voices() const                   { return m_synth.activeVoices(); }
  int  load() const                     { return m_load; }                    // % of a core
  uint32_t takeUnderruns()              { return m_stream.takeUnderruns(); }

  // writes the settings of the song when they have been changed
  void saveMix();

private:

  // settings of a song
  struct Mix {
    uint8_t  version = 0;
    int8_t   transpose = 0;
    uint8_t  speed = 100;          // %
    uint8_t  ownDrums = 0;       // MOD: 1 = "drums" chosen by the user
    uint32_t mutes = 0;
    uint8_t  fader[32] = { };
    int8_t   program[16] = { };
    uint32_t drums = 0;          // MOD: samples not transposed
    TrackEffects effects[32];
  };

  static constexpr int MIX_VERSION = 1;

  struct Lock {
    Lock(Engine * e) : engine(e) { xSemaphoreTakeRecursive(engine->m_mutex, portMAX_DELAY); }
    ~Lock()                      { xSemaphoreGiveRecursive(engine->m_mutex); }
    Engine * engine;
  };

  static void taskFunc(void * arg);
  void unload();
  void defaultMix();
  void loadMix();
  void applyMix();
  void applyEffects(int index);
  std::string mixFile() const;
  void changed()                        { m_mixChanged = true; }
  void prepareMIDI();
  void prepareLyrics();
  bool prepareBank(bool freeOthers);
  static bool bankProgress(void * context, int percent);

  SemaphoreHandle_t       m_mutex = nullptr;
  fabgl::SoundGenerator * m_generator = nullptr;
  fabgl::StreamGenerator  m_stream;
  fabgl::SoundFont        m_included;
  fabgl::SoundFont *      m_bank = nullptr;       // from the SD card
  fabgl::SampleSynth      m_synth;
  fabgl::MIDIFile         m_file;
  fabgl::MIDIPlayer       m_midi { &m_synth };
  fabgl::MODPlayer        m_mod;
  fabgl::SongPlayer *     m_song = nullptr;
  std::string             m_path;
  std::string             m_title;
  std::string             m_details;
  std::string             m_bankPath;
  char const *            m_error = "";
  std::vector<Track>      m_tracks;
  std::vector<Section>    m_sections;
  std::vector<LyricLine>  m_lyrics;
  int                     m_pendingSection = -1;
  Mix                     m_mix;
  bool                    m_mixChanged = false;
  int                     m_master = 75;
  volatile float          m_level  = 0;
  volatile int            m_load   = 0;
};


extern Engine engine;
