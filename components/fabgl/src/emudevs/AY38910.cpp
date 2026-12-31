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


#include <string.h>

#include "AY38910.h"



namespace fabgl {


// output level of the 16 volume steps (logarithmic, about 3 dB per step), measured on a real AY-3-8912
static const uint16_t AYLevels[16] = {
  0x0000, 0x0385, 0x053d, 0x0770, 0x0ad7, 0x0fd5, 0x15b0, 0x230c,
  0x2b4c, 0x43c1, 0x5a4b, 0x732f, 0x9204, 0xaff1, 0xd921, 0xffff,
};

// YM2149: 32 steps of 1.5 dB, a volume register selects the odd ones
static const uint16_t YMLevels[32] = {
  0x0000, 0x0171, 0x01b6, 0x0209, 0x026b, 0x02df, 0x036a, 0x040f,
  0x04d2, 0x05bb, 0x06d0, 0x0818, 0x099f, 0x0b6f, 0x0d97, 0x1027,
  0x1332, 0x16d1, 0x1b1e, 0x203a, 0x264e, 0x2d86, 0x361b, 0x404e,
  0x4c6d, 0x5ad5, 0x6bf4, 0x804d, 0x987d, 0xb53b, 0xd765, 0xffff
};

// bits of the registers that exist (the others read as zero)
static const uint8_t AYRegMask[16] = {
  0xff, 0x0f, 0xff, 0x0f, 0xff, 0x0f, 0x1f, 0xff,
  0x1f, 0x1f, 0x1f, 0xff, 0xff, 0x0f, 0xff, 0xff,
};


AY38910::AY38910()
  : m_selected(0),
    m_model(Model::AY38910),
    m_clock(1773450),
    m_sampleRate(31250)
{
  setModel(Model::AY38910);
  reset();
}


void AY38910::setModel(Model model)
{
  bool YM   = model == Model::YM2149;
  m_model   = model;
  m_envLast = YM ? 31 : 15;
  for (int i = 0; i < 16; ++i)
    m_amp[i] = (int) (YM ? YMLevels[i ? i * 2 + 1 : 0] : AYLevels[i]) * ChannelMax / 0xffff;
  for (int i = 0; i <= m_envLast; ++i)
    m_envAmp[i] = (int) (YM ? YMLevels[i] : AYLevels[i]) * ChannelMax / 0xffff;
  updateIncrements();
  restartEnvelope();
}


void AY38910::setClock(int clockHz, int sampleRate)
{
  m_clock      = clockHz;
  m_sampleRate = sampleRate;
  updateIncrements();
}


void AY38910::updateIncrements()
{
  // tone output toggles every 8 * period clocks (frequency = clock / (16 * period)), the noise shift register is
  // clocked every 16 * period clocks, a cycle of the envelope (16 or 32 steps) takes 256 * period clocks
  m_toneIncr  = (uint32_t) (((uint64_t) m_clock << 16) / (8 * (uint64_t) m_sampleRate));
  m_noiseIncr = (uint32_t) (((uint64_t) m_clock << 16) / (16 * (uint64_t) m_sampleRate));
  m_envIncr   = (uint32_t) (((uint64_t) m_clock << 16) * (m_envLast + 1) / (256 * (uint64_t) m_sampleRate));
}


void AY38910::reset()
{
  memset(m_reg, 0, sizeof(m_reg));
  m_reg[7] = 0xff;     // mixer: everything off (the BIOS of every machine sets it anyway)
  for (int i = 0; i < 3; ++i) {
    m_toneCount[i] = 0;
    m_toneOut[i]   = 0;
  }
  m_noiseCount = 0;
  m_rng        = 1;
  m_envCount   = 0;
  restartEnvelope();
}


void AY38910::write(int reg, uint8_t value)
{
  if (reg < 0 || reg > 15)
    return;
  m_reg[reg] = value & AYRegMask[reg];
  if (reg == 13)
    restartEnvelope();
}


uint8_t AY38910::read(int reg)
{
  if (reg < 0 || reg > 15)
    return 0xff;
  return m_reg[reg];
}


void AY38910::restartEnvelope()
{
  m_envCount   = 0;
  m_envStep    = 0;
  m_envAttack  = (m_reg[13] & 0x04) != 0;
  m_envHolding = false;
  m_envValue   = m_envAttack ? 0 : m_envLast;
}


// one of the 16 or 32 steps of the envelope
void AY38910::stepEnvelope()
{
  if (m_envHolding)
    return;
  if (++m_envStep > m_envLast) {
    int shape = m_reg[13];
    if ((shape & 0x08) == 0) {
      // single cycle, then zero
      m_envHolding = true;
      m_envValue   = 0;
      return;
    }
    if (shape & 0x01) {
      // hold: the final level, inverted when alternate is set
      m_envHolding = true;
      m_envValue   = (m_envAttack != ((shape & 0x02) != 0)) ? m_envLast : 0;
      return;
    }
    if (shape & 0x02)
      m_envAttack = !m_envAttack;
    m_envStep = 0;
  }
  m_envValue = m_envAttack ? m_envStep : m_envLast - m_envStep;
}


void AY38910::render(int16_t * buffer, int count, bool add)
{
  uint8_t const mixer = m_reg[7];

  for (int i = 0; i < count; ++i) {

    // noise: 17 bit LFSR
    uint32_t noisePeriod = (m_reg[6] ? m_reg[6] : 1) << 16;
    m_noiseCount += m_noiseIncr;
    if (m_noiseCount >= noisePeriod) {
      int steps = m_noiseCount / noisePeriod;
      m_noiseCount -= steps * noisePeriod;
      while (steps--)
        m_rng = (m_rng >> 1) | (((m_rng ^ (m_rng >> 3)) & 1) << 16);
    }
    int noiseOut = m_rng & 1;

    // envelope
    if (!m_envHolding) {
      uint32_t envPeriod = m_reg[11] | (m_reg[12] << 8);
      envPeriod = (envPeriod ? envPeriod : 1) << 16;
      m_envCount += m_envIncr;
      if (m_envCount >= envPeriod) {
        int steps = m_envCount / envPeriod;
        m_envCount -= steps * envPeriod;
        while (steps--)
          stepEnvelope();
      }
    }

    int sum = 0;
    for (int ch = 0; ch < 3; ++ch) {
      // the tone counter runs also while the channel is silent (keeps the phase when noise or volume gate it)
      uint32_t tonePeriod = m_reg[ch * 2] | (m_reg[ch * 2 + 1] << 8);
      tonePeriod = (tonePeriod ? tonePeriod : 1) << 16;
      bool ultrasonic = tonePeriod <= m_toneIncr;
      if (!ultrasonic) {
        m_toneCount[ch] += m_toneIncr;
        if (m_toneCount[ch] >= tonePeriod) {
          int toggles = m_toneCount[ch] / tonePeriod;
          m_toneCount[ch] -= toggles * tonePeriod;
          m_toneOut[ch] ^= toggles & 1;
        }
      }
      bool toneOn  = (mixer & (0x01 << ch)) == 0;
      bool noiseOn = (mixer & (0x08 << ch)) == 0;
      if (noiseOn && !noiseOut)
        continue;
      int volReg = m_reg[8 + ch];
      int amp    = (volReg & 0x10) ? m_envAmp[m_envValue] : m_amp[volReg & 0x0f];
      if (!toneOn)
        sum += amp;
      else if (ultrasonic)
        sum += amp / 2;     // above half the sample rate: the average level
      else if (m_toneOut[ch])
        sum += amp;
    }

    if (add)
      buffer[i] += sum;
    else
      buffer[i] = sum;
  }
}



} // namespace fabgl
