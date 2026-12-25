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




#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"
#include "freertos/task.h"

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

#include "fabglconf.h"
#include "esp_private/periph_ctrl.h"
#include "soc/rtc.h"
#include "esp_log.h"
#if FABGL_HAS_DAC
  #include "soc/i2s_reg.h"
  #include <soc/sens_reg.h>
#endif
#include "driver/sdm.h"


#include "soundgen.h"
#include "boards.h"


#pragma GCC optimize ("O2")


namespace fabgl {



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SineWaveformGenerator


static const int8_t sinTable[257] = {
   0,    3,    6,    9,   12,   16,   19,   22,   25,   28,   31,   34,   37,   40,   43,   46,
  49,   51,   54,   57,   60,   63,   65,   68,   71,   73,   76,   78,   81,   83,   85,   88,
  90,   92,   94,   96,   98,  100,  102,  104,  106,  107,  109,  111,  112,  113,  115,  116,
 117,  118,  120,  121,  122,  122,  123,  124,  125,  125,  126,  126,  126,  127,  127,  127,
 127,  127,  127,  127,  126,  126,  126,  125,  125,  124,  123,  122,  122,  121,  120,  118,
 117,  116,  115,  113,  112,  111,  109,  107,  106,  104,  102,  100,   98,   96,   94,   92,
  90,   88,   85,   83,   81,   78,   76,   73,   71,   68,   65,   63,   60,   57,   54,   51,
  49,   46,   43,   40,   37,   34,   31,   28,   25,   22,   19,   16,   12,    9,    6,    3,
   0,   -3,   -6,   -9,  -12,  -16,  -19,  -22,  -25,  -28,  -31,  -34,  -37,  -40,  -43,  -46,
 -49,  -51,  -54,  -57,  -60,  -63,  -65,  -68,  -71,  -73,  -76,  -78,  -81,  -83,  -85,  -88,
 -90,  -92,  -94,  -96,  -98, -100, -102, -104, -106, -107, -109, -111, -112, -113, -115, -116,
-117, -118, -120, -121, -122, -122, -123, -124, -125, -125, -126, -126, -126, -127, -127, -127,
-127, -127, -127, -127, -126, -126, -126, -125, -125, -124, -123, -122, -122, -121, -120, -118,
-117, -116, -115, -113, -112, -111, -109, -107, -106, -104, -102, -100,  -98,  -96,  -94,  -92,
 -90,  -88,  -85,  -83,  -81,  -78,  -76,  -73,  -71,  -68,  -65,  -63,  -60,  -57,  -54,  -51,
 -49,  -46,  -43,  -40,  -37,  -34,  -31,  -28,  -25,  -22,  -19,  -16,  -12,   -9,   -6,   -3,
   0,
};


SineWaveformGenerator::SineWaveformGenerator()
 : m_phaseInc(0),
   m_phaseAcc(0),
   m_frequency(0),
   m_lastSample(0)
{
}


void SineWaveformGenerator::setFrequency(int value) {
  if (m_frequency != value) {
    m_frequency = value;
    m_phaseInc = (((uint32_t)m_frequency * 256) << 11) / sampleRate();
  }
}


int SineWaveformGenerator::getSample() {
  if (m_frequency == 0 || duration() == 0) {
    if (m_lastSample > 0)
      --m_lastSample;
    else if (m_lastSample < 0)
      ++m_lastSample;
    else
      m_phaseAcc = 0;
    return m_lastSample;
  }

  // get sample  (-128...+127)
  uint32_t index = m_phaseAcc >> 11;
  int sample = sinTable[index];

  // process volume
  sample = sample * volume() / 127;

  m_lastSample = sample;

  m_phaseAcc = (m_phaseAcc + m_phaseInc) & 0x7ffff;

  decDuration();

  return sample;
}


// SineWaveformGenerator
////////////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SquareWaveformGenerator


SquareWaveformGenerator::SquareWaveformGenerator()
  : m_phaseInc(0),
    m_phaseAcc(0),
    m_frequency(0),
    m_lastSample(0),
    m_dutyCycle(127)
{
}


void SquareWaveformGenerator::setFrequency(int value) {
  if (m_frequency != value) {
    m_frequency = value;
    m_phaseInc = (((uint32_t)m_frequency * 256) << 11) / sampleRate();
  }
}


// dutyCycle: 0..255 (255=100%)
void SquareWaveformGenerator::setDutyCycle(int dutyCycle)
{
  m_dutyCycle = dutyCycle;
}


int SquareWaveformGenerator::getSample() {
  if (m_frequency == 0 || duration() == 0) {
    if (m_lastSample > 0)
      --m_lastSample;
    else if (m_lastSample < 0)
      ++m_lastSample;
    else
      m_phaseAcc = 0;
    return m_lastSample;
  }

  uint32_t index = m_phaseAcc >> 11;
  int sample = (index <= m_dutyCycle ? 127 : -127);

  // process volume
  sample = sample * volume() / 127;

  m_lastSample = sample;

  m_phaseAcc = (m_phaseAcc + m_phaseInc) & 0x7ffff;

  decDuration();

  return sample;
}

// SquareWaveformGenerator
////////////////////////////////////////////////////////////////////////////////////////////////////////////


////////////////////////////////////////////////////////////////////////////////////////////////////////////
// TriangleWaveformGenerator


TriangleWaveformGenerator::TriangleWaveformGenerator()
  : m_phaseInc(0),
    m_phaseAcc(0),
    m_frequency(0),
    m_lastSample(0)
{
}


void TriangleWaveformGenerator::setFrequency(int value) {
  if (m_frequency != value) {
    m_frequency = value;
    m_phaseInc = (((uint32_t)m_frequency * 256) << 11) / sampleRate();
  }
}


int TriangleWaveformGenerator::getSample() {
  if (m_frequency == 0 || duration() == 0) {
    if (m_lastSample > 0)
      --m_lastSample;
    else if (m_lastSample < 0)
      ++m_lastSample;
    else
      m_phaseAcc = 0;
    return m_lastSample;
  }

  uint32_t index = m_phaseAcc >> 11;
  int sample = (index & 0x80 ? -1 : 1) * ((index & 0x3F) * 2 - (index & 0x40 ? 0 : 127));

  // process volume
  sample = sample * volume() / 127;

  m_lastSample = sample;

  m_phaseAcc = (m_phaseAcc + m_phaseInc) & 0x7ffff;

  decDuration();

  return sample;
}

// TriangleWaveformGenerator
////////////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SawtoothWaveformGenerator


SawtoothWaveformGenerator::SawtoothWaveformGenerator()
  : m_phaseInc(0),
    m_phaseAcc(0),
    m_frequency(0),
    m_lastSample(0)
{
}


void SawtoothWaveformGenerator::setFrequency(int value) {
  if (m_frequency != value) {
    m_frequency = value;
    m_phaseInc = (((uint32_t)m_frequency * 256) << 11) / sampleRate();
  }
}


int SawtoothWaveformGenerator::getSample() {
  if (m_frequency == 0 || duration() == 0) {
    if (m_lastSample > 0)
      --m_lastSample;
    else if (m_lastSample < 0)
      ++m_lastSample;
    else
      m_phaseAcc = 0;
    return m_lastSample;
  }

  uint32_t index = m_phaseAcc >> 11;
  int sample = index - 128;

  // process volume
  sample = sample * volume() / 127;

  m_lastSample = sample;

  m_phaseAcc = (m_phaseAcc + m_phaseInc) & 0x7ffff;

  decDuration();

  return sample;
}

// TriangleWaveformGenerator
////////////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// NoiseWaveformGenerator


NoiseWaveformGenerator::NoiseWaveformGenerator()
  : m_noise(0xFAB7)
{
}


void NoiseWaveformGenerator::setFrequency(int value)
{
}


int NoiseWaveformGenerator::getSample()
{
  if (duration() == 0) {
    return 0;
  }

  // noise generator based on Galois LFSR
  m_noise = (m_noise >> 1) ^ (-(m_noise & 1) & 0xB400u);
  int sample = 127 - (m_noise >> 8);

  // process volume
  sample = sample * volume() / 127;

  decDuration();

  return sample;
}


// NoiseWaveformGenerator
////////////////////////////////////////////////////////////////////////////////////////////////////////////



/////////////////////////////////////////////////////////////////////////////////////////////
// VICNoiseGenerator
// "tries" to emulate VIC6561 noise generator
// derived from a reverse engineering VHDL code: http://sleepingelephant.com/ipw-web/bulletin/bb/viewtopic.php?f=11&t=8733&fbclid=IwAR16x6OMMb670bA2ZtYcbB0Zat_X-oHNB0NxxYigPffXa8G_InSIoNAEiPU


VICNoiseGenerator::VICNoiseGenerator()
  : m_frequency(0),
    m_counter(0),
    m_LFSR(LFSRINIT),
    m_outSR(0)
{
}


void VICNoiseGenerator::setFrequency(int value)
{
  if (m_frequency != value) {
    m_frequency = value >= 127 ? 0 : value;
    m_LFSR      = LFSRINIT;
    m_counter   = 0;
    m_outSR     = 0;
  }
}


int VICNoiseGenerator::getSample()
{
  if (duration() == 0) {
    return 0;
  }

  const int reduc = CLK / 8 / sampleRate(); // resample to sampleRate() (e.g. 16000Hz)

  int sample = 0;

  for (int i = 0; i < reduc; ++i) {

    if (m_counter >= 127) {

      // reset counter
      m_counter = m_frequency;

      if (m_LFSR & 1)
        m_outSR = ((m_outSR << 1) | ~(m_outSR >> 7));

      m_LFSR <<= 1;
      int bit3  = (m_LFSR >> 3) & 1;
      int bit12 = (m_LFSR >> 12) & 1;
      int bit14 = (m_LFSR >> 14) & 1;
      int bit15 = (m_LFSR >> 15) & 1;
      m_LFSR |= (bit3 ^ bit12) ^ (bit14 ^ bit15);
    } else
      ++m_counter;

    sample += m_outSR & 1 ? 127 : -128;
  }

  // simple mean of all samples

  sample = sample / reduc;

  // process volume
  sample = sample * volume() / 127;

  decDuration();

  return sample;
}


// VICNoiseGenerator
/////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SamplesGenerator


SamplesGenerator::SamplesGenerator(int8_t const * data, int length)
  : m_data(data),
    m_length(length),
    m_index(0)
{
}


void SamplesGenerator::setFrequency(int value)
{
}


int SamplesGenerator::getSample() {

  if (duration() == 0) {
    return 0;
  }

  int sample = m_data[m_index++];

  if (m_index == m_length)
    m_index = 0;

  // process volume
  sample = sample * volume() / 127;

  decDuration();

  return sample;
}


// SamplesGenerator
////////////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SoundGenerator


#if FABGL_HAS_I2S_CODEC
SoundI2SConfig SoundGenerator::s_I2SConfig;
bool           SoundGenerator::s_I2SConfigSet = false;


SoundI2SConfig SoundI2SConfig::board()
{
  return Board::model() == BoardModel::FreenoveFNK0115 ? FreenoveFNK0115() : FreenoveFNK0104();
}


SoundI2SConfig const & SoundGenerator::I2SConfig()
{
  if (!s_I2SConfigSet) {
    s_I2SConfig    = SoundI2SConfig::board();
    s_I2SConfigSet = true;
  }
  return s_I2SConfig;
}
#endif


SoundGenerator::SoundGenerator(int sampleRate, gpio_num_t gpio, SoundGenMethod genMethod)
  : m_channels(nullptr),
    m_sampleBuffer{0},
    m_volume(100),
    m_sampleRate(sampleRate),
    m_play(false),
    m_gpio(gpio),
    m_isr_handle(nullptr),
    m_DMAChain(nullptr),
    m_genMethod(genMethod),
    m_initDone(false),
    m_timerHandle(nullptr)
    , m_sdmChannel(nullptr)
{
}


SoundGenerator::~SoundGenerator()
{
  clear();
    
  #if FABGL_HAS_DAC
  if (m_isr_handle) {
    // cleanup DAC mode
    I2S_moduleDisable(0);
    esp_intr_free(m_isr_handle);
    for (int i = 0; i < 2; ++i)
      heap_caps_free(m_sampleBuffer[i]);
    heap_caps_free((void*)m_DMAChain);
  }
  #endif
  
  if (m_timerHandle) {
    // cleanup sigmadelta mode
    esp_timer_stop(m_timerHandle);
    esp_timer_delete(m_timerHandle);
    m_timerHandle = nullptr;
  }

  if (m_sdmChannel) {
    sdm_channel_disable(m_sdmChannel);
    sdm_del_channel(m_sdmChannel);
    m_sdmChannel = nullptr;
  }

  #if FABGL_HAS_I2S_CODEC
  i2s_end();
  #endif
}


void SoundGenerator::clear()
{
  play(false);
  m_channels = nullptr;
}


#if FABGL_HAS_DAC

void SoundGenerator::setDMANode(int index, volatile uint16_t * buf, int len)
{
  m_DMAChain[index].eof          = 1; // always generate interrupt
  m_DMAChain[index].sosf         = 0;
  m_DMAChain[index].owner        = 1;
  m_DMAChain[index].qe.stqe_next = (lldesc_t *) (m_DMAChain + index + 1);
  m_DMAChain[index].offset       = 0;
  m_DMAChain[index].size         = len * sizeof(uint16_t);
  m_DMAChain[index].length       = len * sizeof(uint16_t);
  m_DMAChain[index].buf          = (uint8_t*) buf;
}


void SoundGenerator::dac_init()
{
  m_DMAChain = (volatile lldesc_t *) heap_caps_malloc(2 * sizeof(lldesc_t), MALLOC_CAP_DMA);
  
  int const bufferSize = FABGL_SOUNDGEN_SAMPLE_BUFFER_SIZE << m_oversamplingShift;   // output samples
  for (int i = 0; i < 2; ++i) {
    m_sampleBuffer[i] = (uint16_t *) heap_caps_malloc(bufferSize * sizeof(uint16_t), MALLOC_CAP_DMA);
    for (int j = 0; j < bufferSize; ++j)
      m_sampleBuffer[i][j] = 0x7f00;
    setDMANode(i, m_sampleBuffer[i], bufferSize);
  }
  m_DMAChain[1].sosf = 1;
  m_DMAChain[1].qe.stqe_next = (lldesc_t *) m_DMAChain; // closes DMA chain
    
  I2S_moduleEnable(0);

  // Initialize I2S device
  I2S0.conf.tx_reset                     = 1;
  I2S0.conf.tx_reset                     = 0;

  // Reset DMA
  I2S0.lc_conf.in_rst                    = 1;
  I2S0.lc_conf.in_rst                    = 0;

  // Reset FIFO
  I2S0.conf.rx_fifo_reset                = 1;
  I2S0.conf.rx_fifo_reset                = 0;
  
  I2S0.conf_chan.tx_chan_mod = (m_gpio == GPIO_NUM_25 ? 3 : 4);

  I2S0.fifo_conf.tx_fifo_mod_force_en    = 1;
  I2S0.fifo_conf.tx_fifo_mod             = 1;
  I2S0.fifo_conf.dscr_en                 = 1;

  I2S0.conf.tx_mono                      = 1;
  I2S0.conf.tx_start                     = 0;
  I2S0.conf.tx_msb_right                 = 1;
  I2S0.conf.tx_right_first               = 1;
  I2S0.conf.tx_slave_mod                 = 0;
  I2S0.conf.tx_short_sync                = 0;
  I2S0.conf.tx_msb_shift                 = 0;
  
  I2S0.conf2.lcd_en                      = 1;
  I2S0.conf2.camera_en                   = 0;

  int a, b, num, m;
  // with oversampling the DAC runs at sampleRate * factor
  m_sampleRate = calcI2STimingParams(m_sampleRate << m_oversamplingShift, &a, &b, &num, &m) >> m_oversamplingShift;
  I2S0.clkm_conf.clka_en                 = 0;
  I2S0.clkm_conf.clkm_div_a              = a;
  I2S0.clkm_conf.clkm_div_b              = b;
  I2S0.clkm_conf.clkm_div_num            = num;
  I2S0.sample_rate_conf.tx_bck_div_num   = m;

  I2S0.sample_rate_conf.tx_bits_mod      = 16;

  if (m_isr_handle == nullptr) {
    esp_intr_alloc_pinnedToCore(ETS_I2S0_INTR_SOURCE, ESP_INTR_FLAG_LEVEL1, m_oversamplingShift ? ISRHandlerOversampled : ISRHandler, this, &m_isr_handle, CoreUsage::quietCore());
    I2S0.int_clr.val     = 0xFFFFFFFF;
    I2S0.int_ena.out_eof = 1;
  }
  
  I2S0.out_link.addr  = (uintptr_t) m_DMAChain;
  I2S0.out_link.start = 1;
  I2S0.conf.tx_start  = 1;

  DAC_enableDMA();
  DAC_outputEnable(m_gpio == GPIO_NUM_25 ? GPIO_NUM_25 : GPIO_NUM_26);
}

#endif  // FABGL_HAS_DAC


void SoundGenerator::sigmadelta_init()
{
  if (m_sdmChannel == nullptr) {
    sdm_config_t sdmConfig = { };
    sdmConfig.gpio_num       = m_gpio;
    sdmConfig.clk_src        = SDM_CLK_SRC_DEFAULT;
    sdmConfig.sample_rate_hz = 8000000;   // 80MHz / 10
    if (sdm_new_channel(&sdmConfig, &m_sdmChannel) == ESP_OK) {
      sdm_channel_enable(m_sdmChannel);
      sdm_channel_set_pulse_density(m_sdmChannel, 0);
    } else {
      ESP_LOGE("FabGL", "Unable to allocate Sigma-Delta channel");
      m_sdmChannel = nullptr;
    }
  }

  esp_timer_create_args_t args = { };
  args.callback        = timerHandler;
  args.arg             = this;
  args.dispatch_method = ESP_TIMER_TASK;
  esp_timer_create(&args, &m_timerHandle);
}




void SoundGenerator::init()
{
  if (!m_initDone) {
    #if FABGL_HAS_DAC
    // handle automatic parameters
    if (m_genMethod == SoundGenMethod::Auto)
      m_genMethod = CurrentVideoMode::get() == VideoMode::CVBS ? SoundGenMethod::SigmaDelta : SoundGenMethod::DAC;
    if (m_gpio == GPIO_AUTO)
      m_gpio = m_genMethod == SoundGenMethod::DAC ? GPIO_NUM_25 : GPIO_NUM_23;

    // actual init
    if (m_genMethod == SoundGenMethod::DAC)
      dac_init();
    else
      sigmadelta_init();
    #else
    // no DAC on this target: I2S codec (SoundI2SConfig) or sigma-delta on a GPIO chosen by the application
    #if FABGL_HAS_I2S_CODEC
    if (m_genMethod == SoundGenMethod::Auto)
      m_genMethod = (m_gpio == GPIO_AUTO && I2SConfig().DOUT >= 0) ? SoundGenMethod::I2S : SoundGenMethod::SigmaDelta;
    if (m_genMethod == SoundGenMethod::I2S) {
      if (!i2s_init())
        ESP_LOGE("FabGL", "SoundGenerator: unable to start the I2S output");
    } else
    #endif
    {
      m_genMethod = SoundGenMethod::SigmaDelta;
      if (m_gpio == GPIO_AUTO) {
        ESP_LOGE("FabGL", "SoundGenerator: no default GPIO on this target, pass one to the constructor");
        m_gpio = GPIO_NUM_NC;
      }
      sigmadelta_init();
    }
    #endif

    m_initDone = true;
  }
}


bool SoundGenerator::play(bool value)
{
  if (value != m_play) {
    init();
    
    if (m_genMethod == SoundGenMethod::DAC) {
      #if FABGL_HAS_DAC
      I2S0.conf.tx_start = value;
      #endif
    } else if (m_genMethod == SoundGenMethod::I2S) {
      #if FABGL_HAS_I2S_CODEC
      m_play = value;
      if (value) {
        if (m_i2sTask)
          xTaskNotifyGive(m_i2sTask);
      } else if (m_mixMutex) {
        // wait for the block being mixed: the caller may change the generators after play(false)
        xSemaphoreTake(m_mixMutex, portMAX_DELAY);
        xSemaphoreGive(m_mixMutex);
      }
      #endif
    } else {
      if (value)
        esp_timer_start_periodic(m_timerHandle, 1000000 / m_sampleRate);
      else
        esp_timer_stop(m_timerHandle);
    }

    m_play = value;
    return !value;
  } else
    return value;
}


SamplesGenerator * SoundGenerator::playSamples(int8_t const * data, int length, int volume, int durationMS)
{
  auto sgen = new SamplesGenerator(data, length);
  attach(sgen);
  sgen->setAutoDestroy(true);
  if (durationMS > -1)
    sgen->setDuration(durationMS > 0 ? (m_sampleRate / 1000 * durationMS) : length );
  sgen->setVolume(volume);
  sgen->enable(true);
  play(true);
  return sgen;
}


// does NOT take ownership of the waveform generator
void SoundGenerator::attach(WaveformGenerator * value)
{
  bool isPlaying = play(false);

  value->setSampleRate(m_sampleRate);

  value->next = m_channels;
  m_channels = value;

  play(isPlaying);
}


void SoundGenerator::detach(WaveformGenerator * value)
{
  if (!value)
    return;

  bool isPlaying = play(false);
  detachNoSuspend(value);
  play(isPlaying);
}


void SoundGenerator::detachNoSuspend(WaveformGenerator * value)
{
  for (WaveformGenerator * c = m_channels, * prev = nullptr; c; prev = c, c = c->next) {
    if (c == value) {
      if (prev)
        prev->next = c->next;
      else
        m_channels = c->next;
      if (value->autoDestroy())
        delete value;
      break;
    }
  }
}


int IRAM_ATTR SoundGenerator::getSample()
{
  int sample = 0, tvol = 0;
  for (auto g = m_channels; g; ) {
    if (g->enabled()) {
      sample += g->getSample();
      tvol += g->volume();
    } else if (g->duration() == 0 && g->autoDetach()) {
      auto curr = g;
      g = g->next;  // setup next item before detaching this one
      detachNoSuspend(curr);
      continue; // bypass "g = g->next;"
    }
    g = g->next;
  }

  int avol = tvol ? imin(127, 127 * 127 / tvol) : 127;
  sample = sample * avol / 127;
  sample = sample * volume() / 127;
  
  return sample;
}


// mix with 16 bit resolution (oversampled DAC output): like getSample()
int IRAM_ATTR SoundGenerator::getSample16()
{
  int sample = 0, tvol = 0;
  for (auto g = m_channels; g; ) {
    if (g->enabled()) {
      sample += g->getSample16();
      tvol += g->volume();
    } else if (g->duration() == 0 && g->autoDetach()) {
      auto curr = g;
      g = g->next;  // setup next item before detaching this one
      detachNoSuspend(curr);
      continue; // bypass "g = g->next;"
    }
    g = g->next;
  }

  int avol = tvol ? imin(127, 127 * 127 / tvol) : 127;
  sample = sample * avol / 127;
  sample = sample * volume() / 127;

  return iclamp(sample, -32767, 32767);
}


void SoundGenerator::setOversampling(int factor)
{
  if (m_initDone)
    return;   // the DAC is already running
  int shift = 0;
  while (shift < 4 && (2 << shift) <= factor)
    ++shift;
  m_oversamplingShift = shift;
}


#if FABGL_HAS_DAC

// used by DAC generator
void IRAM_ATTR SoundGenerator::ISRHandler(void * arg)
{
  if (I2S0.int_st.out_eof) {

    auto soundGenerator = (SoundGenerator *) arg;
    auto desc = (volatile lldesc_t*) I2S0.out_eof_des_addr;
    
    auto buf = (uint16_t *) soundGenerator->m_sampleBuffer[desc->sosf];
    
    for (int i = 0; i < FABGL_SOUNDGEN_SAMPLE_BUFFER_SIZE; ++i)
      buf[i ^ 1] = (soundGenerator->getSample() + 127) << 8;
    
  }
  I2S0.int_clr.val = I2S0.int_st.val;
}


// used by DAC generator with oversampling: every sample (16 bit) becomes "factor" output samples, linearly
// interpolated and converted to 8 bit by a second order noise shaper (error transfer (1 - z^-1)^2: the rounding
// error moves above the audio band)
void IRAM_ATTR SoundGenerator::ISRHandlerOversampled(void * arg)
{
  if (I2S0.int_st.out_eof) {

    auto soundGenerator = (SoundGenerator *) arg;
    auto desc = (volatile lldesc_t*) I2S0.out_eof_des_addr;

    auto buf = (uint16_t *) soundGenerator->m_sampleBuffer[desc->sosf];

    int const shift  = soundGenerator->m_oversamplingShift;
    int const factor = 1 << shift;
    int32_t   prev   = soundGenerator->m_nsPrev;
    int32_t   e1     = soundGenerator->m_nsE1;
    int32_t   e2     = soundGenerator->m_nsE2;
    int       i      = 0;

    for (int n = 0; n < FABGL_SOUNDGEN_SAMPLE_BUFFER_SIZE; ++n) {
      int32_t x   = soundGenerator->getSample16();
      int32_t acc = prev << shift;
      int32_t inc = x - prev;
      prev = x;
      for (int k = 0; k < factor; ++k, ++i) {
        acc += inc;
        int32_t v = (acc >> shift) - 2 * e1 + e2;
        int32_t q = (v + 128) >> 8;
        if (q > 127)
          q = 127;
        else if (q < -127)
          q = -127;
        e2 = e1;
        e1 = (q << 8) - v;
        // keeps the shaper stable when the output clips
        if (e1 > 1024)
          e1 = 1024;
        else if (e1 < -1024)
          e1 = -1024;
        buf[i ^ 1] = (q + 127) << 8;
      }
    }

    soundGenerator->m_nsPrev = prev;
    soundGenerator->m_nsE1   = e1;
    soundGenerator->m_nsE2   = e2;

  }
  I2S0.int_clr.val = I2S0.int_st.val;
}

#endif  // FABGL_HAS_DAC


#if FABGL_HAS_I2S_CODEC

// I2S output: 16 bit stereo, MCLK = 256 x sample rate. The mix runs in a task (not in an interrupt)
bool SoundGenerator::i2s_init()
{
  auto const & cfg = I2SConfig();

  i2s_chan_config_t chanConfig = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
  chanConfig.dma_desc_num  = 4;
  chanConfig.dma_frame_num = 256;
  chanConfig.auto_clear    = true;     // silence when the task doesn't write (not playing)
  bool input = m_useInput && cfg.DIN >= 0;
  if (i2s_new_channel(&chanConfig, &m_i2sChan, input ? &m_i2sInChan : nullptr) != ESP_OK) {
    m_i2sChan   = nullptr;
    m_i2sInChan = nullptr;
    return false;
  }

  i2s_std_config_t stdConfig = { };
  stdConfig.clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(m_sampleRate);
  stdConfig.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  stdConfig.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  stdConfig.gpio_cfg.mclk = (gpio_num_t) cfg.MCLK;
  stdConfig.gpio_cfg.bclk = (gpio_num_t) cfg.BCLK;
  stdConfig.gpio_cfg.ws   = (gpio_num_t) cfg.WS;
  stdConfig.gpio_cfg.dout = (gpio_num_t) cfg.DOUT;
  stdConfig.gpio_cfg.din  = input ? (gpio_num_t) cfg.DIN : GPIO_NUM_NC;
  if (i2s_channel_init_std_mode(m_i2sChan, &stdConfig) != ESP_OK ||
      (input && i2s_channel_init_std_mode(m_i2sInChan, &stdConfig) != ESP_OK) ||
      i2s_channel_enable(m_i2sChan) != ESP_OK) {
    i2s_del_channel(m_i2sChan);
    m_i2sChan = nullptr;
    if (m_i2sInChan)
      i2s_del_channel(m_i2sInChan);
    m_i2sInChan = nullptr;
    return false;
  }
  if (input)
    i2s_channel_enable(m_i2sInChan);

  // codec (needs MCLK running)
  if (cfg.codec == SoundCodec::ES8311) {
    // bus shared with the other devices of the board (touch screen)
    m_i2c = I2C::shared(0, (gpio_num_t) cfg.I2CSDA, (gpio_num_t) cfg.I2CSCL);
    if (m_i2c) {
      m_codec = new ES8311;
      if (m_codec->begin(m_i2c, cfg.codecAddress))
        m_codec->setVolume(cfg.codecVolume);
    }
  }

  // amplifier
  if (cfg.ampEnable >= 0) {
    gpio_reset_pin((gpio_num_t) cfg.ampEnable);
    gpio_set_direction((gpio_num_t) cfg.ampEnable, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t) cfg.ampEnable, cfg.ampActiveHigh ? 1 : 0);
  }

