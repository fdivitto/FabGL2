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

#include "fabgl.h"



namespace fabgl {


// 8042 PS/2 Keyboard Controller. Actually it is emulated how it is seen in the IBM AT

class i8042 {

public:

  typedef bool (*InterruptCallback)(void * context);

  // A20 gate (bit 1 of the output port) changed
  typedef void (*A20Callback)(void * context, bool value);

  i8042();
  ~i8042();

  void init();

  void reset();

  void setCallbacks(void * context, InterruptCallback keyboardInterrupt, InterruptCallback mouseInterrupt, InterruptCallback reset, InterruptCallback sysReq) {
    m_context           = context;
    m_keyboardInterrupt = keyboardInterrupt;
    m_mouseInterrupt    = mouseInterrupt;
    m_reset             = reset;
    m_sysReq            = sysReq;
  }

  // optional: output port bit 1 (A20 gate) changes. Uses the context of setCallbacks()
  void setA20Callback(A20Callback value) { m_A20 = value; }

  // output port (bit 0 = system reset, active low, bit 1 = A20 gate)
  uint8_t outputPort() { return m_outputPort; }

  void tick();

  uint8_t read(int address);
  void write(int address, uint8_t value);

  Keyboard * keyboard()  { return m_keyboard; }
  Mouse * mouse()        { return m_mouse; }

  void enableMouse(bool value);

  /**
   * @brief Size of the mouse packets seen by the emulated machine (3 = standard mouse, 4 = wheel mouse)
   *
   * The physical mouse may be a wheel mouse (4 bytes packets) while the emulated software initialized a standard
   * mouse (3 bytes): packets are cut or extended to this size. It is 3 after reset() and after a mouse reset command
   * (FFh) sent by the emulated machine, 4 after the IntelliMouse sample rates sequence (200, 100, 80) when the
   * physical mouse has a wheel. A BIOS can set it (INT 15h AX=C205h).
   */
  void setMousePacketSize(int value) { m_mouseGuestPacketSize = value; }
  int mousePacketSize()              { return m_mouseGuestPacketSize; }

private:

  void execCommand();
  void updateCommandByte(uint8_t newValue);
  bool trigKeyboardInterrupt();
  bool trigMouseInterrupt();
  void checkSysReq(int scode2);
  void writeOutputPort(uint8_t value);
  void getMousePacket();
  void trackMouseCommand(uint8_t value);

  PS2Controller     m_PS2Controller;
  Keyboard *        m_keyboard;
  Mouse *           m_mouse;

  void *            m_context;
  InterruptCallback m_keyboardInterrupt;
  InterruptCallback m_mouseInterrupt;
  InterruptCallback m_reset;
  InterruptCallback m_sysReq;
  A20Callback       m_A20;

  uint8_t           m_outputPort;

  uint8_t           m_STATUS;
  uint8_t           m_DBBOUT;
  uint8_t           m_DBBIN;
  uint8_t           m_commandByte;
  bool              m_writeToMouse; // if True next byte on port 0 (0x60) is transferred to mouse port
  MousePacket       m_mousePacket;
  int               m_mousePacketIdx;
  MousePacket       m_nextMousePacket;    // packet read while merging, not mergeable: sent next
  bool              m_hasNextMousePacket;
  int               m_mouseWait;          // ticks before the next mouse byte can be sent (see MOUSE_BYTE_TICKS)
  int               m_mouseGuestPacketSize; // packet size seen by the emulated machine (see setMousePacketSize())
  uint8_t           m_mouseCmd;           // last command sent to the mouse by the emulated machine
  uint8_t           m_mouseRates[3];      // last sample rates sent to the mouse (IntelliMouse detection sequence)

  // used when a command requires a parameter
  uint8_t           m_executingCommand; // 0 = none

  SemaphoreHandle_t m_mutex;

  int               m_mouseIntTrigs;
  int               m_keybIntTrigs;

  bool              m_sysReqTriggered;

};











} // namespace fabgl
