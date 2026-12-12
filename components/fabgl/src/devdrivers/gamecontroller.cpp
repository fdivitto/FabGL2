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




#include "driver/gpio.h"

#include "comdrivers/ps2controller.h"
#include "devdrivers/keyboard.h"
#include "devdrivers/mouse.h"
#include "devdrivers/gamecontroller.h"


namespace fabgl {


////////////////////////////////////////////////////////////////////////////////////////////////////
// GameControllerKeys


GameControllerKeys::GameControllerKeys(int id, VirtualKey up, VirtualKey down, VirtualKey left, VirtualKey right, VirtualKey buttonA, VirtualKey buttonB)
  : GameController(id, GameControllerMode::Directional),
    m_up(up),
    m_down(down),
    m_left(left),
    m_right(right),
    m_buttonA(buttonA),
    m_buttonB(buttonB)
{
  auto keyboard = PS2Controller::keyboard();
  active = keyboard && keyboard->isKeyboardAvailable();
}


bool GameControllerKeys::keyDown(VirtualKey key)
{
  return active && key != VK_NONE && PS2Controller::keyboard()->isVKDown(key);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// GameControllerJoystick


GameControllerJoystick::GameControllerJoystick(int id, int pinUp, int pinDown, int pinLeft, int pinRight, int pinButtonA, int pinButtonB)
  : GameController(id, GameControllerMode::Directional),
    m_pinUp(setupPin(pinUp)),
    m_pinDown(setupPin(pinDown)),
    m_pinLeft(setupPin(pinLeft)),
    m_pinRight(setupPin(pinRight)),
    m_pinButtonA(setupPin(pinButtonA)),
    m_pinButtonB(setupPin(pinButtonB))
{
  active = true;
}


int GameControllerJoystick::setupPin(int pin)
{
  if (pin >= 0) {
    gpio_reset_pin((gpio_num_t) pin);
    gpio_set_direction((gpio_num_t) pin, GPIO_MODE_INPUT);
    gpio_set_pull_mode((gpio_num_t) pin, GPIO_PULLDOWN_ONLY);
  }
  return pin;
}


bool GameControllerJoystick::readPin(int pin)
{
  return pin >= 0 && gpio_get_level((gpio_num_t) pin);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// GameControllerMouse


GameControllerMouse::GameControllerMouse(int id)
  : GameController(id, GameControllerMode::RelativePos)
{
  auto mouse = PS2Controller::mouse();
  active = mouse && mouse->isMouseAvailable();
  if (active) {
    mouse->setSampleRate(100);
    mouse->setResolution(2);
    mouse->setScaling(1);
  }
}


void GameControllerMouse::update()
{
  if (!active)
    return;
  m_left = m_right = m_up = m_down = false;
  auto mouse = PS2Controller::mouse();
  while (mouse->deltaAvailable()) {
    MouseDelta delta;
    mouse->getNextDelta(&delta);
    m_leftButton   = delta.buttons.left == 1;
    m_rightButton  = delta.buttons.right == 1;
    m_middleButton = delta.buttons.middle == 1;
    m_dx += delta.deltaX;
    m_dy += delta.deltaY;
  }
  m_right = m_dx >  directionalThreshold;
  m_left  = m_dx < -directionalThreshold;
  m_down  = m_dy >  directionalThreshold;
  m_up    = m_dy < -directionalThreshold;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// GameControllerBLE


GameControllerBLE::GameControllerBLE(int id, int buttonA, int buttonB)
  : GameController(id, GameControllerMode::Directional),
    m_buttonA(buttonA),
    m_buttonB(buttonB)
{
  BLEHIDHost::setGamepadEnabled(true);
}


void GameControllerBLE::update()
{
  active = BLEHIDHost::getGamepadState(&m_state);
}


} // end of namespace
