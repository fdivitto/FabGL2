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
 * @brief This file contains fabgl::BLEHIDHost, the Bluetooth LE keyboard and mouse host.
 */


#include <stdint.h>



namespace fabgl {



/**
 * @brief Bluetooth LE HID host: Bluetooth keyboards and mice in place of the PS/2 devices
 *
 * Connects Bluetooth LE (HID over GATT) keyboards, mice and keyboards with touchpad, and feeds their reports to the
 * PS/2 device emulators of the virtual ports (fabgl::PS2VirtualKeyboard, fabgl::PS2VirtualMouse). Applications keep
 * using fabgl::PS2Controller, fabgl::Keyboard and fabgl::Mouse as with PS/2 devices.
 *
 * It is started by PS2Controller::begin() when Bluetooth input is selected (Kconfig CONFIG_FABGL_BLUETOOTH_INPUT or
 * PS2Controller::setBluetoothInput()). Pairing: put the keyboard or mouse in pairing mode, it is paired (Just Works) and
 * bonded (keys saved in NVS) automatically. Bonded devices reconnect when they are turned on or a key is pressed.
 * Up to CONFIG_BT_NIMBLE_MAX_CONNECTIONS devices are connected at the same time (for example a keyboard and a mouse).
 *
 * Requires NimBLE as central with security and persistent bonds: see components/fabgl/sdkconfig.bluetooth.
 * BLEHIDHost and fabgl::BLEMIDI can't run at the same time (both own the NimBLE host).
 */
class BLEHIDHost {

public:

  /**
   * @brief Starts the Bluetooth stack and looks for HID devices (called by PS2Controller)
   *
   * @return False if NimBLE is not enabled or can't be initialized
   */
  static bool begin();

  /**
   * @brief Number of connected and ready HID devices
   */
  static int connectedDevices();

  /**
   * @brief Removes every bonded device and disconnects the connected ones
   *
   * The devices must be paired again (pairing mode).
   */
  static void forgetDevices();

  /**
   * @brief Sets the LEDs of the connected keyboards (called by the keyboard emulator, applied asynchronously)
   */
  static void setKeyboardLEDs(bool numLock, bool capsLock, bool scrollLock);

  // protect the connections and the emulators used by the Bluetooth host task
  static void lock();
  static void unlock();

};



} // end of namespace
