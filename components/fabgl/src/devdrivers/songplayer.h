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


#pragma once


/**
 * @file
 *
 * @brief This file contains fabgl::SongPlayer, fabgl::MIDIFile, fabgl::MIDIPlayer and fabgl::MODPlayer: players of
 *        Standard MIDI Files and of Amiga modules
 */


#include <stdint.h>
#include <stddef.h>

#include "devdrivers/samplesynth.h"


namespace fabgl {


/** \ingroup Enumerations
 * @brief State of a SongPlayer
 */
enum class SongState : uint8_t {
  Stopped,   /**< Not playing, at the start */
  Paused,    /**< Not playing, it will continue from the current position */
  CountIn,   /**< Counting the beats before the start (MIDIPlayer) */
  Playing,   /**< Playing */
  Ended,     /**< The song has ended: the last sounds are fading */
};


/**
 * @ingroup audio
 *
 * @brief Base class of the players
 *
 * render() makes the next block of samples, also when the song isn't playing (the last notes and the reverb go on).
 * The methods aren't thread safe: the task that calls render() must not call it while another one uses the player.
 */
class SongPlayer {

public:

  virtual ~SongPlayer() { }

  virtual void play() = 0;
  virtual void pause() = 0;

  /** @brief Stops and goes back to the start */
  virtual void stop() = 0;

  /** @brief Changes the position, in seconds at the original speed */
  virtual void seek(float seconds) = 0;

  /** @brief Position in seconds, at the original speed */
  virtual float position() const = 0;

  /** @brief Duration in seconds, at the original speed */
  virtual float duration() const = 0;

  /** @brief Number of strips of the mixer */
  virtual int tracks() const = 0;

  /** @brief Strip of the mixer */
  virtual MixerStrip & strip(int track) = 0;

  /** @brief Makes the next SampleSynth::BLOCK samples */
  virtual void render(int16_t * dest) = 0;

  SongState state() const          { return m_state; }
  bool isPlaying() const           { return m_state == SongState::Playing || m_state == SongState::CountIn; }

  /** @brief Speed, 1 = original */
  void  setSpeed(float value)      { m_speed = value; }
  float speed() const              { return m_speed; }

protected:

  volatile SongState m_state = SongState::Stopped;
  float              m_speed = 1.0f;
};


/**
 * @ingroup audio
 *
 * @brief Event of a MIDIFile
 */
struct MIDIFileEvent {
  uint32_t tick;
  uint8_t  status;     /**< MIDI status, 0xF0 = system exclusive (see MIDIFile::sysEx()), 0xFF = tempo (see tempo()) */
  uint8_t  data1;
  uint8_t  data2;
  uint8_t  data3;

  uint32_t value() const { return (data1 << 16) | (data2 << 8) | data3; }
};


/**
 * @ingroup audio
 *
 * @brief Text of a MIDIFile
 */
struct MIDIFileText {
  enum Type : uint8_t { Text = 1, Copyright = 2, TrackName = 3, Lyric = 5, Marker = 6 };
  uint32_t     tick;
  Type         type;
  uint8_t      track;
  char const * text;
};


/**
 * @ingroup audio
 *
 * @brief What a channel of a MIDIFile plays
 */
struct MIDIFileChannel {
  uint32_t notes;      /**< Number of notes, 0 = channel not used */
  uint8_t  program;    /**< Program of the first note */
  uint8_t  bank;       /**< Bank of the first note */
  uint8_t  minKey;
  uint8_t  maxKey;
  bool     drums;
  char     name[24];   /**< Name of the track, when only this channel uses it */
};


/**
 * @ingroup audio
 *
 * @brief Standard MIDI File (format 0, 1 and 2, also inside a RIFF container) loaded in memory
 *
 * The tracks are merged in a list of events ordered by time (8 bytes each, in PSRAM when available).
 */
class MIDIFile {

public:

  MIDIFile() { }
  ~MIDIFile() { close(); }
  MIDIFile(MIDIFile const &) = delete;
  MIDIFile & operator=(MIDIFile const &) = delete;

  /** @brief Loads a file. False when it isn't valid, or there isn't enough memory */
  bool open(char const * filename);

  /** @brief Loads a file from memory. "data" isn't used after this call */
  bool open(uint8_t const * data, size_t size);

  void close();

  bool isOpen() const                         { return m_events != nullptr; }

