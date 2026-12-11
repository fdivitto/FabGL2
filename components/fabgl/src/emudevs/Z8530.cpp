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
#include <stdio.h>

#include "Z8530.h"


namespace fabgl {


Z8530::Z8530()
{
  reset();
}


void Z8530::reset()
{
  memset(m_ch, 0, sizeof(m_ch));
  m_WR9 = 0;
  m_WR2 = 0;
}


bool Z8530::interrupt()
{
  if (!(m_WR9 & 0x08))
    return false;
  for (int c = 0; c < 2; ++c)
    if (m_ch[c].extIP && (m_ch[c].WR[1] & 1))
      return true;
  return false;
}


uint8_t Z8530::vector()
{
  int status = 3;   // no interrupt
  if (m_ch[0].extIP && (m_ch[0].WR[1] & 1))
    status = 5;     // channel A external/status
  else if (m_ch[1].extIP && (m_ch[1].WR[1] & 1))
    status = 1;     // channel B external/status
  if (m_WR9 & 0x10) {
    // status high: V4-V6 (reversed)
    int rev = ((status & 1) << 2) | (status & 2) | ((status >> 2) & 1);
    return (m_WR2 & 0x8f) | (rev << 4);
  }
  return (m_WR2 & 0xf1) | (status << 1);
}


void Z8530::setDCD(int channel, bool value)
{
  auto & ch = m_ch[channel];
  if (ch.DCD != value) {
    ch.DCD = value;
    if ((ch.WR[15] & 0x08) && (ch.WR[1] & 1))
      ch.extIP = true;
  }
}


uint8_t Z8530::read(int channel, bool data)
{
  auto & ch = m_ch[channel];
  if (data)
    return 0;
  int reg = ch.ptr;
  ch.ptr = 0;
  switch (reg) {
    case 0:
      // Tx buffer empty, DCD, sync/hunt (hunting: no carrier on the AppleTalk line), CTS, Tx underrun/EOM
      return 0x04 | (ch.DCD ? 0x08 : 0) | 0x10 | 0x20 | 0x40;
    case 1:
      return 0x07;
    case 2:
      return channel == 1 ? vector() : m_WR2;
    case 3:
      if (channel == 0)
        return (m_ch[1].extIP ? 0x01 : 0) | (m_ch[0].extIP ? 0x08 : 0);
      return 0;
    case 12:
      return ch.WR[12];
    case 13:
      return ch.WR[13];
    case 15:
      return ch.WR[15] & 0xfa;
    default:
      return 0;
  }
}


void Z8530::write(int channel, bool data, uint8_t value)
{
  auto & ch = m_ch[channel];
  if (data)
    return;   // transmitted data: no device
  int reg = ch.ptr;
  ch.ptr = 0;
  switch (reg) {
    case 0:
      ch.ptr = value & 7;
      switch ((value >> 3) & 7) {
        case 1:   // point high
          ch.ptr |= 8;
          break;
        case 2:   // reset external/status interrupts
          ch.extIP = false;
          break;
      }
      break;
    case 2:
      m_WR2 = value;
      break;
    case 9:
      switch (value >> 6) {
        case 1:
          memset(m_ch[1].WR, 0, sizeof(m_ch[1].WR));
          m_ch[1].extIP = false;
          break;
        case 2:
          memset(m_ch[0].WR, 0, sizeof(m_ch[0].WR));
          m_ch[0].extIP = false;
          break;
        case 3:
          for (int c = 0; c < 2; ++c) {
            memset(m_ch[c].WR, 0, sizeof(m_ch[c].WR));
            m_ch[c].extIP = false;
          }
          break;
      }
      m_WR9 = value & 0x3f;
      break;
    default:
      ch.WR[reg] = value;
      break;
  }
}


void Z8530::dumpState()
{
  for (int c = 0; c < 2; ++c)
    printf("SCC %c: extIP=%d DCD=%d WR1=%02X WR15=%02X ptr=%d\n", 'A' + c, m_ch[c].extIP, m_ch[c].DCD, m_ch[c].WR[1], m_ch[c].WR[15], m_ch[c].ptr);
  printf("SCC WR9=%02X WR2=%02X int=%d vector=%02X\n", m_WR9, m_WR2, interrupt(), vector());
}


} // namespace fabgl
