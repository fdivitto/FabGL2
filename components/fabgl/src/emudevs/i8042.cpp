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


#include "i8042.h"



namespace fabgl {


// Controller status bits
#define STATUS_OBF                            0x01  // 0 : Output Buffer Full (0 = output buffer empty)
#define STATUS_IBF                            0x02  // 1 : Input Buffer Full (0 = input buffer empty)
#define STATUS_SYSFLAG                        0x04  // 2 : 0 = power on reset, 1 = diagnostic ok
#define STATUS_CMD                            0x08  // 3 : Command or Data, 0 = write to port 0 (0x60), 1 = write to port 1 (0x64)
#define STATUS_INH                            0x10  // 4 : Inhibit Switch, 0 = Keyboard inhibited, 1 = Keyboard not inhibited
#define STATUS_AOBF                           0x20  // 5 : Auxiliary Output Buffer Full, 0 = keyboard data, 1 = mouse data
#define STATUS_TIMEOUT                        0x40  // 6 : 1 = Timeout Error
#define STATUS_PARITY_ERR                     0x80  // 7 : 1 = Parity Error


// Controller commands
#define CTRLCMD_NONE                          0x00
#define CTRLCMD_GET_COMMAND_BYTE              0x20
#define CTRLCMD_READ_CONTROLLER_RAM_BEGIN     0x21
#define CTRLCMD_READ_CONTROLLER_RAM_END       0x3f
#define CTRLCMD_WRITE_COMMAND_BYTE            0x60
#define CTRLCMD_WRITE_CONTROLLER_RAM_BEGIN    0x61
#define CTRLCMD_WRITE_CONTROLLER_RAM_END      0x7f
#define CTRLCMD_DISABLE_MOUSE_PORT            0xa7
#define CTRLCMD_ENABLE_MOUSE_PORT             0xa8
#define CTRLCMD_TEST_MOUSE_PORT               0xa9
#define CTRLCMD_SELF_TEST                     0xaa
#define CTRLCMD_TEST_KEYBOARD_PORT            0xab
#define CTRLCMD_DISABLE_KEYBOARD              0xad
#define CTRLCMD_ENABLE_KEYBOARD               0xae
#define CTRLCMD_READ_INPUT_PORT               0xc0
#define CTRLCMD_READ_OUTPUT_PORT              0xd0
#define CTRLCMD_WRITE_OUTPUT_PORT             0xd1
#define CTRLCMD_WRITE_KEYBOARD_OUTPUT_BUFFER  0xd2
#define CTRLCMD_WRITE_MOUSE_OUTPUT_BUFFER     0xd3
#define CTRLCMD_WRITE_TO_MOUSE                0xd4
#define CTRLCMD_SYSTEM_RESET                  0xfe


// Command byte bits
#define CMDBYTE_ENABLE_KEYBOARD_IRQ           0x01  // 0 : 1 = Keyboard output buffer full causes interrupt (IRQ 1)
#define CMDBYTE_ENABLE_MOUSE_IRQ              0x02  // 1 : 1 = Mouse output buffer full causes interrupt (IRQ 12)
#define CMDBYTE_SYSFLAG                       0x04  // 2 : 1 = System flag after successful controller self-test
#define CMDBYTE_UNUSED1                       0x08  // 3 : unused (must be 0)
#define CMDBYTE_DISABLE_KEYBOARD              0x10  // 4 : 1 = Disable keyboard by forcing the keyboard clock low
#define CMDBYTE_DISABLE_MOUSE                 0x20  // 5 : 1 = Disable mouse by forcing the mouse serial clock line low


// Mouse bytes pacing, in tick() calls (PCEmulator calls tick() every 128 instructions): about 1000 instructions between
// the bytes of a packet (~1 ms on a PC/AT) and 5000 instructions between packets
#define MOUSE_BYTE_TICKS                      8
#define MOUSE_PACKET_TICKS                    40
#define CMDBYTE_STD_SCAN_CONVERSION           0x40  // 6 : 1 = Standard Scan conversion
#define CMDBYTE_UNUSED2                       0x80  // 7 : unused (must be 0)


i8042::i8042()
  : m_A20(nullptr),
    m_outputPort(0xdd)
{
}


i8042::~i8042()
{
}


void i8042::init()
{
  // because mouse is optional, don't re-try if it is not found (to speed-up boot)
  Mouse::quickCheckHardware();

  // keyboard configured on port 0, and optionally mouse on port 1
  if (!PS2Controller::initialized())
    m_PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1, KbdMode::NoVirtualKeys);
  else
    m_PS2Controller.keyboard()->enableVirtualKeys(false, false);
  m_keyboard = m_PS2Controller.keyboard();
  m_mouse    = m_PS2Controller.mouse();

