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
 * @brief This file contains the fabgl::AtariSTFrame definition.
 */


#include <stdint.h>



namespace fabgl {


/**
 * @brief A picture of the Atari ST, captured line by line while the machine runs
 *
 * Written by the emulated machine, shown by fabgl::GraphicsAdapter (Emulation::AtariST). Every line has its palette and
 * resolution, so the changes made by the programs at the end of a line are visible.
 */
struct AtariSTFrame {
  uint8_t  data[32000];       /**< Video memory: 200 lines of 160 bytes (low and medium resolution) or 400 of 80 (high) */
  uint16_t palette[200][16];  /**< Color registers of each line (0x0RGB, 3 bits for each component) */
  uint8_t  resolution[200];   /**< 0 = 320x200x16, 1 = 640x200x4, 2 = 640x400x2 (two high resolution lines each) */
};


} // namespace fabgl
