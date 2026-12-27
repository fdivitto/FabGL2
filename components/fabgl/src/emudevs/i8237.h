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


#include <stdint.h>



namespace fabgl {


// DMA controller 8237A

// Registers of the four channels: programs can write them, read them back and see the memory refresh counter moving.
// Nothing is transferred: devices don't request DMA cycles and software requests are ignored, so a channel never
// reaches the terminal count (except channel 0 used for memory refresh, see setRefresh()).


class i8237 {

public:

  // master clear: all the channels masked
  void reset();

  // PC/XT: channel 0 refreshes the memory (one cycle every 15 us, 65536 cycles, auto-initialize), as programmed by the POST
  void setRefresh();

  // reg: 0..15
  void write(int reg, uint8_t value);
  uint8_t read(int reg);


private:

  void updateRefresh();

  struct Channel {
    uint16_t baseAddress;
    uint16_t baseCount;
    uint16_t address;
    uint16_t count;
  };

  Channel m_channel[4];

  bool    m_highByte;     // byte pointer flip-flop: next access to an address or count register is the high byte
  uint8_t m_command;
  uint8_t m_mask;         // bit N = channel N disabled
  uint8_t m_status;       // bit N = channel N has reached the terminal count (cleared when read)

  bool    m_refresh;      // channel 0 is requested every REFRESH_US microseconds
  int64_t m_refreshTime;  // time of the last refresh cycle

};


} // namespace fabgl
