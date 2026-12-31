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
 * @brief This file contains fabgl::SampleSynth (multitimbral synthesizer that plays the instruments of a SoundFont),
 *        fabgl::MixerStrip and fabgl::StreamGenerator
 */


#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "devdrivers/soundgen.h"
#include "devdrivers/soundfont.h"


namespace fabgl {


/** \ingroup Enumerations
 * @brief Kind of a TrackFilter
 */
enum class TrackFilterType : uint8_t {
  Off,         /**< No filter */
  LowPass,     /**< Removes the high frequencies */
  HighPass,    /**< Removes the low frequencies */
};


/**
 * @ingroup audio
 *
 * @brief Resonant filter of a track (12 dB for octave), see MixerStrip
 *
 * The values can be changed at any time by another task: the sound follows them without clicks.
 */
class TrackFilter {

public:

  /**
   * @brief Selects the filter
   *
   * @param type Kind of filter
   * @param frequency Cutoff frequency in Hertz
   * @param Q Resonance: 0.707 = none, 8 = strong
   */
  void set(TrackFilterType type, float frequency = 1000, float Q = 0.707f);

  TrackFilterType type() const { return m_type; }
  float frequency() const      { return m_frequency; }
  float Q() const              { return m_Q; }

  // used by the players
  bool active() const          { return m_type != TrackFilterType::Off || m_wet > 0; }
  bool ringing() const         { return m_ringing && active(); }        // there is still sound, also without input
  void process(float * samples, int count, int sampleRate);

private:

  void update(int sampleRate);

  volatile TrackFilterType m_type = TrackFilterType::Off;
  volatile float  m_frequency = 1000;
  volatile float  m_Q         = 0.707f;

  TrackFilterType m_current   = TrackFilterType::Off;    // the one in use: a change passes through the sound without filter
  bool            m_ringing   = false;
  float           m_wet       = 0;                       // 0..1
  float           m_log       = 0;                       // frequency (log2) and resonance in use
  float           m_res       = 0;
  float           m_k = 0, m_a1 = 0, m_a2 = 0, m_a3 = 0;
  float           m_z1 = 0, m_z2 = 0;
};


/**
 * @ingroup audio
 *
 * @brief Volume, mute, solo, level and effects of a track (used by SampleSynth and MODPlayer)
 *
 * The values can be changed at any time by another task: the players follow them without clicks.
 */
struct MixerStrip {
  volatile float gain  = 1.0f;     /**< Volume, 1 = 0 dB */
  volatile bool  mute  = false;    /**< Silences the track */
  volatile bool  solo  = false;    /**< When at least a track has it, only the tracks with "solo" are heard */
  volatile float level = 0;        /**< Peak level since the last takeLevel(), 1 = full scale */
  volatile int8_t reverb = -1;     /**< Amount sent to the reverb, 0..127. -1 = as asked by the song (nothing in the modules) */
  volatile int8_t chorus = -1;     /**< Amount sent to the chorus, 0..127. -1 = as asked by the song (nothing in the modules) */
  TrackFilter    filter;           /**< Filter, before the volume and the effects */

  /** @brief Gets the peak level and restarts the measure */
  float takeLevel()
  {
    float r = level;
    level = 0;
    return r;
  }

  // used by the players
  float current = 1.0f;
  float target(bool anySolo) const { return mute || (anySolo && !solo) ? 0.0f : gain; }
};


/** @brief True when at least a track has the solo */
inline bool anySolo(MixerStrip const * strips, int count)
{
  for (int i = 0; i < count; ++i)
    if (strips[i].solo)
      return true;
  return false;
}


/**
 * @ingroup audio
 *
 * @brief Prevents the clipping of a mix: lowers the volume at once when the peaks exceed the full scale, and raises it slowly
 */
class PeakLimiter {
public:
  /** @brief Limits a block and converts it to 16 bit */
  void process(float const * src, int16_t * dest, int count);
  /** @brief Current gain, 1 = not limiting */
  float gain() const { return m_gain; }
private:
  float m_gain = 1.0f;
};


/**
 * @ingroup audio
 *
 * @brief Reverb and chorus shared by the tracks: each one sends a part of its sound
 *
 * SampleSynth has its own one (SampleSynth::effects()), that can be lent to a MODPlayer when they don't play together.
 */
class SendEffects {

public:

