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



/*
  Credits: derived from the game controllers of ClassicRacer and ElMuro by Carles Oriol
*/


#pragma once


/**
 * @file
 *
 * @brief This file contains fabgl::GameController and the keyboard, joystick, mouse and Bluetooth gamepad controllers
 */


#include <stdint.h>

#include "fabglconf.h"
#include "fabutils.h"
#include "comdrivers/blehidhost.h"


namespace fabgl {


/** @brief How a game controller reports the movements */
enum class GameControllerMode {
  Directional,   /**< Left/right/up/down states (keys, joystick) */
  AbsolutePos,   /**< Absolute position (not used by the controllers of the library) */
  RelativePos,   /**< Relative movements: getDX(), getDY() (mouse) */
  None,          /**< No device ("no player") */
};


/**
 * @brief Base class of the game controllers: directions and two buttons, the same interface for every device
 *
 * A game keeps an array of controllers and lets each player pick one (keyboard keys, joystick, mouse). Call
 * update() before reading the states. The base class reports nothing pressed: use it as "no controller".
 *
 * Example:
 *
 *     fabgl::GameControllerKeys  arrows(1, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_SPACE);
 *     fabgl::GameControllerMouse mouse(2);
 *     ...
 *     arrows.update();
 *     if (arrows.isLeft())
 *       x -= 4;
 *     x += mouse.getDX();
 *
 * @ingroup input
 */
class GameController {

public:

  /**
   * @brief Creates a controller
   *
   * @param id Number assigned by the application (for example the index in its list of controllers)
   * @param mode How the controller reports the movements
   */
  GameController(int id = 0, GameControllerMode mode = GameControllerMode::Directional) : mode(mode), id(id), active(false) { }

  virtual ~GameController() { }

  virtual bool isLeft()     { return false; }  /**< @brief Left pressed */
  virtual bool isRight()    { return false; }  /**< @brief Right pressed */
  virtual bool isUp()       { return false; }  /**< @brief Up pressed */
  virtual bool isDown()     { return false; }  /**< @brief Down pressed */
  virtual bool isButtonA()  { return false; }  /**< @brief Button A (fire) pressed */
  virtual bool isButtonB()  { return false; }  /**< @brief Button B pressed */
  virtual int  getDX()      { return 0; }      /**< @brief Horizontal movement since the last call (RelativePos) */
  virtual int  getDY()      { return 0; }      /**< @brief Vertical movement since the last call (RelativePos) */

  /** @brief Reads the device (mouse packets...): call it before reading the states */
  virtual void update()     { }

  GameControllerMode mode;    /**< How the controller reports the movements */
  int                id;      /**< Number assigned by the application */
  bool               active;  /**< True when the device is present (keyboard or mouse found, joystick configured) */
};


/**
 * @brief Game controller on the keyboard: one virtual key for each direction and button
 *
 * Uses the keyboard of PS2Controller (PS/2 or Bluetooth), which must be started before creating the controller.
 *
 * @ingroup input
 */
class GameControllerKeys : public GameController {

public:

  GameControllerKeys() : GameController(0, GameControllerMode::Directional) { }

  /**
   * @brief Creates a keyboard controller
   *
   * @param id Number assigned by the application
   * @param up Key for "up" (VK_NONE = none)
   * @param down Key for "down"
   * @param left Key for "left"
   * @param right Key for "right"
   * @param buttonA Key for button A
   * @param buttonB Key for button B
   */
  GameControllerKeys(int id, VirtualKey up = VK_NONE, VirtualKey down = VK_NONE, VirtualKey left = VK_NONE, VirtualKey right = VK_NONE,
                     VirtualKey buttonA = VK_NONE, VirtualKey buttonB = VK_NONE);

  bool isLeft()    override { return keyDown(m_left); }
  bool isRight()   override { return keyDown(m_right); }
  bool isUp()      override { return keyDown(m_up); }
  bool isDown()    override { return keyDown(m_down); }
  bool isButtonA() override { return keyDown(m_buttonA); }
  bool isButtonB() override { return keyDown(m_buttonB); }

private:

  bool keyDown(VirtualKey key);

  VirtualKey m_up      = VK_NONE;
  VirtualKey m_down    = VK_NONE;
  VirtualKey m_left    = VK_NONE;
  VirtualKey m_right   = VK_NONE;
  VirtualKey m_buttonA = VK_NONE;
  VirtualKey m_buttonB = VK_NONE;
};


/**
 * @brief Game controller on GPIOs: one input for each direction and button, active high (internal pull-down)
 *
 * @ingroup input
 */
class GameControllerJoystick : public GameController {

public:

  GameControllerJoystick() : GameController(0, GameControllerMode::Directional) { }

  /**
   * @brief Creates a joystick controller and configures the GPIOs as inputs with pull-down
   *
   * @param id Number assigned by the application
   * @param pinUp GPIO of "up" (-1 = none)
   * @param pinDown GPIO of "down"
   * @param pinLeft GPIO of "left"
   * @param pinRight GPIO of "right"
   * @param pinButtonA GPIO of button A
   * @param pinButtonB GPIO of button B
   */
  GameControllerJoystick(int id, int pinUp = -1, int pinDown = -1, int pinLeft = -1, int pinRight = -1, int pinButtonA = -1, int pinButtonB = -1);

