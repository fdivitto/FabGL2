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
 * @brief This file contains the fabgl::ES8311 audio codec driver
 */


#include <stdint.h>

#include "fabglconf.h"
#include "comdrivers/tsi2c.h"


namespace fabgl {


/**
 * @brief Everest Semiconductor ES8311 mono audio codec (I2C control, I2S audio)
 *
 * Only the playback path is configured: I2S slave, 16 bit Philips format, MCLK = 256 x sample rate on the MCLK pin.
 * SoundGenerator uses it when the I2S output names a codec (see SoundI2SConfig): applications don't need to use this
 * class directly.
 *
 * Example:
 *
 *     fabgl::I2C i2c;
 *     i2c.begin(GPIO_NUM_16, GPIO_NUM_15);
 *     fabgl::ES8311 codec;
 *     codec.begin(&i2c);      // the I2S MCLK must already run
 *     codec.setVolume(80);
 *
 * @ingroup audio
 */
class ES8311 {

public:

  /** @brief Default I2C address (CE pin low) */
  static constexpr int DEFAULT_ADDRESS = 0x18;

  ES8311();

  /**
   * @brief Initializes the codec for playback
   *
   * @param i2c Initialized I2C bus
   * @param address I2C address (0x18 with CE low, 0x19 with CE high)
   *
   * @return True when the codec answers and has been configured
   */
  bool begin(I2C * i2c, int address = DEFAULT_ADDRESS);

  /**
   * @brief Powers down the DAC
   */
  void end();

  /**
   * @brief Sets the DAC volume
   *
   * @param value Volume, 0 (mute) to 100 (0 dB, full scale). Each step below 100 is 0.5 dB
   */
  void setVolume(int value);

  /**
   * @brief Mutes or unmutes the DAC
   *
   * @param value True to mute
   */
  void mute(bool value);

  /** @brief Reads a register (-1 on error) */
  int readReg(int reg);

  /** @brief Writes a register */
  bool writeReg(int reg, int value);

private:

  I2C * m_i2c;
  int   m_address;

};


} // namespace fabgl
