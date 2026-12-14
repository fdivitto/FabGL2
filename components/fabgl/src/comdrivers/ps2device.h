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



#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "fabglconf.h"
#include "ps2controller.h"


/**
 * @file
 *
 * @brief This file contains the fabgl::PS2Device definition.
 */


namespace fabgl {



/** \ingroup Enumerations
 * @brief Types of devices attached to a PS/2 port.
 */
enum class PS2DeviceType {
  UnknownPS2Device,             /**< Unknown device or unable to connect to the device */
  OldATKeyboard,                /**< Old AT keyboard */
  MouseStandard,                /**< Standard mouse */
  MouseWithScrollWheel,         /**< Mouse with scroll wheel */
  Mouse5Buttons,                /**< Mouse with 5 buttons */
  MF2KeyboardWithTranslation,   /**< Standard MF2 keyboard with translation */
  M2Keyboard,                   /**< Standard MF2 keyboard. This is the value most commonly returned by modern USB/PS2 keyboards */
};



/**
 * @brief Base class for PS/2 devices (such as mice and keyboards).
 *
 * PS2Device connects to one port of the PS/2 controller (fabgl::PS2Controller).<br>
 * The PS/2 controller uses the ULP coprocessor and RTC slow memory to communicate with the PS/2 device.<br>
 *
 * @ingroup input
 */
class PS2Device {

public:

  /**
   * @brief Identifies the device attached to the PS/2 port.
   *
   * @return The identification ID sent by the device.
   */
  PS2DeviceType identify() { PS2DeviceType result; send_cmdIdentify(&result); return result; };

  /**
   * @brief Gets exclusive access to the device.
   *
   * @param timeOutMS Maximum time to wait, in milliseconds.
   *
   * @return True if the device has been locked.
   */
  bool lock(int timeOutMS);

  /**
   * @brief Releases the exclusive access to the device.
   */
  void unlock();

  bool parityError();

  bool syncError();

  bool CLKTimeOutError();

  /**
   * @brief Sends a raw command to the PS/2 device and waits for the reply
   *
   * @param cmd The command byte
   * @param expectedReply Expected reply from the PS/2 device
   *
   * @return True on success
   */
  bool sendCommand(uint8_t cmd, uint8_t expectedReply);

  /**
   * @brief Sends a raw command to the PS/2 device
   *
   * @param cmd The command byte
   */
  void sendCommand(uint8_t cmd);

  /**
   * @brief Suspends the PS/2 port by driving the CLK line low
   *
   * Use resumePort() to release the CLK line.
   */
  void suspendPort();

  /**
   * @brief Resumes the PS/2 port by releasing the CLK line
   *
   * Use suspendPort() to suspend it.
   */
  void resumePort();

  uint16_t deviceID()    { return m_deviceID; }


protected:

  PS2Device();
  ~PS2Device();

  void quickCheckHardware();

  void begin(int PS2Port);

  // true when the port is fed by a device emulator (Bluetooth): no power-on or reset waits needed
  bool isVirtual() { return PS2Controller::isVirtualPort(m_PS2Port); }

  int dataAvailable();
  int getData(int timeOutMS);

  void requestToResendLastByte();

  bool send_cmdLEDs(bool numLock, bool capsLock, bool scrollLock);
  bool send_cmdEcho();
  bool send_cmdGetScancodeSet(uint8_t * result);
  bool send_cmdSetScancodeSet(uint8_t scancodeSet);
  bool send_cmdIdentify(PS2DeviceType * result);
  bool send_cmdDisableScanning();
  bool send_cmdEnableScanning();
  bool send_cmdTypematicRateAndDelay(int repeatRateMS, int repeatDelayMS);
  bool send_cmdSetSampleRate(int sampleRate);
  bool send_cmdSetDefaultParams();
  bool send_cmdReset();
  bool send_cmdSetResolution(int resolution);
  bool send_cmdSetScaling(int scaling);
  bool send_cmdStatusRequest(uint8_t * status, uint8_t * resolution = nullptr, uint8_t * sampleRate = nullptr);

private:

  int16_t           m_PS2Port;
  int16_t           m_cmdTimeOut;
  int16_t           m_cmdSubTimeOut;
  uint16_t          m_deviceID;       // read by send_cmdIdentify()
};



struct PS2DeviceLock {
  PS2DeviceLock(PS2Device * PS2Device) : m_PS2Device(PS2Device) { m_PS2Device->lock(-1); }
  ~PS2DeviceLock() { m_PS2Device->unlock(); }

  PS2Device * m_PS2Device;
};







} // end of namespace



