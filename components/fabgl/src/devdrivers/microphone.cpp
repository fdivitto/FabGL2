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

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "fabutils.h"
#include "boards.h"
#include "microphone.h"
#include "soundgen.h"


#ifdef FABGL_EMULATED
  // FabGL Emulator (hal/src/mic.cpp)
  bool emu_micBegin(int sampleRate);
  int  emu_micRead(int16_t * samples, int count, int timeoutMS);
  void emu_micEnd();
#endif


namespace fabgl {


MicrophoneConfig MicrophoneConfig::board()
{
  #if FABGL_HAS_I2S_CODEC
  return Board::model() == BoardModel::FreenoveFNK0115 ? FreenoveFNK0115External() : FreenoveFNK0104();
  #else
  return MicrophoneConfig();
  #endif
}


Microphone::Microphone()
  : m_soundGenerator(nullptr),
    m_sampleRate(0),
    m_running(false)
#if FABGL_HAS_I2S_CODEC
    , m_channel(nullptr),
    m_ownChannel(false),
    m_shift(12)
#endif
{
}


Microphone::~Microphone()
{
  end();
}


#if defined(FABGL_EMULATED)


bool Microphone::begin(SoundGenerator * soundGenerator, MicrophoneConfig const & config)
{
  end();
  m_config         = config;
  m_soundGenerator = soundGenerator;
  m_sampleRate     = soundGenerator ? soundGenerator->sampleRate() : 16000;
  m_running        = emu_micBegin(m_sampleRate);
  return m_running;
}


void Microphone::end()
{
  if (m_running)
    emu_micEnd();
  m_running = false;
}


int Microphone::read(int16_t * samples, int count, int timeoutMS)
{
  return m_running ? emu_micRead(samples, count, timeoutMS) : 0;
}


void Microphone::setGain(int value)
{
  m_config.gain = value;
}


#elif FABGL_HAS_I2S_CODEC


bool Microphone::begin(SoundGenerator * soundGenerator, MicrophoneConfig const & config)
{
  end();
  m_config         = config;
  m_soundGenerator = soundGenerator;
  m_sampleRate     = soundGenerator ? soundGenerator->sampleRate() : 16000;

  if (config.type == MicrophoneType::Codec) {
    if (!soundGenerator || !soundGenerator->openInput() || !soundGenerator->codec() || !soundGenerator->codec()->beginInput(config.gain)) {
      ESP_LOGE("FabGL", "Microphone: the codec input is not available");
      return false;
    }
    m_channel    = soundGenerator->inputChannel();
    m_ownChannel = false;

  } else if (config.type == MicrophoneType::I2S) {
    i2s_chan_config_t chanConfig = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    chanConfig.dma_desc_num  = 6;
    chanConfig.dma_frame_num = 256;
    if (i2s_new_channel(&chanConfig, nullptr, &m_channel) != ESP_OK) {
      m_channel = nullptr;
      return false;
    }
    m_ownChannel = true;
    // 24 bit samples in 32 bit slots, left channel
    i2s_std_config_t stdConfig = { };
    stdConfig.clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG((uint32_t) m_sampleRate);
    stdConfig.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO);
    stdConfig.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
    stdConfig.gpio_cfg.mclk = GPIO_NUM_NC;
    stdConfig.gpio_cfg.bclk = (gpio_num_t) config.BCLK;
    stdConfig.gpio_cfg.ws   = (gpio_num_t) config.WS;
    stdConfig.gpio_cfg.dout = GPIO_NUM_NC;
    stdConfig.gpio_cfg.din  = (gpio_num_t) config.DIN;
    if (i2s_channel_init_std_mode(m_channel, &stdConfig) != ESP_OK || i2s_channel_enable(m_channel) != ESP_OK) {
      i2s_del_channel(m_channel);
      m_channel = nullptr;
      return false;
    }
    setGain(config.gain);

  } else
    return false;

  m_running = true;
  return true;
}


void Microphone::end()
{
  if (!m_running)
    return;
  m_running = false;
  if (m_ownChannel) {
    i2s_channel_disable(m_channel);
    i2s_del_channel(m_channel);
    // the pins can be used by something else (SD card)
    gpio_reset_pin((gpio_num_t) m_config.BCLK);
    gpio_reset_pin((gpio_num_t) m_config.WS);
    gpio_reset_pin((gpio_num_t) m_config.DIN);
  } else if (m_soundGenerator && m_soundGenerator->codec())
    m_soundGenerator->codec()->endInput();
  m_channel = nullptr;
}


int Microphone::read(int16_t * samples, int count, int timeoutMS)
{
  constexpr int FRAMES = 128;
  int32_t buf[FRAMES];
  int done = 0;
  while (m_running && done < count) {
    int    frames = imin(count - done, FRAMES);
    size_t size   = 0;
    // 32 bits per frame in both cases: a stereo pair of 16 bit samples (codec), or one 32 bit sample
    auto   err    = i2s_channel_read(m_channel, buf, frames * sizeof(int32_t), &size, pdMS_TO_TICKS(timeoutMS));
    int    got    = size / sizeof(int32_t);
    if (m_ownChannel) {
      for (int i = 0; i < got; ++i)
        samples[done + i] = iclamp(buf[i] >> m_shift, -32768, 32767);
    } else {
      auto src = (int16_t const *) buf;
      for (int i = 0; i < got; ++i)
        samples[done + i] = src[2 * i];
    }
    done += got;
    if (err != ESP_OK)
      break;
  }
  return done;
}


void Microphone::setGain(int value)
{
  m_config.gain = value;
  // 16 = the 16 high bits of the sample
  m_shift = 16 - iclamp((value * 9 + 50) / 100, 0, 9);
  if (m_running && !m_ownChannel && m_soundGenerator && m_soundGenerator->codec())
    m_soundGenerator->codec()->setInputGain(value);
}


#else


bool Microphone::begin(SoundGenerator * soundGenerator, MicrophoneConfig const & config) { return false; }

void Microphone::end() { }

int Microphone::read(int16_t * samples, int count, int timeoutMS) { return 0; }

void Microphone::setGain(int value) { }


#endif


} // namespace fabgl
