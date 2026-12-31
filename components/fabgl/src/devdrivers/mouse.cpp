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


#include "freertos/FreeRTOS.h"
#include "esp_log.h"

#include "mouse.h"
#include "comdrivers/ps2controller.h"
#include "displaycontroller.h"


#pragma GCC optimize ("O2")



namespace fabgl {


static const char * TAG = "Mouse";


bool Mouse::s_quickCheckHardware = false;


Mouse::Mouse()
  : m_mouseAvailable(false),
    m_mouseType(LegacyMouse),
    m_mouseUpdateTask(nullptr),
    m_receivedPacket(nullptr),
    m_absoluteUpdate(false),
    m_prevDeltaTime(0),
    m_movementAcceleration(180),
    m_wheelAcceleration(60000),
    m_absoluteQueue(nullptr),
    m_updateDisplayController(nullptr),
    m_uiApp(nullptr),
    m_recoveryPending(false),
    m_recoveryTime(0),
    m_resetCount(0)
{
}


Mouse::~Mouse()
{
  PS2DeviceLock lock(this);
  terminateAbsolutePositioner();
  if (m_mouseUpdateTask)
    vTaskDelete(m_mouseUpdateTask);
  if (m_receivedPacket)
    vQueueDelete(m_receivedPacket);
}


void Mouse::begin(int PS2Port)
{
  if (s_quickCheckHardware)
    PS2Device::quickCheckHardware();
  PS2Device::begin(PS2Port);
  PS2Controller::attachVirtualDevice(PS2Port, PS2VirtualDeviceKind::Mouse);  // Bluetooth input
  reset();
  m_receivedPacket = xQueueCreate(FABGLIB_MOUSE_PACKETS_QUEUE_SIZE, sizeof(MousePacket));
  xTaskCreate(&mouseUpdateTask, "", 2048, this, 5, &m_mouseUpdateTask);
  m_area = Size(0, 0);
}


void Mouse::begin(gpio_num_t clkGPIO, gpio_num_t dataGPIO)
{
  PS2Controller::begin(clkGPIO, dataGPIO);
  PS2Controller::setMouse(this);
  begin(0);
}


bool Mouse::reset()
{
  // the mouse task waits for the whole initialization
  PS2DeviceLock deviceLock(this);
  m_resetCount = m_resetCount + 1;

  // a mouse that doesn't answer the IntelliMouse sequence (for example a new mouse after a restart) sends 3 byte packets
  m_mouseType = LegacyMouse;

  if (s_quickCheckHardware) {
    m_mouseAvailable = send_cmdReset();
  } else {
    // tries up to three times (two while probing for the Bluetooth fallback) for mouse reset
    int const attempts = PS2Controller::isProbing() ? 2 : 3;
    for (int i = 0; i < attempts; ++i) {
      m_mouseAvailable = send_cmdReset();
      if (m_mouseAvailable || i == attempts - 1)
        break;
      vTaskDelay(500 / portTICK_PERIOD_MS);
    }
    // give the time to the device to be fully initialized
    if (m_mouseAvailable && !isVirtual())
      vTaskDelay(200 / portTICK_PERIOD_MS);
  }

  // negotiate compatibility and default parameters
  if (m_mouseAvailable) {
    // try Intellimouse (three buttons + scroll wheel, 4 bytes packet)
    if (send_cmdSetSampleRate(200) && send_cmdSetSampleRate(100) && send_cmdSetSampleRate(80) && identify() == PS2DeviceType::MouseWithScrollWheel) {
      // Intellimouse ok!
      m_mouseType = Intellimouse;
    }

    setSampleRate(60);

    // make sure data reporting is enabled (identify() enables it, but it is not called when the Intellimouse
    // negotiation fails, leaving the mouse silent)
    send_cmdEnableScanning();
  }

  return m_mouseAvailable;
}


bool Mouse::recover()
{
  if (isVirtual() || !m_mouseAvailable)
    return m_mouseAvailable;
  PS2DeviceLock deviceLock(this);
  uint8_t status = 0;
  // stream mode (bit 6 = 0) with data reporting enabled (bit 5 = 1)?
  if (send_cmdStatusRequest(&status) && (status & 0x60) == 0x20)
    return true;
  ESP_LOGW(TAG, "mouse not initialized (restarted?), initializing it again");
  return reset();
}


void Mouse::requestRecovery(int delayMS)
{
  m_recoveryTime    = xTaskGetTickCount() + pdMS_TO_TICKS(imax(0, delayMS));
  m_recoveryPending = true;
}


// defined here and not in ps2controller.cpp: the FabGL Emulator replaces that file
void PS2Controller::recoverMouse(int delayMS)
{
  if (s_mouse)
    s_mouse->requestRecovery(delayMS);
}


int Mouse::getPacketSize()
{
  return (m_mouseType == Intellimouse ? 4 : 3);
}


bool Mouse::packetAvailable()
{
  return uxQueueMessagesWaiting(m_receivedPacket) > 0;
}


bool Mouse::getNextPacket(MousePacket * packet, int timeOutMS, bool requestResendOnTimeOut)
{
  return xQueueReceive(m_receivedPacket, packet, msToTicks(timeOutMS));
}


bool Mouse::deltaAvailable()
{
  return packetAvailable();
}


// Mouse packet format:
//    byte 0:
//       bit 0 = Left Button
//       bit 1 = Right Button
//       bit 2 = Middle Button
//       bit 3 = Always 1
//       bit 4 = X sign bit
//       bit 5 = Y sign bit
//       bit 6 = X overflow
//       bit 7 = Y overflow
//    byte 1:
//       X movement
//    byte 2:
//       Y movement
//    byte 3:
//       Z movement
bool Mouse::decodeMousePacket(MousePacket * mousePacket, MouseDelta * delta)
{
  // the bit 4 of first byte must be always 1
  if ((mousePacket->data[0] & 8) == 0)
    return false;

  m_prevStatus = m_status;

  // decode packet
  m_status.buttons.left   = (mousePacket->data[0] & 0x01 ? 1 : 0);
  m_status.buttons.middle = (mousePacket->data[0] & 0x04 ? 1 : 0);
  m_status.buttons.right  = (mousePacket->data[0] & 0x02 ? 1 : 0);
  if (delta) {
    delta->deltaX    = (int16_t)(mousePacket->data[0] & 0x10 ? 0xFF00 | mousePacket->data[1] : mousePacket->data[1]);
    delta->deltaY    = (int16_t)(mousePacket->data[0] & 0x20 ? 0xFF00 | mousePacket->data[2] : mousePacket->data[2]);
    delta->deltaZ    = (int8_t)(getPacketSize() > 3 ? mousePacket->data[3] : 0);
    delta->overflowX = (mousePacket->data[0] & 0x40 ? 1 : 0);
    delta->overflowY = (mousePacket->data[0] & 0x80 ? 1 : 0);
    delta->buttons   = m_status.buttons;
  }

  return true;
}


// Changing parameters while the mouse is streaming data may fail (the command collides with data packets,
// the mouse may wait forever for the parameter byte). So data reporting is suspended, the command is retried
// on failure and finally data reporting is enabled again.
bool Mouse::sendParameterCommand(bool (Mouse::*cmd)(int), int value)
{
  PS2DeviceLock deviceLock(this);
  bool ret = false;
  for (int i = 0; i < 3 && !ret; ++i) {
    send_cmdDisableScanning();
    ret = (this->*cmd)(value);
  }
  bool e = false;
  for (int i = 0; i < 3 && !e; ++i)
    e = send_cmdEnableScanning();
  return ret;
}


bool Mouse::setSampleRate(int value)
{
  return sendParameterCommand(&Mouse::send_cmdSetSampleRate, value);
}


bool Mouse::setResolution(int value)
{
  return sendParameterCommand(&Mouse::send_cmdSetResolution, value);
}


bool Mouse::setScaling(int value)
{
  return sendParameterCommand(&Mouse::send_cmdSetScaling, value);
}


bool Mouse::getNextDelta(MouseDelta * delta, int timeOutMS, bool requestResendOnTimeOut)
{
  MousePacket mousePacket;
  return getNextPacket(&mousePacket, timeOutMS, requestResendOnTimeOut) && decodeMousePacket(&mousePacket, delta);
}


void Mouse::setupAbsolutePositioner(int width, int height, bool createAbsolutePositionsQueue, BitmappedDisplayController * updateDisplayController, uiApp * app)
{
  if (m_area != Size(width, height)) {
    m_area                  = Size(width, height);
    m_status.X              = width >> 1;
    m_status.Y              = height >> 1;
  }
  m_status.wheelDelta     = 0;
  m_status.buttons.left   = 0;
  m_status.buttons.middle = 0;
  m_status.buttons.right  = 0;
  m_prevStatus            = m_status;

  m_updateDisplayController = updateDisplayController;

  m_uiApp = app;

  if (createAbsolutePositionsQueue && m_absoluteQueue == nullptr) {
    m_absoluteQueue = xQueueCreate(FABGLIB_MOUSE_EVENTS_QUEUE_SIZE, sizeof(MouseStatus));
  }

  if (m_updateDisplayController) {
    // setup initial position
    m_updateDisplayController->setMouseCursorPos(m_status.X, m_status.Y);
  }

  m_absoluteUpdate = (m_updateDisplayController || createAbsolutePositionsQueue || m_uiApp);
}


void Mouse::terminateAbsolutePositioner()
{
  if (m_absoluteQueue) {
    vQueueDelete(m_absoluteQueue);
    m_absoluteQueue = nullptr;
  }
  m_absoluteUpdate = false;
  m_updateDisplayController = nullptr;
  m_uiApp = nullptr;
}


void Mouse::updateAbsolutePosition(MouseDelta * delta)
{
  const int maxDeltaTimeUS = 500000; // after 0.5s doesn't consider acceleration

  int dx = delta->deltaX;
  int dy = delta->deltaY;
  int dz = delta->deltaZ;

  int64_t now   = esp_timer_get_time();
  int deltaTime = (int) (now - m_prevDeltaTime); // time in microseconds

  if (deltaTime < maxDeltaTimeUS) {

    // calculate movement acceleration
    if (dx != 0 || dy != 0) {
      int   deltaDist    = isqrt(dx * dx + dy * dy);                 // distance in mouse points
      float vel          = (float)deltaDist / deltaTime;             // velocity in mousepoints/microsecond
      float newVel       = vel + m_movementAcceleration * vel * vel; // new velocity
      int   newDeltaDist = newVel * deltaTime;                       // new distance
      dx = dx * newDeltaDist / deltaDist;
      dy = dy * newDeltaDist / deltaDist;
    }

    // calculate wheel acceleration
    if (dz != 0) {
      int   deltaDist    = abs(dz);                                  // distance in wheel points
      float vel          = (float)deltaDist / deltaTime;             // velocity in mousepoints/microsecond
      float newVel       = vel + m_wheelAcceleration * vel * vel;    // new velocity
      int   newDeltaDist = newVel * deltaTime;                       // new distance
      dz = dz * newDeltaDist / deltaDist;
    }

  }

  m_status.X           = tclamp((int)m_status.X + dx, 0, m_area.width  - 1);
  m_status.Y           = tclamp((int)m_status.Y - dy, 0, m_area.height - 1);
  m_status.wheelDelta  = dz;
  m_prevDeltaTime      = now;
}


void Mouse::mouseUpdateTask(void * arg)
{
  constexpr int MAX_TIME_BETWEEN_DATA_US = 500000;  // maximum time between data composing a delta frame
  constexpr int POLL_MS                  = 100;     // the task checks recovery requests at this interval
  constexpr int SELFTEST_SILENCE_MS      = 50;      // bytes of a packet are about 1 ms apart

  Mouse * mouse = (Mouse*) arg;

  int64_t prevDataTime = 0;
  int     prevByte     = -1;

  while (true) {

    MousePacket mousePacket;
    int mousePacketLen = 0;
    int pendingByte    = -1;   // byte received while checking for the self test result
    uint32_t resetCount = mouse->m_resetCount;

    while (mousePacketLen < mouse->getPacketSize()) {

      // recovery requested (radio started)
      if (mouse->m_recoveryPending && (int32_t)(xTaskGetTickCount() - mouse->m_recoveryTime) >= 0) {
        mouse->m_recoveryPending = false;
        mouse->recover();
      }

      // reset by recover() or by the application: discard the partial packet
      if (resetCount != mouse->m_resetCount) {
        resetCount     = mouse->m_resetCount;
        mousePacketLen = 0;
        prevByte       = -1;
        pendingByte    = -1;
      }

      int r = pendingByte;
      pendingByte = -1;
      if (r < 0) {
        r = mouse->getData(POLL_MS);
        if (mouse->parityError() || mouse->syncError()) {
          mousePacketLen = 0;
          prevByte       = -1;
          continue;
        }
        if (r < 0)
          continue;
      }

      int64_t now = esp_timer_get_time();
      if (mousePacketLen > 0 && prevDataTime > 0 && (now - prevDataTime) > MAX_TIME_BETWEEN_DATA_US) {
        // too much time elapsed since last byte, start a new delta
        mousePacketLen = 0;
      }
      prevDataTime = now;

      // A mouse that restarts by itself (hot plug, supply dip) sends its self test result AA 00 and then stays
      // silent with data reporting disabled. AA 00 followed by silence can't be data when the packet is not
      // complete with the 00 (the bytes of a packet are sent together) or when 00 would be the first byte.
      if (prevByte == 0xAA && r == 0x00 && mousePacketLen + 1 < mouse->getPacketSize() && !mouse->isVirtual()) {
        int next = mouse->getData(SELFTEST_SILENCE_MS);
        if (next < 0) {
          if (!mouse->parityError() && !mouse->syncError()) {
            ESP_LOGW(TAG, "mouse restarted, initializing it again");
            mouse->reset();   // m_resetCount changes: the packet starts again
          }
          mousePacketLen = 0;
          prevByte       = -1;
          continue;
        }
        pendingByte = next;
      }
      prevByte = r;

      // the first byte of a packet always has bit 3 set: skip bytes until the packets are in sync again
      if (mousePacketLen == 0 && (r & 0x08) == 0)
        continue;

      mousePacket.data[mousePacketLen++] = r;
    }

    if (mouse->m_absoluteUpdate) {
      MouseDelta delta;
      if (mouse->decodeMousePacket(&mousePacket, &delta)) {
        mouse->updateAbsolutePosition(&delta);

        mouse->publishStatus();
      }

    } else {

      // queue full: the oldest packet is lost
      if (xQueueSendToBack(mouse->m_receivedPacket, &mousePacket, 0) != pdTRUE) {
        MousePacket oldest;
        xQueueReceive(mouse->m_receivedPacket, &oldest, 0);
        xQueueSendToBack(mouse->m_receivedPacket, &mousePacket, 0);
      }

    }

  }
}


// sends the current status to the display (pointer), to the status queue and to the uiApp
void Mouse::publishStatus()
{
  // VGA Controller
  if (m_updateDisplayController)
    m_updateDisplayController->setMouseCursorPos(m_status.X, m_status.Y);

  // queue (if you need availableStatus() or getNextStatus())
  if (m_absoluteQueue) {
    xQueueSendToBack(m_absoluteQueue, &m_status, 0);
  }

  if (m_uiApp) {
    // generate uiApp events
    if (m_prevStatus.X != m_status.X || m_prevStatus.Y != m_status.Y) {
      // X and Y movement: UIEVT_MOUSEMOVE
      uiEvent evt = uiEvent(nullptr, UIEVT_MOUSEMOVE);
      evt.params.mouse.status = m_status;
      evt.params.mouse.changedButton = 0;
      m_uiApp->postEvent(&evt);
    }
    if (m_status.wheelDelta != 0) {
      // wheel movement: UIEVT_MOUSEWHEEL
      uiEvent evt = uiEvent(nullptr, UIEVT_MOUSEWHEEL);
      evt.params.mouse.status = m_status;
      evt.params.mouse.changedButton = 0;
      m_uiApp->postEvent(&evt);
    }
    if (m_prevStatus.buttons.left != m_status.buttons.left) {
      // left button: UIEVT_MOUSEBUTTONDOWN, UIEVT_MOUSEBUTTONUP
      uiEvent evt = uiEvent(nullptr, m_status.buttons.left ? UIEVT_MOUSEBUTTONDOWN : UIEVT_MOUSEBUTTONUP);
      evt.params.mouse.status = m_status;
      evt.params.mouse.changedButton = 1;
      m_uiApp->postEvent(&evt);
    }
    if (m_prevStatus.buttons.middle != m_status.buttons.middle) {
      // middle button: UIEVT_MOUSEBUTTONDOWN, UIEVT_MOUSEBUTTONUP
      uiEvent evt = uiEvent(nullptr, m_status.buttons.middle ? UIEVT_MOUSEBUTTONDOWN : UIEVT_MOUSEBUTTONUP);
      evt.params.mouse.status = m_status;
      evt.params.mouse.changedButton = 2;
      m_uiApp->postEvent(&evt);
    }
    if (m_prevStatus.buttons.right != m_status.buttons.right) {
      // right button: UIEVT_MOUSEBUTTONDOWN, UIEVT_MOUSEBUTTONUP
      uiEvent evt = uiEvent(nullptr, m_status.buttons.right ? UIEVT_MOUSEBUTTONDOWN : UIEVT_MOUSEBUTTONUP);
      evt.params.mouse.status = m_status;
      evt.params.mouse.changedButton = 3;
      m_uiApp->postEvent(&evt);
    }
  }
}


void Mouse::setAbsoluteStatus(int x, int y, MouseButtons buttons)
{
  m_prevStatus        = m_status;
  m_status.X          = m_area.width  > 0 ? tclamp(x, 0, (int) m_area.width  - 1) : x;
  m_status.Y          = m_area.height > 0 ? tclamp(y, 0, (int) m_area.height - 1) : y;
  m_status.wheelDelta = 0;
  m_status.buttons    = buttons;
  if (m_absoluteUpdate)
    publishStatus();
}


int Mouse::availableStatus()
{
  return m_absoluteQueue ? uxQueueMessagesWaiting(m_absoluteQueue) : 0;
}


MouseStatus Mouse::getNextStatus(int timeOutMS)
{
  MouseStatus status = m_status;   // on timeout returns the current status (was uninitialized)
  if (m_absoluteQueue)
    xQueueReceive(m_absoluteQueue, &status, msToTicks(timeOutMS));
  return status;
}


void Mouse::emptyQueue()
{
  while (getData(0) != -1)
    ;
  if (m_absoluteQueue)
    xQueueReset(m_absoluteQueue);
}



} // end of namespace
