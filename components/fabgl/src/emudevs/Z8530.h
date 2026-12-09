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
 * @brief This file contains the fabgl::Z8530 definition.
 */


#include <stdint.h>


namespace fabgl {


/**
 * @brief Zilog Z8530 SCC (Serial Communications Controller), minimal emulation
 *
 * Emulates the register access, the DCD lines and the external/status interrupts (with the interrupt vector of
 * RR2), enough for the Macintosh mouse (X1 and Y1 are DCD of channel A and B). Serial data is not emulated: the ports
 * appear without devices.
 *
 * See the MacEmulator app.
 *
 * @ingroup emulation
 */
class Z8530 {

public:

  Z8530();

  void reset();

  /**
   * @brief Reads a register
   *
   * @param channel 0 = A, 1 = B
   * @param data true = data register, false = control (register selected by WR0)
   */
  uint8_t read(int channel, bool data);

  /**
   * @brief Writes a register
   *
   * @param channel 0 = A, 1 = B
   * @param data true = data register, false = control (register selected by WR0)
   * @param value Value to write
   */
  void write(int channel, bool data, uint8_t value);

  /** @brief Sets the DCD input of a channel: may raise an external/status interrupt */
  void setDCD(int channel, bool value);

  bool DCD(int channel)                       { return m_ch[channel].DCD; }

  /** @brief External/status interrupt of the channel pending (not yet reset by the program) */
  bool externalPending(int channel)           { return m_ch[channel].extIP; }

  /** @brief Interrupt request (master interrupt enabled and an enabled interrupt pending) */
  bool interrupt();

  /** @brief RR2 of channel B: interrupt vector modified by the highest pending interrupt */
  uint8_t vector();

  void dumpState();

private:

  struct Channel {
    uint8_t WR[16];
    uint8_t ptr;          // register pointer
    bool    DCD;
    bool    extIP;        // external/status interrupt pending
  };

  Channel  m_ch[2];      // 0 = A, 1 = B
  uint8_t  m_WR9;
  uint8_t  m_WR2;
};


} // namespace fabgl
