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




#include "fabglconf.h"

#if FABGL_HAS_TFT   // boards with a TFT display (not in the FabGL Emulator)

#include <stdlib.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"

#include "gt911.h"
#include "dispdrivers/tftbasecontroller.h"


#define GT911_I2C_FREQ        400000

// registers (16 bit addresses, sent high byte first)
#define GT911_REG_XMAX        0x8048    // 2 bytes, little endian
#define GT911_REG_PRODUCT_ID  0x8140    // 4 ASCII characters ("911")
#define GT911_REG_STATUS      0x814E    // bit 7 = buffer ready, bits 0-3 = points; write 0 after reading
#define GT911_REG_POINTS      0x814F    // 8 bytes per point: track ID, X (2), Y (2), size (2), reserved


namespace fabgl {


bool GT911::readRegs(int reg, uint8_t * data, int count)
{
  uint8_t r[2] = { (uint8_t) (reg >> 8), (uint8_t) reg };
  return m_i2c->writeRead(m_config.address, r, 2, data, count, GT911_I2C_FREQ);
}


bool GT911::writeReg(int reg, uint8_t value)
{
  uint8_t d[3] = { (uint8_t) (reg >> 8), (uint8_t) reg, value };
  return m_i2c->write(m_config.address, d, 3, GT911_I2C_FREQ);
}


bool GT911::init(TouchScreenConfig & config)
{
  // (config is m_config)
  // reset: INT low while RST rises selects address 0x5D (only when both pins are available)
  if (config.RST >= 0 && config.INT >= 0) {
    gpio_set_direction((gpio_num_t) config.INT, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t) config.INT, 0);
    gpio_reset_pin((gpio_num_t) config.RST);
    gpio_set_direction((gpio_num_t) config.RST, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t) config.RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level((gpio_num_t) config.RST, 1);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_direction((gpio_num_t) config.INT, GPIO_MODE_INPUT);
    vTaskDelay(pdMS_TO_TICKS(50));
    if (config.address < 0)
      config.address = 0x5D;
  }

  // product ID ("911"), at the given address or at one of the two possible addresses
  // (config is m_config: readRegs() uses m_config.address)
  static const int Addresses[] = { 0x5D, 0x14 };
  int wanted = config.address;
  uint8_t id[4] = { };
  bool found = false;
  for (int i = 0; i < 2 && !found; ++i) {
    config.address = wanted >= 0 ? wanted : Addresses[i];
    found = readRegs(GT911_REG_PRODUCT_ID, id, 4);
    if (wanted >= 0)
      break;
  }
  if (!found)
    return false;
  m_chipID = atoi((char const *) id);   // 911

  if (config.rawWidth <= 0 || config.rawHeight <= 0) {
    uint8_t res[4];
    if (readRegs(GT911_REG_XMAX, res, 4)) {
      config.rawWidth  = res[0] | (res[1] << 8);
      config.rawHeight = res[2] | (res[3] << 8);
    }
    if (config.rawWidth <= 0 || config.rawHeight <= 0) {
      config.rawWidth  = 800;
      config.rawHeight = 480;
    }
  }
  writeReg(GT911_REG_STATUS, 0);
  return true;
}


#if FABGL_HAS_TFT
void GT911::setTransform(TFTBaseController * display)
{
  setTransform(display->getViewPortWidth(), display->getViewPortHeight(), false, false, false);
}
#endif


int GT911::readRawPoints(RawPoint * points)
{
  uint8_t status;
  if (!readRegs(GT911_REG_STATUS, &status, 1))
    return -1;
  if ((status & 0x80) == 0)
    return -1;   // no new data: keep the previous points
  int n = status & 0x0f;
  int count = 0;
  if (n > 0 && n <= 5) {
    uint8_t buf[8 * 2];
    int toRead = n > 2 ? 2 : n;
    if (!readRegs(GT911_REG_POINTS, buf, 8 * toRead)) {
      writeReg(GT911_REG_STATUS, 0);
      return -1;
    }
    for (int i = 0; i < toRead; ++i) {
      uint8_t const * p = buf + 8 * i;
      points[count].id = p[0];
      points[count].X  = p[1] | (p[2] << 8);
      points[count].Y  = p[3] | (p[4] << 8);
      ++count;
    }
  }
  writeReg(GT911_REG_STATUS, 0);
  return count;
}


} // namespace fabgl

#endif  // FABGL_HAS_TFT
