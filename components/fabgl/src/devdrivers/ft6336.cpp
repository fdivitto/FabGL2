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

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"

#include "ft6336.h"
#include "dispdrivers/tftbasecontroller.h"


#define FT6336_I2C_FREQ   400000


namespace fabgl {


int FT6336::readReg(int reg)
{
  uint8_t r = reg, v;
  if (!m_i2c->writeRead(m_config.address, &r, 1, &v, 1, FT6336_I2C_FREQ))
    return -1;
  return v;
}


bool FT6336::init(TouchScreenConfig & config)
{
  if (config.address < 0)
    config.address = 0x38;
  if (config.rawWidth <= 0 || config.rawHeight <= 0) {
    config.rawWidth  = 320;
    config.rawHeight = 480;
  }

  if (config.RST >= 0) {
    gpio_reset_pin((gpio_num_t) config.RST);
    gpio_set_direction((gpio_num_t) config.RST, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t) config.RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level((gpio_num_t) config.RST, 1);
    vTaskDelay(pdMS_TO_TICKS(300));
  }

  m_chipID = readReg(0xa3);
  if (m_chipID < 0)
    return false;
  uint8_t mode[2] = { 0xa4, 0x00 };   // G_MODE: interrupt (INT low) while touched
  m_i2c->write(config.address, mode, 2, FT6336_I2C_FREQ);
  return true;
}


#if FABGL_HAS_TFT
void FT6336::setTransform(TFTBaseController * display)
{
  // measured on the FNK0104: raw X runs opposite to the panel native columns (raw X = 319 - native X), raw Y = native
  // Y. The display orientations follow the MADCTL table of TFTPanel_ST7796
  int w = display->getViewPortWidth();
  int h = display->getViewPortHeight();
  switch (display->orientation()) {
    case TFTOrientation::Portrait:          setTransform(w, h, false, false, false); break;
    case TFTOrientation::Landscape:         setTransform(w, h, true,  false, true);  break;
    case TFTOrientation::PortraitInverted:  setTransform(w, h, false, true,  true);  break;
    case TFTOrientation::LandscapeInverted: setTransform(w, h, true,  true,  false); break;
  }
}
#endif


// reads TD_STATUS and the two points (registers 0x02..0x0e)
int FT6336::readRawPoints(RawPoint * points)
{
  uint8_t r = 0x02, buf[13];
  if (!m_i2c->writeRead(m_config.address, &r, 1, buf, sizeof(buf), FT6336_I2C_FREQ))
    return -1;
  int n = buf[0] & 0x0f;
  if (n > 2)
    n = 0;
  int count = 0;
  for (int i = 0; i < n; ++i) {
    uint8_t const * p = buf + 1 + 6 * i;
    int event = p[0] >> 6;    // 0 = press down, 1 = lift up, 2 = contact, 3 = no event
    int id    = p[2] >> 4;
    if (event == 1 || id > 1)
      continue;
    points[count].id = id;
    points[count].X  = ((p[0] & 0x0f) << 8) | p[1];
    points[count].Y  = ((p[2] & 0x0f) << 8) | p[3];
    ++count;
  }
  return count;
}


} // namespace fabgl

#endif  // FABGL_HAS_TFT
