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
#include "esp_rom_sys.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#if CONFIG_IDF_TARGET_ESP32S3 && !defined(FABGL_EMULATED)
  #include "soc/usb_serial_jtag_struct.h"
#endif

#include "boards.h"



namespace fabgl {


static const char * TAG = "Board";


int Board::s_model = -1;


BoardModel Board::model()
{
  if (s_model < 0)
    s_model = (int) detect();
  return (BoardModel) s_model;
}


void Board::setModel(BoardModel value)
{
  s_model = (int) value;
}


char const * Board::name()
{
  switch (model()) {
    case BoardModel::FreenoveFNK0104: return "Freenove FNK0104";
    case BoardModel::FreenoveFNK0115: return "Freenove FNK0115";
    default:                          return "Generic";
  }
}


#if CONFIG_IDF_TARGET_ESP32S3 && !defined(FABGL_EMULATED)

// returns true if one of the addresses answers on a temporary I2C bus
static bool probeI2C(int SDA, int SCL, uint16_t const * addresses, int count)
{
  i2c_master_bus_config_t cfg = { };
  cfg.i2c_port          = -1;   // any free port
  cfg.sda_io_num        = (gpio_num_t) SDA;
  cfg.scl_io_num        = (gpio_num_t) SCL;
  cfg.clk_source        = I2C_CLK_SRC_DEFAULT;
  cfg.glitch_ignore_cnt = 7;
  cfg.flags.enable_internal_pullup = true;
  i2c_master_bus_handle_t bus;
  if (i2c_new_master_bus(&cfg, &bus) != ESP_OK)
    return false;
  bool found = false;
  for (int i = 0; i < count && !found; ++i)
    found = i2c_master_probe(bus, addresses[i], 20) == ESP_OK;
  i2c_del_master_bus(bus);
  gpio_reset_pin((gpio_num_t) SDA);
  gpio_reset_pin((gpio_num_t) SCL);
  return found;
}

#endif


// true when a USB host is sending SOF packets to the USB-Serial/JTAG port (one every millisecond)
bool Board::USBHostConnected()
{
  #if CONFIG_IDF_TARGET_ESP32S3 && !defined(FABGL_EMULATED)
  uint32_t f0 = USB_SERIAL_JTAG.fram_num.sof_frame_index;
  esp_rom_delay_us(3000);
  return USB_SERIAL_JTAG.fram_num.sof_frame_index != f0;
  #else
  return false;
  #endif
}


BoardModel Board::detect()
{
  BoardModel model = BoardModel::Generic;

  #if CONFIG_IDF_TARGET_ESP32S3 && !defined(FABGL_EMULATED)

  // FNK0104: ES8311 codec or FT6336 touch on I2C 16/15
  static const uint16_t FNK0104Addr[] = { 0x18, 0x38 };
  // FNK0115 (IPS versions): GT911 touch on I2C 19/20 (address chosen by the INT level at reset)
  static const uint16_t FNK0115Addr[] = { 0x5D, 0x14 };

  // the I2C log of a failed probe is an error: hide it
  auto level = esp_log_level_get("i2c.master");
  esp_log_level_set("i2c.master", ESP_LOG_NONE);

  if (probeI2C(16, 15, FNK0104Addr, 2))
    model = BoardModel::FreenoveFNK0104;
  else if (!USBHostConnected() && probeI2C(19, 20, FNK0115Addr, 2))
    model = BoardModel::FreenoveFNK0115;

  esp_log_level_set("i2c.master", level);

  #endif

  ESP_LOGI(TAG, "%s", model == BoardModel::FreenoveFNK0104 ? "Freenove FNK0104" :
                      model == BoardModel::FreenoveFNK0115 ? "Freenove FNK0115" : "Generic");
  return model;
}


} // end of namespace
