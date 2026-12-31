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
 * @brief This file contains the fabgl::AY38910 definition.
 */


#include <stdint.h>



namespace fabgl {


/**
 * @brief General Instrument AY-3-8910 / AY-3-8912 and Yamaha YM2149 programmable sound generator
 *
 * Three square wave channels, a noise generator and an envelope generator (ZX Spectrum 128K, Amstrad CPC, MSX, Atari ST...).
 * The emulated chip renders signed 16 bit mono samples at the given sample rate: the host calls render() up to the
 * time of each register write, so the changes made in the middle of a frame (sampled sounds) keep their timing.
 * Pure software: it runs on every target.
 *
 * @ingroup emulation
 *
 * Example:
 *
 *     fabgl::AY38910 ay;
 *     ay.setClock(1773450, 31250);     // ZX Spectrum 128K
 *     ay.write(7, 0b00111110);         // tone A only
 *     ay.write(0, 0xfe);               // tone A period (440 Hz)
 *     ay.write(8, 15);                 // volume A
 *     int16_t samples[624];
 *     ay.render(samples, 624);
 */
class AY38910 {

public:

  /** @brief Maximum amplitude of one channel (the sum of the three channels is at most 3 times this) */
  static constexpr int ChannelMax = 10000;

  /** @brief Chip to emulate */
  enum class Model {
    AY38910,   /**< AY-3-8910, AY-3-8912: envelope of 16 steps */
    YM2149,    /**< Yamaha YM2149 (Atari ST): envelope of 32 steps, different output levels */
  };

  AY38910();

  /**
   * @brief Selects the chip to emulate (default AY-3-8910)
   *
   * @param model Chip
   */
  void setModel(Model model);

  /**
   * @brief Sets the clock of the chip and the sample rate of render()
   *
   * @param clockHz Chip clock in Hertz (1773450 on the ZX Spectrum 128K, 1000000 on the Amstrad CPC)
   * @param sampleRate Samples per second produced by render()
   */
  void setClock(int clockHz, int sampleRate);

  /**
   * @brief Power on state: every register zero, channels silent
   */
  void reset();

  /**
   * @brief Selects the register used by writeData() and readData() (address latch)
   *
   * @param reg Register number (0..15). Higher values select no register
   */
  void selectRegister(int reg)                 { m_selected = reg; }

  /** @brief Returns the register selected by selectRegister() */
  int selectedRegister()                       { return m_selected; }

  /** @brief Writes the register selected by selectRegister() */
  void writeData(uint8_t value)                { write(m_selected, value); }

  /** @brief Reads the register selected by selectRegister() */
  uint8_t readData()                           { return read(m_selected); }

  /**
   * @brief Writes a register
   *
   * @param reg Register number (0..15)
   * @param value Value. Writing register 13 (envelope shape) restarts the envelope
   */
  void write(int reg, uint8_t value);

  /**
   * @brief Reads a register
   *
   * The unused bits of the registers read as zero, like on the real chip
   *
   * @param reg Register number (0..15)
   *
   * @return Register value (0xff for invalid registers)
   */
  uint8_t read(int reg);

  /**
   * @brief Renders samples
   *
   * @param buffer Where to write (or add) the samples: mono, signed, 0..3*ChannelMax
   * @param count Number of samples
   * @param add If true the samples are added to the buffer content, otherwise they replace it
   */
  void render(int16_t * buffer, int count, bool add = false);

private:

  void updateIncrements();
  void restartEnvelope();
  void stepEnvelope();


  uint8_t  m_reg[16];
  int      m_selected;

  Model    m_model;
  int      m_clock;
  int      m_sampleRate;

  // tone generators (16.16 fixed point counters, in output toggles)
  uint32_t m_toneIncr;                         // per sample
  uint32_t m_toneCount[3];
  uint8_t  m_toneOut[3];

  // noise generator
  uint32_t m_noiseIncr;
  uint32_t m_noiseCount;
  uint32_t m_rng;

  // envelope generator
  uint32_t m_envIncr;
  uint32_t m_envCount;
  int      m_envLast;                          // last step of the envelope: 15 or 31
  int      m_envStep;
  bool     m_envAttack;
  bool     m_envHolding;
  int      m_envValue;

  int16_t  m_amp[16];                          // of the volume registers
  int16_t  m_envAmp[32];                       // of the envelope
};



} // namespace fabgl
