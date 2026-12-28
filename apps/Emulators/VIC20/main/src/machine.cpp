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


#include "machine.h"

#include "fabgl.h"

#include "../ROM/kernal_rom.h"
#include "../ROM/basic_rom.h"
#include "../ROM/char_rom.h"



#if DEBUGIEC
int testTiming = 0;
#endif


#pragma GCC optimize ("O2")


Machine::Machine(fabgl::VGAController * displayController)
  : m_VIA1(1),
    m_VIA2(2),
    m_VIC(displayController),
    m_joyEmu(JE_CursorKeys),
    m_IECDrive(&m_fileBrowser, 8)
{
  m_VIC.setMemoryCallbacks(this, VICReadVideo, VICReadColor, VICReadCharDefs);
  m_IECDrive.setOutputCallbacks(this, IECSetDATA, IECSetCLK);

  m_RAM1K    = new uint8_t[0x0400];
  m_RAM4K    = new uint8_t[0x1000];
  m_RAMColor = new uint8_t[0x0400];

  m_expRAM[0] = m_expRAM[1] = m_expRAM[2] = m_expRAM[3] = m_expRAM[4] = nullptr;
  m_expROM[0] = m_expROM[1] = m_expROM[2] = m_expROM[3] = nullptr;

  m_CPU.setCallbacks(this, busRead, busWrite, page0Read, page0Write, page1Read, page1Write);

  m_VIA1.setCallbacks(this, VIA1PortIn, VIA1PortOut);
  m_VIA2.setCallbacks(this, VIA2PortIn, VIA2PortOut);

  reset();
}


Machine::~Machine()
{
  removeCRT();

  delete [] m_RAM1K;
  delete [] m_RAM4K;
  delete [] m_RAMColor;

  for (int i = 0; i < 5; ++i)
    delete [] m_expRAM[i];
}


void Machine::reset()
{
  #if DEBUGMACHINE
  printf("Reset\n");
  #endif

  m_NMI           = false;
  m_typingString  = nullptr;
  m_lastSyncCycle = 0;
  m_lastSyncTime  = 0;

  VIA1().reset();
  VIA2().reset();

  VIC().reset();

  resetJoy();
  resetKeyboard();

  m_IECDrive.reset();

  m_cycle = m_CPU.reset();
}


// 0: 3K expansion (0x0400 - 0x0fff)
// 1: 8K expansion (0x2000 - 0x3fff)
// 2: 8K expansion (0x4000 - 0x5fff)
// 3: 8K expansion (0x6000 - 0x7fff)
// 4: 8K expansion (0xA000 - 0xBfff)
void Machine::enableRAMBlock(int block, bool enabled)
{
  static const uint16_t BLKSIZE[] = { 0x0c00, 0x2000, 0x2000, 0x2000, 0x2000 };
  if (enabled && !m_expRAM[block]) {
    m_expRAM[block] = new uint8_t[BLKSIZE[block]];
  } else if (!enabled && m_expRAM[block]) {
    delete [] m_expRAM[block];
    m_expRAM[block] = nullptr;
  }
}


void Machine::setRAMExpansion(RAMExpansionOption value)
{
  static const uint8_t CONFS[RAM_35K + 1][5] = { { 0, 0, 0, 0, 0 },   // RAM_unexp
                                                 { 1, 0, 0, 0, 0 },   // RAM_3K
                                                 { 0, 1, 0, 0, 0 },   // RAM_8K
                                                 { 0, 1, 1, 0, 0 },   // RAM_16K
                                                 { 0, 1, 1, 1, 0 },   // RAM_24K
                                                 { 1, 1, 1, 1, 0 },   // RAM_27K
                                                 { 0, 1, 1, 1, 1 },   // RAM_32K
                                                 { 1, 1, 1, 1, 1 },   // RAM_35K
                                               };
  for (int i = 0; i < 5; ++i)
    enableRAMBlock(i, CONFS[value][i]);
  m_RAMExpansion = value;
}


void Machine::resetKeyboard()
{
  for (int row = 0; row < 8; ++row)
    for (int col = 0; col < 8; ++col)
      m_KBD[row][col] = 0;
}


