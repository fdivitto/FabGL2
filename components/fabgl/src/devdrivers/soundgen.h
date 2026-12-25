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
 * @brief This file contains all the classes of the FabGL sound system
 */




#include <stdint.h>
#include <stddef.h>

#include "freertos/FreeRTOS.h"

#include "fabglconf.h"
#if FABGL_HAS_DAC
  #include "soc/i2s_struct.h"
  #include "soc/sens_struct.h"
#endif
#include "esp_timer.h"
#include "driver/sdm.h"
#if FABGL_HAS_I2S_CODEC
  #include "freertos/task.h"
  #include "freertos/semphr.h"
  #include "driver/i2s_std.h"
  #include "devdrivers/es8311.h"
#endif

#include "fabglconf.h"
#include "fabutils.h"



namespace fabgl {


#define FABGL_SOUNDGEN_DEFAULT_SAMPLE_RATE 16384


// DAC mode specific:
// setting 64 at 16KHz, generates 16000/64=250 interrupts per second
#define FABGL_SOUNDGEN_SAMPLE_BUFFER_SIZE 64



/**
 * @brief Abstract base class for waveform generators. A waveform generator is an audio channel that SoundGenerator mixes with the others.
 *
 * @ingroup audio
 */
class WaveformGenerator {
public:
  WaveformGenerator() : next(nullptr), m_sampleRate(0), m_volume(100), m_enabled(false), m_duration(-1), m_autoDestroy(false), m_autoDetach(false) { }

  virtual ~WaveformGenerator() { }

  /**
   * @brief Sets the output frequency
   *
   * @param value Frequency in Hertz
   */
  virtual void setFrequency(int value) = 0;

  /**
   * @brief Sets the number of samples to play
   *
   * @param value Number of samples to play. -1 = infinite.
   */
  void setDuration(uint32_t value) { m_duration = value; }

  /**
   * @brief Returns the number of samples still to play
   *
   * @return Number of samples still to play. -1 = infinite.
   */
  uint32_t duration() { return m_duration; }

  /**
   * @brief Sets the auto-detach mode
   *
   * @param value If true, this object is detached from the sound generator when there are no more samples to play.
   */
  void setAutoDetach(bool value) { m_autoDetach = value; }

  bool autoDetach() { return m_autoDetach; }

  /**
   * @brief Sets the auto-destroy mode
   *
   * @param value If true, this object is destroyed by the sound generator when there are no more samples to play. This also implies setAutoDetach(true).
   */
  void setAutoDestroy(bool value) { m_autoDestroy = value; m_autoDetach |= value; }

  bool autoDestroy() { return m_autoDestroy; }

  /**
   * @brief Gets the next sample
   *
   * @return Sample value as a signed 8-bit integer (-128..127)
   */
  virtual int getSample() = 0;

  /**
   * @brief Gets the next sample with 16 bit resolution
   *
   * Called instead of getSample() by SoundGenerator when the oversampled output is enabled
   * (SoundGenerator::setOversampling()). The default implementation returns getSample() * 256: generators with more
   * resolution (for example DrumMachine) override it, so their quiet sounds keep their resolution on the 8 bit DAC.
   *
   * @return Sample value as a signed 16-bit integer (-32767..32767)
   */
  virtual int getSample16() { return getSample() << 8; }

  /**
   * @brief Sets the volume of this generator
   *
   * @param value Volume value. Minimum is 0, maximum is 127.
   */
  void setVolume(int value) { m_volume = value; }

  /**
   * @brief Determines the current volume
   *
   * @return Current volume of this generator (0 = minimum, 127 = maximum)
   */
  int volume() { return m_volume; }

  /**
   * @brief Determines whether this generator is enabled or disabled
   *
   * @return True if this generator is enabled
   */
  bool enabled() { return m_enabled; }

  /**
   * @brief Enables or disables this generator
   *
   * Generators are disabled by default and must be enabled to play sound.
   *
   * @param value True to enable the generator, false to disable it
   */
  void enable(bool value) { m_enabled = value; }

  /**
   * @brief Sets the sample rate
   *
   * The default sample rate is FABGL_SOUNDGEN_DEFAULT_SAMPLE_RATE (16384 Hz).
   *
   * @param value Sample rate in Hertz
   */
  void setSampleRate(int value) { m_sampleRate = value; }

  /**
   * @brief Determines the sample rate
   *
   * @return Current sample rate in Hertz
   */
  uint16_t sampleRate() { return m_sampleRate; }

  WaveformGenerator * next;

protected:

  void decDuration() { --m_duration; if (m_duration == 0) m_enabled = false; }

private:
  uint16_t m_sampleRate;
  int8_t   m_volume;
  int8_t   m_enabled;   // 0 = disabled, 1 = enabled
  uint32_t m_duration;  // number of samples to play (-1 = infinite)
  bool     m_autoDestroy; // if true: this object needs to be destroyed by the sound generator when there are no more samples to play
  bool     m_autoDetach;  // if true: this object needs to be autodetached from the sound generator when there are no more samples to play
};


/**
 * @brief Sine waveform generator
 *
 * @ingroup audio
 */
class SineWaveformGenerator : public WaveformGenerator {
public:
  SineWaveformGenerator();

  void setFrequency(int value);

  int getSample();

private:
  uint32_t m_phaseInc;
  uint32_t m_phaseAcc;
  uint16_t m_frequency;
  int16_t  m_lastSample;
};


/**
 * @brief Square waveform generator
 *
 * @ingroup audio
 */
class SquareWaveformGenerator : public WaveformGenerator {
public:
  SquareWaveformGenerator();

  void setFrequency(int value);

  /**
   * @brief Sets the square wave duty cycle
   *
   * @param dutyCycle Duty cycle in the 0..255 range (255 = 100%)
   */
  void setDutyCycle(int dutyCycle);

  int getSample();

private:
  uint32_t m_phaseInc;
  uint32_t m_phaseAcc;
  uint16_t m_frequency;
  int8_t   m_lastSample;
  uint8_t  m_dutyCycle;
};


/**
 * @brief Triangle waveform generator
 *
 * @ingroup audio
 */
class TriangleWaveformGenerator : public WaveformGenerator {
public:
  TriangleWaveformGenerator();

  void setFrequency(int value);

  int getSample();

private:
  uint32_t m_phaseInc;
  uint32_t m_phaseAcc;
  uint16_t m_frequency;
  int8_t   m_lastSample;
};


/**
 * @brief Sawtooth waveform generator
 *
 * @ingroup audio
 */
class SawtoothWaveformGenerator : public WaveformGenerator {
public:
  SawtoothWaveformGenerator();

  void setFrequency(int value);

  int getSample();

private:
  uint32_t m_phaseInc;
  uint32_t m_phaseAcc;
  uint16_t m_frequency;
  int8_t   m_lastSample;
};


/**
 * @brief Noise generator
 *
 * @ingroup audio
 */
class NoiseWaveformGenerator : public WaveformGenerator {
public:
  NoiseWaveformGenerator();

  void setFrequency(int value);

  int getSample();

private:
  uint16_t m_noise;
};


/////////////////////////////////////////////////////////////////////////////////////////////
// "tries" to emulate VIC6561 noise generator
// derived from a reverse engineered VHDL code: http://www.denial.shamani.dk/bb/viewtopic.php?t=8733&start=210

/**
 * @brief Emulates the VIC 6561 (VIC-20) noise generator
 *
 * Based on reverse-engineered VHDL code: http://www.denial.shamani.dk/bb/viewtopic.php?t=8733&start=210
 *
 * @ingroup audio
 */
class VICNoiseGenerator : public WaveformGenerator {
public:
  VICNoiseGenerator();

  void setFrequency(int value);
  uint16_t frequency() { return m_frequency; }

