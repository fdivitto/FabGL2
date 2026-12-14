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
 * @brief This file contains fabgl::Board: detection of the board the application runs on.
 */


#include "fabglconf.h"


namespace fabgl {


/**
 * @brief Boards recognized by fabgl::Board
 *
 * @ingroup devices
 */
enum class BoardModel {
  Generic,            /**< Any other board (on ESP32-S3 the defaults are the FNK0104 pins) */
  FreenoveFNK0104,    /**< Freenove ESP32-S3 Display FNK0104 (4" ST7796 SPI 480x320, FT6336 touch, ES8311 codec, SDMMC) */
  FreenoveFNK0115,    /**< Freenove ESP32-S3 Display FNK0115 (5" or 4.3" RGB 800x480, GT911 touch, NS4168 I2S amplifier, SD on SPI) */
};


/**
 * @brief Detects the board at runtime, so one firmware runs on every supported board
 *
 * The ESP32-S3 boards have the same chip, flash and PSRAM: they are told apart by the devices on their I2C buses.
 * The first call probes:
 * - I2C on GPIO 16/15: ES8311 codec (0x18) or FT6336 touch (0x38) -> FNK0104. On the FNK0115 these pins are
 *   data lines of the (still idle) RGB panel.
 * - I2C on GPIO 19/20: GT911 touch (0x5D or 0x14) -> FNK0115. Skipped when the USB-Serial/JTAG port is connected to a
 *   host (GPIO 19/20 are the native USB pins of the FNK0104).
 *
 * The drivers ask Board::model() for their default pins (TFTBaseController::begin(), SoundGenerator, touch,
 * FileBrowser). On the classic ESP32 the model is always BoardModel::Generic.
 *
 * Example:
 *
 *     if (fabgl::Board::model() == fabgl::BoardModel::FreenoveFNK0115)
 *       printf("Running on %s\n", fabgl::Board::name());
 *
 * @ingroup devices
 */
struct Board {

  /**
   * @brief Returns the board model (detected at the first call)
   */
  static BoardModel model();

  /**
   * @brief Sets the board model, skipping the detection
   *
   * Call before any driver is initialized.
   *
   * @param value Board model
   */
  static void setModel(BoardModel value);

  /**
   * @brief Returns the name of the board model
   */
  static char const * name();

  /**
   * @brief Returns true when a USB host is connected to the USB-Serial/JTAG port (ESP32-S3)
   *
   * The host sends a start of frame packet every millisecond: this function waits 3 ms.
   */
  static bool USBHostConnected();

private:

  static BoardModel detect();

  static int s_model;   // -1 = not detected yet
};


} // end of namespace