  int  eventsCount() const                    { return m_eventsCount; }
  MIDIFileEvent const & event(int i) const    { return m_events[i]; }

  int  textsCount() const                     { return m_textsCount; }
  MIDIFileText const & text(int i) const      { return m_texts[i]; }

  /** @brief Title: name of the first track, or an empty string */
  char const * title() const                  { return m_title; }

  int  tracksCount() const                    { return m_tracksCount; }
  int  division() const                       { return m_division; }      /**< Ticks per quarter note */
  uint32_t lastTick() const                   { return m_lastTick; }
  MIDIFileChannel const & channel(int i) const { return m_channels[i]; }

  /** @brief Data of a system exclusive event, without F0 */
  uint8_t const * sysEx(MIDIFileEvent const & e, int * size) const;

  /** @brief Index of the first event at or after a position */
  int find(uint32_t tick) const;

  float    seconds(uint32_t tick) const;      /**< Time of a position */
  uint32_t tickAt(float seconds) const;       /**< Position at a time */
  uint32_t tempoAt(uint32_t tick) const;      /**< Microseconds per quarter note */

  /** @brief Bar and beat of a position, from 0 */
  void     barAt(uint32_t tick, int * bar, int * beat, int * beats = nullptr) const;

  /** @brief Position of the start of a bar (from 0) */
  uint32_t barTick(int bar) const;

  int      barsCount() const;

  /** @brief Ticks of a beat at a position */
  uint32_t beatTicks(uint32_t tick) const;

private:

  struct Tempo     { uint32_t tick; uint32_t value; float seconds; };
  struct Signature { uint32_t tick; int bar; uint8_t beats; uint8_t unit; };

  bool parse(uint8_t const * data, size_t size);
  bool addSignature(uint32_t tick, int beats, int unit);
  Signature const & signatureAt(uint32_t tick) const;
  void analyze();

  static constexpr int MAX_SIGNATURES = 64;

  MIDIFileEvent * m_events      = nullptr;
  int             m_eventsCount = 0;
  MIDIFileText *  m_texts       = nullptr;
  int             m_textsCount  = 0;
  uint8_t *       m_data        = nullptr;    // strings and system exclusive messages
  Tempo *         m_tempos      = nullptr;
  int             m_temposCount = 0;
  Signature       m_signatures[MAX_SIGNATURES];
  int             m_signaturesCount = 0;
  int             m_tracksCount = 0;
  int             m_division    = 96;
  uint32_t        m_lastTick    = 0;
  char const *    m_title       = "";
  MIDIFileChannel m_channels[16] = { };
};


/**
 * @ingroup audio
 *
 * @brief Plays a MIDIFile with a SampleSynth
 *
 * Example:
 *
 *     MIDIFile   file;
 *     MIDIPlayer player(&synth);
 *
 *     file.open("/SD/song.mid");
 *     player.setFile(&file);
 *     player.play();
 *     while (player.isPlaying()) {
 *       player.render(samples);
 *       stream.write(samples, SampleSynth::BLOCK);
 *     }
 */
class MIDIPlayer : public SongPlayer {

public:

  MIDIPlayer(SampleSynth * synth) : m_synth(synth) { }

  /** @brief Selects the song. nullptr = none */
  void setFile(MIDIFile const * file);
  MIDIFile const * file() const        { return m_file; }

  void  play() override;
  void  pause() override;
  void  stop() override;
  void  seek(float seconds) override   { if (m_file) seekTick(m_file->tickAt(seconds)); }
  float position() const override      { return m_file ? m_file->seconds((uint32_t) m_tick) : 0; }
  float duration() const override      { return m_file ? m_file->seconds(m_file->lastTick()) : 0; }
  int   tracks() const override        { return SampleSynth::CHANNELS; }
  MixerStrip & strip(int track) override { return m_synth->strip(track); }
  void  render(int16_t * dest) override;

  /** @brief Changes the position. Programs and controllers are the ones that the song has there */
  void seekTick(uint32_t tick);

  /** @brief Current position */
  uint32_t tick() const                { return (uint32_t) m_tick; }

  /** @brief Repeats a part of the song. end = 0: no repetition */
  void setLoop(uint32_t start, uint32_t end) { m_loopStart = start; m_loopEnd = end > start ? end : 0; }
  uint32_t loopStart() const           { return m_loopStart; }
  uint32_t loopEnd() const             { return m_loopEnd; }