  int getSample();

private:
  static const uint16_t LFSRINIT = 0x0202;
  static const int      CLK      = 4433618;

  uint16_t m_frequency;
  uint16_t m_counter;
  uint16_t m_LFSR;
  uint16_t m_outSR;
};



/**
 * @brief Samples generator
 *
 * Sample data must have the same sample rate as the sound generator.
 * Only signed, uncompressed 8-bit samples are supported.
 *
 * @ingroup audio
 */
class SamplesGenerator : public WaveformGenerator {
public:
  SamplesGenerator(int8_t const * data, int length);

  void setFrequency(int value);

  int getSample();

private:
  int8_t const * m_data;
  int            m_length;
  int            m_index;
};


/** \ingroup Enumerations
 * @brief Sound generation methods
 */
enum class SoundGenMethod {
  DAC,             /**< Use the DAC. Available on GPIO 25 or 26. Very low resource usage. */
  SigmaDelta,      /**< Use sigma-delta modulation. Available on almost all GPIOs. Requires a lot of CPU time at high sample rates. */
  Auto,            /**< Use the DAC when the video output is VGA, sigma-delta when the video output is composite. On targets without DAC (ESP32-S3): the I2S codec of SoundI2SConfig (see SoundGenerator::setI2SConfig()). */
  I2S,             /**< External I2S DAC or codec, 16 bit stereo (ESP32-S3, see SoundGenerator::setI2SConfig()). */
};


/** \ingroup Enumerations
 * @brief Audio codecs configured by SoundGenerator through I2C
 */
enum class SoundCodec {
  None,            /**< Plain I2S DAC, no configuration needed */
  ES8311,          /**< Everest ES8311 (see ES8311 class) */
};


/**
 * @brief I2S output of SoundGenerator (pins, codec, amplifier), used with SoundGenMethod::I2S
 *
 * @ingroup audio
 */
struct SoundI2SConfig {
  int        MCLK          = -1;    /**< Master clock GPIO (256 x sample rate), -1 = not used */
  int        BCLK          = -1;    /**< Bit clock GPIO */
  int        WS            = -1;    /**< Word select (LRCK) GPIO */
  int        DOUT          = -1;    /**< Data output GPIO, -1 = no I2S output */
  int        DIN           = -1;    /**< Data input GPIO (microphone of the codec, see fabgl::Microphone), -1 = none */
  int        ampEnable     = -1;    /**< Amplifier enable GPIO, -1 = none */
  bool       ampActiveHigh = true;  /**< Amplifier enable polarity */
  SoundCodec codec         = SoundCodec::None;  /**< Codec to configure through I2C */
  int        I2CSDA        = -1;    /**< I2C data GPIO of the codec */
  int        I2CSCL        = -1;    /**< I2C clock GPIO of the codec */
  int        codecAddress  = 0x18;  /**< I2C address of the codec */
  int        codecVolume   = 100;   /**< Codec volume, 0..100 (see ES8311::setVolume()) */

  /** @brief Freenove ESP32-S3 Display (FNK0104): ES8311 (MCLK 4, BCLK 5, WS 7, DOUT 8, DIN 6, I2C SDA 16, SCL 15), amplifier enable on GPIO 1 (active low) */
  static SoundI2SConfig FreenoveFNK0104() {
    SoundI2SConfig c;
    c.MCLK = 4; c.BCLK = 5; c.WS = 7; c.DOUT = 8; c.DIN = 6;
    c.ampEnable = 1; c.ampActiveHigh = false;
    c.codec = SoundCodec::ES8311; c.I2CSDA = 16; c.I2CSCL = 15;
    return c;
  }

  /** @brief Freenove ESP32-S3 Display (FNK0115): NS4168 mono amplifier (no codec, no MCLK): BCLK 0, WS 18, DOUT 17 */
  static SoundI2SConfig FreenoveFNK0115() {
    SoundI2SConfig c;
    c.BCLK = 0; c.WS = 18; c.DOUT = 17;
    return c;
  }

  /** @brief Default configuration of the board (see fabgl::Board): FNK0115 or FNK0104 */
  static SoundI2SConfig board();
};


/** @brief Waveform of a SoundEffect */
enum class SoundEffectWave {
  Square,     /**< SquareWaveformGenerator */
  Sine,       /**< SineWaveformGenerator */
  Triangle,   /**< TriangleWaveformGenerator */
  Sawtooth,   /**< SawtoothWaveformGenerator */
  Noise,      /**< NoiseWaveformGenerator */
};


/** @brief Frequency sweep of a SoundEffect: the frequency goes from freqStart to freqEnd... */
enum class SoundEffectSweep {
  None,       /**< ...never: the effect plays at freqStart */
  ToEnd,      /**< ...during the whole effect */
  ToRelease,  /**< ...until the release starts */
  ToSustain,  /**< ...until the sustain starts (attack + decay) */
};


/**
 * @brief A short sound with an ADSR envelope and an optional frequency sweep, played by SoundGenerator::playEffect()
 *
 * Example (fields in declaration order):
 *
 *     // a short click and a falling "laser"
 *     SoundEffect click = { 2, 1, 127, 3, SoundEffectWave::Square, 127, 12, 977, 0, SoundEffectSweep::None };
 *     SoundEffect laser = { 0, 1, 127, 8, SoundEffectWave::Square, 127, 75, 392, 10, SoundEffectSweep::ToEnd };
 *
 * @ingroup audio
 */
struct SoundEffect {
  int              attack;     /**< Attack time in milliseconds (volume from 0 to "volume") */
  int              decay;      /**< Decay time in milliseconds (volume from "volume" to the sustain level) */
  int              sustain;    /**< Sustain level, 0..127 of "volume" */
  int              release;    /**< Release time in milliseconds, at the end of the effect (volume to 0) */
  SoundEffectWave  wave;       /**< Waveform */
  int              volume;     /**< Peak volume, 0..127 */
  int              duration;   /**< Duration in milliseconds (release included) */
  int              freqStart;  /**< Frequency in Hertz */
  int              freqEnd;    /**< Final frequency of the sweep in Hertz */
  SoundEffectSweep sweep;      /**< Frequency sweep */
};


/**
 * @brief SoundGenerator handles audio output
 *
 * SoundGenerator generates audio using the DAC, sigma-delta modulation or an external I2S codec (ESP32-S3). The GPIO and the generation method are specified in the constructor.
 * Applications attach waveform generators (such as SineWaveformGenerator, SquareWaveformGenerator, etc.) and call SoundGenerator::play() to start audio generation.
 *
 * The available generators are:
 * - SineWaveformGenerator
 * - SquareWaveformGenerator
 * - TriangleWaveformGenerator
 * - SawtoothWaveformGenerator
 * - NoiseWaveformGenerator
 * - VICNoiseGenerator
 * - SamplesGenerator
 *
 * @see @ref guide_sound
 *
 * @ingroup audio
 */
class SoundGenerator {

public:

  /**
   * @brief Creates the sound generator. Only one instance is allowed
   *
   * @param sampleRate Sample rate in Hertz.
   * @param gpio GPIO to use. DAC mode is available on GPIO 25 or 26. GPIO_AUTO selects GPIO 25 when genMethod is DAC and GPIO 23 when genMethod is SigmaDelta.
   * @param genMethod Sound generation method: DAC, sigma-delta or automatic. Automatic selects the DAC with VGA output and sigma-delta with composite output.
   *
   * Example:
   *
   *     // create a sound generator with automatic settings (depending on the video output, VGA or CVBS)
   *     SoundGenerator soundGenerator;
   *
   *     // create a sound generator with a 16 kHz sample rate, GPIO 25 in DAC mode
   *     SoundGenerator soundGenerator(16000, GPIO_NUM_25, SoundGenMethod::DAC);
   *
   *     // create a sound generator with a 16 kHz sample rate, GPIO 23 in sigma-delta mode
   *     SoundGenerator soundGenerator(16000, GPIO_NUM_23, SoundGenMethod::SigmaDelta);
   */
  SoundGenerator(int sampleRate = FABGL_SOUNDGEN_DEFAULT_SAMPLE_RATE, gpio_num_t gpio = GPIO_AUTO, SoundGenMethod genMethod = SoundGenMethod::Auto);

