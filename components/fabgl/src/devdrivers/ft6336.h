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
 * @brief This file contains the fabgl::FT6336 touch screen driver
 */


#include "devdrivers/touchscreen.h"


namespace fabgl {


/**
 * @brief FocalTech FT6336 (FT6336U, FT6236...) capacitive touch controller, up to two touch points
 *
 * See fabgl::TouchScreen for the touch events, the mouse and the uiApp support.
 *
 * Example:
 *
 *     fabgl::FT6336 touch;
 *     touch.begin(fabgl::TouchScreenConfig::FreenoveFNK0104());
 *     touch.setTransform(&DisplayController);        // TFT display: size and orientation
 *     touch.attachMouse(PS2Controller::mouse());
 *
 * @ingroup input
 */
class FT6336 : public TouchScreen {

public:

  /**
   * @brief Initializes the controller and starts the polling task
   *
   * @param config Pins and address (default address 0x38, raw range 320x480)
   *
   * @return True when the controller answers
   */
  bool begin(TouchScreenConfig const & config = TouchScreenConfig::FreenoveFNK0104()) { return TouchScreen::begin(config); }

  using TouchScreen::setTransform;

#if FABGL_HAS_TFT
  /**
   * @brief Sets the transform for a TFT display, from its size and orientation (setResolution() and orientation
   * must already be set)
   *
   * Calibrated on the Freenove ESP32-S3 Display (FNK0104, ST7796 + FT6336U).
   *
   * @param display The TFT display controller
   */
  void setTransform(class TFTBaseController * display);
#endif

  char const * name() { return "FT6336"; }

protected:

  bool init(TouchScreenConfig & config);

  int readRawPoints(RawPoint * points);

private:

  int readReg(int reg);
};


} // namespace fabgl
