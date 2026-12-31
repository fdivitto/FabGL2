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

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "fabgl.h"
#include "comdrivers/serialport.h"
#include "machine.h"


#define MIDI_USB_BAUD 115200  // boards with USB-UART chip


namespace st {


enum class MIDIMode { Off, USB, GPIO };     // same order of the "midi" options


/**
 * Connects the MIDI ports of the machine to the USB connector of the board or to its GPIOs (31250 baud, they need the usual MIDI
 * interface circuit).
 *
 * The machine is emulated a frame at a time, faster than the real time, so the bytes sent in a frame are ready all together: a
 * task sends each one after a constant delay from the time it was sent by the ST. The received bytes are delivered
 * with the same intervals they had, a frame later.
 */
class MIDIPort {

public:

  MIDIPort() : m_mode(MIDIMode::Off), m_nativeUSB(false) { }

  // core = where the task runs (not the one of the emulation)
  // outPin, inPin = GPIOs of MIDI OUT and MIDI IN (mode GPIO), -1 = not connected
  // Returns false when there isn't enough memory
  bool begin(MIDIMode mode, Machine * machine, int core, int outPin, int inPin);

  MIDIMode mode()                                 { return m_mode; }

  // nothing must be printed: the messages would go to the computer connected to the USB port
  bool usesConsole()                              { return m_mode == MIDIMode::USB; }

  // before each frame: gives the received bytes to the machine
  void receive();

  uint32_t sent()                                 { return m_sent; }
  uint32_t received()                             { return m_received; }
  uint32_t lost()                                 { return m_lost; }

private:

  static constexpr int OUTSIZE = 1024;            // power of two
  static constexpr int INSIZE  = 2048;            // power of two

  struct OutByte {
    uint32_t time;      // of the ST, microseconds
    uint8_t  value;
  };

  static void sendCallback(void * context, uint8_t value, uint64_t time);
  static void rxCallback(void * args, uint8_t value, bool fromISR);
  static bool rxReadyCallback(void * args, bool fromISR);
  static void sendTask(void * arg);

  MIDIMode          m_mode;
  bool              m_nativeUSB;                  // USB-Serial/JTAG port (ESP32-S3)
  Machine *         m_machine;
  fabgl::SerialPort m_serial;
  OutByte *         m_out;
  volatile int      m_outHead, m_outTail;
  int32_t           m_offset;                     // from the time of the ST to the time of the board
  uint32_t *        m_in;                         // bits 0-7 = value, 8-31 = time in microseconds
  volatile int      m_inHead, m_inTail;
  uint32_t          m_lastReceive;
  volatile uint32_t m_sent, m_received, m_lost;
};


} // namespace st