  ~SoundGenerator();

  /**
   * @brief Stops playing and removes all attached waveform generators
   */
  void clear();

  /**
   * @brief Starts or stops playing
   *
   * @param value True to start playing, false to stop
   *
   * @return The previous playing state
   *
   * Example:
   *
   *     soundGenerator.play(true);
   */
  bool play(bool value);

  /**
   * @brief Plays the specified samples
   *
   * Starts playing the specified samples immediately; there is no need to call play().
   * This method returns without waiting for the sound to end.
   *
   * @param data Samples to play.
   * @param length Number of samples to play.
   * @param volume Volume value. Minimum is 0, maximum is 127.
   * @param durationMS Duration in milliseconds. 0 = until end of samples, -1 = infinite loop.
   *
   * @return Pointer to the SamplesGenerator object. The object lives only for the duration of the sound.
   */
  SamplesGenerator * playSamples(int8_t const * data, int length, int volume = 100, int durationMS = 0);

  /**
   * @brief Plays the specified waveform
   *
   * Starts playing the specified waveform immediately; there is no need to call play().
   * This method returns without waiting for the sound to end.
   *
   * @param waveform Waveform to play.
   * @param frequency Frequency in Hertz.
   * @param durationMS Duration in milliseconds.
   * @param volume Volume value. Minimum is 0, maximum is 127.
   *
   * Example:
   *
   *     // play a sine wave at 500 Hz for 200 milliseconds
   *     soundGen.playSound(SineWaveformGenerator(), 500, 200);
   *
   *     // play a C major chord for 1 second
   *     soundGen.playSound(SineWaveformGenerator(), 262, 1000);  // C
   *     soundGen.playSound(SineWaveformGenerator(), 330, 1000);  // E
   *     soundGen.playSound(SineWaveformGenerator(), 392, 1000);  // G
   */
  template <typename T>
  void playSound(T const & waveform, int frequency, int durationMS, int volume = 100) {
    auto wf = new T(waveform);
    attach(wf);
    wf->setFrequency(frequency);
    wf->setVolume(volume);
    wf->setAutoDestroy(true);
    wf->setDuration(m_sampleRate / 1000 * durationMS);
    wf->enable(true);
    play(true);
  }

  /**
   * @brief Plays a sound effect (ADSR envelope and frequency sweep) on a new channel
   *
   * The effect is played by a short-lived task that updates volume and frequency every millisecond, so several
   * effects can overlap. This method returns immediately; the effect is copied. Call play(true) once before.
   *
   * @param effect The sound effect.
   *
   * Example:
   *
   *     soundGen.play(true);
   *     soundGen.playEffect({ 5, 0, 127, 39, SoundEffectWave::Triangle, 127, 44, 352, 275, SoundEffectSweep::ToEnd });
   */
  void playEffect(SoundEffect const & effect);

  /**
   * @brief Determines whether the sound generator is playing
   *
   * @return True when playing, false otherwise
   */
  bool playing() { return m_play; }

  WaveformGenerator * channels() { return m_channels; }

  /**
   * @brief Attaches a waveform generator
   *
   * @param value Pointer to the waveform generator to attach
   *
   * Example:
   *
   *     SineWaveformGenerator sine;
   *     soundGenerator.attach(&sine);
   *     sine.enable(true);
   *     sine.setFrequency(500);  // 500 Hz
   */
  void attach(WaveformGenerator * value);

  /**
   * @brief Detaches a waveform generator
   *
   * @param value Pointer to the waveform generator to detach
   */
  void detach(WaveformGenerator * value);

  /**
   * @brief Sets the overall volume
   *
   * @param value Volume value. Minimum is 0, maximum is 127.
   */
  void setVolume(int value) { m_volume = value; }

  /**
   * @brief Determines the current overall volume
   *
   * @return Current overall volume (0 = minimum, 127 = maximum)
   */
  int volume() { return m_volume; }

  /**
   * @brief Determines the sample rate
   *
   * @return Sample rate in Hertz
   */
  int sampleRate() { return m_sampleRate; }

  /**
   * @brief Enables the oversampled output of the DAC (DAC mode only)
   *
   * The DAC has only 8 bits: the tail of a quiet sound uses a few levels, and the rounding error follows the
   * waveform (a buzzing distortion at the same pitch). With oversampling the DAC runs at sampleRate * factor:
   * the samples are mixed with 16 bit resolution (WaveformGenerator::getSample16()), interpolated and converted to
   * 8 bit by a second order noise shaper, that moves the rounding error above the audio band. At 22050 Hz with
   * factor 16 (352.8 kHz) the audible error drops by about 50 dB.
   *
   * Costs: CPU time in the sound interrupt (about 20 cycles per output sample: 7 M cycles per second at 352.8 kHz),
   * DMA buffers of 2 * 128 * factor bytes. The ultrasonic noise goes to the audio output: an amplifier filters it.
   * Must be called before the first play() (also before attaching generators that start playing). Default 1
   * (disabled: the output is the same as before). Ignored in sigma-delta mode.
   *
   * @param factor Oversampling factor: 1 (disabled), 2, 4, 8 or 16
   */
  void setOversampling(int factor);

  /** @brief Gets the oversampling factor (see setOversampling()) */
  int oversampling() { return 1 << m_oversamplingShift; }

#if FABGL_HAS_I2S_CODEC
  /**
   * @brief Sets the I2S output used by SoundGenMethod::I2S and SoundGenMethod::Auto (targets without DAC)
   *
   * Call before the first play(). The default on ESP32-S3 is SoundI2SConfig::FreenoveFNK0104().
   * The samples are mixed with 16 bit resolution (WaveformGenerator::getSample16()) by a task on
   * CoreUsage::quietCore() and sent as 16 bit stereo; setOversampling() is ignored.
   *
   * @param config Pins, codec and amplifier
   */
  static void setI2SConfig(SoundI2SConfig const & config) { s_I2SConfig = config; s_I2SConfigSet = true; }

  /** @brief Gets the I2S output configuration (see setI2SConfig()) */
  static SoundI2SConfig const & I2SConfig();

  /**
   * @brief Sets the volume of the codec (SoundGenMethod::I2S with a codec)
   *
   * @param value Volume, 0 (mute) to 100 (0 dB)
   */
  void setCodecVolume(int value);

  /**
   * @brief Starts the I2S output with the microphone input of the codec (used by fabgl::Microphone)
   *
   * Input and output share the clocks: call it before the first play().
   *
   * @return False when the output has no input pin (SoundI2SConfig::DIN), or it was already started without the input
   */
  bool openInput();

  /** @brief I2S input channel (nullptr = not open), see openInput() */
  i2s_chan_handle_t inputChannel() { return m_i2sInChan; }

  /** @brief Codec (nullptr = none, or not started) */
  ES8311 * codec() { return m_codec; }
#endif


private:

  static void ISRHandler(void * arg);     // used in DAC mode
  static void ISRHandlerOversampled(void * arg);  // used in DAC mode with oversampling
  static void timerHandler(void * args);  // used in sigma-delta mode

  void dac_init();
  void sigmadelta_init();
#if FABGL_HAS_I2S_CODEC
  bool i2s_init();
  void i2s_end();
  static void i2sTask(void * arg);
#endif
  void detachNoSuspend(WaveformGenerator * value);
  void setDMANode(int index, volatile uint16_t * buf, int len);
  void init();
  
  int getSample();
  int getSample16();


  WaveformGenerator * m_channels;

