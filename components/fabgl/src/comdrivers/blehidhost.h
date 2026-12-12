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
 * @brief This file contains fabgl::BLEHIDHost, the Bluetooth LE keyboard, mouse and gamepad host.
 */


#include <stdint.h>



namespace fabgl {



/** @brief Directions of BLEGamepadState::dpad */
enum BLEGamepadDPad : uint8_t {
  GamepadUp    = 0x01,   /**< Up */
  GamepadDown  = 0x02,   /**< Down */
  GamepadLeft  = 0x04,   /**< Left */
  GamepadRight = 0x08,   /**< Right */
};


/**
 * @brief State of a Bluetooth LE gamepad (see BLEHIDHost::getGamepadState())
 *
 * Sticks: -32767..32767, negative = left / up. Triggers: 0 (released) ..32767. Button numbers are the HID button
 * usages of the device: their position on the gamepad depends on the model (for example A = 1, B = 2 on many
 * gamepads).
 */
struct BLEGamepadState {
  bool     connected;      /**< A gamepad is connected and ready (all the other values are 0 when false) */
  int16_t  x;              /**< Left stick, horizontal (HID X) */
  int16_t  y;              /**< Left stick, vertical (HID Y) */
  int16_t  rx;             /**< Right stick, horizontal (HID Z, or Rx when the gamepad has no Z/Rz) */
  int16_t  ry;             /**< Right stick, vertical (HID Rz, or Ry when the gamepad has no Z/Rz) */
  uint16_t leftTrigger;    /**< Left trigger (HID Brake, or Rx when the right stick is on Z/Rz) */
  uint16_t rightTrigger;   /**< Right trigger (HID Accelerator, or Ry when the right stick is on Z/Rz) */
  uint8_t  dpad;           /**< D-pad (hat switch), combination of BLEGamepadDPad */
  uint32_t buttons;        /**< Bit n set = HID button n + 1 pressed (buttons 1..32) */
  bool     home;           /**< Home / guide button (consumer AC Home, e.g. the Xbox button) */
  bool     back;           /**< Back / view button (consumer AC Back) */
};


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
 *
 * Gamepads and joysticks are optional: see setGamepadEnabled().
 */
class BLEHIDHost {

public:

  /**
   * @brief Starts the Bluetooth stack and looks for HID devices
   *
   * Called by PS2Controller::begin() with Bluetooth input. Call it directly for a gamepad when the PS/2 ports are used
   * (after PS2Controller::begin()) or when the application has no keyboard and mouse (see setGamepadEnabled()).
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

  /**
   * @brief Enables Bluetooth LE gamepads and joysticks (disabled by default)
   *
   * When enabled the host also looks for a gamepad (HID Joystick or Game Pad, for example an Xbox Wireless
   * Controller with Bluetooth LE firmware): put it in pairing mode the first time. Read it with getGamepadState() or
   * fabgl::GameControllerBLE. When disabled, a gamepad in pairing mode is not connected (it would take a connection
   * of the keyboard or the mouse).
   *
   * The gamepad takes one of the CONFIG_BT_NIMBLE_MAX_CONNECTIONS connections (2 in sdkconfig.bluetooth): a keyboard,
   * a mouse and a gamepad together need 3 (CONFIG_BT_NIMBLE_MAX_CONNECTIONS and CONFIG_BTDM_CTRL_BLE_MAX_CONN).
   * Only the first gamepad is read.
   *
   * Call it before PS2Controller::begin() (Bluetooth input), or before begin() when the application starts the host
   * itself (gamepad with PS/2 keyboard and mouse, or without keyboard and mouse). It can also be called later.
   *
   * @param value True to look for a gamepad
   */
  static void setGamepadEnabled(bool value);

  /**
   * @brief Determines whether gamepads are enabled (see setGamepadEnabled())
   */
  static bool gamepadEnabled() { return s_gamepadEnabled; }

  /**
   * @brief Gets the current state of the gamepad
   *
   * @param state Filled with the state (all zeros when no gamepad is connected)
   *
   * @return True when a gamepad is connected and ready
   */
  static bool getGamepadState(BLEGamepadState * state);

  // protect the connections and the emulators used by the Bluetooth host task
  static void lock();
  static void unlock();

private:

  static bool s_gamepadEnabled;

};



} // end of namespace
