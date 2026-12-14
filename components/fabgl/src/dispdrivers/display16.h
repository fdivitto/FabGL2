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
 * @brief This file contains fabgl::Display16Controller and the helpers that start the display and the touch screen
 *        of the target (VGA on ESP32, TFT on ESP32-S3).
 */


#include "fabglconf.h"

#if FABGL_HAS_VGA
#include "dispdrivers/vga16controller.h"
#endif
#if FABGL_HAS_TFT
#include "dispdrivers/tft16controller.h"
#endif


namespace fabgl {


class Mouse;
class TouchScreen;


#if FABGL_HAS_VGA

/** @brief 1 when fabgl::Display16Controller is the TFT controller (targets without VGA) */
#define FABGL_DISPLAY16_IS_TFT 0

/**
 * @brief The 16 color display controller of the target: fabgl::VGA16Controller on ESP32, fabgl::TFT16Controller on
 *        ESP32-S3
 *
 * The two controllers have the same drawing functions, palette (setPaletteItem()) and frame buffer format: an
 * application declared with this type builds for both targets. Start it with beginDisplay16().
 */
typedef VGA16Controller Display16Controller;

#elif FABGL_HAS_TFT

#define FABGL_DISPLAY16_IS_TFT 1

typedef TFT16Controller Display16Controller;

#endif


#if FABGL_HAS_VGA || FABGL_HAS_TFT

/**
 * @brief Starts the 16 color display of the target
 *
 * On ESP32 calls begin() (default VGA pins) and setResolution() with the VGA modeline and the viewport size.
 * On ESP32-S3 calls begin() (display of the board, see fabgl::Board) and then:
 * - panels that contain the size of the VGA mode (Freenove FNK0115, 800x480): that size (or the viewport size, if
 *   smaller), centered on the panel. The application keeps its VGA layout.
 * - smaller panels (Freenove FNK0104, 480x320): TFT_480x320, the VGA parameters are ignored.
 * - vgaModeline = nullptr: the whole panel (on ESP32: VGA_640x480_60Hz).
 *
 * Check getViewPortWidth() / getViewPortHeight() for the actual size.
 *
 * @param display The controller
 * @param vgaModeline VGA modeline (nullptr = whole panel on ESP32-S3)
 * @param viewPortWidth Viewport width (-1 = screen width)
 * @param viewPortHeight Viewport height (-1 = screen height)
 *
 * Example:
 *
 *     fabgl::Display16Controller DisplayController;
 *
 *     fabgl::beginDisplay16(&DisplayController, VGA_640x480_60Hz);
 */
void beginDisplay16(Display16Controller * display, char const * vgaModeline = VGA_640x480_60Hz, int viewPortWidth = -1, int viewPortHeight = -1);

/**
 * @brief Starts the touch screen of the board, if there is one, and lets it drive the mouse pointer
 *
 * On a TFT target the touch controller of the board (fabgl::FT6336 on the Freenove FNK0104, fabgl::GT911 on the
 * FNK0115, pins from fabgl::TouchScreenConfig::board()) is started with the size and
 * orientation of the display: the first touch point moves the pointer and presses the left button, so uiApp works
 * with the finger. Does nothing (returns false) when fabgl::Display16Controller is the VGA controller.
 *
 * @param display The display (already started)
 * @param mouse The mouse to drive (nullptr = PS2Controller::mouse())
 *
 * @return True if the touch screen has been found
 */
bool beginTouchScreen(Display16Controller * display, Mouse * mouse = nullptr);

/**
 * @brief Gets the touch screen started by beginTouchScreen()
 *
 * Use it for multitouch (TouchScreen::onTouch): for example a piano keyboard played with two fingers.
 *
 * @return The touch controller, nullptr if there is none (VGA, or not found)
 */
TouchScreen * touchScreen();

#endif


} // namespace fabgl
