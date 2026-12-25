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
 * @brief This file contains fabgl::Microphone: sound input
 */


#include <stdint.h>

#include "fabglconf.h"

#if FABGL_HAS_I2S_CODEC
  #include "driver/i2s_std.h"
#endif


namespace fabgl {


class SoundGenerator;


/** \ingroup Enumerations
 * @brief Kind of microphone of fabgl::MicrophoneConfig
 */
enum class MicrophoneType {
  None,     /**< No microphone */
  Codec,    /**< Microphone connected to the audio codec used by SoundGenerator (SoundI2SConfig) */
  I2S,      /**< I2S digital microphone (INMP441, ICS-43434, SPH0645...) with its own pins */
};


/**
 * @brief Pins and gain of the microphone
 *
 * @ingroup audio
 */
struct MicrophoneConfig {
  MicrophoneType type = MicrophoneType::None;   /**< Kind of microphone */
  int            BCLK = -1;                     /**< Bit clock GPIO (MicrophoneType::I2S) */
  int            WS   = -1;                     /**< Word select GPIO (MicrophoneType::I2S) */
  int            DIN  = -1;                     /**< Data GPIO (MicrophoneType::I2S) */
  int            gain = 60;                     /**< Gain, 0 to 100 (see Microphone::setGain()) */

  /** @brief Freenove ESP32-S3 Display (FNK0104): built-in microphone, connected to the ES8311 codec */
  static MicrophoneConfig FreenoveFNK0104() {
    MicrophoneConfig c;
    c.type = MicrophoneType::Codec;
    c.gain = 100;       // a loud piano is still far from the maximum level
    return c;
  }

  /**
   * @brief Freenove ESP32-S3 Display (FNK0115): this board has NO microphone. These are the pins for an external I2S
   * microphone on the connector P3 (IO19, IO11, IO12, IO13): BCLK (SCK) 12, WS 11, data (SD) 13, L/R to GND, 3.3 V from
   * the connector P5 or P6. They are the pins of the SD card slot: leave it empty
   */
  static MicrophoneConfig FreenoveFNK0115External() {
    MicrophoneConfig c;
    c.type = MicrophoneType::I2S;
    c.BCLK = 12; c.WS = 11; c.DIN = 13;
    return c;
  }

  /** @brief Default configuration of the board (see fabgl::Board) */
  static MicrophoneConfig board();
};


/**
 * @brief Sound input: microphone of the board, or I2S microphone
 *
 * - Freenove FNK0104: the microphone is connected to the ES8311 codec, which shares the I2S clocks with the sound
 *   output. begin() starts the SoundGenerator with the input enabled: call it before the first SoundGenerator::play().
 * - boards with an I2S microphone: MicrophoneConfig with its pins.
 * - FabGL Emulator: the microphone of the Mac (or the file named by the environment variable FABGL_EMU_MIC).
 *
 * Available on ESP32-S3 and in the FabGL Emulator: begin() fails on ESP32.
 *
 * Example:
 *
 *     fabgl::SoundGenerator soundGenerator(16000);
 *     fabgl::Microphone     microphone;
 *
 *     microphone.begin(&soundGenerator);
 *     int16_t buf[256];
 *     int count = microphone.read(buf, 256);
 *
 * @ingroup audio
 */
class Microphone {

public:

  Microphone();

  ~Microphone();

  /**
   * @brief Starts the microphone
   *
   * @param soundGenerator Sound output. The samples have its sample rate. Required by the microphone of a codec
   * @param config Kind of microphone and pins
   *
   * @return False when there is no microphone
   */
  bool begin(SoundGenerator * soundGenerator, MicrophoneConfig const & config = MicrophoneConfig::board());

  /**
   * @brief Stops the microphone
   */
  void end();

  /**
   * @brief Reads samples, waiting until they are available
   *
   * @param samples Destination (mono, 16 bit)
   * @param count Number of samples
   * @param timeoutMS Maximum time to wait
   *
   * @return Number of samples read
   */
  int read(int16_t * samples, int count, int timeoutMS = 200);

  /**
   * @brief Sets the gain
   *
   * @param value 0 to 100, 72 dB in 6 dB steps. Ignored by the FabGL Emulator
   */
  void setGain(int value);

  /** @brief Sample rate of the samples (the one of the SoundGenerator) */
  int sampleRate() const { return m_sampleRate; }

private:

  MicrophoneConfig  m_config;
  SoundGenerator *  m_soundGenerator;
  int               m_sampleRate;
  bool              m_running;
#if FABGL_HAS_I2S_CODEC
  i2s_chan_handle_t m_channel;
  bool              m_ownChannel;
  int               m_shift;       // I2S microphone: right shift of the 32 bit samples
#endif

};


} // namespace fabgl
