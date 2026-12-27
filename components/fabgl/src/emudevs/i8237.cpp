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


#include "i8237.h"

#include <string.h>

#include "esp_timer.h"



namespace fabgl {


#define REG_STATUS_COMMAND 0x08    // read: status, write: command
#define REG_SINGLE_MASK    0x0a    // write: bits 0-1 = channel, bit 2 = mask
#define REG_CLEAR_POINTER  0x0c    // write: clear byte pointer flip-flop
#define REG_TEMP_CLEAR     0x0d    // read: temporary register, write: master clear
#define REG_CLEAR_MASK     0x0e    // write: enable all the channels
#define REG_ALL_MASK       0x0f    // write: bits 0-3 = mask of the channels

#define COMMAND_DISABLE    0x04    // 1 = controller disabled

#define REFRESH_US         15      // 15.085 us on the PC (timer 1)


void i8237::reset()
{
  memset(m_channel, 0, sizeof(m_channel));
  m_highByte    = false;
  m_command     = 0;
  m_mask        = 0x0f;
  m_status      = 0;
  m_refresh     = false;
  m_refreshTime = 0;
}


void i8237::setRefresh()
{
  m_channel[0]  = { 0x0000, 0xffff, 0x0000, 0xffff };
  m_mask       &= ~1;
  m_refresh     = true;
  m_refreshTime = esp_timer_get_time();
}


// Brings channel 0 up to date with the refresh cycles since the last call
void i8237::updateRefresh()
{
  int64_t cycles = (esp_timer_get_time() - m_refreshTime) / REFRESH_US;
  m_refreshTime += cycles * REFRESH_US;

  if ((m_mask & 1) || (m_command & COMMAND_DISABLE))
    return;

  auto & ch = m_channel[0];
  if (cycles > ch.count) {
    // terminal count, then auto-initialize
    m_status |= 1;
    cycles = (cycles - ch.count - 1) % ((int32_t)ch.baseCount + 1);
    ch.address = ch.baseAddress;
    ch.count   = ch.baseCount;
  }
  ch.address += cycles;
  ch.count   -= cycles;
}


void i8237::write(int reg, uint8_t value)
{
  if (m_refresh)
    updateRefresh();

  switch (reg) {

    // address and count: the base and the current registers are written together
    case 0 ... 7:
    {
      auto & ch = m_channel[reg >> 1];
      uint16_t & base    = reg & 1 ? ch.baseCount : ch.baseAddress;
      uint16_t & current = reg & 1 ? ch.count     : ch.address;
      if (m_highByte) {
        base    = (base & 0x00ff) | (value << 8);
        current = (current & 0x00ff) | (value << 8);
      } else {
        base    = (base & 0xff00) | value;
        current = (current & 0xff00) | value;
      }
      m_highByte = !m_highByte;
      if (reg & 1)
        m_status &= ~(1 << (reg >> 1));
      break;
    }

    case REG_STATUS_COMMAND:
      m_command = value;
      break;

    case REG_SINGLE_MASK:
      if (value & 4)
        m_mask |= 1 << (value & 3);
      else
        m_mask &= ~(1 << (value & 3));
      break;

    case REG_CLEAR_POINTER:
      m_highByte = false;
      break;

    case REG_TEMP_CLEAR:
      m_highByte = false;
      m_command  = 0;
      m_status   = 0;
      m_mask     = 0x0f;
      break;

    case REG_CLEAR_MASK:
      m_mask = 0;
      break;

    case REG_ALL_MASK:
      m_mask = value & 0x0f;
      break;

    // request and mode registers: nothing to do without transfers
    default:
      break;

  }
}


uint8_t i8237::read(int reg)
{
  if (m_refresh)
    updateRefresh();

  switch (reg) {

    // current address and count
    case 0 ... 7:
    {
      auto & ch = m_channel[reg >> 1];
      uint16_t value = reg & 1 ? ch.count : ch.address;
      m_highByte = !m_highByte;
      return m_highByte ? value & 0xff : value >> 8;
    }

    case REG_STATUS_COMMAND:
    {
      uint8_t value = m_status;
      m_status = 0;
      return value;
    }

    // temporary register (memory to memory transfers)
    case REG_TEMP_CLEAR:
      return 0x00;

    default:
      return 0xff;

  }
}


} // namespace fabgl
