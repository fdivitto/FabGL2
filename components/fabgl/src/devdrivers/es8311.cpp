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
#include "freertos/task.h"
#include "esp_log.h"

#include "es8311.h"


#define ES8311_I2C_FREQ 400000


namespace fabgl {


ES8311::ES8311()
  : m_i2c(nullptr),
    m_address(DEFAULT_ADDRESS)
{
}


int ES8311::readReg(int reg)
{
  uint8_t r = reg, v;
  if (!m_i2c || !m_i2c->writeRead(m_address, &r, 1, &v, 1, ES8311_I2C_FREQ))
    return -1;
  return v;
}


bool ES8311::writeReg(int reg, int value)
{
  uint8_t buf[2] = { (uint8_t) reg, (uint8_t) value };
  return m_i2c && m_i2c->write(m_address, buf, 2, ES8311_I2C_FREQ);
}


bool ES8311::begin(I2C * i2c, int address)
{
  m_i2c     = i2c;
  m_address = address;

  // reset
  if (!writeReg(0x00, 0x1f)) {
    ESP_LOGE("FabGL", "ES8311 not found at 0x%02x", address);
    m_i2c = nullptr;
    return false;
  }
  vTaskDelay(pdMS_TO_TICKS(20));
  writeReg(0x00, 0x00);
  writeReg(0x00, 0x80);         // power on, slave mode (bit 6 = 0)

  // clocks: all on, MCLK from the MCLK pin, not inverted
  writeReg(0x01, 0x3f);
  // MCLK = 256 x Fs: pre-divider 1, multiplier 1, ADC/DAC dividers 1, single speed, OSR 16 (same coefficients for
  // every sample rate at 256 x Fs). LRCK/BCLK dividers are used only in master mode
  writeReg(0x02, 0x00);
  writeReg(0x03, 0x10);
  writeReg(0x04, 0x10);
  writeReg(0x05, 0x00);
  writeReg(0x06, 0x03);
  writeReg(0x07, 0x00);
  writeReg(0x08, 0xff);

  // serial data ports: I2S (Philips) format, 16 bit, not muted
  writeReg(0x09, 0x0c);
  writeReg(0x0a, 0x0c);

  // power up: analog, DAC, output driver
  writeReg(0x0d, 0x01);
  writeReg(0x0e, 0x02);
  writeReg(0x12, 0x00);
  writeReg(0x13, 0x10);
  writeReg(0x1c, 0x6a);
  writeReg(0x37, 0x08);         // DAC equalizer bypassed

  writeReg(0x31, 0x00);         // DAC not muted
  setVolume(100);
  return true;
}


void ES8311::end()
{
  if (m_i2c) {
    mute(true);
    writeReg(0x12, 0x02);       // DAC power down
    m_i2c = nullptr;
  }
}


bool ES8311::beginInput(int gain)
{
  if (!m_i2c)
    return false;
  writeReg(0x17, 0xbf);         // ADC volume 0 dB
  writeReg(0x15, 0x40);         // soft ramp of the ADC volume
  writeReg(0x18, 0x00);         // no automatic level control: it would change the level of the fading notes
  writeReg(0x1b, 0x0a);         // high pass filter (offset)
  writeReg(0x1c, 0x6a);         // equalizer bypassed, offset removed
  setInputGain(gain);
  return writeReg(0x0e, 0x02);  // PGA and ADC modulator on
}


void ES8311::endInput()
{
  writeReg(0x17, 0x00);
  writeReg(0x14, 0x10);
}


void ES8311::setInputGain(int value)
{
  value = value < 0 ? 0 : (value > 100 ? 100 : value);
  int steps   = (value * 12 + 50) / 100;              // 6 dB each
  int analog  = steps < 5 ? steps : 5;                // PGA: 3 dB steps, 0 to 30 dB
  int digital = steps - analog;                       // ADC scale: 6 dB steps, 0 to 42 dB. A room microphone needs most of it
  writeReg(0x14, 0x10 | (analog * 2));                // analog microphone on MIC1
  writeReg(0x16, 0x20 | digital);
}


void ES8311::setVolume(int value)
{
  value = value < 0 ? 0 : (value > 100 ? 100 : value);
  // register 0x32: 0x00 = -95.5 dB, 0xbf = 0 dB, 0.5 dB steps
  writeReg(0x32, value == 0 ? 0 : 0xbf - (100 - value));
}


void ES8311::mute(bool value)
{
  writeReg(0x31, value ? 0x60 : 0x00);
}


} // namespace fabgl