  m_mixMutex = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(i2sTask, "soundgen", 3072, this, configMAX_PRIORITIES - 2, &m_i2sTask, CoreUsage::quietCore());
  return true;
}


void SoundGenerator::i2s_end()
{
  if (m_i2sTask) {
    play(false);
    vTaskDelete(m_i2sTask);
    m_i2sTask = nullptr;
  }
  if (m_mixMutex) {
    vSemaphoreDelete(m_mixMutex);
    m_mixMutex = nullptr;
  }
  if (m_i2sChan) {
    i2s_channel_disable(m_i2sChan);
    i2s_del_channel(m_i2sChan);
    m_i2sChan = nullptr;
  }
  if (m_i2sInChan) {
    i2s_channel_disable(m_i2sInChan);
    i2s_del_channel(m_i2sInChan);
    m_i2sInChan = nullptr;
  }
  if (s_I2SConfig.ampEnable >= 0)
    gpio_set_level((gpio_num_t) s_I2SConfig.ampEnable, s_I2SConfig.ampActiveHigh ? 0 : 1);
  if (m_codec) {
    m_codec->end();
    delete m_codec;
    m_codec = nullptr;
  }
  m_i2c = nullptr;    // shared bus, not owned
}


bool SoundGenerator::openInput()
{
  if (!m_initDone) {
    m_useInput = true;
    init();
  }
  return m_i2sInChan != nullptr;
}