  /** @brief Samples made at a time */
  static constexpr int BLOCK = 64;

  SendEffects() { }
  ~SendEffects() { end(); }

  /**
   * @brief Allocates the delay lines, in internal RAM (about 0.7 KB for each kHz)
   *
   * @return False when there isn't enough memory
   */
  bool begin(int sampleRate);

  void end();

  /** @brief Amount of reverb and chorus of all the tracks, 1 = normal, 0 = off */
  void setReverb(float value)  { m_reverbAmount = value; }
  void setChorus(float value)  { m_chorusAmount = value; }

  /**
   * @brief Adds the sound of a track to the ones to process
   *
   * @param samples Sound of the track
   * @param reverb Amount for the reverb, 0..127
   * @param chorus Amount for the chorus, 0..127
   * @param offset Position in the block
   * @param count Number of samples
   */
  void send(float const * samples, int reverb, int chorus, int offset = 0, int count = BLOCK);

  /** @brief Adds the effects of the block to "dest", and starts another block */
  void process(float * dest);

private:

  static constexpr int COMBS     = 6;
  static constexpr int ALLPASSES = 3;
  static constexpr int CHORUS    = 1024;

  struct Line {
    float * data;
    int     size;
    int     pos;
    float   low;
  };

  void processReverb(float * out);
  void processChorus(float * out);

  int     m_sampleRate   = 0;
  float   m_reverbAmount = 1.0f;
  float   m_chorusAmount = 1.0f;
  float * m_memory       = nullptr;
  float   m_reverbIn[BLOCK];
  float   m_chorusIn[BLOCK];
  bool    m_used         = false;
  int     m_silence      = 0;          // blocks without input
  Line    m_comb[COMBS];
  Line    m_allpass[ALLPASSES];
  float * m_chorus       = nullptr;
  int     m_chorusPos    = 0;
  float   m_chorusPhase  = 0;
  float   m_chorusStep   = 0;
};


/**
 * @ingroup audio
 *
 * @brief Multitimbral synthesizer: plays the instruments of a SoundFont, driven by MIDI messages
 *
 * 16 MIDI channels, each one with its own strip of the mixer (volume, mute, solo, level, filter, effects) after the MIDI volume;
 * volume and modulation envelopes, two LFO, resonant low pass filter for each voice, exclusive classes, reverb and chorus.
 *
 * It isn't connected to the sound output: render() makes blocks of samples, for example in a task that writes to a
 * fabgl::StreamGenerator. It uses the FPU: render() can't be called by an interrupt. The methods aren't thread safe
 * (except the ones of the strips): the same task calls them, or a mutex protects them.
 *
 * Example:
 *
 *     SoundFont   bank;
 *     SampleSynth synth;
 *
 *     bank.open("/SD/bank.sf2");
 *     synth.begin(32000, 32);
 *     synth.setFont(&bank);
 *     synth.programChange(0, 48);      // strings
 *     synth.noteOn(0, 60, 100);
 *     int16_t samples[SampleSynth::BLOCK];
 *     synth.render(samples);
 */
class SampleSynth {

public:

  /** @brief Samples made by render() */
  static constexpr int BLOCK    = 64;

  static constexpr int CHANNELS = 16;

  SampleSynth();
  ~SampleSynth();

  /**
   * @brief Allocates voices and effects
   *
   * @param sampleRate Sample rate in Hertz
   * @param voices Maximum number of voices
   *
   * @return False when there isn't enough memory
   */
  bool begin(int sampleRate, int voices);

  void end();

  int sampleRate() const         { return m_sampleRate; }

  /**
   * @brief Selects the banks. Stops the notes
   *
   * @param font Main bank
   * @param fallback Used when the main one doesn't have an instrument, or its samples aren't loaded. Can be nullptr
   */
  void setFont(SoundFont * font, SoundFont * fallback = nullptr);

  /** @brief Sends a MIDI message (channel messages only) */
  void message(uint8_t status, uint8_t data1, uint8_t data2);