int Machine::run()
{
  int runCycles = 0;
  while (runCycles < MOS6561::CyclesPerFrame) {

    int cycles = m_CPU.step();

    #if DEBUGIEC
    testTiming += cycles;
    #endif

    // VIA1
    if (m_VIA1.tick(cycles) != m_NMI) {  // true = NMI request
      // NMI happens only on transition high->low (that is when was m_NMI=false)
      m_NMI = !m_NMI;
      if (m_NMI) {
        int addCycles = m_CPU.NMI();
        cycles += addCycles;
        m_VIA1.tick(addCycles);
      }
    }

    // VIA2
    if (m_VIA2.tick(cycles)) { // true = IRQ request
      int addCycles = m_CPU.IRQ();
      cycles += addCycles;
      m_VIA1.tick(addCycles); // TODO: may this to miss an MMI?
      m_VIA2.tick(addCycles);
    }

    // VIC
    m_VIC.tick(cycles);

    // IECDrive
    if (m_IECDrive.isActive())
      m_IECDrive.tick(cycles);

    runCycles += cycles;
  }

  m_cycle += runCycles;

  handleCharInjecting();
  handleMouse();
  syncTime();

  return runCycles;
}


void Machine::handleCharInjecting()
{
  // char injecting?
  while (m_typingString) {
    int kbdBufSize = busRead(0x00C6);   // $00C6 = number of chars in keyboard buffer
    if (kbdBufSize < busRead(0x0289)) { // $0289 = maximum keyboard buffer size
      busWrite(0x0277 + kbdBufSize, *m_typingString++); // $0277 = keyboard buffer
      busWrite(0x00C6, ++kbdBufSize);
      if (!*m_typingString)
        m_typingString = nullptr;
    } else
      break;
  }
}


void Machine::handleMouse()
{
  // read mouse deltas (emulates joystick)
  if (m_joyEmu == JE_Mouse) {
    setJoy(JoyUp,    false);
    setJoy(JoyDown,  false);
    setJoy(JoyLeft,  false);
    setJoy(JoyRight, false);
    auto mouse = fabgl::PS2Controller::mouse();
    if (mouse->deltaAvailable()) {
      MouseDelta d;
      mouse->getNextDelta(&d);
      if (d.deltaX < 0)
        setJoy(JoyLeft,  true);
      else if (d.deltaX > 0)
        setJoy(JoyRight, true);
      if (d.deltaY > 0)
        setJoy(JoyUp,    true);
      else if (d.deltaY < 0)
        setJoy(JoyDown,  true);
      setJoy(JoyFire, d.buttons.left | d.buttons.middle | d.buttons.right);
    }
  }
}


// delay number of cycles elapsed since last call to syncTime()
void Machine::syncTime()
{
  int diffNS = (int) (esp_timer_get_time() - m_lastSyncTime) * 1000;
  int delayNS = (m_cycle - m_lastSyncCycle) * 900/*1108*/ - diffNS;
  if (delayNS > 0 && delayNS < 30000000) {
    esp_rom_delay_us(delayNS / 1000);
  }

  m_lastSyncCycle = m_cycle;
  m_lastSyncTime  = esp_timer_get_time();
}


// only addresses restricted to characters definitions
uint8_t Machine::busReadCharDefs(int addr)
{
  int block = (addr >> 12) & 0xf; // 4K blocks
  switch (block) {
    case 0:
      // 1K RAM (0000-03FF)
      return m_RAM1K[addr & 0x3ff];
    case 1:
      // 4K RAM (1000-1FFF)
      return m_RAM4K[addr & 0xFFF];
    default:
      return char_rom[addr & 0xfff];
  }
}


// only addresses restricted to video RAM
uint8_t const * Machine::busReadVideoP(int addr)
{
  // 1K RAM (0000-03FF)
  if (addr < 0x400)
    return m_RAM1K + addr;

  // 4K RAM (1000-1FFF)
  else
    return m_RAM4K + (addr & 0xFFF);
}


// only addresses restricted to color RAM
uint8_t const * Machine::busReadColorP(int addr)
{
  return m_RAMColor + (addr & 0x3ff);
}