void SoundGenerator::setCodecVolume(int value)
{
  I2SConfig();
  s_I2SConfig.codecVolume = value;
  if (m_codec)
    m_codec->setVolume(value);
}


void SoundGenerator::i2sTask(void * arg)
{
  auto sg = (SoundGenerator *) arg;
  constexpr int FRAMES = 128;
  int16_t buf[FRAMES * 2];
  while (true) {
    if (!sg->m_play) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    xSemaphoreTake(sg->m_mixMutex, portMAX_DELAY);
    if (sg->m_play) {
      for (int i = 0; i < FRAMES; ++i) {
        int16_t s = sg->getSample16();
        buf[2 * i]     = s;
        buf[2 * i + 1] = s;
      }
    } else
      memset(buf, 0, sizeof(buf));
    xSemaphoreGive(sg->m_mixMutex);
    size_t written;
    i2s_channel_write(sg->m_i2sChan, buf, sizeof(buf), &written, portMAX_DELAY);
  }
}

#endif  // FABGL_HAS_I2S_CODEC


// used by sigma-delta generator
void SoundGenerator::timerHandler(void * args)
{
  auto soundGenerator = (SoundGenerator *) args;

  if (soundGenerator->m_sdmChannel)
    sdm_channel_set_pulse_density(soundGenerator->m_sdmChannel, (int8_t) soundGenerator->getSample());
}