  /** @brief Sends a system exclusive message (without F0). GM / GS / XG resets, GS drum parts and master volume are recognized */
  void sysEx(uint8_t const * data, int size);

  void noteOn(int channel, int key, int velocity);
  void noteOff(int channel, int key);
  void programChange(int channel, int program);
  void controlChange(int channel, int control, int value);

  /** @brief Pitch bend, 0..16383 (8192 = center) */
  void pitchBend(int channel, int value);

  /** @brief Releases the notes of a channel (-1 = every channel) */
  void allNotesOff(int channel = -1);

  /** @brief Stops every sound at once (with a fade of 2 milliseconds) */
  void allSoundsOff();

  /** @brief Controllers, programs and tuning at their initial value. The mixer doesn't change */
  void reset();

  /** @brief Transposition in semitones, applied to the next notes (not to the drums) */
  void setTranspose(int semitones)  { m_transpose = semitones; }
  int  transpose() const            { return m_transpose; }

  /** @brief Program used in place of the ones selected by the messages. -1 = none */
  void setProgramOverride(int channel, int program);
  int  programOverride(int channel) const { return m_channels[channel].override; }

  /** @brief Program in use */
  int  program(int channel) const   { auto & c = m_channels[channel]; return c.override >= 0 ? c.override : c.program; }

  bool isDrums(int channel) const   { return m_channels[channel].drums; }

  /**
   * @brief Finds the preset for a program, as noteOn() does
   *
   * @param font The bank
   * @param drums True for a drum kit
   * @param bank MIDI bank
   * @param program MIDI program
   *
   * @return The preset with this bank, or the one of the General MIDI bank, or -1
   */
  static int choosePreset(SoundFont * font, bool drums, int bank, int program);

  /** @brief Strip of the mixer of a channel */
  MixerStrip & strip(int channel)   { return m_strips[channel]; }

  /** @brief Master volume, 1 = 0 dB */
  void setVolume(float value)       { m_volume = value; }

  /** @brief Amount of reverb and chorus, 1 = as asked by the MIDI messages, 0 = off */
  void setReverb(float value)       { m_effects.setReverb(value); }
  void setChorus(float value)       { m_effects.setChorus(value); }

  /** @brief Reverb and chorus */
  SendEffects & effects()           { return m_effects; }

  /** @brief Amounts asked by the MIDI messages, 0..127. The ones of the strip replace them */
  int  reverbSend(int channel) const { return m_channels[channel].reverb; }
  int  chorusSend(int channel) const { return m_channels[channel].chorus; }

  /** @brief Changes the maximum number of voices, up to the one given to begin() */
  void setMaxVoices(int value)      { m_maxVoices = value < m_voicesCount ? value : m_voicesCount; }

  /** @brief Voices playing now */
  int  activeVoices() const         { return m_active; }

  /** @brief Voices of a channel playing now (released notes included) */
  int  activeVoices(int channel) const { return m_channels[channel].voices; }

  /**
   * @brief Makes the next BLOCK samples
   *
   * @param dest Receives BLOCK samples
   */
  void render(int16_t * dest);

  /** @brief Makes the next BLOCK samples without the final limiter, 1 = full scale */
  void render(float * dest);

private:

  struct Channel {
    uint8_t  program;
    int8_t   override;
    uint8_t  bank;
    uint8_t  volume;
    uint8_t  expression;
    uint8_t  modulation;
    uint8_t  reverb;
    uint8_t  chorus;
    bool     drums;
    bool     sustain;
    uint8_t  rpn[2];         // selected parameter (127, 127 = none)
    float    bend;           // -1..1
    float    bendRange;      // semitones
    float    tune;           // semitones
    int      voices;
    float    gain;           // volume * expression, from the messages
    float    currentGain;
  };

  enum Stage : uint8_t { Delay, Attack, Hold, Decay, Sustain, Release, Off };

  struct Voice {
    SFSample const * sample;
    uint8_t  channel;
    uint8_t  key;
    uint8_t  exclusive;
    uint8_t  loop;           // 0 = no, 1 = always, 3 = until the release
    bool     active;
    bool     held;           // key released, but the pedal is down
    bool     killed;
    Stage    stage;          // volume envelope
    Stage    modStage;
    uint32_t order;

