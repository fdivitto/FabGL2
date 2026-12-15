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


#include <stdint.h>
#include <stdio.h>

#include "emudevs/Z80.h"
#include "emudevs/AY38910.h"
#include "emudevs/TMS9918.h"


namespace msx {


// Z80 clock (NTSC color subcarrier / 1, the same on 50 Hz machines)
static constexpr int CPU_CLOCK        = 3579545;
// T-states per line, lines per frame (60 Hz, 50 Hz)
static constexpr int LINE_T           = 228;
static constexpr int LINES_60HZ       = 262;
static constexpr int LINES_50HZ       = 313;

static constexpr int SAMPLE_RATE      = 31250;
static constexpr int MAX_FRAME_SAMPLES = 700;

static constexpr int CARTRIDGE_SLOTS  = 2;      // slots 1 and 2
static constexpr int MAX_ROM_SIZE     = 2 * 1024 * 1024;


// interrupt frequency (C-BIOS international = 60 Hz, EU = 50 Hz)
enum class Region {
  Hz60,
  Hz50,
};


// cartridge memory mappers
enum class Mapper {
  Plain,        // up to 64 KB, no bank switching
  ASCII8,       // 8 KB banks: writes to 6000h, 6800h, 7000h, 7800h select the banks of 4000h, 6000h, 8000h, A000h
  ASCII16,      // 16 KB banks: writes to 6000h, 7000h select the banks of 4000h, 8000h
  Konami,       // 8 KB banks, 4000h fixed: writes to 6000h, 8000h, A000h (Konami without SCC)
  KonamiSCC,    // 8 KB banks: writes to 5000h, 7000h, 9000h, B000h (the SCC sound chip is not emulated)
  COUNT,
};

char const * mapperName(Mapper mapper);


// keyboard matrix (international layout): key = row * 8 + bit
enum Key : uint8_t {
  KEY_0 = 0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7,
  KEY_8, KEY_9, KEY_MINUS, KEY_EQUAL, KEY_BACKSLASH, KEY_LBRACKET, KEY_RBRACKET, KEY_SEMICOLON,
  KEY_QUOTE, KEY_BACKQUOTE, KEY_COMMA, KEY_PERIOD, KEY_SLASH, KEY_DEAD, KEY_A, KEY_B,
  KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J,
  KEY_K, KEY_L, KEY_M, KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R,
  KEY_S, KEY_T, KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z,
  KEY_SHIFT, KEY_CTRL, KEY_GRAPH, KEY_CAPS, KEY_CODE, KEY_F1, KEY_F2, KEY_F3,
  KEY_F4, KEY_F5, KEY_ESC, KEY_TAB, KEY_STOP, KEY_BS, KEY_SELECT, KEY_RETURN,
  KEY_SPACE, KEY_HOME, KEY_INS, KEY_DEL, KEY_LEFT, KEY_UP, KEY_DOWN, KEY_RIGHT,
  KEY_KP_MUL, KEY_KP_PLUS, KEY_KP_DIV, KEY_KP_0, KEY_KP_1, KEY_KP_2, KEY_KP_3, KEY_KP_4,
  KEY_KP_5, KEY_KP_6, KEY_KP_7, KEY_KP_8, KEY_KP_9, KEY_KP_MINUS, KEY_KP_COMMA, KEY_KP_PERIOD,
  KEY_COUNT,
  KEY_NONE = 0xff,
};

static constexpr int KEY_ROWS = 11;


// joystick bits (PSG register 14, active high here)
enum {
  JOY_UP      = 0x01,
  JOY_DOWN    = 0x02,
  JOY_LEFT    = 0x04,
  JOY_RIGHT   = 0x08,
  JOY_TRIGA   = 0x10,
  JOY_TRIGB   = 0x20,
};


// called at the end of each frame with the samples of the frame (SAMPLE_RATE, mono, signed 16 bit)
typedef void (*SoundCallback)(void * context, int16_t const * samples, int count);


struct Cartridge {
  uint8_t const * ROM;
  bool      owned;           // ROM allocated with heap_caps_malloc (freed at eject), false = in flash
  int       size;            // bytes (0 = empty slot)
  int       bankMask;        // number of 8 KB banks - 1 (power of two)
  Mapper    mapper;
  int       base;            // plain: address of the first byte
  uint8_t   bank[4];         // 8 KB bank of 4000h, 6000h, 8000h, A000h
};


class Machine {

public:

  Machine();
  ~Machine();