uint8_t Machine::busRead(int addr)
{
  switch ((addr >> 12) & 0xf) { // 4K blocks

    case 0:
      // 1K RAM (0000-03FF)
      if (addr < 0x400)
        return m_RAM1K[addr];
      // 3K RAM Expansion (0400-0FFF)
      else if (m_expRAM[0])
        return m_expRAM[0][addr - 0x400];
      break;

    case 1:
      // 4K RAM (1000-1FFF)
      return m_RAM4K[addr & 0xFFF];

    case 2 ... 3:
      // 8K RAM Expansion or Cartridge (2000-3FFF)
      if (m_expROM[0])
        return m_expROM[0][addr & 0x1fff];
      else if (m_expRAM[1])
        return m_expRAM[1][addr & 0x1fff];
      break;

    case 4 ... 5:
      // 8K RAM expansion or Cartridge (4000-5fff)
      if (m_expROM[1])
        return m_expROM[1][addr & 0x1fff];
      else if (m_expRAM[2])
        return m_expRAM[2][addr & 0x1fff];
      break;

    case 6 ... 7:
      // 8K RAM expansion or Cartridge (6000-7fff)
      if (m_expROM[2])
        return m_expROM[2][addr & 0x1fff];
      else if (m_expRAM[3])
        return m_expRAM[3][addr & 0x1fff];
      break;

    case 8:
      // 4K ROM (8000-8FFF)
      return char_rom[addr & 0xfff];

    case 9:
    {
      // VIC (9000-90FF)
      switch ((addr >> 8) & 0xf) {
        case 0:
          return m_VIC.readReg(addr & 0xf);
        case 1 ... 3:
          // VIAs (9100-93FF)
          if (addr & 0x10)
            return m_VIA1.readReg(addr & 0xf);
          else if (addr & 0x20)
            return m_VIA2.readReg(addr & 0xf);
          break;
        case 4 ... 7:
          // 1Kx4 RAM (9400-97FF)
          return m_RAMColor[addr & 0x3ff] & 0x0f;
      }
      break;
    }

    case 0xa ... 0xb:
      // 8K Cartridge or RAM expansion (A000-BFFF)
      if (m_expROM[3])
        return m_expROM[3][addr & 0x1fff];
      else if (m_expRAM[4])
        return m_expRAM[4][addr & 0x1fff];
      break;

    case 0xc ... 0xd:
      // 8K ROM (C000-DFFF)
      return basic_rom[addr & 0x1fff];

    case 0xe ... 0xf:
      // 8K ROM (E000-FFFF)
      return kernal_rom[addr & 0x1fff];

  }

  // unwired address returns high byte of the address
  return addr >> 8;
}


void Machine::busWrite(int addr, uint8_t value)
{
  // optimization for zero page, stack... (from tests this is useful just on write!)
  // 1K RAM (0000-03FF)
  if (addr < 0x400) {
    m_RAM1K[addr] = value;
    return;
  }

  switch ((addr >> 12) & 0xf) { // 4K blocks

    case 0:
      // 3K RAM Expansion (0400-0FFF)
      if (m_expRAM[0])
        m_expRAM[0][addr - 0x400] = value;
      break;

    case 1:
      // 4K RAM (1000-1FFF)
      m_RAM4K[addr & 0xFFF] = value;
      break;

    case 2 ... 3:
      // 8K RAM Expansion (2000-3FFF)
      if (m_expRAM[1])
        m_expRAM[1][addr & 0x1fff] = value;
      break;

    case 4 ... 5:
      // 8K RAM expansion (4000-5fff)
      if (m_expRAM[2])
        m_expRAM[2][addr & 0x1fff] = value;
      break;

    case 6 ... 7:
      // 8K RAM expansion (6000-7fff)
      if (m_expRAM[3])
        m_expRAM[3][addr & 0x1fff] = value;
      break;

    case 9:
    {
      switch ((addr >> 8) & 0xf) {
        case 0:
          // VIC (9000-90FF)
          m_VIC.writeReg(addr & 0xf, value);
          break;
        case 1 ...3:
          // VIAs (9100-93FF)
          if (addr & 0x10)
            m_VIA1.writeReg(addr & 0xf, value);
          else if (addr & 0x20)
            m_VIA2.writeReg(addr & 0xf, value);
          break;
        case 4 ... 7:
          // 1Kx4 RAM (9400-97FF)
          m_RAMColor[addr & 0x3ff] = value;
          break;
      }
      break;
    }

    case 0xa ... 0xb:
      // RAM expansion (A000-BFFF)
      if (m_expRAM[4])
        m_expRAM[4][addr & 0x1fff] = value;
      break;

  }
}


