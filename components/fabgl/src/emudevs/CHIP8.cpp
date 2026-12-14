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
#include <math.h>

#include "esp_heap_caps.h"
#include "esp_random.h"

#include "CHIP8.h"



namespace fabgl {


// small font (FX29): 16 characters of 4x5 pixels
static const uint8_t SmallFont[16 * 5] = {
  0xF0, 0x90, 0x90, 0x90, 0xF0,   // 0
  0x20, 0x60, 0x20, 0x20, 0x70,   // 1
  0xF0, 0x10, 0xF0, 0x80, 0xF0,   // 2
  0xF0, 0x10, 0xF0, 0x10, 0xF0,   // 3
  0x90, 0x90, 0xF0, 0x10, 0x10,   // 4
  0xF0, 0x80, 0xF0, 0x10, 0xF0,   // 5
  0xF0, 0x80, 0xF0, 0x90, 0xF0,   // 6
  0xF0, 0x10, 0x20, 0x40, 0x40,   // 7
  0xF0, 0x90, 0xF0, 0x90, 0xF0,   // 8
  0xF0, 0x90, 0xF0, 0x10, 0xF0,   // 9
  0xF0, 0x90, 0xF0, 0x90, 0x90,   // A
  0xE0, 0x90, 0xE0, 0x90, 0xE0,   // B
  0xF0, 0x80, 0x80, 0x80, 0xF0,   // C
  0xE0, 0x90, 0x90, 0x90, 0xE0,   // D
  0xF0, 0x80, 0xF0, 0x80, 0xF0,   // E
  0xF0, 0x80, 0xF0, 0x80, 0x80,   // F
};


// big font (FX30): 16 characters of 8x10 pixels (SUPER-CHIP has only 0-9, XO-CHIP all of them)
static const uint8_t BigFont[16 * 10] = {
  0x3C, 0x7E, 0xE7, 0xC3, 0xC3, 0xC3, 0xC3, 0xE7, 0x7E, 0x3C,   // 0
  0x18, 0x38, 0x58, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x3C,   // 1
  0x3E, 0x7F, 0xC3, 0x06, 0x0C, 0x18, 0x30, 0x60, 0xFF, 0xFF,   // 2
  0x3C, 0x7E, 0xC3, 0x03, 0x0E, 0x0E, 0x03, 0xC3, 0x7E, 0x3C,   // 3
  0x06, 0x0E, 0x1E, 0x36, 0x66, 0xC6, 0xFF, 0xFF, 0x06, 0x06,   // 4
  0xFF, 0xFF, 0xC0, 0xC0, 0xFC, 0xFE, 0x03, 0xC3, 0x7E, 0x3C,   // 5
  0x3E, 0x7C, 0xC0, 0xC0, 0xFC, 0xFE, 0xC3, 0xC3, 0x7E, 0x3C,   // 6
  0xFF, 0xFF, 0x03, 0x06, 0x0C, 0x18, 0x30, 0x60, 0x60, 0x60,   // 7
  0x3C, 0x7E, 0xC3, 0xC3, 0x7E, 0x7E, 0xC3, 0xC3, 0x7E, 0x3C,   // 8
  0x3C, 0x7E, 0xC3, 0xC3, 0x7F, 0x3F, 0x03, 0x03, 0x3E, 0x7C,   // 9
  0x3C, 0x7E, 0xC3, 0xC3, 0xFF, 0xFF, 0xC3, 0xC3, 0xC3, 0xC3,   // A
  0xFC, 0xFE, 0xC3, 0xC3, 0xFE, 0xFE, 0xC3, 0xC3, 0xFE, 0xFC,   // B
  0x3C, 0x7E, 0xC3, 0xC0, 0xC0, 0xC0, 0xC0, 0xC3, 0x7E, 0x3C,   // C
  0xFC, 0xFE, 0xC3, 0xC3, 0xC3, 0xC3, 0xC3, 0xC3, 0xFE, 0xFC,   // D
  0xFF, 0xFF, 0xC0, 0xC0, 0xFC, 0xFC, 0xC0, 0xC0, 0xFF, 0xFF,   // E
  0xFF, 0xFF, 0xC0, 0xC0, 0xFC, 0xFC, 0xC0, 0xC0, 0xC0, 0xC0,   // F
};


static constexpr int SmallFontAddress = 0x050;
static constexpr int BigFontAddress   = 0x0A0;

// default audio pattern: a square wave of 8 samples (500 Hz at pitch 64)
static const uint8_t DefaultPattern[16] = {
  0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0,
};



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// CHIP8Quirks


CHIP8Quirks CHIP8Quirks::platformDefaults(CHIP8Platform platform)
{
  CHIP8Quirks q = { };
  switch (platform) {
    case CHIP8Platform::CHIP8:
      q.logic  = true;
      q.clip   = true;
      q.vblank = true;
      break;
    case CHIP8Platform::SCHIP:
      q.shift     = true;
      q.loadStore = true;
      q.jump      = true;
      q.clip      = true;
      break;
    case CHIP8Platform::XOCHIP:
      break;
  }
  return q;
}


CHIP8Quirks CHIP8Quirks::fromLetters(char const * letters)
{
  CHIP8Quirks q = { };
  for (auto p = letters; p && *p; ++p) {
    switch (*p | 0x20) {
      case 'v': q.logic     = true; break;
      case 's': q.shift     = true; break;
      case 'l': q.loadStore = true; break;
      case 'j': q.jump      = true; break;
      case 'c': q.clip      = true; break;
      case 'w': q.vblank    = true; break;
      default:  break;
    }
  }
  return q;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// CHIP8


CHIP8::CHIP8()
  : m_platform(CHIP8Platform::CHIP8),
    m_quirks(CHIP8Quirks::platformDefaults(CHIP8Platform::CHIP8)),
    m_ipf(15),
    m_pages(),
    m_memSize(0),
    m_screen(nullptr),
    m_addrMask(0xFFF),
    m_program(nullptr),
    m_programSize(0),
    m_state(CHIP8State::Running),
    m_errorPC(0),
    m_errorOpcode(0),
    m_frames(0),
    m_rnd(1)
{
  memset(m_flags, 0, sizeof(m_flags));
}


CHIP8::~CHIP8()
{
  end();
}


bool CHIP8::begin()
{
  end();
  m_screen = (uint8_t *) heap_caps_malloc(ScreenWidth * ScreenHeight, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  if (!m_screen || !allocMemory()) {
    end();
    return false;
  }
  m_rnd = esp_random() | 1;
  reset();
  return true;
}


void CHIP8::end()
{
  freeMemory();
  heap_caps_free(m_screen);
  m_screen = nullptr;
}


void CHIP8::freeMemory()
{
  for (int i = 0; i < PagesCount; ++i) {
    heap_caps_free(m_pages[i]);
    m_pages[i] = nullptr;
  }
  m_memSize = 0;
}


// the address space of the platform (64 KB only for XO-CHIP). Only page 0 is allocated here, the others when written
bool CHIP8::allocMemory()
{
  int size = m_platform == CHIP8Platform::XOCHIP ? MemorySize : PageSize;
  if (m_memSize != size) {
    freeMemory();
    m_memSize = size;
  }
  if (!m_pages[0])
    m_pages[0] = allocPage();
  return m_pages[0] != nullptr;
}


uint8_t * CHIP8::allocPage()
{
  auto page = (uint8_t *) heap_caps_malloc(PageSize, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  if (!page)
    page = (uint8_t *) heap_caps_malloc(PageSize, MALLOC_CAP_8BIT);
  if (page)
    memset(page, 0, PageSize);
  return page;
}


// first write to a page: allocates it
void CHIP8::wrNewPage(uint32_t addr, uint8_t value)
{
  auto page = allocPage();
  if (!page) {
    m_state    = CHIP8State::OutOfMemory;
    m_frameEnd = true;
    return;
  }
  m_pages[addr / PageSize] = page;
  page[addr % PageSize] = value;
}


void CHIP8::setInstructionsPerFrame(int value)
{
  m_ipf = value < 1 ? 1 : (value > 100000 ? 100000 : value);
}


bool CHIP8::load(void const * program, int size)
{
  int maxSize = (m_platform == CHIP8Platform::XOCHIP ? MemorySize : 4096) - ProgramAddress;
  if (size < 0 || size > maxSize)
    return false;
  if (!m_screen || !allocMemory())
    return false;
  m_program     = program;
  m_programSize = size;
  reset();
  return true;
}


void CHIP8::reset()
{
  if (!m_screen || !allocMemory())
    return;
  m_addrMask = m_memSize - 1;
  // memory cleared: the pages after the first one are freed (allocated again when written)
  memset(m_pages[0], 0, PageSize);
  for (int i = 1; i < PagesCount; ++i) {
    heap_caps_free(m_pages[i]);
    m_pages[i] = nullptr;
  }
  memcpy(m_pages[0] + SmallFontAddress, SmallFont, sizeof(SmallFont));
  memcpy(m_pages[0] + BigFontAddress, BigFont, sizeof(BigFont));
  memset(m_screen, 0, ScreenWidth * ScreenHeight);
  memset(m_V, 0, sizeof(m_V));
  memset(m_stack, 0, sizeof(m_stack));
  memcpy(m_pattern, DefaultPattern, sizeof(m_pattern));
  m_I          = 0;
  m_PC         = ProgramAddress;
  m_SP         = 0;
  m_DT         = 0;
  m_ST         = 0;
  m_hires      = false;
  m_planes     = 1;
  m_pitch      = 64;
  m_keys       = 0;
  m_released   = 0;
  m_waitingKey = false;
  m_waitReg    = 0;
  m_frameEnd   = false;
  m_state      = CHIP8State::Running;
  m_errorPC    = 0;
  m_errorOpcode = 0;
  m_frames     = 0;
  // the program last: a page that can't be allocated sets the state OutOfMemory
  for (int i = 0; m_program && i < m_programSize; ++i)
    wr(ProgramAddress + i, ((uint8_t const *) m_program)[i]);
}


void CHIP8::setKey(int key, bool down)
{
  key &= 15;
  uint16_t bit = 1 << key;
  if (down)
    m_keys |= bit;
  else {
    if (m_keys & bit)
      m_released |= bit;
    m_keys &= ~bit;
  }
}


void CHIP8::releaseAllKeys()
{
  for (int k = 0; k < 16; ++k)
    setKey(k, false);
}


uint8_t CHIP8::random()
{
  // xorshift32
  m_rnd ^= m_rnd << 13;
  m_rnd ^= m_rnd >> 17;
  m_rnd ^= m_rnd << 5;
  return m_rnd >> 24;
}


void CHIP8::runFrame()
{
  if (!m_pages[0])
    return;
  if (m_state == CHIP8State::Running) {
    m_frameEnd = false;
    execute(m_ipf);
  }
  if (m_DT)
    --m_DT;
  if (m_ST)
    --m_ST;
  ++m_frames;
}


void CHIP8::setError(int pc, int opcode)
{
  m_state       = CHIP8State::Error;
  m_errorPC     = pc;
  m_errorOpcode = opcode;
  m_frameEnd    = true;
}


// skips the next instruction (XO-CHIP: F000 NNNN is 4 bytes long)
void CHIP8::skip()
{
  if (m_platform == CHIP8Platform::XOCHIP && rd(m_PC) == 0xF0 && rd(m_PC + 1) == 0x00)
    m_PC += 4;
  else
    m_PC += 2;
}


void CHIP8::execute(int count)
{
  auto V = m_V;

  for (; count > 0 && !m_frameEnd; --count) {

    const int pc     = m_PC;
    const int opcode = (rd(pc) << 8) | rd(pc + 1);
    m_PC += 2;

    const int x   = (opcode >> 8) & 0xF;
    const int y   = (opcode >> 4) & 0xF;
    const int n   = opcode & 0xF;
    const int nn  = opcode & 0xFF;
    const int nnn = opcode & 0xFFF;

    switch (opcode >> 12) {

      case 0x0:
        if ((opcode & 0xFFF0) == 0x00C0)           // 00CN: scroll down N lines
          scrollDown(n);
        else if ((opcode & 0xFFF0) == 0x00D0)      // 00DN: scroll up N lines (XO-CHIP)
          scrollUp(n);
        else {
          switch (opcode) {
            case 0x00E0:                           // clear the selected planes
              clearPlanes();
              break;
            case 0x00EE:                           // return
              if (m_SP == 0) {
                setError(pc, opcode);
                return;
              }
              m_PC = m_stack[--m_SP];
              break;
            case 0x00FB:                           // scroll right 4 pixels
              scrollRight(4);
              break;
            case 0x00FC:                           // scroll left 4 pixels
              scrollLeft(4);
              break;
            case 0x00FD:                           // exit
              m_state    = CHIP8State::Exited;
              m_frameEnd = true;
              return;
            case 0x00FE:                           // low resolution
              m_hires = false;
              memset(m_screen, 0, ScreenWidth * ScreenHeight);
              break;
            case 0x00FF:                           // high resolution
              m_hires = true;
              memset(m_screen, 0, ScreenWidth * ScreenHeight);
              break;
            default:                               // 0NNN: machine code routine, not supported
              setError(pc, opcode);
              return;
          }
        }
        break;

      case 0x1:                                    // 1NNN: jump
        m_PC = nnn;
        break;

      case 0x2:                                    // 2NNN: call
        if (m_SP >= 16) {
          setError(pc, opcode);
          return;
        }
        m_stack[m_SP++] = m_PC;
        m_PC = nnn;
        break;

      case 0x3:                                    // 3XNN: skip if VX == NN
        if (V[x] == nn)
          skip();
        break;

      case 0x4:                                    // 4XNN: skip if VX != NN
        if (V[x] != nn)
          skip();
        break;

      case 0x5:
        switch (n) {
          case 0:                                  // 5XY0: skip if VX == VY
            if (V[x] == V[y])
              skip();
            break;
          case 2:                                  // 5XY2: save VX..VY at I (XO-CHIP)
          {
            int dist = x < y ? y - x : x - y;
            for (int i = 0; i <= dist; ++i)
              wr(m_I + i, V[x < y ? x + i : x - i]);
            break;
          }
          case 3:                                  // 5XY3: load VX..VY from I (XO-CHIP)
          {
            int dist = x < y ? y - x : x - y;
            for (int i = 0; i <= dist; ++i)
              V[x < y ? x + i : x - i] = rd(m_I + i);
            break;
          }
          default:
            setError(pc, opcode);
            return;
        }
        break;

      case 0x6:                                    // 6XNN: VX = NN
        V[x] = nn;
        break;

      case 0x7:                                    // 7XNN: VX += NN
        V[x] += nn;
        break;

      case 0x8:
        switch (n) {
          case 0x0:                                // 8XY0: VX = VY
            V[x] = V[y];
            break;
          case 0x1:                                // 8XY1: VX |= VY
            V[x] |= V[y];
            if (m_quirks.logic)
              V[15] = 0;
            break;
          case 0x2:                                // 8XY2: VX &= VY
            V[x] &= V[y];
            if (m_quirks.logic)
              V[15] = 0;
            break;
          case 0x3:                                // 8XY3: VX ^= VY
            V[x] ^= V[y];
            if (m_quirks.logic)
              V[15] = 0;
            break;
          case 0x4:                                // 8XY4: VX += VY, VF = carry
          {
            int r = V[x] + V[y];
            V[x]  = r;
            V[15] = r >> 8;
            break;
          }
          case 0x5:                                // 8XY5: VX -= VY, VF = not borrow
          {
            int f = V[x] >= V[y];
            V[x]  = V[x] - V[y];
            V[15] = f;
            break;
          }
          case 0x6:                                // 8XY6: VX = VY >> 1 (shift quirk: VX >> 1), VF = shifted out bit
          {
            int v = m_quirks.shift ? V[x] : V[y];
            V[x]  = v >> 1;
            V[15] = v & 1;
            break;
          }
          case 0x7:                                // 8XY7: VX = VY - VX, VF = not borrow
          {
            int f = V[y] >= V[x];
            V[x]  = V[y] - V[x];
            V[15] = f;
            break;
          }
          case 0xE:                                // 8XYE: VX = VY << 1 (shift quirk: VX << 1), VF = shifted out bit
          {
            int v = m_quirks.shift ? V[x] : V[y];
            V[x]  = v << 1;
            V[15] = v >> 7;
            break;
          }
          default:
            setError(pc, opcode);
            return;
        }
        break;

      case 0x9:                                    // 9XY0: skip if VX != VY
        if (n != 0) {
          setError(pc, opcode);
          return;
        }
        if (V[x] != V[y])
          skip();
        break;

      case 0xA:                                    // ANNN: I = NNN
        m_I = nnn;
        break;

      case 0xB:                                    // BNNN: jump to NNN + V0 (jump quirk: XNN + VX)
        m_PC = (nnn + V[m_quirks.jump ? x : 0]) & m_addrMask;
        break;

      case 0xC:                                    // CXNN: VX = random & NN
        V[x] = random() & nn;
        break;

      case 0xD:                                    // DXYN: draw sprite
        draw(V[x], V[y], n);
        if (m_quirks.vblank)
          return;
        break;

      case 0xE:
        if (nn == 0x9E) {                          // EX9E: skip if key VX down
          if (m_keys & (1 << (V[x] & 15)))
            skip();
        } else if (nn == 0xA1) {                   // EXA1: skip if key VX up
          if (!(m_keys & (1 << (V[x] & 15))))
            skip();
        } else {
          setError(pc, opcode);
          return;
        }
        break;

      case 0xF:
        switch (nn) {
          case 0x00:                               // F000 NNNN: I = NNNN (XO-CHIP)
            if (x != 0) {
              setError(pc, opcode);
              return;
            }
            m_I = (rd(m_PC) << 8) | rd(m_PC + 1);
            m_PC += 2;
            break;
          case 0x01:                               // FN01: select planes (XO-CHIP)
            m_planes = x & 3;
            break;
          case 0x02:                               // F002: audio pattern from I (XO-CHIP)
            for (int i = 0; i < 16; ++i)
              m_pattern[i] = rd(m_I + i);
            break;
          case 0x07:                               // FX07: VX = delay timer
            V[x] = m_DT;
            break;
          case 0x0A:                               // FX0A: wait for a key (pressed and released)
            if (!m_waitingKey) {
              m_waitingKey = true;
              m_released   = 0;
            }
            if (m_released) {
              int k = 0;
              while (!(m_released & (1 << k)))
                ++k;
              V[x] = k;
              m_waitingKey = false;
            } else {
              m_PC = pc;          // execute it again at the next frame
              return;
            }
            break;
          case 0x15:                               // FX15: delay timer = VX
            m_DT = V[x];
            break;
          case 0x18:                               // FX18: sound timer = VX
            m_ST = V[x];
            break;
          case 0x1E:                               // FX1E: I += VX
            m_I += V[x];
            break;
          case 0x29:                               // FX29: I = small font character VX
            m_I = SmallFontAddress + (V[x] & 15) * 5;
            break;
          case 0x30:                               // FX30: I = big font character VX
            m_I = BigFontAddress + (V[x] & 15) * 10;
            break;
          case 0x33:                               // FX33: BCD of VX at I
            wr(m_I,     V[x] / 100);
            wr(m_I + 1, (V[x] / 10) % 10);
            wr(m_I + 2, V[x] % 10);
            break;
          case 0x3A:                               // FX3A: audio pitch = VX (XO-CHIP)
            m_pitch = V[x];
            break;
          case 0x55:                               // FX55: save V0..VX at I
            for (int i = 0; i <= x; ++i)
              wr(m_I + i, V[i]);
            if (!m_quirks.loadStore)
              m_I += x + 1;
            break;
          case 0x65:                               // FX65: load V0..VX from I
            for (int i = 0; i <= x; ++i)
              V[i] = rd(m_I + i);
            if (!m_quirks.loadStore)
              m_I += x + 1;
            break;
          case 0x75:                               // FX75: save V0..VX to the flags
            for (int i = 0; i <= x; ++i)
              m_flags[i] = V[i];
            break;
          case 0x85:                               // FX85: load V0..VX from the flags
            for (int i = 0; i <= x; ++i)
              V[i] = m_flags[i];
            break;
          default:
            setError(pc, opcode);
            return;
        }
        break;
    }
  }
}


// DXYN: XOR a sprite on the selected planes. N = 0: 16x16 sprite. VF = 1 when a pixel is erased
void CHIP8::draw(int x, int y, int n)
{
  const int width  = m_hires ? ScreenWidth : ScreenWidth / 2;
  const int height = m_hires ? ScreenHeight : ScreenHeight / 2;
  const int scale  = m_hires ? 1 : 2;
  const int rows   = n == 0 ? 16 : n;
  const int cols   = n == 0 ? 16 : 8;

  x %= width;
  y %= height;

  int collision = 0;
  uint32_t addr = m_I;

  for (int plane = 0; plane < 2; ++plane) {
    const uint8_t bit = 1 << plane;
    if (!(m_planes & bit))
      continue;
    for (int r = 0; r < rows; ++r) {
      int data = cols == 16 ? (rd(addr) << 8) | rd(addr + 1) : rd(addr) << 8;
      addr += cols / 8;
      int py = y + r;
      if (py >= height) {
        if (m_quirks.clip)
          continue;
        py -= height;
      }
      for (int c = 0; c < cols && data; ++c, data <<= 1) {
        if (!(data & 0x8000))
          continue;
        int px = x + c;
        if (px >= width) {
          if (m_quirks.clip)
            continue;
          px -= width;
        }
        uint8_t * p = m_screen + py * scale * ScreenWidth + px * scale;
        if (*p & bit)
          collision = 1;
        p[0] ^= bit;
        if (scale == 2) {
          p[1] ^= bit;
          p[ScreenWidth] ^= bit;
          p[ScreenWidth + 1] ^= bit;
        }
      }
    }
  }

  m_V[15] = collision;
}


void CHIP8::clearPlanes()
{
  const uint8_t mask = ~m_planes;
  for (int i = 0; i < ScreenWidth * ScreenHeight; ++i)
    m_screen[i] &= mask;
}


// scrolls the selected planes. Low resolution: the amounts are in low resolution pixels (2 screen pixels)


void CHIP8::scrollDown(int lines)
{
  lines *= m_hires ? 1 : 2;
  const uint8_t planes = m_planes, keep = ~m_planes;
  for (int y = ScreenHeight - 1; y >= 0; --y) {
    uint8_t * d = m_screen + y * ScreenWidth;
    uint8_t const * s = y >= lines ? m_screen + (y - lines) * ScreenWidth : nullptr;
    for (int x = 0; x < ScreenWidth; ++x)
      d[x] = (d[x] & keep) | (s ? s[x] & planes : 0);
  }
}


void CHIP8::scrollUp(int lines)
{
  lines *= m_hires ? 1 : 2;
  const uint8_t planes = m_planes, keep = ~m_planes;
  for (int y = 0; y < ScreenHeight; ++y) {
    uint8_t * d = m_screen + y * ScreenWidth;
    uint8_t const * s = y + lines < ScreenHeight ? m_screen + (y + lines) * ScreenWidth : nullptr;
    for (int x = 0; x < ScreenWidth; ++x)
      d[x] = (d[x] & keep) | (s ? s[x] & planes : 0);
  }
}


void CHIP8::scrollRight(int pixels)
{
  pixels *= m_hires ? 1 : 2;
  const uint8_t planes = m_planes, keep = ~m_planes;
  for (int y = 0; y < ScreenHeight; ++y) {
    uint8_t * row = m_screen + y * ScreenWidth;
    for (int x = ScreenWidth - 1; x >= 0; --x)
      row[x] = (row[x] & keep) | (x >= pixels ? row[x - pixels] & planes : 0);
  }
}


void CHIP8::scrollLeft(int pixels)
{
  pixels *= m_hires ? 1 : 2;
  const uint8_t planes = m_planes, keep = ~m_planes;
  for (int y = 0; y < ScreenHeight; ++y) {
    uint8_t * row = m_screen + y * ScreenWidth;
    for (int x = 0; x < ScreenWidth; ++x)
      row[x] = (row[x] & keep) | (x + pixels < ScreenWidth ? row[x + pixels] & planes : 0);
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// CHIP8Sound


CHIP8Sound::CHIP8Sound()
  : m_increment(0),
    m_phase(0),
    m_on(false),
    m_lastPitch(-1),
    m_lastRate(0)
{
  memcpy(m_pattern, DefaultPattern, sizeof(m_pattern));
}


void CHIP8Sound::update(CHIP8 const * chip8)
{
  // phase increment: the 128 samples of the pattern are 2^32 of phase (2^25 per sample)
  int pitch = chip8->audioPitch();
  int rate  = sampleRate();
  if (rate > 0 && (pitch != m_lastPitch || rate != m_lastRate)) {
    double samplesPerSecond = 4000.0 * pow(2.0, (pitch - 64) / 48.0);
    m_increment = (uint32_t) (samplesPerSecond * 33554432.0 / rate);
    m_lastPitch = pitch;
    m_lastRate  = rate;
  }
  memcpy(m_pattern, chip8->audioPattern(), sizeof(m_pattern));
  m_on = chip8->isSoundOn();
}


// called by the sound interrupt: integer math only
int CHIP8Sound::getSample()
{
  if (!m_on)
    return 0;
  m_phase += m_increment;
  int index = m_phase >> 25;     // 0..127
  int bit   = (m_pattern[index >> 3] >> (7 - (index & 7))) & 1;
  return (bit ? 127 : -127) * volume() / 127;
}


} // end of namespace