  uint16_t *          m_sampleBuffer[2];

  int8_t              m_volume;

  uint16_t            m_sampleRate;

  bool                m_play;
  
  gpio_num_t          m_gpio;
  
  intr_handle_t       m_isr_handle;
  
  lldesc_t volatile * m_DMAChain;
  
  SoundGenMethod      m_genMethod;
  
  bool                m_initDone;
  
  esp_timer_handle_t  m_timerHandle;

  sdm_channel_handle_t m_sdmChannel;   // used by sigma-delta generator

  // oversampled output (DAC mode)
  uint8_t             m_oversamplingShift = 0;  // log2 of the factor
  int32_t             m_nsPrev = 0;             // previous 16 bit sample (interpolation)
  int32_t             m_nsE1   = 0;             // noise shaper errors
  int32_t             m_nsE2   = 0;

#if FABGL_HAS_I2S_CODEC
  // I2S output
  static SoundI2SConfig s_I2SConfig;
  static bool           s_I2SConfigSet;   // false = SoundI2SConfig::board() at the first use
  i2s_chan_handle_t   m_i2sChan   = nullptr;
  i2s_chan_handle_t   m_i2sInChan = nullptr;   // microphone input (openInput())
  bool                m_useInput  = false;
  TaskHandle_t        m_i2sTask   = nullptr;
  SemaphoreHandle_t   m_mixMutex  = nullptr;   // held while the task mixes a block
  I2C *               m_i2c       = nullptr;
  ES8311 *            m_codec     = nullptr;
#endif

};


///////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Synthesizer: ADSREnvelope, ResonantLowPassFilter, SynthVoice, PolySynth


/**
 * @brief ADSR envelope parameters (attack, decay, sustain, release), shared by the voices of a synthesizer
 *
 * Times are in milliseconds, sustain is a percentage of the full level. The parameters can be changed while
 * the voices are playing. The envelope is applied by SynthVoice in fixed point (no floating point in the sound
 * generator interrupt).
 *
 * @ingroup audio
 */
class ADSREnvelope {

public:

  /** @brief Full envelope level (fixed point) */
  static constexpr int MAX_LEVEL = 1 << 24;

  ADSREnvelope();

  /**
   * @brief Sets the sample rate (SynthVoice and PolySynth set it automatically)
   *
   * @param value Sample rate in Hertz
   */
  void setSampleRate(int value);

  /**
   * @brief Sets the attack time: from silence to the full level
   *
   * @param ms Time in milliseconds
   */
  void setAttack(int ms)           { m_attackMs = ms; m_attackInc = msToInc(ms); }

  /**
   * @brief Sets the decay time: from the full level to the sustain level
   *
   * @param ms Time in milliseconds (from the full level to silence, when sustain is 0)
   */
  void setDecay(int ms)            { m_decayMs = ms; m_decayInc = msToInc(ms); }

  /**
   * @brief Sets the sustain level, kept while the note is held
   *
   * @param percent Level as a percentage of the full level (0..100)
   */
  void setSustain(int percent)     { m_sustainPercent = percent; m_sustainLevel = (int64_t) MAX_LEVEL * percent / 100; }

  /**
   * @brief Sets the release time: from the full level to silence, after the note is released
   *
   * @param ms Time in milliseconds
   */
  void setRelease(int ms)          { m_releaseMs = ms; m_releaseInc = msToInc(ms); }

  /** @brief Gets the attack time in milliseconds */
  int attack()                     { return m_attackMs; }

  /** @brief Gets the decay time in milliseconds */
  int decay()                      { return m_decayMs; }

  /** @brief Gets the sustain level in percent */
  int sustain()                    { return m_sustainPercent; }

  /** @brief Gets the release time in milliseconds */
  int release()                    { return m_releaseMs; }

  // used by SynthVoice (level increments per sample)
  int attackInc()                  { return m_attackInc; }
  int decayInc()                   { return m_decayInc; }
  int sustainLevel()               { return m_sustainLevel; }
  int releaseInc()                 { return m_releaseInc; }

private:

  int msToInc(int ms);

  int          m_sampleRate;
  int          m_attackMs;
  int          m_decayMs;
  int          m_sustainPercent;
  int          m_releaseMs;
  volatile int m_attackInc;
  volatile int m_decayInc;
  volatile int m_sustainLevel;
  volatile int m_releaseInc;
};



/**
 * @brief Resonant low-pass filter parameters, shared by the voices of a synthesizer
 *
 * Four pole (24 dB/octave) ladder filter, modeled on the classic analog synthesizer filters: four one-pole stages
 * in series with a negative feedback from the output to the input. The feedback creates the resonance peak at the
 * cutoff frequency; at the maximum resonance the filter self-oscillates (it "sings" at the cutoff frequency).
 * A soft saturation of the feedback signal keeps the resonance bounded, like in the analog filters: small signals
 * see the linear filter, while the self-oscillation grows until the saturation limits it (about at full scale).
 *
 * The stages are "zero delay feedback" (topology-preserving transform) one-pole filters: cutoff and resonance stay
 * accurate up to MAX_CUTOFF.
 *
 * Each voice has its own cutoff: the base cutoff (setCutoff()) moved by the voice filter envelope, scaled by the
 * envelope amount (setEnvelopeAmount()). Each voice keeps its own filter state and coefficients
 * (ResonantLowPassFilter::State, ResonantLowPassFilter::Coeffs), interpolated by SynthVoice every few samples from
 * a table of CUTOFF_STEPS cutoff frequencies on a logarithmic scale. The table is calculated in floating point when
 * the sample rate or the resonance change: the sound generator interrupt (no floating point unit there) only
 * interpolates it, with no divisions.
 *
 * @ingroup audio
 */
class ResonantLowPassFilter {

public:

  /** @brief Fractional bits of the coefficients that can be greater than 1 (fb, in, k, comp) */
  static constexpr int COEFF_SHIFT = 28;

  /** @brief Minimum cutoff frequency in Hertz */
  static constexpr int MIN_CUTOFF  = 50;

  /** @brief Maximum cutoff frequency in Hertz (must be lower than half the sample rate) */
  static constexpr int MAX_CUTOFF  = 7000;

  /** @brief Maximum resonance: the filter self-oscillates */
  static constexpr float MAX_RESONANCE = 1.0f;

  /** @brief Number of cutoff frequencies of the coefficients table (logarithmic scale from MIN_CUTOFF to MAX_CUTOFF) */
  static constexpr int CUTOFF_STEPS = 256;

  /** @brief Maximum cutoff index (Q8 fixed point: 8 fractional bits) */
  static constexpr int MAX_CUTOFF_INDEX = (CUTOFF_STEPS - 1) << 8;

  /** @brief Filter coefficients of a voice (fixed point: Q31 when lower than 1, Q28 otherwise) */
  struct Coeffs {
    int32_t g;               // one-pole stage gain G = g / (1 + g) (Q31)
    int32_t s1, s2, s3, s4;  // contribution of the stage states to the output: G^3(1-G), G^2(1-G), G(1-G), 1-G (Q31)
    int32_t fb;              // feedback k / (1 + k G^4) (Q28)
    int32_t in;              // input gain (with passband compensation) / (1 + k G^4) (Q28)
    int32_t g4;              // G^4 (Q31)
    int32_t k;               // feedback k (Q28)
    int32_t comp;            // input gain (with passband compensation) (Q28)
  };

  /** @brief Filter state of one voice (states of the four stages, Q23) */
  struct State {
    int32_t s1 = 0, s2 = 0, s3 = 0, s4 = 0;

    void reset() { s1 = s2 = s3 = s4 = 0; }
  };

  ResonantLowPassFilter();

  /**
   * @brief Sets the sample rate (SynthVoice and PolySynth set it automatically)
   *
   * @param value Sample rate in Hertz
   */
  void setSampleRate(int value);