/*
   VIC      |  PS/2
   ---------+----------
   CLR/HOME |  HOME
   RUNSTOP  |  ESC
   CBM      |  LGUI      (Left Windows Key)
   RESTORE  |  DELETE    (CANC)
   INST/DEL |  ⌫         (BACKSPACE)
   ↑        |  ^         (caret)
   ←        |  _         (underscore)
   π        |  ~         (tilde)

   Still TODO (when to produce these symbols you need to press SHIFT on your keyboard):
     SHIFT or CBM + @ .... produce graphic chars
     SHIFT or CBM + ↑ .... produce graphic chars
     SHIFT or CBM + + .... produce graphic chars
     SHIFT or CBM + - .... produce graphic chars
     SHIFT or CBM + £ .... produce graphic chars
     SHIFT or CBM + * .... produce graphic chars
     SHIFT or CBM + ↑ .... produce graphic chars
*/
// PC key -> VIC-20 keyboard matrix cell (row, column) and what to do with SHIFT:
//   Press   = press LSHIFT too (the VIC-20 symbol is a shifted key, e.g. "!" = SHIFT + 1)
//   Release = release both shifts (the PC symbol is shifted, the VIC-20 one is not, e.g. "*")
enum class KeyShift : uint8_t { None, Press, Release };

struct VIC20KeyMap {
  VirtualKey vk;
  uint8_t    row;
  uint8_t    col;
  KeyShift   shift;
};