  /** @brief Jumps to a position at the end of the current bar (while playing), else at once */
  void jumpAtBar(uint32_t tick);

  /** @brief True while a jump is waiting for the end of the bar */
  bool isJumpPending() const           { return m_jumpAt != 0; }

  /** @brief Clicks on the beats */
  void setMetronome(bool value)        { m_metronome = value; }
  bool metronome() const               { return m_metronome; }

  /** @brief Number of bars counted before the start, 0 = none */
  void setCountIn(int bars)            { m_countIn = bars; }
  int  countIn() const                 { return m_countIn; }

  /** @brief Beat being counted before the start, from 1 */
  int  countInBeat() const             { return m_countBeat; }

  /** @brief Tempo now, in quarter notes per minute, with the speed applied */
  float tempo() const                  { return m_file ? 60e6f / m_tempo * m_speed : 0; }

private:

  void advance();
  void dispatch(MIDIFileEvent const & e);
  void click(bool strong);
  void addClick(float * dest);

  SampleSynth *    m_synth;
  MIDIFile const * m_file      = nullptr;
  int              m_index     = 0;          // next event
  double           m_tick      = 0;
  uint32_t         m_tempo     = 500000;
  uint32_t         m_loopStart = 0;
  uint32_t         m_loopEnd   = 0;
  uint32_t         m_jumpAt    = 0;
  uint32_t         m_jumpTo    = 0;
  bool             m_metronome = false;
  int              m_countIn   = 0;
  int              m_countBeat = 0;
  int              m_countLeft = 0;          // beats
  float            m_countTime = 0;          // samples to the next beat
  uint32_t         m_nextBeat  = 0;
  float            m_clickPhase = 0;
  float            m_clickStep  = 0;
  float            m_clickLevel = 0;
  PeakLimiter      m_limiter;
};


/**
 * @ingroup audio
 *
 * @brief A cell of a pattern of a MODPlayer
 */
struct MODCell {
  uint8_t  sample;     /**< 1..31, 0 = none */
  uint8_t  note;       /**< Semitones from C-0, 0xFF = none (C-2 of ProTracker = 24) */
  uint8_t  effect;
  uint8_t  parameter;
  uint16_t period;
};


/**
 * @ingroup audio
 *
 * @brief Plays Amiga modules (.mod): ProTracker, Soundtracker with 15 samples, and the variants with up to 32 channels
 *
 * Example:
 *
 *     MODPlayer player;
 *
 *     player.begin(32000);
 *     player.open("/SD/song.mod");
 *     player.play();
 */
class MODPlayer : public SongPlayer {

public:

  static constexpr int MAX_CHANNELS = 32;
  static constexpr int ROWS         = 64;

  MODPlayer() { }
  ~MODPlayer() { close(); }

  void begin(int sampleRate)           { m_sampleRate = sampleRate; }

  bool open(char const * filename);

  /** @brief Opens a module in memory: "data" must remain valid */
  bool open(uint8_t const * data, size_t size);

  void close();

  bool isOpen() const                  { return m_data != nullptr; }

  void  play() override;
  void  pause() override;
  void  stop() override;
  void  seek(float seconds) override;
  float position() const override      { return m_time; }
  float duration() const override      { return m_duration; }
  int   tracks() const override        { return m_channelsCount; }
  MixerStrip & strip(int track) override { return m_strips[track]; }
  void  render(int16_t * dest) override;

  char const * title() const           { return m_title; }

  int  ordersCount() const             { return m_ordersCount; }
  int  order() const                   { return m_order; }
  int  row() const                     { return m_row; }
  int  pattern(int order) const        { return m_data ? m_orders[order] : 0; }
  MODCell cell(int pattern, int row, int channel) const;

  /** @brief Goes to the first row of a position of the song */
  void setOrder(int order);

  /** @brief True to repeat the song forever */
  void setRepeat(bool value)           { m_repeat = value; }
  bool repeat() const                  { return m_repeat; }

  /** @brief Samples of the module: 31 or 15 */
  int  samplesCount() const            { return m_samplesCount; }
  char const * sampleName(int index) const { return m_samples[index].name; }

  /** @brief Last sample played by a channel, 0..30 (-1 = none) */
  int  channelSample(int channel) const { return m_channels[channel].sample; }

  /** @brief True when the song plays the sample "index" (0..30) */
  bool isSampleUsed(int index) const   { return (m_usedSamples >> index) & 1; }

