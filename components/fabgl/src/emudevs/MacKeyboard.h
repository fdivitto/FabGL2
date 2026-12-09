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
 * @brief This file contains the fabgl::MacKeyboard definition.
 */


#include <stdint.h>


namespace fabgl {


/**
 * @brief Macintosh keyboard (M0110A protocol, Macintosh Plus keyboard with keypad) on the VIA shift register
 *
 * Times are in CPU cycles of the Macintosh (7.8336 MHz). The machine:
 * - calls shiftOut() when the program writes the shift register in "shift out under external clock" mode (a
 *   command to the keyboard), and inputMode() when it switches the shift register to "shift in under external clock";
 * - at the times returned by nextEvent() calls commandDone() (true: raise the shift register interrupt) and
 *   response() (a byte to put into the shift register, raising its interrupt).
 *
 * The application sends the keys with keyEvent().
 *
 * See the MacEmulator app.
 *
 * @ingroup emulation
 */
class MacKeyboard {

public:

  static constexpr uint64_t NEVER = ~(uint64_t)0;

  MacKeyboard();

  void reset();

  /**
   * @brief Queues a key
   *
   * @param keyCode Macintosh key code (0x00..0x3a main keys, 0x41..0x5c keypad and arrows)
   * @param down true = pressed, false = released
   */
  void keyEvent(uint8_t keyCode, bool down);

  /** @brief The program shifted a command out to the keyboard */
  void shiftOut(uint8_t command, uint64_t time);

  /** @brief The shift register has been switched to input mode (a byte can be clocked in shortly after) */
  void inputMode(uint64_t time);

  /** @brief Time of the next event (NEVER = none) */
  uint64_t nextEvent();

  /** @brief Returns true when the command shifted out has been completed (the VIA raises the SR interrupt) */
  bool commandDone(uint64_t time);

  /**
   * @brief Returns the byte clocked in to the shift register, -1 = none
   *
   * @param time Current time
   * @param inputMode true if the shift register is in "shift in under external clock" mode
   */
  int response(uint64_t time, bool inputMode);

private:

  void command(uint8_t cmd, uint64_t time);
  uint8_t pop();

  uint8_t    m_queue[32];
  uint8_t    m_head;
  uint8_t    m_count;
  uint8_t    m_response;
  bool       m_responsePending;
  bool       m_inquiry;        // waiting for a key or the timeout
  uint64_t   m_responseTime;   // response can be sent from this time
  uint64_t   m_inquiryEnd;     // send "null" at this time
  uint64_t   m_commandEnd;     // command shift out completed (0 = none)
  uint64_t   m_inputModeTime;  // shift register in input mode: a byte can be received from this time
  uint8_t    m_command;
};


} // namespace fabgl
