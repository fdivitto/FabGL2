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


#include "fabgl.h"
#include "emudevs/graphicsadapter.h"


// VGA BIOS (INT 10h) of the emulated VGA adapter, running on the host.
// bios.asm jumps here (emu_video_handler) when the machine has a VGA.
//
// Video ROM at C000:0000 (written at init, normal RAM for the emulated CPU): ROM header, fonts 8x16, 8x14, 8x8,
// static functionality table, video parameter table (IBM layout, 64 bytes per mode) and video save pointer table.


#define VGAROM_SEG        0xC000
#define VGAROM_ADDR       (VGAROM_SEG << 4)


class Machine;


class VGABIOS {

public:

  VGABIOS();

  void init(Machine * machine);

  // power on: sets mode 3
  void reset();

  // INT 10h, registers from/to the CPU
  void int10h();

  struct ModeDesc {
    uint8_t mode;
    uint8_t model;        // see VGAModel
    uint8_t paramIndex;   // index into the video parameter table
    uint8_t dac;          // see VGADAC
    uint8_t fontHeight;   // INT 43h font (graphics modes)
    uint16_t width;       // graphics: pixels
    uint16_t height;
  };

private:

  static ModeDesc const * findMode(int mode);
  ModeDesc const * currentMode();

  // memory and BIOS data area
  uint8_t & bda8(int offset)                           { return m_memory[0x400 + offset]; }
  uint16_t bda16(int offset)                           { return m_memory[0x400 + offset] | (m_memory[0x401 + offset] << 8); }
  void setBDA16(int offset, uint16_t value)            { m_memory[0x400 + offset] = value & 0xff; m_memory[0x401 + offset] = value >> 8; }
  uint8_t rd8(uint32_t linear);
  void wr8(uint32_t linear, uint8_t value);
  uint32_t vector(int num);
  void setVector(int num, uint16_t seg, uint16_t off);

  // registers through the I/O ports
  void out(int port, uint8_t value);
  uint8_t in(int port);
  void setCRTC(int index, uint8_t value);
  uint8_t getCRTC(int index);
  void setAttr(int index, uint8_t value);
  uint8_t getAttr(int index);
  void setSeq(int index, uint8_t value)                { out(0x3c4, index); out(0x3c5, value); }
  void setDAC(int index, uint8_t r, uint8_t g, uint8_t b);
  void getDAC(int index, uint8_t * r, uint8_t * g, uint8_t * b);
  int crtcPort();

  // services
  void setMode(int mode, bool clear);
  void loadDAC(int type);
  void loadFont(fabgl::FontInfo const * font, int block, int first, int count, uint32_t srcLinear = 0, int srcHeight = 0);
  void setCharHeight(int height);
  void setCursorShape(uint8_t start, uint8_t end);
  void setCursorPos(int page, int row, int col);
  void setActivePage(int page);
  void scroll(bool up, int lines, int attr, int top, int left, int bottom, int right);
  void writeChar(int page, int row, int col, uint8_t ch, uint8_t attr, bool useAttr);
  void readChar(int page, int row, int col, uint8_t * ch, uint8_t * attr);
  void teletype(uint8_t ch, int page, uint8_t color);
  void putPixel(int page, int x, int y, uint8_t color);
  uint8_t getPixel(int page, int x, int y);
  void paletteServices();
  void fontServices();
  void altSelect();
  void writeString();
  void functionalityInfo();
  void saveRestoreState();

  // graphics helpers
  uint32_t lineOffset(int page, int y);
  int unitsPerLine();
  int unitsPerChar();
  uint32_t fillWord(uint8_t color);
  uint32_t planeMask();

  Machine *              m_machine;
  uint8_t *              m_memory;
  fabgl::GraphicsAdapter * m_ga;

};