// SoundGenerator
////////////////////////////////////////////////////////////////////////////////////////////////////////////



/*

// note (C,D,E,F,G,A,B) + [#,b] + octave (2..7) + space + tempo (99..1)
// pause (P) + space + tempo (99.1)
char const * noteToFreq(char const * note, int * freq)
{
  uint16_t NIDX2FREQ[][12] = { {   66,   70,   74,   78,   83,   88,   93,   98,  104,  110,  117,  124 }, // 2
                               {  131,  139,  147,  156,  165,  175,  185,  196,  208,  220,  233,  247 }, // 3
                               {  262,  277,  294,  311,  330,  349,  370,  392,  415,  440,  466,  494 }, // 4
                               {  523,  554,  587,  622,  659,  698,  740,  784,  831,  880,  932,  988 }, // 5
                               { 1046, 1109, 1175, 1245, 1319, 1397, 1480, 1568, 1661, 1760, 1865, 1976 }, // 6
                               { 2093, 2217, 2349, 2489, 2637, 2794, 2960, 3136, 3322, 3520, 3729, 3951 }, // 7
                             };
  uint8_t NNAME2NIDX[] = {9, 11, 0, 2, 4, 5, 7};  // A, B, C, D, E, F, G
  *freq = 0;
  while (*note && *note == ' ')
    ++note;
  if (*note == 0)
    return note;
  int noteIndex = (*note >= 'A' && *note <= 'G' ? NNAME2NIDX[*note - 'A'] : -2); // -2 = pause
  ++note;
  if (*note == '#') {
    ++noteIndex;
    ++note;
  } else if (*note == 'b') {
    --noteIndex;
    ++note;
  }
  int octave = *note - '0';
  ++note;
  if (noteIndex == -1) {
    noteIndex = 11;
    --octave;
  } else if (noteIndex == 12) {
    noteIndex = 0;
    ++octave;
  }
  if (noteIndex >= 0 && noteIndex <= 11 && octave >= 2 && octave <= 7)
    *freq = NIDX2FREQ[octave - 2][noteIndex];
  return note;
}


char const * noteToDelay(char const * note, int * delayMS)
{
  *delayMS = 0;
  while (*note && *note == ' ')
    ++note;
  if (*note == 0)
    return note;
  int val = atoi(note);
  if (val > 0)
    *delayMS = 1000 / val;
  return note + (val > 9 ? 2 : 1);
}



void play_task(void*arg)
{
  const char * music = "A4 4 A4 4 A#4 4 C5 4 C5 4 A#4 4 A4 4 G4 4 F4 4 F4 4 G4 4 A4 4 A4 2 G4 16 G4 2 P 8 "
                       "A4 4 A4 4 A#4 4 C5 4 C5 4 A#4 4 A4 4 G4 4 F4 4 F4 4 G4 4 A4 4 G4 2 F4 16 F4 2 P 8";
  while (true) {
    if (Play) {
      const char * m = music;
      while (*m && Play) {
        int freq, delms;
        m = noteToFreq(m, &freq);
        m = noteToDelay(m, &delms);
        frequency = freq;
        delay(delms);
        frequency = 0;
        delay(25);
      }
      Play = false;
    } else
      delay(100);
  }
}


*/


/////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ADSREnvelope


ADSREnvelope::ADSREnvelope()
  : m_sampleRate(FABGL_SOUNDGEN_DEFAULT_SAMPLE_RATE)
{
  setAttack(10);
  setDecay(200);
  setSustain(70);
  setRelease(300);
}


void ADSREnvelope::setSampleRate(int value)
{
  m_sampleRate = value;
  setAttack(m_attackMs);
  setDecay(m_decayMs);
  setRelease(m_releaseMs);
}


