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
 * @brief This file contains the fabgl::GT911 touch screen driver
 */


#include "devdrivers/touchscreen.h"


namespace fabgl {


/**
 * @brief Goodix GT911 capacitive touch controller (up to 5 points, the first two are used)
 *
 * See fabgl::TouchScreen for the touch events, the mouse and the uiApp support. The raw coordinate range is read from
 * the controller configuration (800x480 on the Freenove FNK0115). Without the INT pin the controller is polled.
 *
 * Example:
 *
 *     fabgl::GT911 touch;
 *     touch.begin(fabgl::TouchScreenConfig::FreenoveFNK0115());
 *     touch.setTransform(&DisplayController);
 *     touch.attachMouse(PS2Controller::mouse());
 *
 * @ingroup input
 */
class GT911 : public TouchScreen {

public:

  /**
   * @brief Initializes the controller and starts the polling task
   *
   * @param config Pins and address (default address: 0x5D or 0x14, whichever answers)
   *
   * @return True when the controller answers
   */
  bool begin(TouchScreenConfig const & config = TouchScreenConfig::FreenoveFNK0115()) { return TouchScreen::begin(config); }

  using TouchScreen::setTransform;

#if FABGL_HAS_TFT
  /**
   * @brief Sets the transform for a TFT display: the raw range is scaled to the viewport (RGB panels have only the
   * landscape orientation)
   *
   * @param display The TFT display controller
   */
  void setTransform(class TFTBaseController * display);
#endif

  char const * name() { return "GT911"; }

protected:

  bool init(TouchScreenConfig & config);

  int readRawPoints(RawPoint * points);

private:

  bool readRegs(int reg, uint8_t * data, int count);
  bool writeReg(int reg, uint8_t value);
};


} // namespace fabgl