  reset();
}


void i8042::reset()
{
  m_STATUS      = STATUS_SYSFLAG | STATUS_INH;
  m_DBBOUT      = 0;
  m_DBBIN       = 0;
  m_commandByte = CMDBYTE_ENABLE_KEYBOARD_IRQ | CMDBYTE_ENABLE_MOUSE_IRQ | CMDBYTE_SYSFLAG | CMDBYTE_STD_SCAN_CONVERSION | CMDBYTE_DISABLE_MOUSE;

  m_executingCommand = CTRLCMD_NONE;
  m_writeToMouse     = false;
  m_mousePacketIdx   = -1;
  m_hasNextMousePacket = false;
  m_mouseWait        = 0;
  m_mouseGuestPacketSize = 3;
  m_mouseCmd         = 0;
  memset(m_mouseRates, 0, sizeof(m_mouseRates));

  m_mouseIntTrigs = 0;
  m_keybIntTrigs  = 0;

  m_sysReqTriggered = false;

  // A20 gate disabled, system reset inactive
  m_outputPort = 0xdd;
}


uint8_t i8042::read(int address)
{
  switch (address) {

    // 0 = read 8042 output register (DBBOUT) and set OBF = 0 and AOBF = 0
    // this is port 0x60 as seen from CPU side
    case 0:
      m_STATUS &= ~(STATUS_OBF | STATUS_AOBF);
      //printf("i8042.read(%02X) => %02X\n", address, m_DBBOUT);
      return m_DBBOUT;

    // 1 = read 8042 status register (STATUS)
    // this is port 0x64 as seen from CPU side
    case 1:
      //printf("i8042.read(%02X) => %02X\n", address, m_STATUS);
      return m_STATUS;

    default:
      return 0;

  }
}


void i8042::write(int address, uint8_t value)
{
  switch (address) {

    // 0 = write 8042 input register (DBBIN), set STATUS_CMD = 0 and STATUS_IBF = 1
    // this is port 0x60 as seen from CPU side
    case 0:
      //printf("i8042.write(%02X, %02X)\n", address, value);
      m_DBBIN = value;
      m_STATUS = (m_STATUS & ~STATUS_CMD) | STATUS_IBF;
      break;

    // 1 = write 8042 input register (DBBIN), set F1 = 1 and STATUS_IBF = 1
    // this is port 0x64 as seen from CPU side
    case 1:
      //printf("i8042.write(%02X, %02X)\n", address, value);
      m_DBBIN = value;
      m_STATUS |= STATUS_CMD | STATUS_IBF;
      break;

  }
}


