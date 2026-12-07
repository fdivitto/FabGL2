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
#if FABGL_HAS_TFT   // SPI TFT panels (esp_lcd), not in the FabGL Emulator



#include "tftpanel.h"



namespace fabgl {



// ST7796S initialization (sequence used by the panel makers, after the software reset and the sleep out)
static const TFTInitCommand ST7796_init[] = {
  { 0xF0, 1,  { 0xC3 }, 0 },                                     // command set control: enable part 1
  { 0xF0, 1,  { 0x96 }, 0 },                                     // command set control: enable part 2
  { 0xB4, 1,  { 0x01 }, 0 },                                     // display inversion control: 1-dot
  { 0xB6, 3,  { 0x80, 0x02, 0x3B }, 0 },                         // display function control
  { 0xE8, 8,  { 0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33 }, 0 },  // display output ctrl adjust
  { 0xC1, 1,  { 0x06 }, 0 },                                     // power control 2
  { 0xC2, 1,  { 0xA7 }, 0 },                                     // power control 3
  { 0xC5, 1,  { 0x18 }, 20 },                                    // VCOM control
  { 0xE0, 14, { 0xF0, 0x09, 0x0B, 0x06, 0x04, 0x15, 0x2F, 0x54, 0x42, 0x3C, 0x17, 0x14, 0x18, 0x1B }, 0 },  // positive gamma
  { 0xE1, 14, { 0xE0, 0x09, 0x0B, 0x06, 0x04, 0x03, 0x2B, 0x43, 0x42, 0x3B, 0x16, 0x14, 0x17, 0x1B }, 20 }, // negative gamma
  { 0xF0, 1,  { 0x3C }, 0 },                                     // command set control: disable part 1
  { 0xF0, 1,  { 0x69 }, 0 },                                     // command set control: disable part 2
};


// MADCTL bits
static constexpr uint8_t MADCTL_MY  = 0x80;
static constexpr uint8_t MADCTL_MX  = 0x40;
static constexpr uint8_t MADCTL_MV  = 0x20;
static constexpr uint8_t MADCTL_BGR = 0x08;


const TFTPanelInfo TFTPanel_ST7796 = {
  .name              = "ST7796",
  .width             = 320,
  .height            = 480,
  .initCommands      = ST7796_init,
  .initCommandsCount = sizeof(ST7796_init) / sizeof(ST7796_init[0]),
  .madctl            = { MADCTL_MX | MADCTL_BGR,                     // portrait
                         MADCTL_MV | MADCTL_BGR,                     // landscape
                         MADCTL_MY | MADCTL_BGR,                     // portrait inverted
                         MADCTL_MX | MADCTL_MY | MADCTL_MV | MADCTL_BGR },  // landscape inverted
  .offsetX           = { 0, 0, 0, 0 },
  .offsetY           = { 0, 0, 0, 0 },
  .invertColors      = true,
};



} // end of namespace


#endif  // FABGL_HAS_TFT
