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
 * @brief This file contains the fabgl::MacRTC definition.
 */


#include <stdint.h>


namespace fabgl {


/**
 * @brief Macintosh real time clock and parameter RAM (128K/512K/Plus)
 *
 * The chip is driven through three VIA port B lines: PB0 data (in/out), PB1 clock, PB2 enable (active low). The
 * machine passes the port B outputs to setLines() at every change and reads the data bit with dataOut().
 * Seconds count from 1 Jan 1904. The parameter RAM has 256 bytes (extended commands of the Macintosh Plus; the
 * older models use bytes 0x08-0x0B and 0x10-0x1F).
 *
 * See the MacEmulator app.
 *
 * @ingroup emulation
 */
class MacRTC {

public:

  MacRTC();

  /** @brief Resets the serial interface (keeps the clock and the parameter RAM) */
  void reset();

  /**
   * @brief Updates the serial lines
   *
   * @param pb VIA port B value (bit 0 data, bit 1 clock, bit 2 enable)
   * @param ddrb VIA port B direction (bit 0 = 1: the VIA drives the data line)
   */
  void setLines(uint8_t pb, uint8_t ddrb);

  /** @brief Data bit driven by the clock (PB0 input) */
  int dataOut()                                  { return m_out; }

  /** @brief Advances the clock by one second (the machine raises its one second interrupt) */
  void tickSecond()                              { ++m_seconds; }

  /** @brief Seconds since 1 Jan 1904 */
  uint32_t seconds()                             { return m_seconds; }

  void setSeconds(uint32_t value)                { m_seconds = value; }

  /** @brief Parameter RAM (256 bytes), to save and restore it */
  uint8_t * PRAM()                               { return m_PRAM; }

  /** @brief Returns true (once) if the parameter RAM has been written since the last call */
  bool PRAMChanged()                             { bool r = m_PRAMChanged; m_PRAMChanged = false; return r; }

private:

  void byteReceived(uint8_t value);

  uint8_t   m_PRAM[256];
  bool      m_PRAMChanged;
  uint32_t  m_seconds;
  uint8_t   m_writeProtect;
  uint8_t   m_lastLines;
  uint8_t   m_shift;
  uint8_t   m_bits;
  uint8_t   m_state;    // 0 = command, 1 = second byte of extended command, 2 = write data, 3 = read data, 4 = done
  uint8_t   m_cmd;
  uint8_t   m_addr;     // extended address
  uint8_t   m_out;      // data bit to the VIA (PB0 input)
};


} // namespace fabgl