static const VIC20KeyMap VIC20Keys[] = {
  { VirtualKey::VK_0,            4, 7, KeyShift::None    },  // 0
  { VirtualKey::VK_1,            0, 0, KeyShift::None    },  // 1
  { VirtualKey::VK_2,            0, 7, KeyShift::None    },  // 2
  { VirtualKey::VK_3,            1, 0, KeyShift::None    },  // 3
  { VirtualKey::VK_4,            1, 7, KeyShift::None    },  // 4
  { VirtualKey::VK_5,            2, 0, KeyShift::None    },  // 5
  { VirtualKey::VK_6,            2, 7, KeyShift::None    },  // 6
  { VirtualKey::VK_7,            3, 0, KeyShift::None    },  // 7
  { VirtualKey::VK_8,            3, 7, KeyShift::None    },  // 8
  { VirtualKey::VK_9,            4, 0, KeyShift::None    },  // 9
  { VirtualKey::VK_w,            1, 1, KeyShift::None    },  // w
  { VirtualKey::VK_W,            1, 1, KeyShift::Press   },  // W
  { VirtualKey::VK_r,            2, 1, KeyShift::None    },  // r
  { VirtualKey::VK_R,            2, 1, KeyShift::Press   },  // R
  { VirtualKey::VK_y,            3, 1, KeyShift::None    },  // y
  { VirtualKey::VK_Y,            3, 1, KeyShift::Press   },  // Y
  { VirtualKey::VK_i,            4, 1, KeyShift::None    },  // i
  { VirtualKey::VK_I,            4, 1, KeyShift::Press   },  // I
  { VirtualKey::VK_p,            5, 1, KeyShift::None    },  // p
  { VirtualKey::VK_P,            5, 1, KeyShift::Press   },  // P
  { VirtualKey::VK_a,            1, 2, KeyShift::None    },  // a
  { VirtualKey::VK_A,            1, 2, KeyShift::Press   },  // A
  { VirtualKey::VK_d,            2, 2, KeyShift::None    },  // d
  { VirtualKey::VK_D,            2, 2, KeyShift::Press   },  // D
  { VirtualKey::VK_g,            3, 2, KeyShift::None    },  // g
  { VirtualKey::VK_G,            3, 2, KeyShift::Press   },  // G
  { VirtualKey::VK_j,            4, 2, KeyShift::None    },  // j
  { VirtualKey::VK_J,            4, 2, KeyShift::Press   },  // J
  { VirtualKey::VK_l,            5, 2, KeyShift::None    },  // l
  { VirtualKey::VK_L,            5, 2, KeyShift::Press   },  // L
  { VirtualKey::VK_x,            2, 3, KeyShift::None    },  // x
  { VirtualKey::VK_X,            2, 3, KeyShift::Press   },  // X
  { VirtualKey::VK_v,            3, 3, KeyShift::None    },  // v
  { VirtualKey::VK_V,            3, 3, KeyShift::Press   },  // V
  { VirtualKey::VK_n,            4, 3, KeyShift::None    },  // n
  { VirtualKey::VK_N,            4, 3, KeyShift::Press   },  // N
  { VirtualKey::VK_z,            1, 4, KeyShift::None    },  // z
  { VirtualKey::VK_Z,            1, 4, KeyShift::Press   },  // Z
  { VirtualKey::VK_c,            2, 4, KeyShift::None    },  // c
  { VirtualKey::VK_C,            2, 4, KeyShift::Press   },  // C
  { VirtualKey::VK_b,            3, 4, KeyShift::None    },  // b
  { VirtualKey::VK_B,            3, 4, KeyShift::Press   },  // B
  { VirtualKey::VK_m,            4, 4, KeyShift::None    },  // m
  { VirtualKey::VK_M,            4, 4, KeyShift::Press   },  // M
  { VirtualKey::VK_s,            1, 5, KeyShift::None    },  // s
  { VirtualKey::VK_S,            1, 5, KeyShift::Press   },  // S
  { VirtualKey::VK_f,            2, 5, KeyShift::None    },  // f
  { VirtualKey::VK_F,            2, 5, KeyShift::Press   },  // F
  { VirtualKey::VK_h,            3, 5, KeyShift::None    },  // h
  { VirtualKey::VK_H,            3, 5, KeyShift::Press   },  // H
  { VirtualKey::VK_k,            4, 5, KeyShift::None    },  // k
  { VirtualKey::VK_K,            4, 5, KeyShift::Press   },  // K
  { VirtualKey::VK_q,            0, 6, KeyShift::None    },  // q
  { VirtualKey::VK_Q,            0, 6, KeyShift::Press   },  // Q
  { VirtualKey::VK_e,            1, 6, KeyShift::None    },  // e
  { VirtualKey::VK_E,            1, 6, KeyShift::Press   },  // E
  { VirtualKey::VK_t,            2, 6, KeyShift::None    },  // t
  { VirtualKey::VK_T,            2, 6, KeyShift::Press   },  // T
  { VirtualKey::VK_u,            3, 6, KeyShift::None    },  // u
  { VirtualKey::VK_U,            3, 6, KeyShift::Press   },  // U
  { VirtualKey::VK_o,            4, 6, KeyShift::None    },  // o
  { VirtualKey::VK_O,            4, 6, KeyShift::Press   },  // O
  { VirtualKey::VK_SPACE,        0, 4, KeyShift::None    },  // SPACE
  { VirtualKey::VK_BACKSPACE,    7, 0, KeyShift::None    },  // BACKSPACE -> INST/DEL
  { VirtualKey::VK_RETURN,       7, 1, KeyShift::None    },  // RETURN
  { VirtualKey::VK_HOME,         6, 7, KeyShift::None    },  // HOME -> CLR/HOME
  { VirtualKey::VK_ESCAPE,       0, 3, KeyShift::None    },  // ESC -> RUNSTOP
  { VirtualKey::VK_LCTRL,        0, 2, KeyShift::None    },  // LCTRL, RCTRL
  { VirtualKey::VK_RCTRL,        0, 2, KeyShift::None    },  // LCTRL, RCTRL
  { VirtualKey::VK_LSHIFT,       1, 3, KeyShift::None    },  // LSHIFT
  { VirtualKey::VK_RSHIFT,       6, 4, KeyShift::None    },  // RSHIFT
  { VirtualKey::VK_LGUI,         0, 5, KeyShift::None    },  // LGUI -> CBM
  { VirtualKey::VK_F1,           7, 4, KeyShift::None    },  // F1
  { VirtualKey::VK_F2,           7, 4, KeyShift::Press   },  // F2
  { VirtualKey::VK_F3,           7, 5, KeyShift::None    },  // F3
  { VirtualKey::VK_F4,           7, 5, KeyShift::Press   },  // F4
  { VirtualKey::VK_F5,           7, 6, KeyShift::None    },  // F5
  { VirtualKey::VK_F6,           7, 6, KeyShift::Press   },  // F6
  { VirtualKey::VK_F7,           7, 7, KeyShift::None    },  // F7
  { VirtualKey::VK_F8,           7, 7, KeyShift::Press   },  // F8
  { VirtualKey::VK_CARET,        6, 6, KeyShift::Release },  // ^ -> ↑
  { VirtualKey::VK_TILDE,        6, 6, KeyShift::Press   },  // ~ -> π
  { VirtualKey::VK_EQUALS,       6, 5, KeyShift::Release },  // =
  { VirtualKey::VK_POUND,        6, 0, KeyShift::Release },  // £
  { VirtualKey::VK_SLASH,        6, 3, KeyShift::Release },  // /
  { VirtualKey::VK_EXCLAIM,      0, 0, KeyShift::Press   },  // !
  { VirtualKey::VK_DOLLAR,       1, 7, KeyShift::Press   },  // $
  { VirtualKey::VK_PERCENT,      2, 0, KeyShift::Press   },  // %
  { VirtualKey::VK_AMPERSAND,    2, 7, KeyShift::Press   },  // &
  { VirtualKey::VK_LEFTPAREN,    3, 7, KeyShift::Press   },  // (
  { VirtualKey::VK_RIGHTPAREN,   4, 0, KeyShift::Press   },  // )
  { VirtualKey::VK_QUOTE,        3, 0, KeyShift::Press   },  // '
  { VirtualKey::VK_QUOTEDBL,     0, 7, KeyShift::Press   },  // "
  { VirtualKey::VK_AT,           5, 6, KeyShift::Release },  // @
  { VirtualKey::VK_SEMICOLON,    6, 2, KeyShift::Release },  // ;
  { VirtualKey::VK_COMMA,        5, 3, KeyShift::Release },  // ,
  { VirtualKey::VK_UNDERSCORE,   0, 1, KeyShift::Release },  // _
  { VirtualKey::VK_MINUS,        5, 7, KeyShift::Release },  // -
  { VirtualKey::VK_LEFTBRACKET,  5, 5, KeyShift::Press   },  // [
  { VirtualKey::VK_RIGHTBRACKET, 6, 2, KeyShift::Press   },  // ]
  { VirtualKey::VK_ASTERISK,     6, 1, KeyShift::Release },  // *
  { VirtualKey::VK_PLUS,         5, 0, KeyShift::Release },  // +
  { VirtualKey::VK_HASH,         1, 0, KeyShift::Press   },  // #
  { VirtualKey::VK_GREATER,      5, 4, KeyShift::Press   },  // >
  { VirtualKey::VK_LESS,         5, 3, KeyShift::Press   },  // <
  { VirtualKey::VK_QUESTION,     6, 3, KeyShift::Press   },  // ?
  { VirtualKey::VK_COLON,        5, 5, KeyShift::Release },  // :
  { VirtualKey::VK_PERIOD,       5, 4, KeyShift::Release },  // .
  { VirtualKey::VK_LEFT,         7, 2, KeyShift::Press   },  // LEFT
  { VirtualKey::VK_RIGHT,        7, 2, KeyShift::None    },  // RIGHT
  { VirtualKey::VK_UP,           7, 3, KeyShift::Press   },  // UP
  { VirtualKey::VK_DOWN,         7, 3, KeyShift::None    },  // DOWN
};