void i8042::tick()
{
  // something to receive from keyboard?
  if ((m_STATUS & STATUS_OBF) == 0 && m_keyboard->scancodeAvailable() && (m_commandByte & CMDBYTE_DISABLE_KEYBOARD) == 0) {
    if (m_commandByte & CMDBYTE_STD_SCAN_CONVERSION) {
      // transform "set 2" scancodes to "set 1"
      int scode2 = m_keyboard->getNextScancode();
      checkSysReq(scode2);
      uint8_t scode = Keyboard::convScancodeSet2To1(scode2);  // "set 1" code (0xf0 doesn't change!)
      m_DBBOUT = (m_DBBOUT == 0xf0 ? (0x80 | scode) : scode);
      if (scode != 0xf0) {
        m_STATUS |= STATUS_OBF;
        // IR1 (IRQ9) triggered when non break code or when code+break has been received
        ++m_keybIntTrigs;
      }
    } else {
      // no transform
      int scode2 = m_keyboard->getNextScancode();
      checkSysReq(scode2);
      m_DBBOUT = scode2;
      m_STATUS |= STATUS_OBF;
      ++m_keybIntTrigs;
    }
  }

  // something to receive from mouse?
  // The bytes are spaced as on a real PC (PS/2 serial line: about 1 ms per byte, packets at the sample rate), counted
  // in ticks of the emulated machine: sending the next byte as soon as the previous one was read nested the mouse
  // interrupts on a slow emulated CPU (Windows 3.0 Standard Mode switches mode for every byte and its mouse driver
  // re-enables the interrupts while it handles a packet: the nested handlers corrupted the DOS extender state).
  if (m_mouseWait > 0)
    --m_mouseWait;
  if (m_mouseWait == 0 && (m_STATUS & STATUS_OBF) == 0 && (m_mousePacketIdx > -1 || m_hasNextMousePacket || m_mouse->packetAvailable()) && (m_commandByte & CMDBYTE_DISABLE_MOUSE) == 0) {
    if (m_mousePacketIdx == -1)
      getMousePacket();
    // the packet has the size expected by the emulated machine: the wheel byte is dropped or added (0)
    ++m_mousePacketIdx;
    m_DBBOUT = m_mousePacketIdx < m_mouse->getPacketSize() ? m_mousePacket.data[m_mousePacketIdx] : 0;
    if (m_mousePacketIdx == m_mouseGuestPacketSize - 1) {
      m_mousePacketIdx = -1;
      m_mouseWait      = MOUSE_PACKET_TICKS;
    } else
      m_mouseWait      = MOUSE_BYTE_TICKS;
    m_STATUS |= STATUS_OBF | STATUS_AOBF;
    ++m_mouseIntTrigs;
  }

  // something to execute?
  if (m_STATUS & STATUS_CMD) {
    m_STATUS &= ~(STATUS_IBF | STATUS_CMD);
    execCommand();
  }

  // something to execute (with parameters)?
  if ((m_STATUS & STATUS_IBF) && m_executingCommand != CTRLCMD_NONE) {
    m_STATUS &= ~STATUS_IBF;
    execCommand();
  }

  // something to send?
  if (m_STATUS & STATUS_IBF) {
    m_STATUS &= ~(STATUS_IBF | STATUS_PARITY_ERR);
    if (m_writeToMouse) {
      trackMouseCommand(m_DBBIN);
      m_mouse->sendCommand(m_DBBIN);
    }
    else
      m_keyboard->sendCommand(m_DBBIN);
    m_writeToMouse = false;
    m_STATUS |= STATUS_PARITY_ERR * m_keyboard->parityError();
  }

  // are there interrupts to trig?
  if (m_keybIntTrigs && trigKeyboardInterrupt())
    --m_keybIntTrigs;
  if (m_mouseIntTrigs && trigMouseInterrupt())
    --m_mouseIntTrigs;
}


// Follows the commands sent to the mouse by the emulated machine, to know the packet size it expects
void i8042::trackMouseCommand(uint8_t value)
{
  if (m_mouseCmd == 0xf3) {
    // parameter of "set sample rate"
    m_mouseRates[0] = m_mouseRates[1];
    m_mouseRates[1] = m_mouseRates[2];
    m_mouseRates[2] = value;
    if (m_mouseRates[0] == 200 && m_mouseRates[1] == 100 && m_mouseRates[2] == 80 && m_mouse->getPacketSize() > 3)
      m_mouseGuestPacketSize = 4;
    m_mouseCmd = 0;
    return;
  }
  if (m_mouseCmd == 0xe8) {
    // parameter of "set resolution"
    m_mouseCmd = 0;
    return;
  }
  m_mouseCmd = value;
  if (value == 0xff)
    m_mouseGuestPacketSize = 3;   // reset: standard mouse
}


