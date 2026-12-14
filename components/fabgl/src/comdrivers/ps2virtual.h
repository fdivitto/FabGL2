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
 * @brief This file contains the PS/2 device emulators used by the virtual PS/2 ports.
 *
 * A virtual port replaces a physical PS/2 port: fabgl::Keyboard and fabgl::Mouse talk to it exactly as they talk to a
 * PS/2 device (commands, acknowledges, scancodes, mouse packets), while the input comes from another source, such as
 * a Bluetooth LE HID keyboard or mouse (see fabgl::BLEHIDHost). The emulators take USB/Bluetooth HID usages and
 * generate PS/2 scancode set 2 bytes and PS/2 (IntelliMouse) packets.
 */


#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_timer.h"



namespace fabgl {



/** \ingroup Enumerations
 * @brief Kind of device emulated on a virtual PS/2 port
 */
enum class PS2VirtualDeviceKind {
  Keyboard,   /**< PS/2 MF2 keyboard (scancode set 2) */
  Mouse,      /**< PS/2 mouse, IntelliMouse compatible (scroll wheel) */
};



/**
 * @brief Base class of the PS/2 device emulators attached to a virtual port
 */
class PS2VirtualDevice {

public:

  PS2VirtualDevice(int port, PS2VirtualDeviceKind kind);
  virtual ~PS2VirtualDevice();

  PS2VirtualDeviceKind kind() { return m_kind; }

  int port() { return m_port; }

  /**
   * @brief A byte sent by the host (PS2Controller::sendData()) to the device
   */
  virtual void hostToDevice(uint8_t data) = 0;

  /**
   * @brief The input device has been disconnected: releases every key or button
   */
  virtual void releaseAll() = 0;

protected:

  // sends bytes to the host, all or none (a scancode sequence or a mouse packet is never split)
  bool deviceToHost(uint8_t const * data, int count, bool front = false);

  // replies to a command (before the pending data when m_repliesFirst is true)
  bool reply(uint8_t const * data, int count) { return deviceToHost(data, count, m_repliesFirst); }
  bool reply(uint8_t data)                    { return deviceToHost(&data, 1, m_repliesFirst); }

  void lock()   { xSemaphoreTakeRecursive(m_mutex, portMAX_DELAY); }
  void unlock() { xSemaphoreGiveRecursive(m_mutex); }

  // last command waiting for its parameter byte (0 = none)
  uint8_t              m_pendingCommand;
  uint8_t              m_lastSent[8];
  int                  m_lastSentCount;
  bool                 m_repliesFirst;

private:

  int                  m_port;
  PS2VirtualDeviceKind m_kind;
  SemaphoreHandle_t    m_mutex;
};



/**
 * @brief Emulates a PS/2 MF2 keyboard (scancode set 2) from HID keyboard usages
 *
 * Implements the PS/2 commands used by fabgl::Keyboard (reset, LEDs, identify, scancode set, typematic, scanning) and the
 * typematic repeat (Bluetooth and USB keyboards don't repeat keys, PS/2 keyboards do).
 */
class PS2VirtualKeyboard : public PS2VirtualDevice {

public:

  PS2VirtualKeyboard(int port);
  ~PS2VirtualKeyboard();

  void hostToDevice(uint8_t data);

  void releaseAll();

  /**
   * @brief Sets the state of the keyboard from an HID report
   *
   * Releases the keys not in the new state and presses the new ones, generating break and make codes.
   *
   * @param modifiers HID modifier bits (bit 0 = left CTRL ... bit 7 = right GUI)
   * @param keys HID usages (page 7) of the pressed keys, 0 and duplicates ignored
   * @param count Number of items of keys
   */
  void setKeys(uint8_t modifiers, uint8_t const * keys, int count);

  /**
   * @brief Called when the host sets the keyboard LEDs (it may be called while holding the port lock)
   */
  void (*onLEDs)(bool numLock, bool capsLock, bool scrollLock);

  void getLEDs(bool * numLock, bool * capsLock, bool * scrollLock);

private:

  void sendKey(uint8_t usage, bool down);
  void startRepeat(uint8_t usage);
  void stopRepeat();
  static void repeatTimerCallback(void * arg);

  bool                 m_scanning;
  uint8_t              m_state[32];      // pressed keys (HID usages, modifiers as 0xE0..0xE7)
  uint8_t              m_LEDs;           // PS/2 order: bit 0 scroll, bit 1 num, bit 2 caps
  uint8_t              m_repeatKey;      // key being repeated (0 = none)
  bool                 m_altHeld;        // left or right ALT pressed
  bool                 m_sysReqDown;     // Print Screen sent as SysReq (0x84)
  int                  m_repeatDelayMS;
  int                  m_repeatRateMS;
  esp_timer_handle_t   m_repeatTimer;
};



/**
 * @brief Emulates a PS/2 mouse (IntelliMouse with scroll wheel) from HID mouse reports
 *
 * Starts as a standard mouse (3 byte packets) and becomes an IntelliMouse (4 byte packets) after the sample rate sequence
 * 200, 100, 80, like a real IntelliMouse.
 */
class PS2VirtualMouse : public PS2VirtualDevice {

public:

  PS2VirtualMouse(int port);

  void hostToDevice(uint8_t data);

  void releaseAll();

  /**
   * @brief Sends a movement (HID orientation)
   *
   * @param buttons Bit 0 = left, bit 1 = right, bit 2 = middle
   * @param dx Horizontal movement (positive = right)
   * @param dy Vertical movement (positive = down, as HID)
   * @param wheel Vertical wheel (positive = scroll up, as HID)
   */
  void report(int buttons, int dx, int dy, int wheel);

  /**
   * @brief Sets the resolution of the HID device (counts per millimeter)
   *
   * HID movements are converted to the PS/2 resolution set by Mouse::setResolution() (default 4 counts/mm).
   * The default, 16 counts/mm (about 400 dpi), suits touchpads and common mice. Larger values slow the pointer down.
   *
   * @param countsPerMM HID counts per millimeter (1...255)
   */
  void setHIDResolution(int countsPerMM) { m_HIDCountsPerMM = countsPerMM < 1 ? 1 : countsPerMM; }

private:

  void reset();
  int scale(int delta, int * remainder);

  bool                 m_reporting;
  uint8_t              m_deviceID;       // 0 = standard, 3 = IntelliMouse
  uint8_t              m_rates[3];       // last sample rates (IntelliMouse detection)
  uint8_t              m_sampleRate;
  uint8_t              m_resolution;
  uint8_t              m_scaling;
  uint8_t              m_buttons;
  int                  m_HIDCountsPerMM;
  int                  m_remX;           // remainders of the resolution conversion (slow movements)
  int                  m_remY;
};



} // end of namespace