// ms -> level increment per sample (from 0 to MAX_LEVEL)
int ADSREnvelope::msToInc(int ms)
{
  int samples = ms * m_sampleRate / 1000;
  return samples > 0 ? MAX_LEVEL / samples : MAX_LEVEL;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ResonantLowPassFilter


ResonantLowPassFilter::ResonantLowPassFilter()
  : m_enabled(true),
    m_sampleRate(FABGL_SOUNDGEN_DEFAULT_SAMPLE_RATE),
    m_cutoff(2000),
    m_cutoffIndex(0),
    m_resonance(0.5f),
    m_envAmount(0),
    m_envAmountQ8(0)
{
  setCutoff(m_cutoff);
  updateResonance();    // also builds the table
}


void ResonantLowPassFilter::setSampleRate(int value)
{
  m_sampleRate = value;
  buildTable();
}


// position of a frequency in the cutoff table (Q8)
static int cutoffToIndex(float hz)
{
  using F = ResonantLowPassFilter;
  float pos = logf(hz / F::MIN_CUTOFF) / logf((float) F::MAX_CUTOFF / F::MIN_CUTOFF);
  return iclamp((int) lroundf(pos * F::MAX_CUTOFF_INDEX), 0, F::MAX_CUTOFF_INDEX);
}


void ResonantLowPassFilter::setCutoff(int hz)
{
  m_cutoff      = iclamp(hz, MIN_CUTOFF, MAX_CUTOFF);
  m_cutoffIndex = cutoffToIndex(m_cutoff);
}


void ResonantLowPassFilter::setResonance(float value)
{
  m_resonance = tclamp(value, 0.0f, MAX_RESONANCE);
  updateResonance();
}


void ResonantLowPassFilter::setEnvelopeAmount(int percent)
{
  m_envAmount   = iclamp(percent, -100, 100);
  m_envAmountQ8 = m_envAmount * MAX_CUTOFF_INDEX / 100;
}


// feedback gain of the ladder. k = 4 is the self-oscillation threshold: above it (last 7% of the resonance range)
// the oscillation grows until the feedback saturation limits it, like in the analog ladder filters
static float ladderFeedback(float resonance)
{
  return 4.3f * resonance;
}


// input gain: partially compensates the passband attenuation 1 / (1 + k) caused by the feedback
static float ladderInputGain(float k)
{
  return 1.0f + 0.5f * k;
}


void ResonantLowPassFilter::updateResonance()
{
  float k = ladderFeedback(m_resonance);
  m_k     = (int) lroundf(k * (1 << COEFF_SHIFT));
  m_comp  = (int) lroundf(ladderInputGain(k) * (1 << COEFF_SHIFT));
  buildTable();
}


// coefficients for CUTOFF_STEPS frequencies on a logarithmic scale
void ResonantLowPassFilter::buildTable()
{
  float scale = (float) (1 << COEFF_SHIFT);   // Q28
  float q31   = 2147483648.0f;                // Q31 (values lower than 1)
  float k     = ladderFeedback(m_resonance);
  float comp  = ladderInputGain(k);
  for (int i = 0; i < CUTOFF_STEPS; ++i) {
    float hz  = MIN_CUTOFF * powf((float) MAX_CUTOFF / MIN_CUTOFF, (float) i / (CUTOFF_STEPS - 1));
    float g   = tanf((float) M_PI * hz / m_sampleRate);   // prewarped cutoff
    float G   = g / (1.0f + g);
    float G2  = G * G, G3 = G2 * G, G4 = G3 * G;
    float den = 1.0f + k * G4;
    auto & t = m_table[i];
    t.g  = (int32_t) llroundf(G * q31);
    t.s1 = (int32_t) llroundf(G3 * (1.0f - G) * q31);
    t.s2 = (int32_t) llroundf(G2 * (1.0f - G) * q31);
    t.s3 = (int32_t) llroundf(G  * (1.0f - G) * q31);
    t.s4 = (int32_t) llroundf((1.0f - G) * q31);
    t.g4 = (int32_t) llroundf(G4 * q31);
    t.fb = (int32_t) lroundf(k / den * scale);
    t.in = (int32_t) lroundf(comp / den * scale);
  }
}


// runs inside the sound generator interrupt: fixed point only, no divisions
void ResonantLowPassFilter::calcCoeffs(int cutoffIndex, Coeffs & c)
{
  cutoffIndex = iclamp(cutoffIndex, 0, MAX_CUTOFF_INDEX);
  int i = cutoffIndex >> 8, f = cutoffIndex & 0xff;
  auto const & a = m_table[i];
  auto const & b = m_table[i < CUTOFF_STEPS - 1 ? i + 1 : i];
  // (b - a) is small between adjacent steps, but computed in 64 bit to be safe with Q31 values
  auto lerp = [f](int32_t a, int32_t b) { return a + (int32_t) (((int64_t) (b - a) * f) >> 8); };
  c.g    = lerp(a.g,  b.g);
  c.s1   = lerp(a.s1, b.s1);
  c.s2   = lerp(a.s2, b.s2);
  c.s3   = lerp(a.s3, b.s3);
  c.s4   = lerp(a.s4, b.s4);
  c.g4   = lerp(a.g4, b.g4);
  c.fb   = lerp(a.fb, b.fb);
  c.in   = lerp(a.in, b.in);
  c.k    = m_k;
  c.comp = m_comp;
}


// the ladder of trapezoidal one-pole stages is the bilinear transform (prewarped at the cutoff) of the analog
// prototype H(s) = 1 / ((1 + s)^4 + k), with s = j tan(pi f / fs) / tan(pi fc / fs)
float ResonantLowPassFilter::responseDB(float freq)
{
  float w  = tanf((float) M_PI * tclamp(freq, 1.0f, m_sampleRate * 0.499f) / m_sampleRate) /
             tanf((float) M_PI * m_cutoff / m_sampleRate);
  float k  = ladderFeedback(m_resonance);
  // (1 + jw)^2 = (1 - w^2) + j 2w ; (1 + jw)^4 = (a + jb)^2
  float a  = 1.0f - w * w, b = 2.0f * w;
  float dr = a * a - b * b + k, di = 2.0f * a * b;
  float gain = ladderInputGain(k);
  return 10.0f * log10f(gain * gain / (dr * dr + di * di) + 1e-12f);
}


int ResonantLowPassFilter::cutoffFromPosition(int position)
{
  return (int) lroundf(MIN_CUTOFF * powf((float) MAX_CUTOFF / MIN_CUTOFF, position / 100.0f));
}


float ResonantLowPassFilter::resonanceFromPosition(int position)
{
  return MAX_RESONANCE * tclamp(position, 0, 100) / 100.0f;
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SynthVoice


// 16 bit sine table (257 entries: the last one helps the interpolation), filled by the first SynthVoice constructor
static int16_t s_synthSineTable[257];
static bool    s_synthSineTableReady = false;


static void initSynthSineTable()
{
  if (!s_synthSineTableReady) {
    for (int i = 0; i < 257; ++i)
      s_synthSineTable[i] = (int16_t) lroundf(32767.0f * sinf(i * 2.0f * (float) M_PI / 256.0f));
    s_synthSineTableReady = true;
  }
}


// interpolated sine (Q15) of a 32 bit phase
__attribute__((always_inline)) static inline int synthSine(uint32_t phase)
{
  int i = phase >> 24;
  int f = (phase >> 8) & 0xffff;
  int a = s_synthSineTable[i];
  return a + (((s_synthSineTable[i + 1] - a) * f) >> 16);
}


// PolyBLEP correction (band-limited step) for a discontinuity of height 2 at phase 0.
// t = phase, dt = phase increment, both as fractions of a cycle in Q16. Returns Q15.
// dt must be <= 16384 (frequency <= sample rate / 4): see SynthVoice::setFrequency()
__attribute__((always_inline)) static inline int polyBLEP(int t, int dt)
{
  if (t < dt) {
    int x = (t << 15) / dt;                 // 0..32767
    return 2 * x - ((x * x) >> 15) - 32768;
  }
  if (t > 65536 - dt) {
    int x = ((t - 65536) << 15) / dt;       // -32768..0
    return ((x * x) >> 15) + 2 * x + 32768;
  }
  return 0;
}


SynthVoice::SynthVoice()
  : m_envelope(nullptr),
    m_filter(nullptr),
    m_filterEnvelope(nullptr),
    m_lfo(nullptr),
    m_filterCoeffs(),
    m_controlCounter(0),
    m_filterEnvState(SynthVoiceState::Idle),
    m_filterLevel(0),
    m_sampleRate(FABGL_SOUNDGEN_DEFAULT_SAMPLE_RATE),
    m_waveform(SynthWaveform::Sawtooth),
    m_phase(0),
    m_phaseInc(0),
    m_note(-1),
    m_state(SynthVoiceState::Idle),
    m_level(0)
{
  initSynthSineTable();
}


void SynthVoice::setSampleRate(int value)
{
  m_sampleRate = value;
}


void SynthVoice::setup(ADSREnvelope * envelope, ResonantLowPassFilter * filter, ADSREnvelope * filterEnvelope, SynthLFO * lfo)
{
  m_envelope       = envelope;
  m_filter         = filter;
  m_filterEnvelope = filterEnvelope;
  m_lfo            = lfo;
}


uint32_t SynthVoice::phaseIncrement(float frequency, int sampleRate)
{
  // limited to sample rate / 4: higher frequencies would alias anyway, and PolyBLEP needs it
  float inc = frequency / sampleRate * 4294967296.0f;
  return (uint32_t) tclamp(inc, 0.0f, 1073741824.0f);
}


void SynthVoice::setFrequency(float value)
{
  m_phaseInc = phaseIncrement(value, m_sampleRate);
}


void SynthVoice::noteOn(int note)
{
  noteOn(note, phaseIncrement(440.0f * powf(2.0f, (note - 69) / 12.0f), m_sampleRate));
}


void SynthVoice::noteOn(int note, uint32_t phaseInc)
{
  if (m_state == SynthVoiceState::Idle) {
    // safe: the interrupt doesn't touch idle voices
    m_filterState.reset();
    m_phase       = 0;
    m_filterLevel = 0;
  }
  m_note     = note;
  m_phaseInc = phaseInc;
  m_filterEnvState = SynthVoiceState::Attack;
  m_controlCounter = 0;               // filter coefficients recalculated at the next sample
  __sync_synchronize();               // the interrupt (maybe on the other core) must see the above before the new state
  m_state = SynthVoiceState::Attack;  // a retriggered voice restarts from its current levels (no clicks)
}


void SynthVoice::noteOff()
{
  if (m_state != SynthVoiceState::Idle) {
    m_filterEnvState = SynthVoiceState::Release;
    m_state          = SynthVoiceState::Release;
  }
}


// envelope parameters, read once per block
struct EnvelopeIncs {
  int attack, decay, sustain, release;

  EnvelopeIncs(ADSREnvelope * env)
    : attack(env->attackInc()), decay(env->decayInc()), sustain(env->sustainLevel()), release(env->releaseInc())
  {
  }
};


// advances an envelope by one sample. Returns false when the release phase is over (state becomes Idle)
__attribute__((always_inline)) static inline bool advanceEnvelope(EnvelopeIncs const & env, SynthVoiceState & state, int & level)
{
  switch (state) {
    case SynthVoiceState::Attack:
      level += env.attack;
      if (level >= ADSREnvelope::MAX_LEVEL) {
        level = ADSREnvelope::MAX_LEVEL;
        state = SynthVoiceState::Decay;
      }
      break;
    case SynthVoiceState::Decay:
      level -= env.decay;
      if (level <= env.sustain) {
        level = env.sustain;
        state = SynthVoiceState::Sustain;
      }
      break;
    case SynthVoiceState::Sustain:
      level = env.sustain;                  // follows the sustain level while the key is held
      break;
    case SynthVoiceState::Release:
      level -= env.release;
      if (level <= 0) {
        level = 0;
        state = SynthVoiceState::Idle;
        return false;
      }
      break;
    case SynthVoiceState::Idle:
      return false;
  }
  return true;
}


// band-limited oscillator sample (Q15). t = phase (Q16), dt = phase increment (Q16)
template <int WAVEFORM>
__attribute__((always_inline)) static inline int oscillatorSample(uint32_t phase, int dt)
{
  int t = phase >> 16;
  switch ((SynthWaveform) WAVEFORM) {
    case SynthWaveform::Sine:
      return synthSine(phase);
    case SynthWaveform::Square:
      return (t < 32768 ? 32767 : -32767) + polyBLEP(t, dt) - polyBLEP((t + 32768) & 0xffff, dt);
    case SynthWaveform::Pulse:
      return (t < 16384 ? 32767 : -32767) + polyBLEP(t, dt) - polyBLEP((t + 49152) & 0xffff, dt);
    case SynthWaveform::Triangle:
      return t < 32768 ? -32767 + 2 * t : 98303 - 2 * t;
    default:  // Sawtooth
      return (t - 32768) - polyBLEP(t, dt);
  }
}


// Runs inside the sound generator interrupt: fixed point only.
// The fields shared with the application (parameters, states) are read once per block and kept in local
// variables (registers): volatile accesses and function calls for every sample are expensive.
// A note on / note off arriving during the block is applied at the next block (at most CONTROL_PERIOD samples).
template <int WAVEFORM, bool FILTER>
void SynthVoice::renderLoop(int32_t * buffer, int count)
{
  uint32_t phase = m_phase;
  uint32_t inc   = m_phaseInc;
  int      dt    = imax(1, inc >> 16);

  SynthVoiceState const state0  = m_state;
  SynthVoiceState       state   = state0;
  int                   level   = m_level;
  EnvelopeIncs const    ampEnv(m_envelope);

  SynthVoiceState const fstate0 = m_filterEnvState;
  SynthVoiceState       fstate  = fstate0;
  int                   flevel  = m_filterLevel;
  EnvelopeIncs const    filterEnv(m_filterEnvelope ? m_filterEnvelope : m_envelope);

  // separate passes over the block: each loop has few live variables, so they stay in registers
  int32_t osc[CONTROL_PERIOD];   // oscillator, then filter output (Q15)
  int32_t amp[CONTROL_PERIOD];   // amplitude envelope (0..4096)
  count = imin(count, CONTROL_PERIOD);

  // amplitude envelope and oscillator
  int n = 0;
  for (; n < count; ++n) {
    if (!advanceEnvelope(ampEnv, state, level))
      break;
    amp[n] = level >> LEVEL_SHIFT;
    osc[n] = oscillatorSample<WAVEFORM>(phase, dt);
    phase += inc;
  }

  if (FILTER) {
    // filter envelope (used for the coefficients of the next block)
    if (m_filterEnvelope)
      for (int i = 0; i < n; ++i)
        advanceEnvelope(filterEnv, fstate, flevel);
    // filter
    auto filterState = m_filterState;
    auto const & c   = m_filterCoeffs;
    for (int i = 0; i < n; ++i)
      osc[i] = m_filter->process(filterState, c, osc[i]);
    m_filterState = filterState;
  } else if (n > 0) {
    // keep the filter state settled on the signal: enabling the filter doesn't click
    m_filterState.s1 = m_filterState.s2 = m_filterState.s3 = m_filterState.s4 = osc[n - 1] << 8;
  }

  for (int i = 0; i < n; ++i)
    buffer[i] += (osc[i] * amp[i]) >> 12;

  m_phase       = phase;
  m_level       = level;
  m_filterLevel = flevel;
  // write the states only if the application didn't change them meanwhile (note on / note off)
  if (fstate != fstate0 && m_filterEnvState == fstate0)
    m_filterEnvState = fstate;
  if (state != state0 && m_state == state0) {
    if (state == SynthVoiceState::Idle)
      m_note = -1;
    m_state = state;
  }
}


// runs inside the sound generator interrupt: fixed point only
void SynthVoice::render(int32_t * buffer, int count)
{
  if (!m_envelope || m_state == SynthVoiceState::Idle)
    return;

  // cutoff = base cutoff moved by the filter envelope and by the LFO, recalculated at control rate
  bool filterOn = m_filter && m_filter->enabled();
  if (filterOn) {
    if (m_controlCounter <= 0) {
      m_controlCounter = CONTROL_PERIOD;
      int index = m_filter->cutoffIndex() + m_filter->envelopeOffset(filterEnvelopeLevel());
      if (m_lfo)
        index += m_lfo->cutoffOffset();
      m_filter->calcCoeffs(index, m_filterCoeffs);
    }
    m_controlCounter -= count;
  } else
    m_controlCounter = 0;

  #define FABGL_SYNTH_RENDER(W) (filterOn ? renderLoop<(int) W, true>(buffer, count) : renderLoop<(int) W, false>(buffer, count))
  switch (m_waveform) {
    case SynthWaveform::Sine:     FABGL_SYNTH_RENDER(SynthWaveform::Sine);     break;
    case SynthWaveform::Square:   FABGL_SYNTH_RENDER(SynthWaveform::Square);   break;
    case SynthWaveform::Pulse:    FABGL_SYNTH_RENDER(SynthWaveform::Pulse);    break;
    case SynthWaveform::Triangle: FABGL_SYNTH_RENDER(SynthWaveform::Triangle); break;
    default:                      FABGL_SYNTH_RENDER(SynthWaveform::Sawtooth); break;
  }
  #undef FABGL_SYNTH_RENDER
}


int SynthVoice::getSample()
{
  int32_t sample = 0;
  render(&sample, 1);
  return sample;
}


int SynthVoice::waveformShape(SynthWaveform waveform, int phase)
{
  phase &= 255;
  switch (waveform) {
    case SynthWaveform::Sine:     return (int) lroundf(127.0f * sinf(phase * 2.0f * (float) M_PI / 256.0f));
    case SynthWaveform::Square:   return phase < 128 ? 127 : -127;
    case SynthWaveform::Pulse:    return phase < 64 ? 127 : -127;
    case SynthWaveform::Triangle: return phase < 128 ? -127 + phase * 2 : 127 - (phase - 128) * 2;
    default:                      return -127 + phase;   // Sawtooth
  }
}


char const * SynthVoice::waveformName(SynthWaveform waveform)
{
  static char const * names[] = { "SINE", "SQUARE", "PULSE 25%", "TRIANGLE", "SAWTOOTH" };
  return names[(int) waveform];
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SynthLFO


SynthLFO::SynthLFO()
  : m_sampleRate(FABGL_SOUNDGEN_DEFAULT_SAMPLE_RATE),
    m_waveform(LFOWaveform::Triangle),
    m_rate(5.0f),
    m_phase(0),
    m_phaseInc(0),
    m_value(0),
    m_randomValue(0),
    m_randomSeed(12345),
    m_cutoffDepth(0),
    m_cutoffDepthQ8(0),
    m_ampDepth(0),
    m_ampDepthQ12(0)
{
  initSynthSineTable();
  setRate(m_rate);
}


void SynthLFO::setSampleRate(int value)
{
  m_sampleRate = value;
  setRate(m_rate);
}


void SynthLFO::setRate(float hz)
{
  m_rate     = tclamp(hz, MIN_RATE, MAX_RATE);
  m_phaseInc = (uint32_t) (m_rate / m_sampleRate * 4294967296.0f);
}


void SynthLFO::setCutoffDepth(int percent)
{
  m_cutoffDepth   = iclamp(percent, 0, 100);
  m_cutoffDepthQ8 = m_cutoffDepth * (ResonantLowPassFilter::MAX_CUTOFF_INDEX / 2) / 100;
}


void SynthLFO::setAmpDepth(int percent)
{
  m_ampDepth    = iclamp(percent, 0, 100);
  m_ampDepthQ12 = m_ampDepth * 4096 / 100;
}


// runs inside the sound generator interrupt: fixed point only
void SynthLFO::advance(int samples)
{
  uint32_t prev  = m_phase;
  uint32_t phase = prev + m_phaseInc * samples;
  m_phase = phase;
  int t = phase >> 16;                       // Q16
  switch (m_waveform) {
    case LFOWaveform::Triangle:
      m_value = t < 32768 ? -32767 + 2 * t : 98303 - 2 * t;
      break;
    case LFOWaveform::Sine:
      m_value = synthSine(phase);
      break;
    case LFOWaveform::Square:
      m_value = t < 32768 ? 32767 : -32767;
      break;
    case LFOWaveform::Sawtooth:
      m_value = iclamp(t - 32768, -32767, 32767);
      break;
    case LFOWaveform::Random:
      if (phase < prev) {                    // new cycle: new random value
        m_randomSeed  = m_randomSeed * 1664525 + 1013904223;
        m_randomValue = iclamp((int32_t) m_randomSeed >> 16, -32767, 32767);
      }
      m_value = m_randomValue;
      break;
  }
}


float SynthLFO::rateFromPosition(int position)
{
  return MIN_RATE * powf(MAX_RATE / MIN_RATE, tclamp(position, 0, 100) / 100.0f);
}


int SynthLFO::waveformShape(LFOWaveform waveform, int phase)
{
  static const int8_t randomSteps[4] = { 60, -110, 115, -30 };
  phase &= 255;
  switch (waveform) {
    case LFOWaveform::Triangle: return phase < 128 ? -127 + phase * 2 : 127 - (phase - 128) * 2;
    case LFOWaveform::Sine:     return (int) lroundf(127.0f * sinf(phase * 2.0f * (float) M_PI / 256.0f));
    case LFOWaveform::Square:   return phase < 128 ? 127 : -127;
    case LFOWaveform::Sawtooth: return -127 + phase;
    default:                    return randomSteps[phase / 64];   // Random
  }
}


char const * SynthLFO::waveformName(LFOWaveform waveform)
{
  static char const * names[] = { "TRIANGLE", "SINE", "SQUARE", "SAWTOOTH", "RANDOM" };
  return names[(int) waveform];
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SynthArpeggiator


SynthArpeggiator::SynthArpeggiator(PolySynth * synth)
  : m_synth(synth),
    m_count(0),
    m_enabled(false),
    m_running(false),
    m_restart(false),
    m_mode(ArpMode::Up),
    m_octaves(1),
    m_tempo(120),
    m_division(ArpDivision::Sixteenth),
    m_gate(50),
    m_latch(false),
    m_sampleRate(16000),
    m_phaseQ8(0),
    m_step(0),
    m_playing(-1),
    m_randomSeed(12345)
{
  portMUX_INITIALIZE(&m_lock);
  updateTiming();
}


void SynthArpeggiator::setSampleRate(int value)
{
  m_sampleRate = value;
  updateTiming();
}


void SynthArpeggiator::setOctaves(int value)
{
  m_octaves = iclamp(value, 1, MAX_OCTAVES);
}


void SynthArpeggiator::setTempo(int bpm)
{
  m_tempo = iclamp(bpm, MIN_TEMPO, MAX_TEMPO);
  updateTiming();
}


void SynthArpeggiator::setDivision(ArpDivision value)
{
  m_division = value;
  updateTiming();
}


void SynthArpeggiator::setGate(int percent)
{
  m_gate = iclamp(percent, MIN_GATE, 100);
  updateTiming();
}


void SynthArpeggiator::updateTiming()
{
  static const uint8_t stepsPerBeat[] = { 1, 2, 3, 4, 6, 8 };
  int stepLen = (int) ((int64_t) m_sampleRate * 60 * 256 / (m_tempo * stepsPerBeat[(int) m_division]));
  m_gateLenQ8 = (int) ((int64_t) stepLen * m_gate / 100);
  m_stepLenQ8 = stepLen;
}


void SynthArpeggiator::setEnabled(bool value)
{
  if (value == m_enabled)
    return;
  if (value) {
    // the held keys become the arpeggio: release the notes they play. The interrupt doesn't start notes yet
    m_synth->stopVoices();
    m_restart = true;
    __sync_synchronize();
    m_enabled = true;
  } else {
    // the interrupt releases the playing note (see advance())
    m_enabled = false;
    portENTER_CRITICAL(&m_lock);
    removeReleased();
    portEXIT_CRITICAL(&m_lock);
  }
}


void SynthArpeggiator::setLatch(bool value)
{
  portENTER_CRITICAL(&m_lock);
  m_latch = value;
  if (!value)
    removeReleased();
  portEXIT_CRITICAL(&m_lock);
}


// removes the notes whose key is released (m_lock taken)
void SynthArpeggiator::removeReleased()
{
  int count = 0;
  for (int i = 0; i < m_count; ++i)
    if (m_held[i]) {
      m_notes[count] = m_notes[i];
      m_held[count]  = true;
      ++count;
    }
  m_count = count;
}


void SynthArpeggiator::keyDown(int note)
{
  portENTER_CRITICAL(&m_lock);
  // only latched notes (no key held): the key starts a new arpeggio
  bool anyHeld = false;
  for (int i = 0; i < m_count; ++i)
    anyHeld |= m_held[i];
  if (!anyHeld)
    m_count = 0;
  int i = 0;
  while (i < m_count && m_notes[i] != note)
    ++i;
  if (i < m_count)
    m_held[i] = true;
  else if (m_count < MAX_NOTES) {
    m_notes[m_count] = note;
    m_held[m_count]  = true;
    if (m_count++ == 0)
      m_restart = true;    // first note: the pattern starts now
  }
  portEXIT_CRITICAL(&m_lock);
}


void SynthArpeggiator::keyUp(int note)
{
  portENTER_CRITICAL(&m_lock);
  for (int i = 0; i < m_count; ++i)
    if (m_notes[i] == note) {
      m_held[i] = false;
      if (!m_latch || !m_enabled)   // latch only while the arpeggiator plays
        removeReleased();
      break;
    }
  portEXIT_CRITICAL(&m_lock);
}


void SynthArpeggiator::clear()
{
  portENTER_CRITICAL(&m_lock);
  m_count = 0;
  portEXIT_CRITICAL(&m_lock);
}


// runs inside the sound generator interrupt
void SynthArpeggiator::advance(int samples)
{
  if (!m_enabled) {
    if (m_running) {
      m_running = false;
      if (m_playing >= 0)
        m_synth->stopVoice(m_playing);
      m_playing = -1;
    }
    return;
  }
  m_running = true;

  int stepLen = m_stepLenQ8;

  if (m_restart) {
    m_restart = false;
    m_step    = 0;
    m_phaseQ8 = stepLen;   // a step now
  } else
    m_phaseQ8 += samples << 8;

  // end of the note: gate elapsed, or no notes left
  if (m_playing >= 0 && ((m_gate < 100 && m_phaseQ8 >= m_gateLenQ8) || m_count == 0)) {
    m_synth->stopVoice(m_playing);
    m_playing = -1;
  }

  if (m_phaseQ8 >= stepLen) {
    m_phaseQ8 -= stepLen;
    if (m_phaseQ8 >= stepLen)   // the tempo has been increased
      m_phaseQ8 = 0;
    int note = nextNote();
    if (m_playing >= 0)
      m_synth->stopVoice(m_playing);   // legato (gate 100%)
    if (note >= 0)
      m_synth->startVoice(note);
    m_playing = note;
  }
}


// next note of the pattern, -1 = none (runs inside the interrupt)
int SynthArpeggiator::nextNote()
{
  int8_t notes[MAX_NOTES];
  portENTER_CRITICAL_ISR(&m_lock);
  int count = m_count;
  memcpy(notes, m_notes, count);
  portEXIT_CRITICAL_ISR(&m_lock);
  if (count == 0)
    return -1;

  auto mode = m_mode;
  if (mode != ArpMode::AsPlayed) {
    // sort by pitch (insertion sort: few notes)
    for (int i = 1; i < count; ++i) {
      int8_t v = notes[i];
      int j = i;
      for (; j > 0 && notes[j - 1] > v; --j)
        notes[j] = notes[j - 1];
      notes[j] = v;
    }
  }

  // pattern: the notes repeated over the octaves
  int len = count * m_octaves;
  int index;
  switch (mode) {
    case ArpMode::Down:
      index  = len - 1 - m_step % len;
      m_step = m_step % len + 1;
      break;
    case ArpMode::UpDown:
    {
      int period = len > 1 ? 2 * len - 2 : 1;
      int pos    = m_step % period;
      index      = pos < len ? pos : period - pos;
      m_step     = pos + 1;
      break;
    }
    case ArpMode::Random:
      m_randomSeed = m_randomSeed * 1664525 + 1013904223;
      index = (int) ((m_randomSeed >> 16) % len);
      break;
    default:   // Up, AsPlayed
      index  = m_step % len;
      m_step = index + 1;
      break;
  }

  int note = notes[index % count] + 12 * (index / count);
  while (note > 127)
    note -= 12;
  return note;
}


char const * SynthArpeggiator::modeName(ArpMode value)
{
  static char const * names[] = { "UP", "DOWN", "UP-DOWN", "RANDOM", "AS PLAYED" };
  return names[(int) value];
}


char const * SynthArpeggiator::divisionName(ArpDivision value)
{
  static char const * names[] = { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
  return names[(int) value];
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////
// PolySynth


// gain fractional bits (1.0 = 1 << GAIN_SHIFT)
static constexpr int GAIN_SHIFT = 20;


PolySynth::PolySynth(int voices)
  : m_soundGenerator(nullptr),
    m_arpeggiator(this),
    m_voicesCount(voices),
    m_waveform(SynthWaveform::Sawtooth),
    m_nextSteal(0),
    m_channel(this),
    m_gain(1 << GAIN_SHIFT),
    m_lfoGain(1 << GAIN_SHIFT)
{
  m_voices = new SynthVoice[voices];
  memset(m_noteInc, 0, sizeof(m_noteInc));
  // default filter envelope: a short sweep that settles low (the amount is 0: the cutoff doesn't move)
  m_filterEnvelope.setAttack(5);
  m_filterEnvelope.setDecay(400);
  m_filterEnvelope.setSustain(30);
  m_filterEnvelope.setRelease(300);
  for (int i = 0; i < voices; ++i) {
    m_voices[i].setup(&m_envelope, &m_filter, &m_filterEnvelope, &m_lfo);
    m_voices[i].setWaveform(m_waveform);
  }
  m_channel.setVolume(127);
}


PolySynth::~PolySynth()
{
  if (m_soundGenerator)
    m_soundGenerator->detach(&m_channel);
  delete [] m_voices;
}


void PolySynth::begin(SoundGenerator * soundGenerator)
{
  m_soundGenerator = soundGenerator;
  int sampleRate = soundGenerator->sampleRate();
  m_envelope.setSampleRate(sampleRate);
  m_filterEnvelope.setSampleRate(sampleRate);
  m_filter.setSampleRate(sampleRate);
  m_lfo.setSampleRate(sampleRate);
  m_arpeggiator.setSampleRate(sampleRate);
  for (int i = 0; i < m_voicesCount; ++i)
    m_voices[i].setSampleRate(sampleRate);
  for (int note = 0; note < 128; ++note)
    m_noteInc[note] = SynthVoice::phaseIncrement(440.0f * powf(2.0f, (note - 69) / 12.0f), sampleRate);
  soundGenerator->attach(&m_channel);
  m_channel.enable(true);
  soundGenerator->play(true);
}


void PolySynth::setWaveform(SynthWaveform value)
{
  m_waveform = value;
  for (int i = 0; i < m_voicesCount; ++i)
    m_voices[i].setWaveform(value);
}


void PolySynth::noteOn(int note)
{
  if (note < 0 || note > 127)
    return;
  // the arpeggiator always tracks the keys: it knows the held ones when enabled
  m_arpeggiator.keyDown(note);
  if (!m_arpeggiator.enabled())
    startVoice(note);
}


void PolySynth::noteOff(int note)
{
  m_arpeggiator.keyUp(note);
  if (!m_arpeggiator.enabled())
    stopVoice(note);
}


void PolySynth::allNotesOff()
{
  m_arpeggiator.clear();
  stopVoices();
}


// no floating point: also called inside the interrupt by the arpeggiator
void PolySynth::startVoice(int note)
{
  SynthVoice * voice = nullptr;
  // same note still sounding (releasing)? reuse its voice
  for (int i = 0; !voice && i < m_voicesCount; ++i)
    if (m_voices[i].note() == note)
      voice = &m_voices[i];
  // free voice?
  for (int i = 0; !voice && i < m_voicesCount; ++i)
    if (m_voices[i].isIdle())
      voice = &m_voices[i];
  // all voices busy: steal a releasing one, otherwise the oldest one
  for (int i = 0; !voice && i < m_voicesCount; ++i)
    if (m_voices[i].state() == SynthVoiceState::Release)
      voice = &m_voices[i];
  if (!voice)
    voice = &m_voices[m_nextSteal++ % m_voicesCount];

  voice->noteOn(note, m_noteInc[note]);
}


void PolySynth::stopVoice(int note)
{
  for (int i = 0; i < m_voicesCount; ++i)
    if (m_voices[i].note() == note && m_voices[i].state() != SynthVoiceState::Release)
      m_voices[i].noteOff();
}


void PolySynth::stopVoices()
{
  for (int i = 0; i < m_voicesCount; ++i)
    m_voices[i].noteOff();
}


// level of a single voice at the full envelope level (Q15): leaves room for the peaks of more notes
static constexpr int MIX_HEADROOM = 24576;   // 0.75


// soft limiter (Q15): linear up to MIX_HEADROOM, then smoothly bent towards the full scale (never reached)
static inline int softClip(int x)
{
  constexpr int R = 32767 - MIX_HEADROOM;
  int a = x < 0 ? -x : x;
  if (a <= MIX_HEADROOM)
    return x;
  int u = a - MIX_HEADROOM;
  int y = MIX_HEADROOM + (int) ((int64_t) R * u / (R + u));
  return x < 0 ? -y : y;
}


// runs inside the sound generator interrupt: fixed point only. Renders BLOCK_SIZE samples (-32767..32767)
void PolySynth::renderBlock(int16_t * dest)
{
  m_arpeggiator.advance(BLOCK_SIZE);
  m_lfo.advance(BLOCK_SIZE);

  int32_t sum[BLOCK_SIZE] = { };
  int levels = 0;
  for (int i = 0; i < m_voicesCount; ++i) {
    auto & voice = m_voices[i];
    if (!voice.isIdle()) {
      voice.render(sum, BLOCK_SIZE);
      levels += voice.level();
    }
  }

  // automatic gain: 1 up to a total envelope level of 1, then 1 / sqrt(total level). Different notes add up in power,
  // not in amplitude: this keeps the loudness constant when more notes play. The peaks that exceed the headroom
  // are bent by the soft limiter.
  // The gain follows the target quickly when it must decrease, slowly when it increases (no level jumps when a note ends)
  constexpr int ONE = SynthVoice::LEVEL_ONE;                   // 4096 = 64 * 64
  int target    = (levels > ONE ? ONE * 64 / isqrt(levels) : ONE) << (GAIN_SHIFT - 12);
  int lfoTarget = m_lfo.ampGain() << (GAIN_SHIFT - 12);
  int volume    = m_channel.volume();

  for (int i = 0; i < BLOCK_SIZE; ++i) {
    m_gain += (target - m_gain) >> (target < m_gain ? 4 : 8);
    // LFO tremolo, smoothed (about 2 ms) so the square and random waveforms don't click
    m_lfoGain += (lfoTarget - m_lfoGain) >> 5;
    int gain = (int) (((int64_t) m_gain * m_lfoGain) >> GAIN_SHIFT);
    int out  = (int) (((int64_t) sum[i] * gain) >> GAIN_SHIFT);  // Q15
    out = softClip((out * MIX_HEADROOM) >> 15);
    dest[i] = iclamp(out * volume / 127, -32767, 32767);
  }
}


int PolySynth::noteFrequency(int note)
{
  return (int) lroundf(440.0f * powf(2.0f, (note - 69) / 12.0f));
}






////////////////////////////////////////////////////////////////////////////////////////////////////
// SoundGenerator::playEffect()


namespace {

struct SoundEffectTaskParams {
  SoundGenerator * generator;
  SoundEffect      effect;
};

int effectMap(int x, int inMin, int inMax, int outMin, int outMax)
{
  return inMax == inMin ? outMax : (x - inMin) * (outMax - outMin) / (inMax - inMin) + outMin;
}

void soundEffectTask(void * arg)
{
  auto params = (SoundEffectTaskParams *) arg;
  auto & e    = params->effect;

  WaveformGenerator * wave = nullptr;
  switch (e.wave) {
    case SoundEffectWave::Square:   wave = new SquareWaveformGenerator;   break;
    case SoundEffectWave::Sine:     wave = new SineWaveformGenerator;     break;
    case SoundEffectWave::Triangle: wave = new TriangleWaveformGenerator; break;
    case SoundEffectWave::Sawtooth: wave = new SawtoothWaveformGenerator; break;
    case SoundEffectWave::Noise:    wave = new NoiseWaveformGenerator;    break;
  }

  if (wave) {
    int sustainVolume = e.sustain * e.volume / 127;

    params->generator->attach(wave);
    wave->setVolume(e.attack == 0 ? (e.decay != 0 ? e.volume : sustainVolume) : 0);
    wave->setFrequency(e.freqStart);
    wave->enable(true);

    int64_t start = esp_timer_get_time() / 1000;
    for (int t; (t = esp_timer_get_time() / 1000 - start) < e.duration; ) {
      if (t < e.attack)
        wave->setVolume(e.volume * t / e.attack);
      else if (t > e.attack && t < e.attack + e.decay)
        wave->setVolume(effectMap(t - e.attack, 0, e.decay, e.volume, sustainVolume));
      else if (t > e.duration - e.release)
        wave->setVolume(effectMap(t - (e.duration - e.release), 0, e.release, sustainVolume, 0));
      else
        wave->setVolume(sustainVolume);

      if (e.sweep != SoundEffectSweep::None) {
        int sweepEnd = e.duration;
        if (e.sweep == SoundEffectSweep::ToRelease)
          sweepEnd = e.duration - e.release;
        else if (e.sweep == SoundEffectSweep::ToSustain)
          sweepEnd = e.attack + e.decay;
        wave->setFrequency(t > sweepEnd ? e.freqEnd : effectMap(t, 0, sweepEnd, e.freqStart, e.freqEnd));
      }
      vTaskDelay(1);
    }

    params->generator->detach(wave);
    wave->enable(false);
    delete wave;
  }

  delete params;
  vTaskDelete(nullptr);
}

}


void SoundGenerator::playEffect(SoundEffect const & effect)
{
  auto params = new SoundEffectTaskParams { this, effect };
  // same core and priority of the original games (core 1 unless single core)
  if (xTaskCreatePinnedToCore(soundEffectTask, "soundEffect", 3072, params, configMAX_PRIORITIES - 1, nullptr, portNUM_PROCESSORS > 1 ? 1 : 0) != pdPASS)
    delete params;
}



} // end of namespace
