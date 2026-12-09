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


#include "MacKeyboard.h"


namespace fabgl {


// keyboard protocol
enum {
  KBD_INQUIRY  = 0x10,
  KBD_INSTANT  = 0x14,
  KBD_MODEL    = 0x16,
  KBD_TEST     = 0x36,
  KBD_NULL     = 0x7b,
  KBD_ACK      = 0x7d,
  KBD_KEYPAD   = 0x79,
  KBD_MODELNUM = 0x0b,    // M0110A (Macintosh Plus keyboard)
};

static constexpr int KBD_CLOCK       = 7833600;   // CPU cycles per second
static constexpr int KBD_BYTE_CYCLES = 2400;      // a byte clocked by the keyboard (~0.3 ms, shortened)


MacKeyboard::MacKeyboard()
{
  reset();
}


void MacKeyboard::reset()
{
  m_head = m_count = 0;
  m_response = 0;
  m_responsePending = false;
  m_inquiry = false;
  m_responseTime = m_inquiryEnd = m_commandEnd = m_inputModeTime = 0;
  m_command = 0;
}


void MacKeyboard::keyEvent(uint8_t keyCode, bool down)
{
  auto push = [&](uint8_t b) {
    if (m_count < sizeof(m_queue)) {
      m_queue[(m_head + m_count) % sizeof(m_queue)] = b;
      ++m_count;
    }
  };
  if (m_count > sizeof(m_queue) - 2)
    return;
  if (keyCode >= 0x40) {
    // keypad and arrows: prefix
    push(KBD_KEYPAD);
    push((((keyCode & 0x3f) << 1) | 1) | (down ? 0 : 0x80));
  } else
    push(((keyCode << 1) | 1) | (down ? 0 : 0x80));
}


uint8_t MacKeyboard::pop()
{
  uint8_t r = m_queue[m_head];
  m_head = (m_head + 1) % sizeof(m_queue);
  --m_count;
  return r;
}


void MacKeyboard::shiftOut(uint8_t command, uint64_t time)
{
  m_command    = command;
  m_commandEnd = time + 1600;
}


// the keyboard clocks a byte in only after the shift register has been in input mode for a while (the ROM switches
// to input mode and then reads SR to clear it: a byte delivered right at the switch would be lost)
void MacKeyboard::inputMode(uint64_t time)
{
  m_inputModeTime = time + KBD_BYTE_CYCLES;
}


uint64_t MacKeyboard::nextEvent()
{
  uint64_t n = NEVER;
  if (m_commandEnd && m_commandEnd < n)
    n = m_commandEnd;
  if (m_responsePending) {
    uint64_t r = m_responseTime > m_inputModeTime ? m_responseTime : m_inputModeTime;
    if (r < n)
      n = r;
  }
  if (m_inquiry && m_inquiryEnd < n)
    n = m_inquiryEnd;
  return n;
}


bool MacKeyboard::commandDone(uint64_t time)
{
  if (m_commandEnd && time >= m_commandEnd) {
    m_commandEnd = 0;
    command(m_command, time);
    return true;
  }
  return false;
}


void MacKeyboard::command(uint8_t cmd, uint64_t t)
{
  switch (cmd) {
    case KBD_INQUIRY:
      m_inquiry    = true;
      m_inquiryEnd = t + KBD_CLOCK / 4;
      break;
    case KBD_INSTANT:
      m_response        = m_count ? pop() : (uint8_t) KBD_NULL;
      m_responsePending = true;
      m_responseTime    = t + 800;
      break;
    case KBD_MODEL:
      m_count           = 0;
      m_inquiry         = false;
      m_response        = KBD_MODELNUM;
      m_responsePending = true;
      m_responseTime    = t + 2000;
      break;
    case KBD_TEST:
      m_response        = KBD_ACK;
      m_responsePending = true;
      m_responseTime    = t + 800;
      break;
    default:
      break;
  }
}


int MacKeyboard::response(uint64_t t, bool inputMode)
{
  if (m_inquiry) {
    if (m_count) {
      m_response        = pop();
      m_inquiry         = false;
      m_responsePending = true;
      m_responseTime    = t + 800;
    } else if (t >= m_inquiryEnd) {
      m_inquiry         = false;
      m_response        = KBD_NULL;
      m_responsePending = true;
      m_responseTime    = t;
    }
  }
  if (m_responsePending && t >= m_responseTime && t >= m_inputModeTime && inputMode) {
    m_responsePending = false;
    return m_response;
  }
  return -1;
}


} // namespace fabgl
