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


#include <string.h>

#include "MacRTC.h"


namespace fabgl {


// Serial protocol through PB0 (data), PB1 (clock), PB2 (enable, active low). Bits are sent MSB first and sampled on
// the rising edge of the clock; when the clock reads, the RTC puts the next bit on PB0 at the falling edge.
//   z0000001..z0001101 seconds registers 0-3 (z = 1 read, 0 write)
//   00110001 test register, 00110101 write protect register
//   z010aa01 parameter RAM 8..11, z1aaaa01 parameter RAM 16..31
//   z0111aaa 0aaaaa00 extended parameter RAM (256 bytes, Macintosh Plus)


MacRTC::MacRTC()
{
  memset(m_PRAM, 0, sizeof(m_PRAM));
  m_PRAMChanged = false;
  m_seconds     = 0;
  reset();
}


void MacRTC::reset()
{
  m_writeProtect = 0x80;
  m_lastLines    = 0xff;
  m_shift = m_bits = m_state = 0;
  m_cmd  = m_addr = 0;
  m_out  = 1;
}


void MacRTC::setLines(uint8_t pb, uint8_t ddrb)
{
  uint8_t last = m_lastLines;
  m_lastLines = pb;

  if (pb & 4) {
    // disabled
    m_state = 0;
    m_bits  = 0;
    return;
  }
  if (last & 4) {
    // just enabled
    m_state = 0;
    m_bits  = 0;
  }

  bool clk  = pb & 2;
  bool lclk = last & 2;

  if (m_state == 3) {
    // sending data to the VIA
    if (!clk && lclk) {
      m_out = (m_shift >> 7) & 1;
      m_shift <<= 1;
      if (++m_bits == 8) {
        m_bits  = 0;
        m_state = 4;   // done
      }
    }
  } else if (m_state != 4 && clk && !lclk && (ddrb & 1)) {
    m_shift = (m_shift << 1) | (pb & 1);
    if (++m_bits == 8) {
      m_bits = 0;
      byteReceived(m_shift);
    }
  }
}


void MacRTC::byteReceived(uint8_t value)
{
  switch (m_state) {

    // command
    case 0:
    {
      m_cmd = value;
      if ((value & 0x78) == 0x38) {
        m_state = 1;   // extended command, address follows
        return;
      }
      if (value & 0x80) {
        // read
        int r = (value >> 2) & 0x1f;
        uint8_t v = 0;
        if (r < 8)
          v = m_seconds >> ((r & 3) * 8);
        else if (r < 12)
          v = m_PRAM[0x08 + (r & 3)];
        else if (r >= 16)
          v = m_PRAM[0x10 + (r & 15)];
        m_shift = v;
        m_bits  = 0;
        m_state = 3;
      } else
        m_state = 2;
      break;
    }

    // extended address
    case 1:
      m_addr = ((m_cmd & 7) << 5) | ((value >> 2) & 0x1f);
      if (m_cmd & 0x80) {
        m_shift = m_PRAM[m_addr];
        m_bits  = 0;
        m_state = 3;
      } else
        m_state = 2;
      break;

    // data to write
    case 2:
    {
      m_state = 4;
      if ((m_cmd & 0x78) == 0x38) {
        if (!(m_writeProtect & 0x80) && m_PRAM[m_addr] != value) {
          m_PRAM[m_addr] = value;
          m_PRAMChanged = true;
        }
        break;
      }
      int r = (m_cmd >> 2) & 0x1f;
      if (r == 13) {
        m_writeProtect = value;
        break;
      }
      if (m_writeProtect & 0x80)
        break;
      if (r < 8) {
        int shift = (r & 3) * 8;
        m_seconds = (m_seconds & ~(0xffu << shift)) | ((uint32_t) value << shift);
      } else if (r < 12 || r >= 16) {
        int addr = r < 12 ? 0x08 + (r & 3) : 0x10 + (r & 15);
        if (m_PRAM[addr] != value) {
          m_PRAM[addr] = value;
          m_PRAMChanged = true;
        }
      }
      break;
    }
  }
}


} // namespace fabgl