  bool isLeft()    override { return readPin(m_pinLeft); }
  bool isRight()   override { return readPin(m_pinRight); }
  bool isUp()      override { return readPin(m_pinUp); }
  bool isDown()    override { return readPin(m_pinDown); }
  bool isButtonA() override { return readPin(m_pinButtonA); }
  bool isButtonB() override { return readPin(m_pinButtonB); }

private:

  static int  setupPin(int pin);
  static bool readPin(int pin);

  int m_pinUp      = -1;
  int m_pinDown    = -1;
  int m_pinLeft    = -1;
  int m_pinRight   = -1;
  int m_pinButtonA = -1;
  int m_pinButtonB = -1;
};


/**
 * @brief Game controller on the mouse: relative movements, left button = A (and up), right button = B (and down)
 *
 * Uses the mouse of PS2Controller (PS/2 or Bluetooth), which must be started before creating the controller.
 * isLeft() / isRight() report a horizontal movement larger than directionalThreshold since the last update() (and
 * clear the accumulated movement); getDX() / getDY() return and clear the accumulated movement.
 *
 * @ingroup input
 */
class GameControllerMouse : public GameController {

public:

  GameControllerMouse() : GameController(0, GameControllerMode::Directional) { }

  /**
   * @brief Creates a mouse controller (sample rate 100, resolution 2, scaling 1:1)
   *
   * @param id Number assigned by the application
   */
  GameControllerMouse(int id);

  void update() override;

  bool isLeft()    override { m_dx = 0; return m_left; }
  bool isRight()   override { m_dx = 0; return m_right; }
  bool isUp()      override { return m_leftButton; }
  bool isDown()    override { return m_rightButton; }
  bool isButtonA() override { return m_leftButton; }
  bool isButtonB() override { return m_rightButton; }
  int  getDX()     override { int v = m_dx; m_dx = 0; return v; }
  int  getDY()     override { int v = m_dy; m_dy = 0; return v; }

  /** @brief Movement (in mouse counts) reported as left/right/up/down by update() */
  static constexpr int directionalThreshold = 20;

private:

  bool m_leftButton   = false;
  bool m_rightButton  = false;
  bool m_middleButton = false;
  bool m_left         = false;
  bool m_right        = false;
  bool m_up           = false;
  bool m_down         = false;
  int  m_dx           = 0;
  int  m_dy           = 0;
};


/**
 * @brief Game controller on a Bluetooth LE gamepad: D-pad or left stick, two configurable buttons
 *
 * The constructor enables gamepads in fabgl::BLEHIDHost (BLEHIDHost::setGamepadEnabled()); the Bluetooth host must be
 * running: Bluetooth input of PS2Controller, PS2Controller::setBluetoothFallback(), or BLEHIDHost::begin() called by
 * the application (create the controller, or call setGamepadEnabled(true), before starting it).
 * Directions come from the D-pad and from the left stick beyond stickThreshold. update() reads the gamepad and sets
 * 'active' when it is connected; state() gives everything else (right stick, triggers, all the buttons).
 *
 * Example:
 *
 *     fabgl::GameControllerBLE gamepad(1);   // A = button 1, B = button 2
 *     PS2Controller.begin(PS2Preset::KeyboardPort0);
 *     ...
 *     gamepad.update();
 *     if (gamepad.isLeft())
 *       x -= 4;
 *
 * @ingroup input
 */
class GameControllerBLE : public GameController {

public:

  /**
   * @brief Creates a Bluetooth LE gamepad controller
   *
   * @param id Number assigned by the application
   * @param buttonA HID button number (1..32) of button A
   * @param buttonB HID button number (1..32) of button B
   */
  GameControllerBLE(int id = 0, int buttonA = 1, int buttonB = 2);

  void update() override;

  bool isLeft()    override { return (m_state.dpad & GamepadLeft)  || m_state.x < -stickThreshold; }
  bool isRight()   override { return (m_state.dpad & GamepadRight) || m_state.x >  stickThreshold; }
  bool isUp()      override { return (m_state.dpad & GamepadUp)    || m_state.y < -stickThreshold; }
  bool isDown()    override { return (m_state.dpad & GamepadDown)  || m_state.y >  stickThreshold; }
  bool isButtonA() override { return isButton(m_buttonA); }
  bool isButtonB() override { return isButton(m_buttonB); }

  /**
   * @brief HID button pressed (state read by the last update())
   *
   * @param button HID button number (1..32)
   */
  bool isButton(int button) const { return button >= 1 && button <= 32 && (m_state.buttons & (1u << (button - 1))); }

  /** @brief Complete gamepad state read by the last update() */
  BLEGamepadState const & state() const { return m_state; }

  /** @brief Left stick deflection (of 32767) reported as a direction */
  static constexpr int stickThreshold = 16384;

private:

  BLEGamepadState m_state = { };
  int             m_buttonA;
  int             m_buttonB;
};


} // end of namespace