  /** @brief Transposition in semitones. The drums don't change, see setDrumSamples() */
  void setTranspose(int semitones);

  /**
   * @brief Selects the samples not transposed: bit 0 = first sample
   *
   * A module doesn't tell which samples are drums: open() selects detectedDrumSamples().
   */
  void setDrumSamples(uint32_t mask)   { m_drumSamples = mask; }
  uint32_t drumSamples() const         { return m_drumSamples; }

  /**
   * @brief Samples that look like drums: by their name or, without a meaningful name, because they are short sounds
   *        without loop, always played at the same pitch
   */
  uint32_t detectedDrumSamples() const { return m_detectedDrums; }

  /**
   * @brief Reverb and chorus for the strips that ask for them (MixerStrip::reverb, MixerStrip::chorus)
   *
   * @param effects For example SampleSynth::effects(), when the synthesizer doesn't play. nullptr = no effects
   */
  void setEffects(SendEffects * effects) { m_effects = effects; }

  /** @brief Volume, 1 = 0 dB */
  void setVolume(float value)          { m_volume = value; }

  int  speedTicks() const              { return m_ticksPerRow; }
  int  tempoBPM() const                { return m_BPM; }

private:

  struct Sample {
    char           name[23];
    int8_t const * data;
    uint32_t       length;
    uint32_t       loopStart;
    uint32_t       loopLength;       // 0 = no loop
    int8_t         finetune;
    uint8_t        volume;
  };

  struct Channel {
    int      sample;                 // -1 = none
    int8_t   finetune;
    int      volume;
    int      period;                 // without the vibrato
    int      target;
    int      outPeriod;
    int      outVolume;
    uint8_t  portamento;
    uint8_t  vibratoSpeed, vibratoDepth, vibratoWave, vibratoPos;
    uint8_t  tremoloSpeed, tremoloDepth, tremoloWave, tremoloPos;
    uint8_t  offset;
    uint8_t  loopRow, loopCount;
    int      delayedPeriod;
    int8_t   nextSample;
    MODCell  cell;

    Sample const * playing;          // nullptr = silent
    uint32_t position;
    uint32_t fraction;               // 16 bits
    float    gain;
  };

  bool load();
  void findDrums();
  void restart();
  void tick();
  void startRow();
  void startNote(Channel & c, int period);
  void updateEffects(Channel & c);
  void moveSamples(int frames);
  void mix(float * dest, int offset, int frames);
  int  mixChannel(Channel & c, float target, float level, float * dest, int frames);
  uint32_t increment(Channel const & c) const;
  float samplesPerTick() const       { return m_sampleRate * 2.5f / m_BPM; }

  int             m_sampleRate   = 32000;
  uint8_t const * m_data         = nullptr;
  uint8_t *       m_allocated    = nullptr;
  size_t          m_size         = 0;
  uint8_t const * m_orders       = nullptr;
  uint8_t const * m_patterns     = nullptr;
  int             m_patternsCount = 0;
  int             m_ordersCount  = 0;
  int             m_samplesCount = 31;
  int             m_channelsCount = 4;
  char            m_title[21]    = "";
  Sample          m_samples[31];
  Channel         m_channels[MAX_CHANNELS];
  MixerStrip      m_strips[MAX_CHANNELS];
  int             m_minPeriod    = 113;
  int             m_maxPeriod    = 856;

  int             m_order        = 0;
  int             m_row          = 0;
  int             m_tickInRow    = 0;
  int             m_ticksPerRow  = 6;
  int             m_BPM          = 125;
  int             m_rowRepeat    = 0;       // EEx
  bool            m_repeating    = false;
  int             m_nextOrder    = -1;      // Bxx, Dxx
  int             m_nextRow      = -1;
  int             m_loopTo       = -1;      // E6x
  bool            m_atEnd        = false;
  float           m_left         = 0;       // samples to the next tick
  float           m_time         = 0;
  float           m_duration     = 0;
  bool            m_repeat       = false;
  float           m_ratio        = 1.0f;    // transposition
  uint32_t        m_usedSamples   = 0;      // a bit for each sample
  uint32_t        m_detectedDrums = 0;
  volatile uint32_t m_drumSamples = 0;
  float           m_volume       = 1.0f;
  uint8_t         m_visited[128 * ROWS / 8];
  SendEffects *   m_effects      = nullptr;
  PeakLimiter     m_limiter;
};


} // end of namespace