void Machine::setKeyboard(VirtualKey key, bool down)
{
  auto keyboard = fabgl::PS2Controller::keyboard();

  #if DEBUGMACHINE
  printf("VirtualKey = %s %s\n", keyboard->virtualKeyToString(key), down ? "DN" : "UP");
  #endif

  switch (key) {

    // LALT + W, A, S, Z: move the screen up, left, right, down
    case VirtualKey::VK_w:
    case VirtualKey::VK_a:
    case VirtualKey::VK_s:
    case VirtualKey::VK_z:
      if (keyboard->isVKDown(VirtualKey::VK_LALT)) {
        if (down) {
          int x = VIC().readReg(0) & 0x7f;
          int y = VIC().readReg(1);
          switch (key) {
            case VirtualKey::VK_w: VIC().writeReg(1, fabgl::imax(y - 1, 0));   break;
            case VirtualKey::VK_z: VIC().writeReg(1, fabgl::imin(y + 1, 255)); break;
            case VirtualKey::VK_a: VIC().writeReg(0, fabgl::imax(x - 1, 0));   break;
            default:               VIC().writeReg(0, fabgl::imin(x + 1, 127)); break;
          }
        }
        return;
      }
      break;

    // cursor keys and fire keys: joystick when the joystick is emulated by the cursor keys, or with RALT
    // SPACE also remains the VIC-20 SPACE: some games want it, and not every keyboard has the MENU key
    case VirtualKey::VK_LEFT:
    case VirtualKey::VK_RIGHT:
    case VirtualKey::VK_UP:
    case VirtualKey::VK_DOWN:
    case VirtualKey::VK_APPLICATION:  // also called MENU key
    case VirtualKey::VK_RCTRL:
    case VirtualKey::VK_SPACE:
    {
      Joy joy = key == VirtualKey::VK_LEFT  ? JoyLeft  :
                key == VirtualKey::VK_RIGHT ? JoyRight :
                key == VirtualKey::VK_UP    ? JoyUp    :
                key == VirtualKey::VK_DOWN  ? JoyDown  : JoyFire;
      if (!down)
        setJoy(joy, false); // always: RALT may have been released before this key
      else if (m_joyEmu == JE_CursorKeys || keyboard->isVKDown(VirtualKey::VK_RALT)) {
        setJoy(joy, true);
        if (key != VirtualKey::VK_SPACE)
          return;
      }
      break;
    }

    // DELETE (CANC) -> RESTORE
    case VirtualKey::VK_DELETE:
      VIA1().setCA1(!down);
      return;

    default:
      break;
  }

  for (auto const & k : VIC20Keys)
    if (k.vk == key) {
      m_KBD[k.row][k.col] = down;
      if (k.shift == KeyShift::Press)
        m_KBD[1][3] = down;                 // LSHIFT
      else if (k.shift == KeyShift::Release)
        m_KBD[1][3] = m_KBD[6][4] = false;  // LSHIFT, RSHIFT
      break;
    }

  #if DEBUGMACHINE
  for (int y = 0; y < 8; ++y) {
    for (int x = 0; x < 8; ++x)
      printf("%02X ", m_KBD[y][x]);
    printf("\n");
  }
  #endif

}