// Gets the next mouse packet. Movement packets waiting in the queue with the same buttons are merged into it: when the
// emulated machine reads the packets slower than the mouse produces them, the pointer keeps up with the mouse.
void i8042::getMousePacket()
{
  if (m_hasNextMousePacket) {
    m_mousePacket        = m_nextMousePacket;
    m_hasNextMousePacket = false;
  } else
    m_mouse->getNextPacket(&m_mousePacket);

  const int size = m_mouse->getPacketSize();

  // byte 0: bit 0..2 = buttons, bit 3 = always 1, bit 4 = X sign, bit 5 = Y sign, bit 6 = X overflow, bit 7 = Y overflow
  auto isMovement = [](MousePacket const & p) { return (p.data[0] & 0xc8) == 0x08; };
  auto getX = [](MousePacket const & p) { return (int)p.data[1] - ((p.data[0] & 0x10) ? 256 : 0); };
  auto getY = [](MousePacket const & p) { return (int)p.data[2] - ((p.data[0] & 0x20) ? 256 : 0); };
  // byte 3 (wheel mice): bits 0..3 = Z movement (-8..7), bits 4..5 = buttons 4 and 5 (IntelliMouse Explorer)
  auto getZ = [](MousePacket const & p) { return (int)(p.data[3] & 0x0f) - ((p.data[3] & 0x08) ? 16 : 0); };

  if (!isMovement(m_mousePacket))
    return;
  int x = getX(m_mousePacket);
  int y = getY(m_mousePacket);
  int z = size > 3 ? getZ(m_mousePacket) : 0;
  while (m_mouse->packetAvailable()) {
    m_mouse->getNextPacket(&m_nextMousePacket);
    int nx = x + getX(m_nextMousePacket);
    int ny = y + getY(m_nextMousePacket);
    int nz = z + (size > 3 ? getZ(m_nextMousePacket) : 0);
    if (!isMovement(m_nextMousePacket) || (m_nextMousePacket.data[0] & 0x07) != (m_mousePacket.data[0] & 0x07) ||
        (size > 3 && (m_nextMousePacket.data[3] & 0xf0) != (m_mousePacket.data[3] & 0xf0)) ||
        nx < -256 || nx > 255 || ny < -256 || ny > 255 || nz < -8 || nz > 7) {
      // not mergeable: send it after this one
      m_hasNextMousePacket = true;
      break;
    }
    x = nx;
    y = ny;
    z = nz;
  }
  m_mousePacket.data[0] = (m_mousePacket.data[0] & 0x0f) | (x < 0 ? 0x10 : 0) | (y < 0 ? 0x20 : 0);
  m_mousePacket.data[1] = x & 0xff;
  m_mousePacket.data[2] = y & 0xff;
  if (size > 3)
    m_mousePacket.data[3] = (m_mousePacket.data[3] & 0xf0) | (z & 0x0f);
}