    uint32_t position;
    uint32_t fraction;       // 16 bits
    uint32_t end;
    uint32_t loopStart;
    uint32_t loopEnd;

    float    pitch;          // semitones relative to the original speed, without the modulations
    float    baseRatio;      // sample rate ratio
    float    lastPitch;
    uint32_t increment;      // 16.16

    float    loopLevel;      // decay of the loop: attenuation in dB
    float    amplitude;
    float    lastGain;

    // volume envelope: attack is linear, the other stages in dB
    float    level;          // attack: 0..1. Then attenuation in dB
    int32_t  delay;          // samples
    float    attackStep;     // for each block
    int32_t  hold;
    float    decayStep;
    float    sustain;
    float    releaseStep;

    float    modLevel;
    int32_t  modDelay;
    float    modAttackStep;
    int32_t  modHold;
    float    modDecayStep;
    float    modSustain;
    float    modReleaseStep;

    float    modLFOPhase, modLFOStep;
    float    vibLFOPhase, vibLFOStep;
    int32_t  modLFODelay, vibLFODelay;

    float    modLFOToPitch, vibLFOToPitch, modEnvToPitch;      // semitones
    float    modLFOToFilter, modEnvToFilter, modLFOToVolume;   // cents, dB

    bool     filter;
    float    cutoff;         // cents
    float    lastCutoff;
    float    q;
    float    b0, b1, a1, a2;
    float    z1, z2;
  };

  void  startVoice(int channel, int key, SFRegion const & region);
  void  releaseVoice(Voice & v);
  void  resetChannel(Channel & c, int index);
  void  updateGain(Channel & c);
  float timeToStep(int timecents, float range);
  bool  renderVoice(Voice & v, float * dest);
  int   fetch(Voice & v, int count);
  void  setFilter(Voice & v, float cents);

  int            m_sampleRate   = 0;
  Voice *        m_voices       = nullptr;
  int            m_voicesCount  = 0;       // without the ones kept for the fades
  int            m_maxVoices    = 0;
  int            m_active       = 0;
  uint32_t       m_order        = 0;
  SoundFont *    m_font         = nullptr;
  SoundFont *    m_fallback     = nullptr;
  Channel        m_channels[CHANNELS];
  MixerStrip     m_strips[CHANNELS];
  int            m_transpose    = 0;
  float          m_volume       = 1.0f;
  float          m_midiVolume   = 1.0f;
  SendEffects    m_effects;
  int16_t *      m_buffer       = nullptr;
  PeakLimiter    m_limiter;
};


/**
 * @ingroup audio
 *
 * @brief Channel of the SoundGenerator that plays the samples written by a task
 *
 * The task that makes the samples calls write(), that waits until there is room: the sound output gives the time.
 *
 * Example:
 *
 *     StreamGenerator stream;
 *
 *     stream.begin(1024);
 *     soundGenerator.attach(&stream);
 *     stream.enable(true);
 *     soundGenerator.play(true);
 *     while (true) {
 *       synth.render(samples);
 *       stream.write(samples, SampleSynth::BLOCK);
 *     }
 */
class StreamGenerator : public WaveformGenerator {

public:

  ~StreamGenerator();

  /**
   * @brief Allocates the queue
   *
   * @param samples Size of the queue (a power of two): the delay between write() and the sound
   */
  bool begin(int samples);

  /** @brief Writes some samples, waiting for the room. Only one task can call it */
  void write(int16_t const * samples, int count);

  /** @brief Samples in the queue */
  int queued() const        { return m_written - m_read; }

  /** @brief Samples missed since the last call: the writer was late */
  uint32_t takeUnderruns()  { auto r = m_underruns; m_underruns = 0; return r; }

  void setFrequency(int value) { }
  int getSample();
  int getSample16();

private:

  int16_t *             m_queue     = nullptr;
  uint32_t              m_mask      = 0;
  volatile uint32_t     m_written   = 0;
  volatile uint32_t     m_read      = 0;
  volatile uint32_t     m_underruns = 0;
};


} // end of namespace