void Machine::VIA1PortIn(void * context, VIA6522 * via, VIA6522Port port)
{
  auto m = (Machine*)context;

  switch (port) {
    case VIA6522Port::PA:
      if (m->m_JOY[JoyUp])
        via->setBitPA(2, 0);
      else
        via->openBitPA(2);
      if (m->m_JOY[JoyDown])
        via->setBitPA(3, 0);
      else
        via->openBitPA(3);
      if (m->m_JOY[JoyLeft])
        via->setBitPA(4, 0);
      else
        via->openBitPA(4);
      if (m->m_JOY[JoyFire])
        via->setBitPA(5, 0);
      else
        via->openBitPA(5);
      break;

    default:
      break;
  }
}


void Machine::VIA1PortOut(void * context, VIA6522 * via, VIA6522Port port)
{
  auto m = (Machine*)context;

  switch (port) {
    case VIA6522Port::PA:
      #if DEBUGIEC
      testTiming = 0;
      printf("%d: ATN => %s\n", testTiming, ((via->PA() & 0x80) >> 7) ? "true" : "false");
      #endif
      // don't need to negate because VIC20 has inverters out of DATA
      m->m_IECDrive.setInputATN((via->PA() & 0x80) != 0);
      break;

    default:
      break;
  }
}


// Keyboard matrix: the lines driven low by one port of VIA2 pull down the lines of the other port through the pressed keys.
// Calculated when a port is read, so a program can select the lines once and then just wait for a key.

// PB lines pulled down by the rows selected with PA
uint8_t Machine::pressedColumns()
{
  int rows = m_VIA2.DDRA() & ~m_VIA2.ORA();
  int cols = 0;
  if (rows)
    for (int r = 0; r < 8; ++r)
      if (rows & (1 << r))
        for (int c = 0; c < 8; ++c)
          cols |= (m_KBD[r][c] & 1) << c;
  return cols;
}


// PA lines pulled down by the columns selected with PB
uint8_t Machine::pressedRows()
{
  int cols = m_VIA2.DDRB() & ~m_VIA2.ORB();
  int rows = 0;
  if (cols)
    for (int c = 0; c < 8; ++c)
      if (cols & (1 << c))
        for (int r = 0; r < 8; ++r)
          rows |= (m_KBD[r][c] & 1) << r;
  return rows;
}