  /**
   * @brief Sets the cutoff frequency
   *
   * @param hz Frequency in Hertz (MIN_CUTOFF..MAX_CUTOFF)
   */
  void setCutoff(int hz);

  /** @brief Gets the cutoff frequency in Hertz */
  int cutoff()                    { return m_cutoff; }

  /**
   * @brief Sets how much the filter envelope moves the cutoff frequency
   *
   * @param percent -100..100. 100 = at the full envelope level the cutoff moves up by the whole range
   *                (MIN_CUTOFF to MAX_CUTOFF, about 7 octaves). Negative values move it down. 0 = no envelope
   */
  void setEnvelopeAmount(int percent);

  /** @brief Gets the filter envelope amount (-100..100) */
  int envelopeAmount()            { return m_envAmount; }

  /**
   * @brief Sets the resonance
   *
   * @param value Resonance (0..MAX_RESONANCE). 0 = no resonance, MAX_RESONANCE = self-oscillation
   */
  void setResonance(float value);

  /** @brief Gets the resonance (0..MAX_RESONANCE) */
  float resonance()               { return m_resonance; }

  /**
   * @brief Enables or disables (bypasses) the filter
   *
   * @param value True to enable the filter
   */
  void setEnabled(bool value)     { m_enabled = value; }

  /** @brief Determines whether the filter is enabled */
  bool enabled()                  { return m_enabled; }

  /**
   * @brief Calculates the magnitude response of the filter (floating point: do not call from the sound generator interrupt)
   *
   * This is the response of the linear filter (no saturation).
   *
   * @param freq Frequency in Hertz
   *
   * @return Gain at "freq" in dB (very high values when the filter self-oscillates)
   */
  float responseDB(float freq);

  /**
   * @brief Maps a linear position (for example a knob) to a cutoff frequency on a logarithmic scale
   *
   * @param position Position (0..100)
   *
   * @return Cutoff frequency (MIN_CUTOFF..MAX_CUTOFF)
   */
  static int cutoffFromPosition(int position);

  /**
   * @brief Maps a linear position (for example a knob) to a resonance
   *
   * @param position Position (0..100)
   *
   * @return Resonance (0..MAX_RESONANCE)
   */
  static float resonanceFromPosition(int position);

  /**
   * @brief Gets the cutoff index of the base cutoff frequency (used by SynthVoice)
   *
   * @return Index in the cutoff table (0..MAX_CUTOFF_INDEX, Q8)
   */
  int cutoffIndex()               { return m_cutoffIndex; }

  /**
   * @brief Calculates the cutoff index offset produced by the filter envelope (fixed point, used by SynthVoice)
   *
   * @param level Envelope level (0..SynthVoice::LEVEL_ONE)
   *
   * @return Offset to add to cutoffIndex() (Q8)
   */
  int envelopeOffset(int level)   { return (m_envAmountQ8 * level) >> 12; }

  /**
   * @brief Calculates the coefficients for a cutoff (fixed point, used by SynthVoice inside the sound generator interrupt)
   *
   * @param cutoffIndex Index in the cutoff table (0..MAX_CUTOFF_INDEX, Q8: values between two steps are interpolated)
   * @param c Receives the coefficients
   */
  void calcCoeffs(int cutoffIndex, Coeffs & c);

  /**
   * @brief Filters one sample (fixed point, used inside the sound generator interrupt)
   *
   * @param state State of the voice
   * @param c Coefficients of the voice (see calcCoeffs())
   * @param sample Input sample (Q15: -32768..32767)
   *
   * @return Filtered sample (Q15). The resonance can take it beyond the input range: it is not clipped here
   */
  __attribute__((always_inline)) int process(State & state, Coeffs const & c, int sample)
  {
    // 32 bit arithmetic only (high word of the 32x32 products): 64 bit sums need too many registers on the ESP32
    int32_t x = sample << 8;                                  // Q23

    // the output is y4 = G^4 u + S, where S depends only on the stage states. Solving u = comp x - k y4 for u
    // (zero delay feedback) gives the linear solution u = (comp x - k S) / (1 + k G^4) ...
    int32_t S  = (mulHigh(c.s1, state.s1) + mulHigh(c.s2, state.s2) + mulHigh(c.s3, state.s3) + mulHigh(c.s4, state.s4)) << 1;
    int32_t u  = (mulHigh(c.in, x) - mulHigh(c.fb, S)) << 4;
    // ... then the feedback is saturated: u = comp x - k sat(y4). When y4 is in the linear range u doesn't change
    int32_t y4 = (mulHigh(c.g4, u) << 1) + S;
    int32_t sy = saturate(y4);
    if (sy != y4)
      u = (mulHigh(c.comp, x) - mulHigh(c.k, sy)) << 4;

    // four one-pole stages (trapezoidal integrators)
    u = stage(c.g, state.s1, u);
    u = stage(c.g, state.s2, u);
    u = stage(c.g, state.s3, u);
    u = stage(c.g, state.s4, u);

    return iclamp(u >> 8, -(1 << 18), (1 << 18));          // safety net
  }

private:

  // high word of the 64 bit product: a single instruction (mulsh) on the ESP32
  __attribute__((always_inline)) static int32_t mulHigh(int32_t a, int32_t b)
  {
    return (int32_t) (((int64_t) a * b) >> 32);
  }

  __attribute__((always_inline)) static int32_t stage(int32_t g, int32_t & s, int32_t x)
  {
    int32_t v = mulHigh(g, x - s) << 1;                       // g is Q31
    int32_t y = v + s;
    s = y + v;
    return y;
  }

  // soft saturation (Q23): linear up to 1.0, then smoothly bent towards 2.0 (applied to the feedback)
  __attribute__((always_inline)) static int32_t saturate(int32_t x)
  {
    constexpr int32_t K = 1 << 23;
    int32_t a = x < 0 ? -x : x;
    if (a <= K)
      return x;
    int32_t d = a - K;
    int32_t y = K + (int32_t) (((int64_t) K * d) / (K + d));
    return x < 0 ? -y : y;
  }

  void buildTable();
  void updateResonance();

  // coefficients that depend only on the cutoff
  // coefficients for each cutoff of the table (fb and in depend also on the resonance)
  struct Step {
    int32_t g, s1, s2, s3, s4, g4, fb, in;
  };

  Step          m_table[CUTOFF_STEPS];
  volatile bool m_enabled;
  int           m_sampleRate;
  int           m_cutoff;
  volatile int  m_cutoffIndex;
  float         m_resonance;
  volatile int  m_k;              // feedback (Q28)
  volatile int  m_comp;           // input gain (Q28)
  int           m_envAmount;
  volatile int  m_envAmountQ8;    // cutoff index offset at the full envelope level (Q8)
};



/** \ingroup Enumerations
 * @brief Waveforms of SynthVoice
 */
enum class SynthWaveform {
  Sine,       /**< Sine */
  Square,     /**< Square (50% duty cycle) */
  Pulse,      /**< Pulse (25% duty cycle) */
  Triangle,   /**< Triangle */
  Sawtooth,   /**< Sawtooth */
};


/** \ingroup Enumerations
 * @brief Waveforms of SynthLFO
 */
enum class LFOWaveform {
  Triangle,   /**< Triangle */
  Sine,       /**< Sine */
  Square,     /**< Square */
  Sawtooth,   /**< Sawtooth (rising) */
  Random,     /**< Random values held for one cycle (sample and hold) */
};


/**
 * @brief Low frequency oscillator of a synthesizer: modulates the filter cutoff (wah) and the amplitude (tremolo)
 *
 * One LFO is shared by all the voices of PolySynth: it is free running (not restarted by the notes).
 * The parameters can be changed while the voices are playing. The LFO runs in fixed point inside the sound
 * generator interrupt.
 *
 * @ingroup audio
 */
class SynthLFO {

public:

  /** @brief Minimum rate in Hertz */
  static constexpr float MIN_RATE = 0.1f;

  /** @brief Maximum rate in Hertz */
  static constexpr float MAX_RATE = 20.0f;

  SynthLFO();

  /**
   * @brief Sets the sample rate (PolySynth sets it automatically)
   *
   * @param value Sample rate in Hertz
   */
  void setSampleRate(int value);

  /**
   * @brief Selects the waveform
   *
   * @param value The waveform
   */
  void setWaveform(LFOWaveform value)   { m_waveform = value; }

  /** @brief Gets the waveform */
  LFOWaveform waveform()                { return m_waveform; }

  /**
   * @brief Sets the rate (frequency)
   *
   * @param hz Rate in Hertz (MIN_RATE..MAX_RATE)
   */
  void setRate(float hz);

  /** @brief Gets the rate in Hertz */
  float rate()                          { return m_rate; }

  /**
   * @brief Sets how much the LFO moves the filter cutoff
   *
   * @param percent 0..100. 100 = the cutoff moves up and down by half the cutoff range (about 3.5 octaves)
   */
  void setCutoffDepth(int percent);

  /** @brief Gets the cutoff modulation depth (0..100) */
  int cutoffDepth()                     { return m_cutoffDepth; }

  /**
   * @brief Sets how much the LFO changes the amplitude (tremolo)
   *
   * @param percent 0..100. 100 = the amplitude goes from full level down to silence
   */
  void setAmpDepth(int percent);

  /** @brief Gets the amplitude modulation depth (0..100) */
  int ampDepth()                        { return m_ampDepth; }

  /**
   * @brief Advances the LFO (fixed point, used by PolySynth inside the sound generator interrupt)
   *
   * @param samples Number of samples
   */
  void advance(int samples = 1);

  /**
   * @brief Gets the current LFO value
   *
   * @return Value in Q15 (-32767..32767)
   */
  int value()                           { return m_value; }

  /**
   * @brief Gets the current cutoff modulation (fixed point, used by SynthVoice)
   *
   * @return Offset to add to the cutoff index (Q8, see ResonantLowPassFilter::calcCoeffs())
   */
  int cutoffOffset()                    { return (m_value * m_cutoffDepthQ8) >> 15; }

  /**
   * @brief Gets the current amplitude modulation (fixed point, used by PolySynth)
   *
   * @return Gain (0..4096 = 1.0)
   */
  int ampGain()                         { return 4096 - ((m_ampDepthQ12 * (32767 - m_value)) >> 16); }

  /**
   * @brief Maps a linear position (for example a knob) to a rate on a logarithmic scale
   *
   * @param position Position (0..100)
   *
   * @return Rate in Hertz (MIN_RATE..MAX_RATE)
   */
  static float rateFromPosition(int position);

  /**
   * @brief Calculates the shape of a waveform, for display purposes (not for the sound generator interrupt)
   *
   * Random returns a fixed pattern of steps.
   *
   * @param waveform The waveform
   * @param phase Phase in a cycle (0..255)
   *
   * @return Sample value (-127..127)
   */
  static int waveformShape(LFOWaveform waveform, int phase);

  /**
   * @brief Gets the name of a waveform
   *
   * @param waveform The waveform
   *
   * @return Name in upper case (for example "TRIANGLE")
   */
  static char const * waveformName(LFOWaveform waveform);

private:

  int                    m_sampleRate;
  volatile LFOWaveform   m_waveform;
  float                  m_rate;
  uint32_t               m_phase;
  volatile uint32_t      m_phaseInc;
  int                    m_value;
  int                    m_randomValue;
  uint32_t               m_randomSeed;
  int                    m_cutoffDepth;
  volatile int           m_cutoffDepthQ8;
  int                    m_ampDepth;
  volatile int           m_ampDepthQ12;
};



/** \ingroup Enumerations
 * @brief States of SynthVoice envelope
 */
enum class SynthVoiceState {
  Idle,       /**< Not playing */
  Attack,     /**< Attack phase */
  Decay,      /**< Decay phase */
  Sustain,    /**< Sustain phase (note held) */
  Release,    /**< Release phase (note released) */
};


/**
 * @brief A synthesizer voice: a band-limited oscillator followed by a resonant low-pass filter, shaped by an ADSR envelope
 *
 * A second ADSR envelope (the filter envelope) and the LFO move the cutoff frequency of the voice filter.
 * The oscillator runs at 16 bit resolution with a 32 bit phase accumulator. Square, pulse and sawtooth waveforms are
 * band-limited (PolyBLEP): their discontinuities are smoothed, so the harmonics above half the sample rate don't
 * fold back as unwanted (non harmonic) tones.
 * The envelopes and the filter parameters are shared objects (see setup()). Usually voices are managed by PolySynth,
 * which mixes them into one SoundGenerator channel.
 *
 * @ingroup audio
 */
class SynthVoice {

public:

  SynthVoice();

  /**
   * @brief Sets the sample rate (PolySynth sets it automatically)
   *
   * @param value Sample rate in Hertz
   */
  void setSampleRate(int value);

  /**
   * @brief Sets the shared envelopes and filter parameters
   *
   * @param envelope Amplitude envelope parameters
   * @param filter Filter parameters (nullptr = no filter)
   * @param filterEnvelope Filter envelope parameters (nullptr = no filter envelope)
   * @param lfo LFO that modulates the filter cutoff (nullptr = no LFO)
   */
  void setup(ADSREnvelope * envelope, ResonantLowPassFilter * filter, ADSREnvelope * filterEnvelope = nullptr, SynthLFO * lfo = nullptr);

  /**
   * @brief Selects the oscillator waveform. It can be changed while the voice is playing
   *
   * @param waveform The waveform
   */
  void setWaveform(SynthWaveform waveform)   { m_waveform = waveform; }

  /**
   * @brief Sets the oscillator frequency
   *
   * @param value Frequency in Hertz
   */
  void setFrequency(float value);

  /**
   * @brief Starts a note (attack phase). A voice still playing restarts from its current level
   *
   * @param note MIDI note number (60 = C4, 69 = A4 = 440 Hz)
   */
  void noteOn(int note);

  /**
   * @brief Starts a note with a precalculated oscillator phase increment (no floating point: usable inside the
   * sound generator interrupt)
   *
   * @param note MIDI note number
   * @param phaseInc Phase increment per sample (see phaseIncrement())
   */
  void noteOn(int note, uint32_t phaseInc);

  /**
   * @brief Calculates the oscillator phase increment of a frequency
   *
   * @param frequency Frequency in Hertz
   * @param sampleRate Sample rate in Hertz
   *
   * @return Phase increment per sample (limited to sample rate / 4)
   */
  static uint32_t phaseIncrement(float frequency, int sampleRate);

  /**
   * @brief Releases the note (release phase)
   */
  void noteOff();

  /**
   * @brief Gets the playing note
   *
   * @return MIDI note number, -1 when the voice is idle
   */
  int note()                { return m_note; }

  /**
   * @brief Gets the envelope state
   *
   * @return The envelope state
   */
  SynthVoiceState state()   { return m_state; }

  /**
   * @brief Determines whether the voice is idle (not playing)
   *
   * @return True if the voice is idle
   */
  bool isIdle()             { return m_state == SynthVoiceState::Idle; }

  /**
   * @brief Calculates the next samples and adds them to a buffer (fixed point, used inside the sound generator interrupt)
   *
   * Advances envelopes, oscillator and filter. The filter coefficients are recalculated every CONTROL_PERIOD
   * samples: PolySynth renders blocks of CONTROL_PERIOD samples. Rendering blocks avoids a chain of function calls
   * for every sample, which is expensive on the ESP32 (register window spills).
   *
   * @param buffer Samples are added to this buffer: Q15 (-32768..32767 at the full envelope level; the filter
   *               resonance can exceed this range)
   * @param count Number of samples
   */
  void render(int32_t * buffer, int count);

