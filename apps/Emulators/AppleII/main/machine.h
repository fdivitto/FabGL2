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
#include <stddef.h>

#include "emudevs/MOS65C02.h"
#include "emudevs/DiskII.h"


// Apple II Plus / Apple IIe with a Disk II controller in slot 6. No dependencies on the user interface.
namespace a2 {


enum class Model : uint8_t {
  AppleIIPlus,     // 6502, 48K or 64K (language card)
  AppleIIe,        // 6502
  AppleIIeEnh,     // 65C02, MouseText
};


// Card in the auxiliary slot of the Apple IIe
constexpr int AUX_NONE    = 0;
constexpr int AUX_80COL   = 1;       // 80-Column Text Card: 1 KB
constexpr int AUX_EXT80   = 64;      // Extended 80-Column Text Card: 64 KB
constexpr int AUX_MAX     = 1024;    // RamWorks compatible cards: 256, 512, 1024 KB


struct Config {
  Model           model;
  int             mainKB;    // 48 or 64
  int             auxKB;     // AUX_xxx or the size of the RamWorks card
  uint8_t const * ROM;       // $D000-$FFFF (12 KB) or $C000-$FFFF (16 KB, Apple IIe). It must stay valid
  int             ROMSize;
};


// allocates memory: preferInternal = memory used at every instruction
typedef void * (*Allocator)(size_t size, bool preferInternal);


class Machine {

public:

  static constexpr int CYCLES_PER_LINE  = 65;
  static constexpr int BLANK_CYCLES     = 25;       // horizontal blanking, before the 40 columns
  static constexpr int LINES_PER_FRAME  = 262;
  static constexpr int CYCLES_PER_FRAME = CYCLES_PER_LINE * LINES_PER_FRAME;
  static constexpr int CPU_FREQUENCY    = 1020484;

  // picture: 192 lines of 640 dots at 14.318 MHz (LSB of the first word = first dot)
  static constexpr int VIDEO_LINES      = 192;
  static constexpr int VIDEO_WORDS      = 20;
  static constexpr int VIDEO_LEFT       = 44;       // first dot of the 40 column modes (multiple of 4: phase of the colors)
  static constexpr int VIDEO_LEFT80     = 37;       // first dot of the 80 column modes

  // sound: a sample every 32 CPU cycles
  static constexpr int SAMPLE_CYCLES    = 32;
  static constexpr int SAMPLE_RATE      = 31890;
  static constexpr int MAX_SAMPLES      = CYCLES_PER_FRAME / SAMPLE_CYCLES + 2;

  Machine();
  ~Machine();

  // returns false if there isn't enough memory
  bool begin(Config const & config, Allocator allocator);

  // Control-Reset. cold = power on: the memory is lost
  void reset(bool cold);

  // runs a frame (1/59.92 s). Returns the number of samples written to samples (MAX_SAMPLES, nullptr = no sound)
  int runFrame(int16_t * samples);

  // The controller of the disk drives
  fabgl::DiskII & disk()                              { return m_disk; }
  bool diskActive()                                   { return m_disk.spinning(m_CPU.cycles()); }

  // keyboard: ASCII code of a key
  void key(uint8_t ascii);
  void setKeyDown(bool value)                         { m_anyKeyDown = value; }
  bool keyPending() const                             { return m_keyHead != m_keyTail; }

  // game connector: buttons 0 and 1 are the Open Apple and Solid Apple keys
  void setButton(int index, bool value)               { m_button[index] = value; }
  void setPaddle(int index, uint8_t value)            { m_paddle[index] = value; }

  uint32_t const * videoLines() const                 { return m_video; }
  uint8_t const * videoFlags() const                  { return m_videoFlags; }    // bit 0 = no color burst (text mode), bit 1 = text

  Config const & config() const                       { return m_config; }
  fabgl::MOS65C02 & CPU()                             { return m_CPU; }

  // reads the memory as the CPU does, without side effects (I/O = 0)
  uint8_t peek(uint16_t addr) const                   { return m_readPage[addr >> 8] ? m_readPage[addr >> 8][addr & 0xff] : 0; }

private:

  static uint8_t ioRead(void * context, uint16_t addr);
  static void ioWrite(void * context, uint16_t addr, uint8_t value);

  bool isIIe() const                                  { return m_config.model != Model::AppleIIPlus; }

  uint8_t switchAccess(uint16_t addr, bool write, uint8_t value);
  uint8_t slotROM(uint16_t addr, bool write);
  void languageCard(int reg, bool write);

  void setReadPage(int page, uint8_t const * data);
  void setWritePage(int page, uint8_t * data);
  uint8_t * mainPage(int page) const                  { return m_main[page >> 6] ? m_main[page >> 6] + ((page & 63) << 8) : nullptr; }
  uint8_t * auxPage(int page) const;
  void mapLowMemory();
  void mapHighMemory();
  void mapSlots();
  void mapAll();

  uint8_t floatingBus();
  uint8_t const * videoMemory(int addr, bool aux) const;
  void videoUpdate();                    // draws up to the current cycle: before a change of mode
  void drawColumns(int line, int from, int to);
  void buildTextMap();

  void soundUpdate(uint32_t cycles);

  fabgl::MOS65C02 m_CPU;
  fabgl::DiskII   m_disk;
  Config          m_config;

  uint8_t const * m_readPage[256];
  uint8_t *       m_main[4];             // 16 KB each. $C000 = bank 1 of the language card
  uint8_t *       m_aux[AUX_MAX / 64];   // 64 KB banks (1 KB with the 80 column text card)
  int             m_auxBanks;
  int             m_auxBank;

  // memory switches
  bool            m_80store;
  bool            m_ramRd;
  bool            m_ramWrt;
  bool            m_altZP;
  bool            m_intCxROM;
  bool            m_slotC3ROM;
  bool            m_intC8ROM;
  bool            m_diskC8ROM;
  bool            m_lcRead;
  bool            m_lcWrite;
  bool            m_lcPreWrite;
  bool            m_lcBank2;

  // video switches
  bool            m_text;
  bool            m_mixed;
  bool            m_page2;
  bool            m_hires;
  bool            m_80col;
  bool            m_altChar;
  bool            m_dhires;

  // keyboard
  uint8_t         m_key;                 // bit 7 = strobe
  volatile bool   m_anyKeyDown;
  uint8_t         m_keys[16];
  volatile uint8_t m_keyHead;
  volatile uint8_t m_keyTail;
  int             m_keyWait;

  // game connector
  volatile bool   m_button[3];
  volatile uint8_t m_paddle[4];
  uint32_t        m_paddleStart;

  // video
  uint32_t *      m_video;               // VIDEO_LINES * VIDEO_WORDS
  uint8_t         m_videoFlags[VIDEO_LINES];
  uint32_t        m_line[VIDEO_WORDS];
  uint32_t        m_frameStart;
  int             m_videoPos;            // cycle of the frame, already drawn
  uint32_t        m_lastDot;             // last dot of the previous hires byte
  int             m_flash;
  uint16_t        m_textMap[2][256];     // [alternate character set][code] -> glyph, attributes
  uint16_t        m_double[128];         // 7 bits -> 14 dots

  // speaker
  int16_t *       m_samples;
  int             m_samplesCount;
  bool            m_speaker;
  uint32_t        m_soundTime;           // time of the last update
  int             m_soundPos;            // cycles in the current sample
  int             m_soundAcc;            // of which with the speaker high
  int32_t         m_soundDC;
};


}  // namespace a2
