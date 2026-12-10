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


#include "fabgl.h"
#include "dispdrivers/display16.h"


namespace fabgl {


#if FABGL_HAS_VGA || FABGL_HAS_TFT


void beginDisplay16(Display16Controller * display, char const * vgaModeline, int viewPortWidth, int viewPortHeight)
{
  display->begin();
  #if !FABGL_DISPLAY16_IS_TFT
  display->setResolution(vgaModeline, viewPortWidth, viewPortHeight);
  #else
  display->setResolution(TFT_480x320);
  #endif
}


#if FABGL_DISPLAY16_IS_TFT
static FT6336 * s_touchScreen = nullptr;
#endif


FT6336 * touchScreen()
{
  #if FABGL_DISPLAY16_IS_TFT
  return s_touchScreen;
  #else
  return nullptr;
  #endif
}


bool beginTouchScreen(Display16Controller * display, Mouse * mouse)
{
  #if FABGL_DISPLAY16_IS_TFT
  auto & touch = s_touchScreen;
  if (!touch) {
    touch = new FT6336;
    if (!touch->begin()) {
      delete touch;
      touch = nullptr;
      return false;
    }
  }
  touch->setTransform(display);
  touch->attachMouse(mouse ? mouse : PS2Controller::mouse());
  return true;
  #else
  return false;
  #endif
}


#endif


} // namespace fabgl
