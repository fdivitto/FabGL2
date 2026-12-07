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
 * @brief This file contains the fabgl::TFTPanelInfo definition and the predefined TFT panels.
 */


#include <stdint.h>



namespace fabgl {



/** \ingroup Enumerations
 * @brief Orientation of a TFT display
 *
 * The orientation is the rotation applied to the native (portrait) panel, clockwise.
 */
enum class TFTOrientation : uint8_t {
  Portrait,             /**< Native orientation (for example 320x480) */
  Landscape,            /**< Rotated by 90 degrees (for example 480x320) */
  PortraitInverted,     /**< Rotated by 180 degrees */
  LandscapeInverted,    /**< Rotated by 270 degrees */
};


/**
 * @brief A command of the initialization sequence of a TFT panel
 */
struct TFTInitCommand {
  uint8_t  cmd;        /**< MIPI DCS command */
  uint8_t  len;        /**< Number of parameter bytes */
  uint8_t  data[14];   /**< Parameter bytes */
  uint16_t delayMS;    /**< Delay after the command, in milliseconds */
};


/**
 * @brief Describes a TFT panel with a MIPI DCS command set (ST7796, ST7789, ILI9341...)
 *
 * The TFT display controllers (see fabgl::TFT16Controller) use this information to initialize the panel and to
 * select the orientation. The initialization sequence must not include MADCTL (0x36), COLMOD (0x3A), INVON/INVOFF
 * (0x20/0x21) and DISPON (0x29): the controller sends them.
 *
 * @ingroup display
 */
struct TFTPanelInfo {
  char const *           name;              /**< Panel name */
  int16_t                width;             /**< Native width (portrait) */
  int16_t                height;            /**< Native height (portrait) */
  TFTInitCommand const * initCommands;      /**< Initialization sequence (after the software reset) */
  int                    initCommandsCount; /**< Number of commands in initCommands */
  uint8_t                madctl[4];         /**< MADCTL value for each fabgl::TFTOrientation (BGR bit included) */
  int16_t                offsetX[4];        /**< Column offset of the visible area for each orientation (panels smaller than the driver RAM) */
  int16_t                offsetY[4];        /**< Row offset of the visible area for each orientation */
  bool                   invertColors;      /**< True = send INVON (panels with inverted pixel values) */
};


/**
 * @brief ST7796S, 320x480, 16 bit RGB565 over SPI
 *
 * This is the panel of the Freenove ESP32-S3 Display (FNK0104).
 */
extern const TFTPanelInfo TFTPanel_ST7796;



} // end of namespace