  /**
   * @brief Calculates the next sample (fixed point, used inside the sound generator interrupt). See render()
   *
   * @return Sample in Q15
   */
  int getSample();

  /** @brief The filter coefficients are recalculated every CONTROL_PERIOD samples */
  static constexpr int CONTROL_PERIOD = 16;

  /**
   * @brief Gets the current level of the amplitude envelope
   *
   * @return Level (0..LEVEL_ONE)
   */
  int level()               { return m_level >> LEVEL_SHIFT; }

  /**
   * @brief Gets the current level of the filter envelope
   *
   * @return Level (0..LEVEL_ONE)
   */
  int filterEnvelopeLevel() { return m_filterLevel >> LEVEL_SHIFT; }

  /** @brief Envelope level returned by level() at the full level */
  static constexpr int LEVEL_ONE = 4096;

  /**
   * @brief Calculates the shape of a waveform, for display purposes (uses floating point: not for the sound generator interrupt)
   *
   * @param waveform The waveform
   * @param phase Phase in a cycle (0..255)
   *
   * @return Sample value (-127..127)
   */
  static int waveformShape(SynthWaveform waveform, int phase);

  /**
   * @brief Gets the name of a waveform
   *
   * @param waveform The waveform
   *
   * @return Name in upper case (for example "SAWTOOTH")
   */
  static char const * waveformName(SynthWaveform waveform);

private:

  static constexpr int LEVEL_SHIFT = 12;   // ADSREnvelope::MAX_LEVEL (1 << 24) >> 12 = LEVEL_ONE

  template <int WAVEFORM, bool FILTER> void renderLoop(int32_t * buffer, int count);

  ADSREnvelope *                 m_envelope;
  ResonantLowPassFilter *        m_filter;
  ADSREnvelope *                 m_filterEnvelope;
  SynthLFO *                     m_lfo;
  ResonantLowPassFilter::State   m_filterState;
  ResonantLowPassFilter::Coeffs  m_filterCoeffs;
  int                            m_controlCounter;
  volatile SynthVoiceState       m_filterEnvState;
  int                            m_filterLevel;
  int                            m_sampleRate;
  volatile SynthWaveform         m_waveform;
  uint32_t                       m_phase;
  volatile uint32_t              m_phaseInc;
  int                            m_note;
  volatile SynthVoiceState       m_state;
  int                            m_level;
};


/** \ingroup Enumerations
 * @brief Note orders of SynthArpeggiator
 */
enum class ArpMode {
  Up,         /**< From the lowest to the highest note */
  Down,       /**< From the highest to the lowest note */
  UpDown,     /**< Up then down (the highest and lowest notes are not repeated) */
  Random,     /**< Random notes */
  AsPlayed,   /**< In the order the keys were pressed */
};


/** \ingroup Enumerations
 * @brief Note lengths (steps) of SynthArpeggiator, relative to the tempo (a beat is a quarter note)
 */
enum class ArpDivision {
  Quarter,            /**< 1/4: one note per beat */
  Eighth,             /**< 1/8: two notes per beat */
  EighthTriplet,      /**< 1/8T: three notes per beat */
  Sixteenth,          /**< 1/16: four notes per beat */
  SixteenthTriplet,   /**< 1/16T: six notes per beat */
  ThirtySecond,       /**< 1/32: eight notes per beat */
};


class PolySynth;


/**
 * @brief Arpeggiator of PolySynth: plays the held notes one at a time, in a pattern, at the tempo
 *
 * When enabled, PolySynth::noteOn() and PolySynth::noteOff() don't play the notes: they add and remove them from the
 * arpeggio. The pattern (mode) repeats the notes over one to four octaves. Each step lasts a division of the beat;
 * the gate sets how much of the step the note sounds (100% = legato).
 * With latch on, the notes keep playing after the keys are released; the next key pressed after releasing all keys
 * starts a new arpeggio (keys pressed while others are held are added to it).
 *
 * The arpeggiator runs inside the sound generator interrupt (fixed point, block resolution: 16 samples), so its
 * timing doesn't depend on the application. Get it with PolySynth::arpeggiator().
 *
 * Example:
 *
 *     auto & arp = synth.arpeggiator();
 *     arp.setMode(ArpMode::UpDown);
 *     arp.setOctaves(2);
 *     arp.setTempo(120);
 *     arp.setDivision(ArpDivision::Sixteenth);
 *     arp.setLatch(true);
 *     arp.setEnabled(true);
 *     synth.noteOn(60);    // C4, E4, G4: arpeggiated
 *     synth.noteOn(64);
 *     synth.noteOn(67);
 *
 * @ingroup audio
 */
class SynthArpeggiator {

public:

  /** @brief Maximum number of notes in the arpeggio (more notes are ignored) */
  static constexpr int MAX_NOTES   = 16;

  /** @brief Minimum tempo in beats per minute */
  static constexpr int MIN_TEMPO   = 30;

  /** @brief Maximum tempo in beats per minute */
  static constexpr int MAX_TEMPO   = 300;

  /** @brief Maximum octaves range */
  static constexpr int MAX_OCTAVES = 4;

  /** @brief Minimum gate (percent of the step) */
  static constexpr int MIN_GATE    = 5;

  SynthArpeggiator(PolySynth * synth);

  /**
   * @brief Sets the sample rate (PolySynth sets it automatically)
   *
   * @param value Sample rate in Hertz
   */
  void setSampleRate(int value);

  /**
   * @brief Enables or disables the arpeggiator
   *
   * Enabling it releases the notes playing: the held keys become the arpeggio. Disabling it stops the arpeggio and
   * forgets the latched notes; the keys still held play again when pressed again.
   *
   * @param value True to enable
   */
  void setEnabled(bool value);

  /** @brief Determines whether the arpeggiator is enabled */
  bool enabled()                    { return m_enabled; }

  /**
   * @brief Sets the note order
   *
   * @param value The mode
   */
  void setMode(ArpMode value)       { m_mode = value; }

  /** @brief Gets the note order */
  ArpMode mode()                    { return m_mode; }

  /**
   * @brief Sets the octaves range: the notes are repeated one octave higher for each octave
   *
   * @param value 1..MAX_OCTAVES
   */
  void setOctaves(int value);

  /** @brief Gets the octaves range */
  int octaves()                     { return m_octaves; }

  /**
   * @brief Sets the tempo
   *
   * @param bpm Beats (quarter notes) per minute, MIN_TEMPO..MAX_TEMPO
   */
  void setTempo(int bpm);

  /** @brief Gets the tempo in beats per minute */
  int tempo()                       { return m_tempo; }

  /**
   * @brief Sets the length of a step
   *
   * @param value The division of the beat
   */
  void setDivision(ArpDivision value);

  /** @brief Gets the length of a step */
  ArpDivision division()            { return m_division; }

  /**
   * @brief Sets the gate: how much of the step the note sounds
   *
   * @param percent MIN_GATE..100 (100 = legato: the note is released when the next one starts)
   */
  void setGate(int percent);

  /** @brief Gets the gate (percent) */
  int gate()                        { return m_gate; }

  /**
   * @brief Sets the latch: the notes keep playing after the keys are released
   *
   * Turning the latch off removes the notes whose keys are not held.
   *
   * @param value True to keep the notes
   */
  void setLatch(bool value);

  /** @brief Determines whether the latch is on */
  bool latch()                      { return m_latch; }

  /** @brief Gets the number of notes in the arpeggio (held and latched) */
  int notesCount()                  { return m_count; }

  /** @brief Gets the note playing now (-1 = none) */
  int playingNote()                 { return m_playing; }