void i8042::execCommand()
{
  uint8_t cmd = m_executingCommand == CTRLCMD_NONE ? m_DBBIN : m_executingCommand;

  switch (cmd) {

    case CTRLCMD_GET_COMMAND_BYTE:
      m_DBBOUT = m_commandByte;
      m_STATUS |= STATUS_OBF;
      break;

    case CTRLCMD_WRITE_COMMAND_BYTE:
      if (m_executingCommand) {
        // data received
        updateCommandByte(m_DBBIN);
        m_executingCommand = CTRLCMD_NONE;
      } else {
        // wait for data
        m_executingCommand = CTRLCMD_WRITE_COMMAND_BYTE;
      }
      break;

    case CTRLCMD_DISABLE_MOUSE_PORT:
      enableMouse(false);
      break;

    case CTRLCMD_ENABLE_MOUSE_PORT:
      enableMouse(true);
      break;

    case CTRLCMD_TEST_MOUSE_PORT:
      m_DBBOUT = m_mouse->isMouseAvailable() ? 0x00 : 0x02;
      m_STATUS |= STATUS_OBF;
      break;

    case CTRLCMD_SELF_TEST:
      m_DBBOUT = 0x55;  // no errors!
      m_STATUS |= STATUS_OBF;
      break;

    case CTRLCMD_TEST_KEYBOARD_PORT:
      m_DBBOUT = m_keyboard->isKeyboardAvailable() ? 0x00 : 0x02;
      m_STATUS |= STATUS_OBF;
      break;

    case CTRLCMD_DISABLE_KEYBOARD:
      updateCommandByte(m_commandByte | CMDBYTE_DISABLE_KEYBOARD);
      break;

    case CTRLCMD_ENABLE_KEYBOARD:
      updateCommandByte(m_commandByte & ~CMDBYTE_DISABLE_KEYBOARD);
      break;

    case CTRLCMD_WRITE_TO_MOUSE:
      m_writeToMouse = 1;
      break;

    case CTRLCMD_READ_INPUT_PORT:
      m_DBBOUT = 0xbf;  // keyboard not inhibited, color display
      m_STATUS |= STATUS_OBF;
      break;

    case CTRLCMD_READ_OUTPUT_PORT:
      m_DBBOUT = m_outputPort;
      m_STATUS |= STATUS_OBF;
      break;

    case CTRLCMD_WRITE_OUTPUT_PORT:
      if (m_executingCommand) {
        // data received
        m_executingCommand = CTRLCMD_NONE;
        writeOutputPort(m_DBBIN);
      } else {
        // wait for data
        m_executingCommand = CTRLCMD_WRITE_OUTPUT_PORT;
      }
      break;

    // A20 gate disable/enable (not on every 8042)
    case 0xdd:
    case 0xdf:
      writeOutputPort((m_outputPort & ~0x02) | (cmd & 0x02));
      break;

    // pulse output port bits 0..3 (bits low in the command are pulsed): bit 0 = system reset
    case 0xf0 ... 0xff:
      if ((cmd & 1) == 0)
        m_reset(m_context);
      break;

    default:
      printf("8042: unsupported controller command %02X\n", cmd);
      break;
  }
}


void i8042::writeOutputPort(uint8_t value)
{
  uint8_t changed = m_outputPort ^ value;
  m_outputPort = value;
  if ((changed & 0x02) && m_A20)
    m_A20(m_context, value & 0x02);
  if ((value & 0x01) == 0) {
    // system reset (active low): the line goes back high by itself
    m_outputPort |= 0x01;
    m_reset(m_context);
  }
}


void i8042::enableMouse(bool value)
{
  updateCommandByte(value ? (m_commandByte & ~CMDBYTE_DISABLE_MOUSE) : (m_commandByte | CMDBYTE_DISABLE_MOUSE));
}


// The disable bits only stop the delivery to the emulated machine (see tick()): the data waits in the device queues.
// The physical ports are not suspended: while a port is disabled the PS/2 ULP program wakes the CPU about 22 times
// per second, and its high priority interrupt on core 1 delays the video interrupt (Windows 3.x disables the mouse
// while a DOS application runs: the screen flickered).
void i8042::updateCommandByte(uint8_t newValue)
{
  m_commandByte = newValue;
}


bool i8042::trigKeyboardInterrupt()
{
  return m_commandByte & CMDBYTE_ENABLE_KEYBOARD_IRQ ? m_keyboardInterrupt(m_context) : true;
}


bool i8042::trigMouseInterrupt()
{
  return m_commandByte & CMDBYTE_ENABLE_MOUSE_IRQ ? m_mouseInterrupt(m_context) : true;
}


// check if SysReq (ALT + PRINT SCREEN) has been released
void i8042::checkSysReq(int scode2)
{
  if (m_DBBOUT == 0xf0) {
    if (scode2 == 0x84) { // SysReq released?
      m_sysReqTriggered = true;
    } else if (m_sysReqTriggered && scode2 == 0x11) { // ALT released?
      m_sysReqTriggered = false;
      m_sysReq(m_context);
    }
  }
}



} // namespace fabgl