  // allocates RAM and video RAM. bios: 32 KB main ROM (slot 0, 0000h-7FFFh), logo: 16 KB at 8000h of slot 0 or nullptr
  bool begin(uint8_t const * bios, uint8_t const * logo, Region region);
  void setBIOS(uint8_t const * bios, uint8_t const * logo, Region region);

  Region region()                       { return m_region; }
  int frameTStates()                    { return m_frameT; }
  int64_t frameMicros()                 { return 1000000LL * m_frameT / CPU_CLOCK; }

  void reset();

  // runs one frame (262 or 313 lines): the VDP interrupt at the end of the active area (line 192)
  void runFrame();

  uint32_t frameCount()                 { return m_frameCount; }

  // cartridges (slot 0..1 = MSX slot 1..2). The ROM buffer (heap_caps_malloc) is owned by the machine
  // owned = true: ROM was allocated with heap_caps_malloc and the machine frees it. false: ROM stays valid (flash)
  bool insertCartridge(int slot, uint8_t const * ROM, int size, Mapper mapper, bool owned = true);
  void ejectCartridge(int slot);
  Cartridge const * cartridge(int slot) { return &m_cart[slot]; }
  static Mapper guessMapper(uint8_t const * ROM, int size);

  // cassette (.CAS): the BIOS routines TAPION/TAPIN are trapped (needs a BIOS with MSX-BASIC, not C-BIOS)
  bool insertTape(char const * path);
  void ejectTape();
  void rewindTape();
  bool tapeInserted()                   { return m_tape != nullptr; }
  int tapePosition()                    { return m_tapePos; }
  int tapeSize()                        { return m_tapeSize; }

  // video
  fabgl::TMS9918 * VDP()                { return &m_VDP; }

  // input
  void setKey(int key, bool down);
  void releaseAllKeys();
  void setJoystick(int port, uint8_t bits)  { m_joy[port & 1] = bits; }

  // sound
  void setSoundCallback(void * context, SoundCallback callback) { m_soundContext = context; m_soundCallback = callback; }

  fabgl::Z80 * CPU()                    { return &m_Z80; }

  uint8_t peek(int addr)                { return m_read[(addr >> 13) & 7][addr & 0x1fff]; }
  uint8_t slotSelect()                  { return m_slotSelect; }

private:

  static int readByte(void * context, int addr);
  static void writeByte(void * context, int addr, int value);
  static int readWord(void * context, int addr);
  static void writeWord(void * context, int addr, int value);
  static int readIO(void * context, int addr);
  static void writeIO(void * context, int addr, int value);

  void freeMemory();
  void updatePages();
  void cartridgePages(int slot, int page, uint8_t const * * read);
  void cartridgeWrite(int slot, int addr, int value);
  void writePPIC(uint8_t value);

  void soundUpdate(int t);
  void flushSound();

  bool tapeTrap(int pc);
  void popPC();


  fabgl::Z80        m_Z80;
  fabgl::AY38910    m_AY;
  fabgl::TMS9918    m_VDP;

  Region            m_region;
  int               m_frameT;           // T-states per frame
  int               m_t;                // T-state in the current frame
  uint32_t          m_frameCount;
  bool              m_halted;

  // memory: 8 KB pages
  uint8_t const *   m_BIOS;
  uint8_t const *   m_logo;
  uint8_t *         m_RAM;              // 64 KB, slot 3
  Cartridge         m_cart[CARTRIDGE_SLOTS];
  uint8_t const *   m_read[8];
  uint8_t *         m_write[8];         // nullptr: ROM or cartridge mapper (writeByte decides)
  uint8_t           m_pageSlot[8];
  uint8_t           m_slotSelect;       // PPI port A

  // PPI
  uint8_t           m_portC;
  uint8_t           m_keyRow[KEY_ROWS]; // active low

  // PSG
  uint8_t           m_joy[2];           // JOY_ bits, active high

  // sound: key click integrated over each sample period, PSG rendered up to each register write
  void *            m_soundContext;
  SoundCallback     m_soundCallback;
  int16_t           m_samples[MAX_FRAME_SAMPLES];
  int               m_sampleCount;
  int               m_AYRendered;
  uint32_t          m_samplePeriod;     // T-states per sample, 24.8 fixed point
  uint32_t          m_sampleEnd;        // end of the current sample (24.8)
  uint32_t          m_soundT;           // integrated up to (24.8)
  int32_t           m_clickAcc;
  int               m_clickLevel;
  int32_t           m_dcIn;             // DC blocker state
  int32_t           m_dcOut;

  // cassette
  FILE *            m_tape;
  int               m_tapePos;
  int               m_tapeSize;
};


}   // namespace msx
