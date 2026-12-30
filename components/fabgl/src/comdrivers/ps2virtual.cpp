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


#include <string.h>

#include "ps2virtual.h"
#include "ps2controller.h"


#pragma GCC optimize ("O2")


namespace fabgl {


// PS/2 commands and replies
#define CMD_SETLEDS          0xED
#define CMD_ECHO             0xEE
#define CMD_SCANCODESET      0xF0   // keyboard
#define CMD_REMOTEMODE       0xF0   // mouse
#define CMD_IDENTIFY         0xF2
#define CMD_TYPEMATIC        0xF3   // keyboard
#define CMD_SAMPLERATE       0xF3   // mouse
#define CMD_ENABLE           0xF4
#define CMD_DISABLE          0xF5
#define CMD_DEFAULTS         0xF6
#define CMD_RESEND           0xFE
#define CMD_RESET            0xFF
#define CMD_WRAPMODE         0xEE   // mouse
#define CMD_RESETWRAP        0xEC   // mouse
#define CMD_READDATA         0xEB   // mouse
#define CMD_STREAMMODE       0xEA   // mouse
#define CMD_STATUS           0xE9   // mouse
#define CMD_RESOLUTION       0xE8   // mouse
#define CMD_SCALING21        0xE7   // mouse
#define CMD_SCALING11        0xE6   // mouse

#define REPLY_ACK            0xFA
#define REPLY_SELFTEST_OK    0xAA
#define REPLY_ECHO           0xEE



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// PS2VirtualDevice


PS2VirtualDevice::PS2VirtualDevice(int port, PS2VirtualDeviceKind kind)
  : m_pendingCommand(0),
    m_lastSentCount(0),
    m_repliesFirst(false),
    m_port(port),
    m_kind(kind)
{
  m_mutex = xSemaphoreCreateRecursiveMutex();
}


PS2VirtualDevice::~PS2VirtualDevice()
{
  vSemaphoreDelete(m_mutex);
}


bool PS2VirtualDevice::deviceToHost(uint8_t const * data, int count, bool front)
{
  if (count <= (int) sizeof(m_lastSent)) {
    memcpy(m_lastSent, data, count);
    m_lastSentCount = count;
  }
  return PS2Controller::virtualPortWrite(m_port, data, count, front);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// PS2VirtualKeyboard


// HID keyboard usage (page 7) to PS/2 scancode set 2. 0x00 = no key, 0xE0xx = extended key.
// PrintScreen (0x46) and Pause (0x48) are sent as special sequences.
static const uint16_t HIDToSet2[0x74] = {
  //       0       1       2       3       4       5       6       7       8       9       A       B       C       D       E       F
  /* 0 */  0x00,   0x00,   0x00,   0x00,   0x1C,   0x32,   0x21,   0x23,   0x24,   0x2B,   0x34,   0x33,   0x43,   0x3B,   0x42,   0x4B,
  /* 1 */  0x3A,   0x31,   0x44,   0x4D,   0x15,   0x2D,   0x1B,   0x2C,   0x3C,   0x2A,   0x1D,   0x22,   0x35,   0x1A,   0x16,   0x1E,
  /* 2 */  0x26,   0x25,   0x2E,   0x36,   0x3D,   0x3E,   0x46,   0x45,   0x5A,   0x76,   0x66,   0x0D,   0x29,   0x4E,   0x55,   0x54,
  /* 3 */  0x5B,   0x5D,   0x5D,   0x4C,   0x52,   0x0E,   0x41,   0x49,   0x4A,   0x58,   0x05,   0x06,   0x04,   0x0C,   0x03,   0x0B,
  /* 4 */  0x83,   0x0A,   0x01,   0x09,   0x78,   0x07,   0x00,   0x7E,   0x00,   0xE070, 0xE06C, 0xE07D, 0xE071, 0xE069, 0xE07A, 0xE074,
  /* 5 */  0xE06B, 0xE072, 0xE075, 0x77,   0xE04A, 0x7C,   0x7B,   0x79,   0xE05A, 0x69,   0x72,   0x7A,   0x6B,   0x73,   0x74,   0x6C,
  /* 6 */  0x75,   0x7D,   0x70,   0x71,   0x61,   0xE02F, 0xE037, 0x0F,   0x08,   0x10,   0x18,   0x20,   0x28,   0x30,   0x38,   0x40,
  /* 7 */  0x48,   0x50,   0x57,   0x5F,
};


// international keys (0x87..0x8B)
static const uint8_t HIDToSet2Intl[5] = { 0x51, 0x13, 0x6A, 0x64, 0x67 };


// modifiers (0xE0..0xE7): left CTRL, SHIFT, ALT, GUI, right CTRL, SHIFT, ALT, GUI
static const uint16_t HIDModToSet2[8] = { 0x14, 0x12, 0x11, 0xE01F, 0xE014, 0x59, 0xE011, 0xE027 };


static uint16_t usageToSet2(uint8_t usage)
{
  if (usage < sizeof(HIDToSet2) / sizeof(HIDToSet2[0]))
    return HIDToSet2[usage];
  if (usage >= 0x87 && usage <= 0x8B)
    return HIDToSet2Intl[usage - 0x87];
  if (usage >= 0xE0 && usage <= 0xE7)
    return HIDModToSet2[usage - 0xE0];
  return 0;
}


// typematic rates (ms), same table of PS2Device
static const int16_t REPEATRATES[32] = { 33,  37,  41,  45,  50,  54,  58,  62,  66,  75,  83,  91,
                                        100, 108, 125, 125, 133, 149, 166, 181, 200, 217, 232, 250,
                                        270, 303, 333, 370, 400, 434, 476, 500};


PS2VirtualKeyboard::PS2VirtualKeyboard(int port)
  : PS2VirtualDevice(port, PS2VirtualDeviceKind::Keyboard),
    onLEDs(nullptr),
    m_scanning(true),
    m_LEDs(0),
    m_repeatKey(0),
    m_altHeld(false),
    m_sysReqDown(false),
    m_repeatDelayMS(500),
    m_repeatRateMS(91),
    m_repeatTimer(nullptr)
{
  // A real keyboard keeps its buffered scancodes while it answers a command. Here the replies go before the queued
  // scancodes: PS2Device::sendCommand() discards everything it reads before the acknowledge.
  m_repliesFirst = true;
  memset(m_state, 0, sizeof(m_state));
  esp_timer_create_args_t args = { };
  args.callback = repeatTimerCallback;
  args.arg      = this;
  args.name     = "kbdrepeat";
  esp_timer_create(&args, &m_repeatTimer);
}


PS2VirtualKeyboard::~PS2VirtualKeyboard()
{
  esp_timer_stop(m_repeatTimer);
  esp_timer_delete(m_repeatTimer);
}


void PS2VirtualKeyboard::hostToDevice(uint8_t data)
{
  lock();

  uint8_t cmd = m_pendingCommand;
  m_pendingCommand = 0;

  if (cmd == CMD_SETLEDS) {
    m_LEDs = data & 7;
    reply(REPLY_ACK);
    if (onLEDs)
      onLEDs(m_LEDs & 2, m_LEDs & 4, m_LEDs & 1);
  } else if (cmd == CMD_SCANCODESET) {
    if (data == 0) {
      uint8_t r[2] = { REPLY_ACK, 2 };
      reply(r, 2);
    } else
      reply(REPLY_ACK);   // only set 2 is emulated, PS2Controller users translate it
  } else if (cmd == CMD_TYPEMATIC) {
    m_repeatRateMS  = REPEATRATES[data & 0x1F];
    m_repeatDelayMS = 250 * (((data >> 5) & 3) + 1);
    reply(REPLY_ACK);
  } else {
    switch (data) {
      case CMD_RESET:
      {
        stopRepeat();
        m_scanning      = true;
        m_repeatDelayMS = 500;
        m_repeatRateMS  = 91;
        uint8_t r[2] = { REPLY_ACK, REPLY_SELFTEST_OK };
        reply(r, 2);
        break;
      }
      case CMD_RESEND:
        if (m_lastSentCount > 0) {
          uint8_t r[8];
          int n = m_lastSentCount;
          memcpy(r, m_lastSent, n);
          reply(r, n);
        }
        break;
      case CMD_ECHO:
        reply(REPLY_ECHO);
        break;
      case CMD_IDENTIFY:
      {
        uint8_t r[3] = { REPLY_ACK, 0xAB, 0x83 };
        reply(r, 3);
        break;
      }
      case CMD_ENABLE:
        m_scanning = true;
        reply(REPLY_ACK);
        break;
      case CMD_DISABLE:
        stopRepeat();
        m_scanning = false;
        reply(REPLY_ACK);
        break;
      case CMD_DEFAULTS:
        m_repeatDelayMS = 500;
        m_repeatRateMS  = 91;
        reply(REPLY_ACK);
        break;
      case CMD_SETLEDS:
      case CMD_SCANCODESET:
      case CMD_TYPEMATIC:
        m_pendingCommand = data;
        reply(REPLY_ACK);
        break;
      default:
        reply(REPLY_ACK);
        break;
    }
  }

  unlock();
}


void PS2VirtualKeyboard::getLEDs(bool * numLock, bool * capsLock, bool * scrollLock)
{
  *numLock    = m_LEDs & 2;
  *capsLock   = m_LEDs & 4;
  *scrollLock = m_LEDs & 1;
}


// sends make (down) or break (up) code of the HID usage
void PS2VirtualKeyboard::sendKey(uint8_t usage, bool down)
{
  if (!m_scanning)
    return;

  if (usage == 0x46) {
    // Print Screen. With ALT held a PS/2 keyboard sends SysReq (0x84) instead, like the key of the old XT keyboards
    static const uint8_t MAKE[4]  = { 0xE0, 0x12, 0xE0, 0x7C };
    static const uint8_t BREAK[6] = { 0xE0, 0xF0, 0x7C, 0xE0, 0xF0, 0x12 };
    static const uint8_t SYSREQ_MAKE[1]  = { 0x84 };
    static const uint8_t SYSREQ_BREAK[2] = { 0xF0, 0x84 };
    if (down) {
      m_sysReqDown = m_altHeld;
      if (m_sysReqDown)
        deviceToHost(SYSREQ_MAKE, sizeof(SYSREQ_MAKE));
      else
        deviceToHost(MAKE, sizeof(MAKE));
    } else {
      if (m_sysReqDown)
        deviceToHost(SYSREQ_BREAK, sizeof(SYSREQ_BREAK));
      else
        deviceToHost(BREAK, sizeof(BREAK));
      m_sysReqDown = false;
    }
    return;
  }

  if (usage == 0x48) {
    // Pause: make sequence only
    static const uint8_t MAKE[8] = { 0xE1, 0x14, 0x77, 0xE1, 0xF0, 0x14, 0xF0, 0x77 };
    if (down)
      deviceToHost(MAKE, sizeof(MAKE));
    return;
  }

  uint16_t code = usageToSet2(usage);
  if (code == 0)
    return;

  uint8_t seq[3];
  int len = 0;
  if (code & 0xE000)
    seq[len++] = 0xE0;
  if (!down)
    seq[len++] = 0xF0;
  seq[len++] = code & 0xFF;
  deviceToHost(seq, len);
}


void PS2VirtualKeyboard::setKeys(uint8_t modifiers, uint8_t const * keys, int count)
{
  uint8_t newState[32] = { };
  for (int i = 0; i < count; ++i)
    if (keys[i] > 3)   // 0 = none, 1..3 = errors
      newState[keys[i] >> 3] |= 1 << (keys[i] & 7);
  newState[0xE0 >> 3] = modifiers;

  lock();

  // left or right ALT (Print Screen becomes SysReq)
  m_altHeld = modifiers & 0x44;

  // releases first
  for (int u = 0; u < 256; ++u) {
    uint8_t mask = 1 << (u & 7);
    if ((m_state[u >> 3] & mask) && !(newState[u >> 3] & mask)) {
      if (u == m_repeatKey)
        stopRepeat();
      sendKey(u, false);
    }
  }

  // then presses. Modifiers (usages 0xE0..0xE7) first: a report may contain a modifier and a key pressed together (for
  // example the symbol keys of the small keyboards), and SHIFT must come before its key
  for (int i = 0; i < 256; ++i) {
    int     u    = (i + 0xE0) & 0xFF;
    uint8_t mask = 1 << (u & 7);
    if (!(m_state[u >> 3] & mask) && (newState[u >> 3] & mask)) {
      sendKey(u, true);
      // the last pressed key repeats (modifiers and Pause don't)
      if (u < 0xE0 && u != 0x48)
        startRepeat(u);
    }
  }

  memcpy(m_state, newState, sizeof(m_state));

  unlock();
}


void PS2VirtualKeyboard::releaseAll()
{
  setKeys(0, nullptr, 0);
}


void PS2VirtualKeyboard::startRepeat(uint8_t usage)
{
  esp_timer_stop(m_repeatTimer);
  m_repeatKey = usage;
  esp_timer_start_once(m_repeatTimer, (uint64_t) m_repeatDelayMS * 1000);
}


void PS2VirtualKeyboard::stopRepeat()
{
  esp_timer_stop(m_repeatTimer);
  m_repeatKey = 0;
}


void PS2VirtualKeyboard::repeatTimerCallback(void * arg)
{
  auto kbd = (PS2VirtualKeyboard *) arg;
  kbd->lock();
  if (kbd->m_repeatKey) {
    kbd->sendKey(kbd->m_repeatKey, true);
    esp_timer_start_once(kbd->m_repeatTimer, (uint64_t) kbd->m_repeatRateMS * 1000);
  }
  kbd->unlock();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// PS2VirtualMouse


PS2VirtualMouse::PS2VirtualMouse(int port)
  : PS2VirtualDevice(port, PS2VirtualDeviceKind::Mouse),
    m_HIDCountsPerMM(16)
{
  reset();
}


void PS2VirtualMouse::reset()
{
  m_reporting  = false;
  m_deviceID   = 0;
  m_sampleRate = 100;
  m_resolution = 2;
  m_scaling    = 1;
  m_buttons    = 0;
  m_remX       = 0;
  m_remY       = 0;
  memset(m_rates, 0, sizeof(m_rates));
}


// HID counts to PS/2 counts (1 << m_resolution per mm), the remainder is kept for the next movement
int PS2VirtualMouse::scale(int delta, int * remainder)
{
  int v = delta * (1 << m_resolution) + *remainder;
  int r = v / m_HIDCountsPerMM;
  *remainder = v - r * m_HIDCountsPerMM;
  return r;
}


void PS2VirtualMouse::hostToDevice(uint8_t data)
{
  lock();

  // like a real device, the output not yet read is dropped when the host sends (e.g. the 00 after FA AA of a reset,
  // which Mouse doesn't read, or packets that would be taken as the reply)
  PS2Controller::virtualPortClear(port());

  uint8_t cmd = m_pendingCommand;
  m_pendingCommand = 0;

  if (cmd == CMD_SAMPLERATE) {
    m_sampleRate = data;
    m_rates[0] = m_rates[1];
    m_rates[1] = m_rates[2];
    m_rates[2] = data;
    if (m_rates[0] == 200 && m_rates[1] == 100 && m_rates[2] == 80)
      m_deviceID = 3;   // IntelliMouse sequence
    reply(REPLY_ACK);
  } else if (cmd == CMD_RESOLUTION) {
    m_resolution = data & 3;
    reply(REPLY_ACK);
  } else {
    switch (data) {
      case CMD_RESET:
      {
        reset();
        uint8_t r[3] = { REPLY_ACK, REPLY_SELFTEST_OK, 0x00 };
        reply(r, 3);
        break;
      }
      case CMD_RESEND:
        if (m_lastSentCount > 0) {
          uint8_t r[8];
          int n = m_lastSentCount;
          memcpy(r, m_lastSent, n);
          reply(r, n);
        }
        break;
      case CMD_IDENTIFY:
      {
        uint8_t r[2] = { REPLY_ACK, m_deviceID };
        reply(r, 2);
        break;
      }
      case CMD_ENABLE:
        m_reporting = true;
        reply(REPLY_ACK);
        break;
      case CMD_DISABLE:
        m_reporting = false;
        reply(REPLY_ACK);
        break;
      case CMD_DEFAULTS:
        m_sampleRate = 100;
        m_resolution = 2;
        m_scaling    = 1;
        reply(REPLY_ACK);
        break;
      case CMD_STATUS:
      {
        uint8_t r[4] = { REPLY_ACK,
                         (uint8_t) ((m_reporting ? 0x20 : 0) | (m_scaling == 2 ? 0x10 : 0) | (m_buttons & 1 ? 4 : 0) | (m_buttons & 4 ? 2 : 0) | (m_buttons & 2 ? 1 : 0)),
                         m_resolution, m_sampleRate };
        reply(r, 4);
        break;
      }
      case CMD_READDATA:
      {
        uint8_t r[5] = { REPLY_ACK, (uint8_t) (0x08 | (m_buttons & 7)), 0, 0, 0 };
        reply(r, m_deviceID == 3 ? 5 : 4);
        break;
      }
      case CMD_SCALING11:
        m_scaling = 1;
        reply(REPLY_ACK);
        break;
      case CMD_SCALING21:
        m_scaling = 2;
        reply(REPLY_ACK);
        break;
      case CMD_SAMPLERATE:
      case CMD_RESOLUTION:
        m_pendingCommand = data;
        reply(REPLY_ACK);
        break;
      default:
        // stream mode, remote mode, wrap mode...: acknowledged, stream mode only
        reply(REPLY_ACK);
        break;
    }
  }

  unlock();
}


void PS2VirtualMouse::report(int buttons, int dx, int dy, int wheel)
{
  lock();

  m_buttons = buttons & 7;

  if (m_reporting) {
    dx = scale(dx, &m_remX);
    dy = scale(dy, &m_remY);
    // PS/2: Y up is positive, wheel down (toward the user) is positive
    dy    = -dy;
    wheel = -wheel;
    // big movements are split into packets (9 bit signed values)
    bool first = true;
    while (first || dx || dy || wheel) {
      int px = dx < -256 ? -256 : (dx > 255 ? 255 : dx);
      int py = dy < -256 ? -256 : (dy > 255 ? 255 : dy);
      int pz = wheel < -8 ? -8 : (wheel > 7 ? 7 : wheel);
      if (m_deviceID != 3)
        pz = 0;
      uint8_t packet[4];
      packet[0] = 0x08 | m_buttons | (px < 0 ? 0x10 : 0) | (py < 0 ? 0x20 : 0);
      packet[1] = px & 0xFF;
      packet[2] = py & 0xFF;
      packet[3] = pz & 0xFF;     // IntelliMouse: 8 bit two's complement
      if (!deviceToHost(packet, m_deviceID == 3 ? 4 : 3))
        break;   // host queue full, drop
      dx -= px;
      dy -= py;
      wheel = (m_deviceID == 3 ? wheel - pz : 0);
      first = false;
    }
  }

  unlock();
}


void PS2VirtualMouse::releaseAll()
{
  lock();
  if (m_buttons)
    report(0, 0, 0, 0);
  unlock();
}



} // end of namespace