void Machine::VIA2PortIn(void * context, VIA6522 * via, VIA6522Port port)
{
  auto m = (Machine*)context;

  // lines configured as inputs are pulled up

  switch (port) {

    case VIA6522Port::PB:
    {
      uint8_t PB = (via->ORB() | ~via->DDRB()) & ~m->pressedColumns();
      if (m->m_JOY[JoyRight])
        PB &= 0x7f;
      via->setPB(PB);
      break;
    }

    case VIA6522Port::PA:
      via->setPA((via->ORA() | ~via->DDRA()) & ~m->pressedRows());
      break;

    default:
      break;
  }
}


void Machine::VIA2PortOut(void * context, VIA6522 * via, VIA6522Port port)
{
  auto m = (Machine*)context;

  switch (port) {

    case VIA6522Port::CA2:
      #if DEBUGIEC
      printf("%d: CLK => %s\n", testTiming, via->CA2() ? "true" : "false");
      #endif
      m->m_IECDrive.setInputCLK(via->CA2());
      break;

    case VIA6522Port::CB2:
      #if DEBUGIEC
      printf("%d: DATA => %s\n", testTiming, via->CB2() ? "true" : "false");
      #endif
      // don't need to negate because VIC20 has inverters out of DATA
      m->m_IECDrive.setInputDATA(via->CB2());
      break;

    default:
      break;

  }

}


void Machine::loadPRG(char const * filename, bool resetRequired, bool execRun)
{
  FILE * f = fopen(filename, "rb");
  if (f) {

    // get file size
    fseek(f, 0, SEEK_END);
    auto size = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (size > 2) {

      // need to reset?
      if (resetRequired) {
        reset();
        // wait for kernel ends boot
        // 0xc9 is a Kernal variable that holds the input cursor row, it should be 5 just when "READY." has been displayed.
        busWrite(0xc9, 0);
        while (busRead(0xc9) != 5)
          run();
      }

      int loadAddr = fgetc(f) | (fgetc(f) << 8);
      size -= 2;
      for (int i = 0; i < size; ++i)
        busWrite(loadAddr + i, fgetc(f));

      //// set basic pointers

      // read "Start of Basic"
      int lo = busRead(0x2b);
      int hi = busRead(0x2c);
      int basicStart = lo | (hi << 8);
      int basicEnd   = basicStart + (int)size;

      // "Tape buffer scrolling"
      busWrite(0xac, 0);
      busWrite(0xad, 0);

      lo = basicEnd & 0xff;
      hi = (basicEnd >> 8) & 0xff;

      // "Start of Variables"
      busWrite(0x2d, lo);
      busWrite(0x2e, hi);

      // "Start of Arrays"
      busWrite(0x2f, lo);
      busWrite(0x30, hi);

      // "End of Arrays"
      busWrite(0x31, lo);
      busWrite(0x32, hi);

      // "Tape end addresses/End of program"
      busWrite(0xae, lo);
      busWrite(0xaf, hi);

      if (execRun)
        type("RUN\r");
    }

    fclose(f);
  }
}


// Address can be: 0x2000, 0x4000, 0x6000 or 0xA000. -1 = auto
// block 0 : 0x2000
// block 1 : 0x4000
// block 2 : 0x6000
// block 3 : 0xA000
// If size is >4096 or >8192 then first bytes are discarded
// return effective load address
int Machine::loadCRT(char const * filename, bool reset, int address)
{
  FILE * f = fopen(filename, "rb");
  if (f) {

    // get file size
    fseek(f, 0, SEEK_END);
    auto size = ftell(f);
    fseek(f, 0, SEEK_SET);

    // get from data or default to 0xa000
    if (address == -1 || size == 4098 || size == 8194) {
      address = fgetc(f) | (fgetc(f) << 8);
      size -= 2;
    }
    int block = (address == 0x2000 ? 0 : (address == 0x4000 ? 1 : (address == 0x6000 ? 2 : 3)));
    for (; size != 4096 && size != 8192; --size)
      fgetc(f); // bypass
    m_expROM[block] = (uint8_t*) malloc(size);
    fread(m_expROM[block], 1, size, f);

    if (reset)
      this->reset();

    fclose(f);

  }
  return address;
}


void Machine::removeCRT()
{
  for (int i = 0; i < 4; ++i) {
    free(m_expROM[i]);
    m_expROM[i] = nullptr;
  }
}


void Machine::resetJoy()
{
  for (int i = JoyUp; i <= JoyFire; ++i)
    setJoy((Joy)i, false);
}


void Machine::setJoy(Joy joy, bool value)
{
  m_JOY[joy] = value;
}