  /**
   * @brief Gets the name of a mode
   *
   * @param value The mode
   *
   * @return Name in upper case (for example "UP-DOWN")
   */
  static char const * modeName(ArpMode value);

  /**
   * @brief Gets the name of a division
   *
   * @param value The division
   *
   * @return Name (for example "1/16T")
   */
  static char const * divisionName(ArpDivision value);

private:

  friend class PolySynth;

  // from PolySynth::noteOn() / noteOff() / allNotesOff() (application task)
  void keyDown(int note);
  void keyUp(int note);
  void clear();

  // from PolySynth::renderBlock() (sound generator interrupt)
  void advance(int samples);
  int nextNote();

  void updateTiming();
  void removeReleased();

  PolySynth *          m_synth;
  portMUX_TYPE         m_lock;

  // notes, protected by m_lock (application task and interrupt)
  int8_t               m_notes[MAX_NOTES];     // in the order they were added
  bool                 m_held[MAX_NOTES];      // key still pressed
  int                  m_count;

  volatile bool        m_enabled;
  volatile bool        m_running;              // interrupt side of m_enabled
  volatile bool        m_restart;              // first note added: start the pattern now
  volatile ArpMode     m_mode;
  int                  m_octaves;
  int                  m_tempo;
  ArpDivision          m_division;
  int                  m_gate;
  bool                 m_latch;
  int                  m_sampleRate;
  volatile int         m_stepLenQ8;            // step length in samples (Q8)
  volatile int         m_gateLenQ8;            // note length in samples (Q8)

  // interrupt state
  int                  m_phaseQ8;              // position inside the step
  int                  m_step;
  volatile int         m_playing;
  uint32_t             m_randomSeed;
};



/**
 * @brief A polyphonic synthesizer: a pool of SynthVoice objects sharing the envelopes and the filter parameters
 *
 * The voices are mixed (at 16 bit resolution) into a single SoundGenerator channel. With the oversampled output
 * (SoundGenerator::setOversampling()) the mix keeps its 16 bit resolution on the 8 bit DAC: quiet sounds (release
 * tails, low cutoff) don't get the buzz of the 8 bit quantization. The mix is scaled by an
 * automatic gain of 1 / sqrt(sum of the envelope levels), so the loudness stays about the same when more notes
 * play together, and the gain changes smoothly when notes start or end. A soft limiter bends the peaks that
 * exceed the headroom (a single note uses 3/4 of the full scale) instead of clipping them.
 * When all voices are busy a new note steals a releasing voice, otherwise the oldest one.
 * The arpeggiator (arpeggiator()) can play the held notes one at a time.
 *
 * Example:
 *
 *     SoundGenerator soundGenerator;
 *     PolySynth      synth;
 *
 *     synth.begin(&soundGenerator);
 *     synth.envelope().setRelease(500);
 *     synth.filter().setCutoff(1000);
 *     synth.filter().setEnvelopeAmount(40);
 *     synth.filterEnvelope().setDecay(400);
 *     synth.lfo().setRate(5.0f);
 *     synth.lfo().setCutoffDepth(20);
 *     synth.noteOn(60);    // C4
 *     ...
 *     synth.noteOff(60);
 *
 * @ingroup audio
 */
class PolySynth {

public:

  /**
   * @brief Creates the synthesizer
   *
   * @param voices Number of voices (maximum number of notes playing at the same time)
   */
  PolySynth(int voices = 8);

  ~PolySynth();

  /**
   * @brief Attaches the synthesizer to the sound generator and starts playing
   *
   * @param soundGenerator The sound generator
   */
  void begin(SoundGenerator * soundGenerator);

  /**
   * @brief Selects the waveform of all voices
   *
   * @param value The waveform
   */
  void setWaveform(SynthWaveform value);

  /** @brief Gets the waveform of the voices */
  SynthWaveform waveform()          { return m_waveform; }

  /**
   * @brief Starts playing a note
   *
   * @param note MIDI note number (60 = C4, 69 = A4 = 440 Hz)
   */
  void noteOn(int note);

  /**
   * @brief Releases a note
   *
   * @param note MIDI note number
   */
  void noteOff(int note);

  /**
   * @brief Releases all notes (and clears the arpeggio, latched notes included)
   */
  void allNotesOff();

  /** @brief Gets the amplitude envelope parameters, shared by all voices */
  ADSREnvelope & envelope()         { return m_envelope; }

  /**
   * @brief Gets the filter envelope parameters, shared by all voices
   *
   * The filter envelope moves the cutoff frequency, by the amount set with ResonantLowPassFilter::setEnvelopeAmount()
   */
  ADSREnvelope & filterEnvelope()   { return m_filterEnvelope; }

  /**
   * @brief Gets the LFO, shared by all voices: it modulates the filter cutoff and the amplitude
   */
  SynthLFO & lfo()                  { return m_lfo; }

  /**
   * @brief Gets the arpeggiator. When enabled, noteOn() and noteOff() set the notes of the arpeggio
   */
  SynthArpeggiator & arpeggiator()  { return m_arpeggiator; }

  /** @brief Gets the filter parameters, shared by all voices */
  ResonantLowPassFilter & filter()  { return m_filter; }

  /** @brief Gets the number of voices */
  int voicesCount()                 { return m_voicesCount; }

  /**
   * @brief Gets a voice
   *
   * @param index Voice index (0..voicesCount()-1)
   *
   * @return The voice
   */
  SynthVoice & voice(int index)     { return m_voices[index]; }

  /**
   * @brief Gets the sound generator channel that plays the mix of the voices
   *
   * Its volume (WaveformGenerator::setVolume()) is the synthesizer volume.
   *
   * @return The channel
   */
  WaveformGenerator & channel()     { return m_channel; }

  /**
   * @brief Calculates the frequency of a note (equal temperament, A4 = 440 Hz)
   *
   * @param note MIDI note number
   *
   * @return Frequency in Hertz (rounded)
   */
  static int noteFrequency(int note);

private:

  friend class SynthArpeggiator;

  // voice allocation, fixed point (also called by the arpeggiator inside the interrupt)
  void startVoice(int note);
  void stopVoice(int note);
  void stopVoices();

  // samples rendered at once (see SynthVoice::render())
  static constexpr int BLOCK_SIZE = SynthVoice::CONTROL_PERIOD;

  // the SoundGenerator channel: plays the mix of the voices, rendered in blocks at 16 bit. getSample16() is used
  // with the oversampled output (SoundGenerator::setOversampling()), getSample() rounds it to 8 bit
  class Channel : public WaveformGenerator {
  public:
    Channel(PolySynth * synth) : m_synth(synth), m_pos(BLOCK_SIZE) { }
    int getSample16()
    {
      if (m_pos >= BLOCK_SIZE) {
        m_synth->renderBlock(m_block);
        m_pos = 0;
      }
      return m_block[m_pos++];
    }
    int getSample()
    {
      int x = (getSample16() + 128) >> 8;
      return x > 127 ? 127 : (x < -127 ? -127 : x);
    }
    void setFrequency(int value)    { }
  private:
    PolySynth * m_synth;
    int16_t     m_block[BLOCK_SIZE];
    int         m_pos;
  };

  void renderBlock(int16_t * dest);

  SoundGenerator *      m_soundGenerator;
  ADSREnvelope          m_envelope;
  ADSREnvelope          m_filterEnvelope;
  ResonantLowPassFilter m_filter;
  SynthLFO              m_lfo;
  SynthArpeggiator      m_arpeggiator;
  uint32_t              m_noteInc[128];   // oscillator phase increment of each MIDI note
  SynthVoice *          m_voices;
  int                   m_voicesCount;
  SynthWaveform         m_waveform;
  int                   m_nextSteal;
  Channel               m_channel;
  int                   m_gain;
  int                   m_lfoGain;
};




} // end of namespace
