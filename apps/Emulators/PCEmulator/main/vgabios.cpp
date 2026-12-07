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


#include "vgabios.h"
#include "machine.h"
#include "cpu.h"


#pragma GCC optimize ("O2")


using fabgl::GraphicsAdapter;


// memory organization of the video modes
enum VGAModel {
  MM_Text,
  MM_CGA4,      // 320x200x4, CGA layout (odd/even, two banks of lines)
  MM_CGA2,      // 640x200x2, CGA layout (plane 0, two banks of lines)
  MM_Planar,    // EGA/VGA 16 colors (and 2 colors)
  MM_256,       // 320x200x256 (chain 4)
};


// palette loaded into the DAC by the mode set
enum VGADAC {
  DAC_CGA,      // 64 entries: bit 0 = blue, 1 = green, 2 = red, 4 = intensity (200 line modes)
  DAC_EGA,      // 64 entries: bits 0..2 = blue, green, red 2/3, bits 3..5 = 1/3 (350, 400 and 480 line modes)
  DAC_Mono,     // 64 entries: bit 3 = normal, bit 4 = intensity
  DAC_256,      // default 256 colors palette
};


// video ROM layout (offsets from C000:0000)
#define VROM_FONT8x16     0x0100
#define VROM_FONT8x14     0x1100
#define VROM_FONT8x8      0x1F00
#define VROM_FONT8x8HI    0x2300
#define VROM_STATIC       0x2700
#define VROM_PARAMS       0x2710    // 29 entries of 64 bytes
#define VROM_SAVEPTR      0x2E50
#define VROM_ALTFONT      0x2E70
#define VROM_SIZE         0x3000


// BIOS data area (offsets from 40:0000)
#define BDA_EQUIP         0x10
#define BDA_MODE          0x49
#define BDA_COLS          0x4a
#define BDA_PAGESIZE      0x4c
#define BDA_PAGESTART     0x4e
#define BDA_CURPOS        0x50
#define BDA_CURSHAPE      0x60
#define BDA_PAGE          0x62
#define BDA_CRTCPORT      0x63
#define BDA_MODESEL       0x65
#define BDA_PALETTE       0x66
#define BDA_ROWS          0x84
#define BDA_CHARHEIGHT    0x85
#define BDA_VIDCTL        0x87
#define BDA_SWITCHES      0x88
#define BDA_MODESET       0x89
#define BDA_DCC           0x8a
#define BDA_SAVEPTR       0xa8



// Video parameter table entries (IBM layout): columns, rows - 1, char height, page size (word), sequencer 1..4,
// misc output, CRTC 0..24, attribute 0..19, graphics controller 0..8
struct VideoParams {
  uint8_t index;
  uint8_t data[64];
};

static const VideoParams VIDEOPARAMS[] = {

  // 04h, 05h: 320x200, 4 colors
  { 0x04, { 0x28, 0x18, 0x08, 0x00, 0x40,  0x09, 0x03, 0x00, 0x02,  0x63,
            0x2d, 0x27, 0x28, 0x90, 0x2b, 0x80, 0xbf, 0x1f, 0x00, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x9c, 0x8e, 0x8f, 0x14, 0x00, 0x96, 0xb9, 0xa2, 0xff,
            0x00, 0x13, 0x15, 0x17, 0x02, 0x04, 0x06, 0x07, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
            0x01, 0x00, 0x03, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x0f, 0x00, 0xff } },
  { 0x05, { 0x28, 0x18, 0x08, 0x00, 0x40,  0x09, 0x03, 0x00, 0x02,  0x63,
            0x2d, 0x27, 0x28, 0x90, 0x2b, 0x80, 0xbf, 0x1f, 0x00, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x9c, 0x8e, 0x8f, 0x14, 0x00, 0x96, 0xb9, 0xa2, 0xff,
            0x00, 0x13, 0x15, 0x17, 0x02, 0x04, 0x06, 0x07, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
            0x01, 0x00, 0x03, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x0f, 0x00, 0xff } },

  // 06h: 640x200, 2 colors
  { 0x06, { 0x50, 0x18, 0x08, 0x00, 0x40,  0x01, 0x01, 0x00, 0x06,  0x63,
            0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f, 0x00, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x9c, 0x8e, 0x8f, 0x28, 0x00, 0x96, 0xb9, 0xc2, 0xff,
            0x00, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17,
            0x01, 0x00, 0x01, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0d, 0x00, 0xff } },

  // 0Dh: 320x200, 16 colors
  { 0x0d, { 0x28, 0x18, 0x08, 0x00, 0x20,  0x09, 0x0f, 0x00, 0x06,  0x63,
            0x2d, 0x27, 0x28, 0x90, 0x2b, 0x80, 0xbf, 0x1f, 0x00, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x9c, 0x8e, 0x8f, 0x14, 0x00, 0x96, 0xb9, 0xe3, 0xff,
            0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
            0x01, 0x00, 0x0f, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0f, 0xff } },

  // 0Eh: 640x200, 16 colors
  { 0x0e, { 0x50, 0x18, 0x08, 0x00, 0x40,  0x01, 0x0f, 0x00, 0x06,  0x63,
            0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f, 0x00, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x9c, 0x8e, 0x8f, 0x28, 0x00, 0x96, 0xb9, 0xe3, 0xff,
            0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
            0x01, 0x00, 0x0f, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0f, 0xff } },

  // 0Fh: 640x350, monochrome
  { 0x11, { 0x50, 0x18, 0x0e, 0x00, 0x80,  0x01, 0x0f, 0x00, 0x06,  0xa2,
            0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x83, 0x85, 0x5d, 0x28, 0x0f, 0x63, 0xba, 0xe3, 0xff,
            0x00, 0x08, 0x00, 0x00, 0x18, 0x18, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x18, 0x00, 0x00,
            0x0b, 0x00, 0x05, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x05, 0xff } },

  // 10h: 640x350, 16 colors
  { 0x12, { 0x50, 0x18, 0x0e, 0x00, 0x80,  0x01, 0x0f, 0x00, 0x06,  0xa3,
            0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x83, 0x85, 0x5d, 0x28, 0x0f, 0x63, 0xba, 0xe3, 0xff,
            0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f,
            0x01, 0x00, 0x0f, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0f, 0xff } },

  // 00h, 01h: 40x25 text, 9x16 (400 lines)
  { 0x17, { 0x28, 0x18, 0x10, 0x00, 0x08,  0x08, 0x03, 0x00, 0x02,  0x67,
            0x2d, 0x27, 0x28, 0x90, 0x2b, 0xa0, 0xbf, 0x1f, 0x00, 0x4f, 0x0d, 0x0e, 0x00, 0x00, 0x00, 0x00,
            0x9c, 0x8e, 0x8f, 0x14, 0x1f, 0x96, 0xb9, 0xa3, 0xff,
            0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f,
            0x0c, 0x00, 0x0f, 0x08,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0e, 0x00, 0xff } },

  // 02h, 03h: 80x25 text, 9x16 (400 lines)
  { 0x18, { 0x50, 0x18, 0x10, 0x00, 0x10,  0x00, 0x03, 0x00, 0x02,  0x67,
            0x5f, 0x4f, 0x50, 0x82, 0x55, 0x81, 0xbf, 0x1f, 0x00, 0x4f, 0x0d, 0x0e, 0x00, 0x00, 0x00, 0x00,
            0x9c, 0x8e, 0x8f, 0x28, 0x1f, 0x96, 0xb9, 0xa3, 0xff,
            0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f,
            0x0c, 0x00, 0x0f, 0x08,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0e, 0x00, 0xff } },

  // 07h: 80x25 monochrome text, 9x16 (400 lines)
  { 0x19, { 0x50, 0x18, 0x10, 0x00, 0x10,  0x00, 0x03, 0x00, 0x02,  0x66,
            0x5f, 0x4f, 0x50, 0x82, 0x55, 0x81, 0xbf, 0x1f, 0x00, 0x4f, 0x0d, 0x0e, 0x00, 0x00, 0x00, 0x00,
            0x9c, 0x8e, 0x8f, 0x28, 0x0f, 0x96, 0xb9, 0xa3, 0xff,
            0x00, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x10, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18,
            0x0e, 0x00, 0x0f, 0x08,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0a, 0x00, 0xff } },

  // 11h: 640x480, 2 colors
  { 0x1a, { 0x50, 0x1d, 0x10, 0x00, 0xa0,  0x01, 0x0f, 0x00, 0x06,  0xe3,
            0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0x0b, 0x3e, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0xea, 0x8c, 0xdf, 0x28, 0x00, 0xe7, 0x04, 0xc3, 0xff,
            0x00, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f,
            0x01, 0x00, 0x0f, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x01, 0xff } },

  // 12h: 640x480, 16 colors
  { 0x1b, { 0x50, 0x1d, 0x10, 0x00, 0xa0,  0x01, 0x0f, 0x00, 0x06,  0xe3,
            0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0x0b, 0x3e, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0xea, 0x8c, 0xdf, 0x28, 0x00, 0xe7, 0x04, 0xe3, 0xff,
            0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f,
            0x01, 0x00, 0x0f, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x0f, 0xff } },

  // 13h: 320x200, 256 colors
  { 0x1c, { 0x28, 0x18, 0x08, 0x00, 0x20,  0x01, 0x0f, 0x00, 0x0e,  0x63,
            0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f, 0x00, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x9c, 0x8e, 0x8f, 0x28, 0x40, 0x96, 0xb9, 0xa3, 0xff,
            0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
            0x41, 0x00, 0x0f, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x05, 0x0f, 0xff } },

};


static const VGABIOS::ModeDesc MODES[] = {
  // mode  model      param  DAC       font  width height
  { 0x00, MM_Text,   0x17, DAC_EGA,   16,   40,  25 },
  { 0x01, MM_Text,   0x17, DAC_EGA,   16,   40,  25 },
  { 0x02, MM_Text,   0x18, DAC_EGA,   16,   80,  25 },
  { 0x03, MM_Text,   0x18, DAC_EGA,   16,   80,  25 },
  { 0x04, MM_CGA4,   0x04, DAC_CGA,    8,  320, 200 },
  { 0x05, MM_CGA4,   0x05, DAC_CGA,    8,  320, 200 },
  { 0x06, MM_CGA2,   0x06, DAC_CGA,    8,  640, 200 },
  { 0x07, MM_Text,   0x19, DAC_Mono,  16,   80,  25 },
  { 0x0d, MM_Planar, 0x0d, DAC_CGA,    8,  320, 200 },
  { 0x0e, MM_Planar, 0x0e, DAC_CGA,    8,  640, 200 },
  { 0x0f, MM_Planar, 0x11, DAC_Mono,  14,  640, 350 },
  { 0x10, MM_Planar, 0x12, DAC_EGA,   14,  640, 350 },
  { 0x11, MM_Planar, 0x1a, DAC_EGA,   16,  640, 480 },
  { 0x12, MM_Planar, 0x1b, DAC_EGA,   16,  640, 480 },
  { 0x13, MM_256,    0x1c, DAC_256,    8,  320, 200 },
};


// CGA mode select register values (BIOS data area 40:65) for modes 0..7
static const uint8_t CGAMODESEL[8] = { 0x2c, 0x28, 0x2d, 0x29, 0x2a, 0x2e, 0x1e, 0x29 };

// static functionality table (INT 10h, AH = 1Bh)
static const uint8_t STATICFUNCTABLE[16] = {
  0xff, 0xe0, 0x0f, 0x00, 0x00, 0x00, 0x00,   // supported modes
  0x07,                                       // scan lines: 200, 350, 400
  0x08,                                       // character blocks
  0x02,                                       // maximum active character blocks
  0xff, 0x0e,                                 // misc capabilities
  0x00, 0x00,
  0x3f,                                       // save pointer function flags
  0x00,
};


static const uint8_t * videoParams(int index)
{
  for (auto const & p : VIDEOPARAMS)
    if (p.index == index)
      return p.data;
  return nullptr;
}


static uint32_t expandPlanes(int color)
{
  return (color & 1 ? 0x000000ff : 0) | (color & 2 ? 0x0000ff00 : 0) | (color & 4 ? 0x00ff0000 : 0) | (color & 8 ? 0xff000000 : 0);
}



VGABIOS::VGABIOS()
  : m_machine(nullptr),
    m_memory(nullptr),
    m_ga(nullptr)
{
}


void VGABIOS::init(Machine * machine)
{
  m_machine = machine;
  m_memory  = machine->memory();
  m_ga      = machine->graphicsAdapter();

  // video ROM
  uint8_t * rom = m_memory + VGAROM_ADDR;
  memset(rom, 0, VROM_SIZE);
  rom[0] = 0x55;
  rom[1] = 0xaa;
  rom[2] = VROM_SIZE / 512;
  rom[3] = 0xcb;                  // RETF (the emulated POST doesn't call option ROMs)
  memcpy(rom + 0x1e, "IBM", 3);   // some programs look for "IBM" here
  memcpy(rom + 0x40, "FabGL VGA BIOS", 14);
  memcpy(rom + VROM_FONT8x16, fabgl::FONT_8x16.data, 256 * 16);
  memcpy(rom + VROM_FONT8x14, fabgl::FONT_8x14.data, 256 * 14);
  memcpy(rom + VROM_FONT8x8, fabgl::FONT_8x8.data, 256 * 8);
  memcpy(rom + VROM_STATIC, STATICFUNCTABLE, sizeof(STATICFUNCTABLE));
  for (auto const & p : VIDEOPARAMS)
    memcpy(rom + VROM_PARAMS + p.index * 64, p.data, 64);
  // video save pointer table: first entry points to the video parameter table
  rom[VROM_SAVEPTR + 0] = VROM_PARAMS & 0xff;
  rom[VROM_SAVEPTR + 1] = VROM_PARAMS >> 8;
  rom[VROM_SAVEPTR + 2] = VGAROM_SEG & 0xff;
  rom[VROM_SAVEPTR + 3] = VGAROM_SEG >> 8;
}


void VGABIOS::reset()
{
  setMode(3, true);
}


// segment:offset addresses go up to 0x10FFEF: above 1 MB (HMA) only with the A20 gate enabled
// (DOS=HIGH: DISPLAY.SYS passes its code page font from FFFF:xxxx)
static uint32_t physical(uint32_t linear)
{
  if (linear >= 0x100000 && !(CPU::is286 && fabgl::i80286::A20()))
    linear &= 0xfffff;
  return linear;
}


uint8_t VGABIOS::rd8(uint32_t linear)
{
  linear = physical(linear);
  if (linear >= 0xa0000 && linear < 0xc0000)
    return m_ga->VGAReadMemory(linear);
  return m_memory[linear];
}


void VGABIOS::wr8(uint32_t linear, uint8_t value)
{
  linear = physical(linear);
  if (linear >= 0xa0000 && linear < 0xc0000)
    m_ga->VGAWriteMemory(linear, value);
  else if (linear < 0xc0000 || linear >= 0x100000)
    m_memory[linear] = value;
}


// returns the linear address of an interrupt vector
uint32_t VGABIOS::vector(int num)
{
  uint16_t off = m_memory[num * 4] | (m_memory[num * 4 + 1] << 8);
  uint16_t seg = m_memory[num * 4 + 2] | (m_memory[num * 4 + 3] << 8);
  return (seg << 4) + off;
}


void VGABIOS::setVector(int num, uint16_t seg, uint16_t off)
{
  m_memory[num * 4 + 0] = off & 0xff;
  m_memory[num * 4 + 1] = off >> 8;
  m_memory[num * 4 + 2] = seg & 0xff;
  m_memory[num * 4 + 3] = seg >> 8;
}


void VGABIOS::out(int port, uint8_t value)
{
  m_ga->VGAWritePort(port, value);
}


uint8_t VGABIOS::in(int port)
{
  return m_ga->VGAReadPort(port);
}


int VGABIOS::crtcPort()
{
  return (in(0x3cc) & 1) ? 0x3d4 : 0x3b4;
}


void VGABIOS::setCRTC(int index, uint8_t value)
{
  int port = crtcPort();
  out(port, index);
  out(port + 1, value);
}


uint8_t VGABIOS::getCRTC(int index)
{
  int port = crtcPort();
  out(port, index);
  return in(port + 1);
}


void VGABIOS::setAttr(int index, uint8_t value)
{
  in(crtcPort() + 6);     // reset flip-flop
  out(0x3c0, index);
  out(0x3c0, value);
  out(0x3c0, 0x20);       // screen on
}


uint8_t VGABIOS::getAttr(int index)
{
  in(crtcPort() + 6);
  out(0x3c0, index);
  uint8_t v = in(0x3c1);
  in(crtcPort() + 6);
  out(0x3c0, 0x20);
  return v;
}


void VGABIOS::setDAC(int index, uint8_t r, uint8_t g, uint8_t b)
{
  out(0x3c8, index);
  out(0x3c9, r);
  out(0x3c9, g);
  out(0x3c9, b);
}


void VGABIOS::getDAC(int index, uint8_t * r, uint8_t * g, uint8_t * b)
{
  out(0x3c7, index);
  *r = in(0x3c9);
  *g = in(0x3c9);
  *b = in(0x3c9);
}


VGABIOS::ModeDesc const * VGABIOS::findMode(int mode)
{
  for (auto const & m : MODES)
    if (m.mode == mode)
      return &m;
  return nullptr;
}


VGABIOS::ModeDesc const * VGABIOS::currentMode()
{
  auto md = findMode(bda8(BDA_MODE));
  return md ? md : findMode(3);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// mode set


void VGABIOS::loadDAC(int type)
{
  static const uint8_t GRAYS[16]   = { 0, 5, 8, 11, 14, 17, 20, 24, 28, 32, 36, 40, 45, 50, 56, 63 };
  static const uint8_t EGA16[16]   = { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f };
  static const uint8_t LEVELS[3][3][5] = {
    { { 0, 16, 31, 47, 63 }, { 31, 39, 47, 55, 63 }, { 45, 49, 54, 58, 63 } },
    { { 0,  7, 14, 21, 28 }, { 14, 17, 21, 24, 28 }, { 20, 22, 24, 26, 28 } },
    { { 0,  4,  8, 12, 16 }, {  8, 10, 12, 14, 16 }, { 11, 12, 13, 15, 16 } },
  };
  static const uint8_t HUES[24][3] = {
    { 0, 0, 4 }, { 1, 0, 4 }, { 2, 0, 4 }, { 3, 0, 4 }, { 4, 0, 4 }, { 4, 0, 3 }, { 4, 0, 2 }, { 4, 0, 1 },
    { 4, 0, 0 }, { 4, 1, 0 }, { 4, 2, 0 }, { 4, 3, 0 }, { 4, 4, 0 }, { 3, 4, 0 }, { 2, 4, 0 }, { 1, 4, 0 },
    { 0, 4, 0 }, { 0, 4, 1 }, { 0, 4, 2 }, { 0, 4, 3 }, { 0, 4, 4 }, { 0, 3, 4 }, { 0, 2, 4 }, { 0, 1, 4 },
  };

  auto ega = [](int i, uint8_t * c) {
    c[0] = 42 * ((i >> 2) & 1) + 21 * ((i >> 5) & 1);
    c[1] = 42 * ((i >> 1) & 1) + 21 * ((i >> 4) & 1);
    c[2] = 42 * (i & 1)        + 21 * ((i >> 3) & 1);
  };

  bool graySum = bda8(BDA_MODESET) & 0x02;

  for (int i = 0; i < 256; ++i) {
    uint8_t c[3] = { 0, 0, 0 };
    switch (type) {
      case DAC_CGA:
        if (i < 64) {
          int in = (i >> 4) & 1;
          c[0] = 42 * ((i >> 2) & 1) + 21 * in;
          c[1] = 42 * ((i >> 1) & 1) + 21 * in;
          c[2] = 42 * (i & 1)        + 21 * in;
          if ((i & 0x17) == 0x06)
            c[1] = 21;                // brown
        }
        break;
      case DAC_EGA:
        if (i < 64)
          ega(i, c);
        break;
      case DAC_Mono:
        if (i < 64)
          c[0] = c[1] = c[2] = ((i & 0x08) ? 42 : 0) + ((i & 0x10) ? 21 : 0);
        break;
      default:  // DAC_256
        if (i < 16)
          ega(EGA16[i], c);
        else if (i < 32)
          c[0] = c[1] = c[2] = GRAYS[i - 16];
        else if (i < 248) {
          int k = i - 32;
          int hue = k % 24;
          int set = k / 24;               // 0..8: intensity (high, medium, low) x saturation
          auto lv = LEVELS[set / 3][set % 3];
          c[0] = lv[HUES[hue][0]];
          c[1] = lv[HUES[hue][1]];
          c[2] = lv[HUES[hue][2]];
        }
        break;
    }
    if (graySum)
      c[0] = c[1] = c[2] = (c[0] * 30 + c[1] * 59 + c[2] * 11 + 50) / 100;
    setDAC(i, c[0], c[1], c[2]);
  }
}


// loads 'count' characters starting at 'first' into the font block (plane 2)
// from a ROM font (font != nullptr) or from emulated memory (srcLinear, srcHeight bytes per character)
void VGABIOS::loadFont(fabgl::FontInfo const * font, int block, int first, int count, uint32_t srcLinear, int srcHeight)
{
  uint32_t blockOffset = ((block & 3) << 14) | ((block & 4) << 11);
  int height = font ? font->height : srcHeight;
  for (int i = 0; i < count; ++i) {
    int ch = (first + i) & 0xff;
    for (int line = 0; line < 32; ++line) {
      uint8_t v = 0;
      if (line < height)
        v = font ? font->data[ch * height + line] : rd8(srcLinear + i * height + line);
      m_ga->VGAWritePlanes(blockOffset + ch * 32 + line, v << 16, 0x00ff0000);
    }
  }
}


void VGABIOS::setMode(int mode, bool clear)
{
  auto md = findMode(mode);
  if (!md)
    return;
  auto p = videoParams(md->paramIndex);

  // sequencer (synchronous reset while programming) and misc output
  setSeq(0, 0x01);
  for (int i = 0; i < 4; ++i)
    setSeq(i + 1, p[5 + i]);
  out(0x3c2, p[9]);
  setSeq(0, 0x03);

  // CRTC (unlock registers 0..7 first)
  int port = (p[9] & 1) ? 0x3d4 : 0x3b4;
  out(port, 0x11);
  out(port + 1, 0x00);
  for (int i = 0; i < 25; ++i) {
    out(port, i);
    out(port + 1, p[10 + i]);
  }

  // attribute controller
  in(port + 6);
  for (int i = 0; i < 20; ++i) {
    out(0x3c0, i);
    out(0x3c0, p[35 + i]);
  }
  out(0x3c0, 0x14);
  out(0x3c0, 0x00);

  // graphics controller
  for (int i = 0; i < 9; ++i) {
    out(0x3ce, i);
    out(0x3cf, p[55 + i]);
  }

  // DAC
  out(0x3c6, 0xff);
  if ((bda8(BDA_MODESET) & 0x08) == 0)
    loadDAC(md->dac);

  // clear the video memory
  if (clear) {
    if (md->model == MM_Text) {
      for (int i = 0; i < 0x4000; ++i)
        m_ga->VGAWritePlanes(i, 0x0720, 0x0000ffff);
    } else {
      for (int i = 0; i < 0x10000; ++i)
        m_ga->VGAWritePlanes(i, 0);
    }
  }

  // text font
  if (md->model == MM_Text)
    loadFont(&fabgl::FONT_8x16, 0, 0, 256);

  // screen on
  in(port + 6);
  out(0x3c0, 0x20);

  // BIOS data area
  bool mono = (p[9] & 1) == 0;
  bda8(BDA_MODE) = mode;
  setBDA16(BDA_COLS, p[0]);
  setBDA16(BDA_PAGESIZE, p[3] | (p[4] << 8));
  setBDA16(BDA_PAGESTART, 0);
  for (int i = 0; i < 8; ++i)
    setBDA16(BDA_CURPOS + i * 2, 0);
  setBDA16(BDA_CURSHAPE, p[10 + 0x0b] | (p[10 + 0x0a] << 8));
  bda8(BDA_PAGE) = 0;
  setBDA16(BDA_CRTCPORT, port);
  bda8(BDA_MODESEL)    = mode < 8 ? CGAMODESEL[mode] : 0x29;
  bda8(BDA_PALETTE)    = mode == 6 ? 0x3f : 0x30;
  bda8(BDA_ROWS)       = p[1];
  setBDA16(BDA_CHARHEIGHT, p[2]);
  bda8(BDA_VIDCTL)     = (clear ? 0x00 : 0x80) | 0x60 | (bda8(BDA_VIDCTL) & 0x01);
  bda8(BDA_SWITCHES)   = 0xf9;
  bda8(BDA_MODESET)    = 0x51 | (bda8(BDA_MODESET) & 0x0e);
  bda8(BDA_DCC)        = 0x0b;
  setBDA16(BDA_EQUIP, (bda16(BDA_EQUIP) & ~0x30) | (mono ? 0x30 : 0x20));
  setBDA16(BDA_SAVEPTR, VROM_SAVEPTR);
  setBDA16(BDA_SAVEPTR + 2, VGAROM_SEG);

  // graphics fonts
  if (md->model != MM_Text) {
    int fontOffset = md->fontHeight == 16 ? VROM_FONT8x16 : (md->fontHeight == 14 ? VROM_FONT8x14 : VROM_FONT8x8);
    setVector(0x43, VGAROM_SEG, fontOffset);
  }
  setVector(0x1f, VGAROM_SEG, VROM_FONT8x8HI);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// cursor and pages


void VGABIOS::setCursorShape(uint8_t start, uint8_t end)
{
  setBDA16(BDA_CURSHAPE, end | (start << 8));
  int height = bda16(BDA_CHARHEIGHT);
  // CGA cursor emulation: scale an 8 lines cursor to the character height
  if ((bda8(BDA_VIDCTL) & 0x01) == 0 && height > 8 && end < 8 && start < 0x20) {
    if (end != start + 1)
      start = ((start + 1) * height / 8) - 1;
    else
      start = ((end + 1) * height / 8) - 2;
    end = ((end + 1) * height / 8) - 1;
  }
  setCRTC(0x0a, start);
  setCRTC(0x0b, end);
}


void VGABIOS::setCursorPos(int page, int row, int col)
{
  page &= 7;
  bda8(BDA_CURPOS + page * 2)     = col;
  bda8(BDA_CURPOS + page * 2 + 1) = row;
  if (page == bda8(BDA_PAGE)) {
    int pos = bda16(BDA_PAGESTART) / 2 + row * bda16(BDA_COLS) + col;
    setCRTC(0x0e, pos >> 8);
    setCRTC(0x0f, pos & 0xff);
  }
}


void VGABIOS::setActivePage(int page)
{
  auto md = currentMode();
  if (md->model == MM_CGA4 || md->model == MM_CGA2 || md->model == MM_256)
    return;
  page &= 7;
  uint16_t start = bda16(BDA_PAGESIZE) * page;
  setBDA16(BDA_PAGESTART, start);
  bda8(BDA_PAGE) = page;
  uint16_t crtcStart = md->model == MM_Text ? start / 2 : start;
  setCRTC(0x0c, crtcStart >> 8);
  setCRTC(0x0d, crtcStart & 0xff);
  setCursorPos(page, bda8(BDA_CURPOS + page * 2 + 1), bda8(BDA_CURPOS + page * 2));
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// graphics helpers


// address of pixel line y
uint32_t VGABIOS::lineOffset(int page, int y)
{
  auto md = currentMode();
  switch (md->model) {
    case MM_CGA2:   return (y & 1) * 0x2000 + (y >> 1) * 80;
    case MM_CGA4:   return (y & 1) * 0x1000 + (y >> 1) * 40;
    case MM_256:    return y * 80;
    default:        return (page & 7) * bda16(BDA_PAGESIZE) + y * (md->width / 8);
  }
}


int VGABIOS::unitsPerLine()
{
  auto md = currentMode();
  switch (md->model) {
    case MM_CGA4:   return 40;
    case MM_CGA2:   return 80;
    case MM_256:    return 80;
    default:        return md->width / 8;
  }
}


// memory units of a character cell (8 pixels)
int VGABIOS::unitsPerChar()
{
  return currentMode()->model == MM_256 ? 2 : 1;
}


uint32_t VGABIOS::fillWord(uint8_t color)
{
  switch (currentMode()->model) {
    case MM_CGA2:   return (color & 1) ? 0xff : 0x00;
    case MM_CGA4:   return ((color & 3) * 0x55) * 0x0101;
    case MM_256:    return color * 0x01010101;
    default:        return expandPlanes(color & 0x0f);
  }
}


uint32_t VGABIOS::planeMask()
{
  switch (currentMode()->model) {
    case MM_CGA2:   return 0x000000ff;
    case MM_CGA4:   return 0x0000ffff;
    default:        return 0xffffffff;
  }
}


void VGABIOS::putPixel(int page, int x, int y, uint8_t color)
{
  auto md = currentMode();
  if (md->model == MM_Text || x < 0 || y < 0 || x >= md->width || y >= md->height)
    return;
  bool xorMode = (color & 0x80) && md->model != MM_256;
  switch (md->model) {

    case MM_Planar:
    case MM_CGA2:
    {
      uint32_t off  = lineOffset(page, y) + (x >> 3);
      uint32_t bits = (0x80 >> (x & 7)) * 0x01010101;
      if (md->model == MM_CGA2)
        bits &= 0xff;
      uint32_t c = expandPlanes(md->model == MM_CGA2 ? (color & 1) : (color & 0x0f)) & bits;
      uint32_t w = m_ga->VGAReadPlanes(off);
      w = xorMode ? (w ^ c) : ((w & ~bits) | c);
      m_ga->VGAWritePlanes(off, w);
      break;
    }

    case MM_CGA4:
    {
      uint32_t a     = (y & 1) * 0x2000 + (y >> 1) * 80 + (x >> 2);
      int      shift = 8 * (a & 1) + 6 - 2 * (x & 3);
      uint32_t off   = a >> 1;
      uint32_t w     = m_ga->VGAReadPlanes(off);
      uint32_t c     = (color & 3) << shift;
      w = xorMode ? (w ^ c) : ((w & ~(3 << shift)) | c);
      m_ga->VGAWritePlanes(off, w);
      break;
    }

    case MM_256:
    {
      uint32_t l = y * 320 + x;
      int shift  = 8 * (l & 3);
      m_ga->VGAWritePlanes(l >> 2, color << shift, 0xff << shift);
      break;
    }

  }
}


uint8_t VGABIOS::getPixel(int page, int x, int y)
{
  auto md = currentMode();
  if (md->model == MM_Text || x < 0 || y < 0 || x >= md->width || y >= md->height)
    return 0;
  switch (md->model) {
    case MM_Planar:
    case MM_CGA2:
    {
      uint32_t w = m_ga->VGAReadPlanes(lineOffset(page, y) + (x >> 3));
      int bit = 7 - (x & 7);
      int c = ((w >> bit) & 1) | (((w >> (8 + bit)) & 1) << 1) | (((w >> (16 + bit)) & 1) << 2) | (((w >> (24 + bit)) & 1) << 3);
      return md->model == MM_CGA2 ? (c & 1) : c;
    }
    case MM_CGA4:
    {
      uint32_t a = (y & 1) * 0x2000 + (y >> 1) * 80 + (x >> 2);
      int shift  = 8 * (a & 1) + 6 - 2 * (x & 3);
      return (m_ga->VGAReadPlanes(a >> 1) >> shift) & 3;
    }
    case MM_256:
    {
      uint32_t l = y * 320 + x;
      return m_ga->VGAReadPlanes(l >> 2) >> (8 * (l & 3));
    }
  }
  return 0;
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// text output


void VGABIOS::scroll(bool up, int lines, int attr, int top, int left, int bottom, int right)
{
  auto md   = currentMode();
  int  cols = bda16(BDA_COLS);
  int  rows = bda8(BDA_ROWS) + 1;
  if (bottom >= rows)
    bottom = rows - 1;
  if (right >= cols)
    right = cols - 1;
  if (top > bottom || left > right)
    return;
  int height = bottom - top + 1;
  if (lines == 0 || lines > height)
    lines = height;

  if (md->model == MM_Text) {

    uint32_t base = bda16(BDA_PAGESTART) / 2;
    uint32_t fill = 0x20 | (attr << 8);
    for (int i = 0; i < height; ++i) {
      int r   = up ? top + i : bottom - i;
      int src = up ? r + lines : r - lines;
      bool valid = up ? src <= bottom : src >= top;
      for (int c = left; c <= right; ++c) {
        uint32_t v = valid ? m_ga->VGAReadPlanes(base + src * cols + c) : fill;
        m_ga->VGAWritePlanes(base + r * cols + c, v, 0x0000ffff);
      }
    }

  } else {

    int      charH = bda16(BDA_CHARHEIGHT);
    int      upc   = unitsPerChar();
    uint32_t fill  = fillWord(attr);
    uint32_t mask  = planeMask();
    int      page  = bda8(BDA_PAGE);
    for (int i = 0; i < height; ++i) {
      int r   = up ? top + i : bottom - i;
      int src = up ? r + lines : r - lines;
      bool valid = up ? src <= bottom : src >= top;
      for (int l = 0; l < charH; ++l) {
        uint32_t dst = lineOffset(page, r * charH + l);
        uint32_t srcOff = valid ? lineOffset(page, src * charH + l) : 0;
        for (int u = left * upc; u < (right + 1) * upc; ++u) {
          uint32_t v = valid ? m_ga->VGAReadPlanes(srcOff + u) : fill;
          m_ga->VGAWritePlanes(dst + u, v, mask);
        }
      }
    }

  }
}


// graphics modes: attr is the color (bit 7 = XOR, except 256 colors)
void VGABIOS::writeChar(int page, int row, int col, uint8_t ch, uint8_t attr, bool useAttr)
{
  auto md = currentMode();

  if (md->model == MM_Text) {
    uint32_t off = (page & 7) * bda16(BDA_PAGESIZE) / 2 + row * bda16(BDA_COLS) + col;
    m_ga->VGAWritePlanes(off, ch | (attr << 8), useAttr ? 0x0000ffff : 0x000000ff);
    return;
  }

  int charH = bda16(BDA_CHARHEIGHT);
  uint32_t font = vector(0x43);
  int idx = ch;
  if ((md->model == MM_CGA4 || md->model == MM_CGA2) && ch >= 128) {
    font  = vector(0x1f);
    idx   = ch - 128;
    charH = 8;
  }
  int x0 = col * 8;
  int y0 = row * charH;
  bool xorMode = (attr & 0x80) && md->model != MM_256;

  for (int l = 0; l < charH; ++l) {
    uint8_t bits = rd8(font + idx * charH + l);
    if (md->model == MM_Planar) {
      // a glyph row is exactly one memory unit
      uint32_t off  = lineOffset(page, y0 + l) + col;
      uint32_t bits32 = bits * 0x01010101;
      uint32_t c = expandPlanes(attr & 0x0f) & bits32;
      if (xorMode)
        m_ga->VGAWritePlanes(off, m_ga->VGAReadPlanes(off) ^ c);
      else
        m_ga->VGAWritePlanes(off, c);
    } else {
      for (int px = 0; px < 8; ++px) {
        bool on = bits & (0x80 >> px);
        if (xorMode) {
          if (on)
            putPixel(page, x0 + px, y0 + l, attr);
        } else
          putPixel(page, x0 + px, y0 + l, on ? attr : 0);
      }
    }
  }
}


void VGABIOS::readChar(int page, int row, int col, uint8_t * ch, uint8_t * attr)
{
  auto md = currentMode();

  if (md->model == MM_Text) {
    uint32_t w = m_ga->VGAReadPlanes((page & 7) * bda16(BDA_PAGESIZE) / 2 + row * bda16(BDA_COLS) + col);
    *ch   = w & 0xff;
    *attr = (w >> 8) & 0xff;
    return;
  }

  // graphics: compare the cell with the font
  *attr = 0;
  *ch   = 0;
  int charH = bda16(BDA_CHARHEIGHT);
  uint8_t cell[32];
  for (int l = 0; l < charH && l < 32; ++l) {
    uint8_t bits = 0;
    for (int px = 0; px < 8; ++px)
      if (getPixel(page, col * 8 + px, row * charH + l))
        bits |= 0x80 >> px;
    cell[l] = bits;
  }
  bool cga = md->model == MM_CGA4 || md->model == MM_CGA2;
  for (int c = 0; c < 256; ++c) {
    uint32_t font = (cga && c >= 128) ? vector(0x1f) + (c - 128) * 8 : vector(0x43) + c * charH;
    int l = 0;
    for (; l < charH; ++l)
      if (rd8(font + l) != cell[l])
        break;
    if (l == charH) {
      *ch = c;
      return;
    }
  }
}


void VGABIOS::teletype(uint8_t ch, int page, uint8_t color)
{
  auto md  = currentMode();
  int cols = bda16(BDA_COLS);
  int rows = bda8(BDA_ROWS) + 1;
  page &= 7;
  int col  = bda8(BDA_CURPOS + page * 2);
  int row  = bda8(BDA_CURPOS + page * 2 + 1);

  switch (ch) {
    case 0x07:    // bell
      break;
    case 0x08:    // backspace
      if (col > 0)
        --col;
      break;
    case 0x0a:    // line feed
      ++row;
      break;
    case 0x0d:    // carriage return
      col = 0;
      break;
    default:
      writeChar(page, row, col, ch, color, md->model != MM_Text);
      if (++col >= cols) {
        col = 0;
        ++row;
      }
      break;
  }

  if (row >= rows) {
    row = rows - 1;
    uint8_t attr = 0;
    if (md->model == MM_Text) {
      uint8_t c;
      readChar(page, row, col, &c, &attr);
    }
    scroll(true, 1, attr, 0, 0, rows - 1, cols - 1);
  }

  setCursorPos(page, row, col);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// INT 10h services


void VGABIOS::paletteServices()
{
  uint32_t esdx = (CPU::ES() << 4) + CPU::DX();
  switch (CPU::AL()) {

    // set palette register
    case 0x00:
      if (CPU::BL() <= 0x14)
        setAttr(CPU::BL(), CPU::BH());
      break;

    // set overscan
    case 0x01:
      setAttr(0x11, CPU::BH());
      break;

    // set all palette registers and overscan
    case 0x02:
      for (int i = 0; i < 16; ++i)
        setAttr(i, rd8(esdx + i));
      setAttr(0x11, rd8(esdx + 16));
      break;

    // toggle intensity/blinking
    case 0x03:
      setAttr(0x10, (getAttr(0x10) & ~0x08) | ((CPU::BL() & 1) << 3));
      bda8(BDA_MODESEL) = (bda8(BDA_MODESEL) & ~0x20) | ((CPU::BL() & 1) << 5);
      break;

    // read palette register
    case 0x07:
      CPU::setBH(getAttr(CPU::BL() & 0x1f));
      break;

    // read overscan
    case 0x08:
      CPU::setBH(getAttr(0x11));
      break;

    // read all palette registers and overscan
    case 0x09:
      for (int i = 0; i < 16; ++i)
        wr8(esdx + i, getAttr(i));
      wr8(esdx + 16, getAttr(0x11));
      break;

    // set DAC register
    case 0x10:
      setDAC(CPU::BX() & 0xff, CPU::DH(), CPU::CH(), CPU::CL());
      break;

    // set block of DAC registers
    case 0x12:
      for (int i = 0; i < CPU::CX(); ++i)
        setDAC((CPU::BX() + i) & 0xff, rd8(esdx + i * 3), rd8(esdx + i * 3 + 1), rd8(esdx + i * 3 + 2));
      break;

    // select color page
    case 0x13:
      if (CPU::BL() == 0)
        setAttr(0x10, (getAttr(0x10) & 0x7f) | ((CPU::BH() & 1) << 7));
      else
        setAttr(0x14, (getAttr(0x10) & 0x80) ? (CPU::BH() & 0x0f) : ((CPU::BH() & 3) << 2));
      break;

    // read DAC register
    case 0x15:
    {
      uint8_t r, g, b;
      getDAC(CPU::BX() & 0xff, &r, &g, &b);
      CPU::setDH(r);
      CPU::setCH(g);
      CPU::setCL(b);
      break;
    }

    // read block of DAC registers
    case 0x17:
      for (int i = 0; i < CPU::CX(); ++i) {
        uint8_t r, g, b;
        getDAC((CPU::BX() + i) & 0xff, &r, &g, &b);
        wr8(esdx + i * 3, r);
        wr8(esdx + i * 3 + 1, g);
        wr8(esdx + i * 3 + 2, b);
      }
      break;

    // set PEL mask
    case 0x18:
      out(0x3c6, CPU::BL());
      break;

    // read PEL mask
    case 0x19:
      CPU::setBL(in(0x3c6));
      break;

    // read color page state
    case 0x1a:
    {
      uint8_t mode = getAttr(0x10) >> 7;
      uint8_t sel  = getAttr(0x14);
      CPU::setBL(mode);
      CPU::setBH(mode ? (sel & 0x0f) : ((sel >> 2) & 3));
      break;
    }

    // sum DAC registers to gray shades
    case 0x1b:
      for (int i = 0; i < CPU::CX(); ++i) {
        uint8_t r, g, b;
        int idx = (CPU::BX() + i) & 0xff;
        getDAC(idx, &r, &g, &b);
        uint8_t gray = (r * 30 + g * 59 + b * 11 + 50) / 100;
        setDAC(idx, gray, gray, gray);
      }
      break;

  }
}


void VGABIOS::setCharHeight(int height)
{
  if (height < 1 || height > 32)
    return;
  setCRTC(0x09, (getCRTC(0x09) & 0xe0) | (height - 1));
  int cs = height > 2 ? height - 3 : 0;
  setCRTC(0x0a, cs);
  setCRTC(0x0b, height > 1 ? height - 2 : 0);
  // displayed lines
  int vde   = getCRTC(0x12) | ((getCRTC(0x07) & 0x02) << 7) | ((getCRTC(0x07) & 0x40) << 3);
  int rows  = (vde + 1) / height;
  int lines = rows * height - 1;
  uint8_t r11 = getCRTC(0x11);
  setCRTC(0x11, r11 & 0x7f);
  setCRTC(0x12, lines & 0xff);
  setCRTC(0x07, (getCRTC(0x07) & ~0x42) | ((lines >> 7) & 0x02) | ((lines >> 3) & 0x40));
  setCRTC(0x11, r11);
  int cols = bda16(BDA_COLS);
  bda8(BDA_ROWS) = rows - 1;
  setBDA16(BDA_CHARHEIGHT, height);
  setBDA16(BDA_PAGESIZE, (rows * cols * 2 + 0xff) & ~0xff);
  setBDA16(BDA_CURSHAPE, (height > 1 ? height - 2 : 0) | (cs << 8));
}


void VGABIOS::fontServices()
{
  uint8_t al = CPU::AL();
  uint32_t esbp = (CPU::ES() << 4) + CPU::BP();

  // rows for the graphics fonts functions (21h..24h)
  auto graphicsRows = [&]() -> int {
    switch (CPU::BL()) {
      case 0:  return CPU::DL();
      case 1:  return 14;
      case 2:  return 25;
      default: return 43;
    }
  };

  switch (al) {

    // load user font (10h: and recalculate the text mode)
    case 0x00:
    case 0x10:
      loadFont(nullptr, CPU::BL(), CPU::DX() & 0xff, CPU::CX(), esbp, CPU::BH());
      if (al == 0x10)
        setCharHeight(CPU::BH());
      break;

    // load ROM 8x14
    case 0x01:
    case 0x11:
      loadFont(&fabgl::FONT_8x14, CPU::BL(), 0, 256);
      if (al == 0x11)
        setCharHeight(14);
      break;

    // load ROM 8x8
    case 0x02:
    case 0x12:
      loadFont(&fabgl::FONT_8x8, CPU::BL(), 0, 256);
      if (al == 0x12)
        setCharHeight(8);
      break;

    // set block specifier
    case 0x03:
      setSeq(3, CPU::BL());
      break;

    // load ROM 8x16
    case 0x04:
    case 0x14:
      loadFont(&fabgl::FONT_8x16, CPU::BL(), 0, 256);
      if (al == 0x14)
        setCharHeight(16);
      break;

    // set INT 1Fh (upper half of the 8x8 graphics font)
    case 0x20:
      setVector(0x1f, CPU::ES(), CPU::BP());
      break;

    // set INT 43h to a user graphics font
    case 0x21:
      setVector(0x43, CPU::ES(), CPU::BP());
      setBDA16(BDA_CHARHEIGHT, CPU::CX());
      bda8(BDA_ROWS) = graphicsRows() - 1;
      break;

    // set INT 43h to a ROM graphics font
    case 0x22:
    case 0x23:
    case 0x24:
    {
      int height = al == 0x22 ? 14 : (al == 0x23 ? 8 : 16);
      setVector(0x43, VGAROM_SEG, height == 14 ? VROM_FONT8x14 : (height == 8 ? VROM_FONT8x8 : VROM_FONT8x16));
      setBDA16(BDA_CHARHEIGHT, height);
      bda8(BDA_ROWS) = graphicsRows() - 1;
      break;
    }

    // get font information
    case 0x30:
    {
      uint16_t seg = VGAROM_SEG, off = 0;
      switch (CPU::BH()) {
        case 0:
          seg = m_memory[0x1f * 4 + 2] | (m_memory[0x1f * 4 + 3] << 8);
          off = m_memory[0x1f * 4]     | (m_memory[0x1f * 4 + 1] << 8);
          break;
        case 1:
          seg = m_memory[0x43 * 4 + 2] | (m_memory[0x43 * 4 + 3] << 8);
          off = m_memory[0x43 * 4]     | (m_memory[0x43 * 4 + 1] << 8);
          break;
        case 2:  off = VROM_FONT8x14;  break;
        case 3:  off = VROM_FONT8x8;   break;
        case 4:  off = VROM_FONT8x8HI; break;
        case 6:  off = VROM_FONT8x16;  break;
        default: off = VROM_ALTFONT;   break;    // 9x14 and 9x16 alternate fonts: empty tables
      }
      CPU::setES(seg);
      CPU::setBP(off);
      CPU::setCX(bda16(BDA_CHARHEIGHT));
      CPU::setDL(bda8(BDA_ROWS));
      break;
    }

  }
}


void VGABIOS::altSelect()
{
  switch (CPU::BL()) {

    // return EGA information
    case 0x10:
      CPU::setBH(crtcPort() == 0x3b4 ? 1 : 0);
      CPU::setBL(3);      // 256 KB
      CPU::setCH(0);
      CPU::setCL(bda8(BDA_SWITCHES) & 0x0f);
      break;

    // select scan lines for text modes
    case 0x30:
    {
      uint8_t v = bda8(BDA_MODESET) & 0x6f;
      if (CPU::AL() == 0)
        v |= 0x80;          // 200
      else if (CPU::AL() == 2)
        v |= 0x10;          // 400
      bda8(BDA_MODESET) = v;
      CPU::setAL(0x12);
      break;
    }

    // default palette loading on mode set (AL = 0 enable, 1 disable)
    case 0x31:
      bda8(BDA_MODESET) = (bda8(BDA_MODESET) & ~0x08) | ((CPU::AL() & 1) << 3);
      CPU::setAL(0x12);
      break;

    // video addressing
    case 0x32:
      CPU::setAL(0x12);
      break;

    // gray scale summing (AL = 0 enable, 1 disable)
    case 0x33:
      bda8(BDA_MODESET) = (bda8(BDA_MODESET) & ~0x02) | ((CPU::AL() & 1) ? 0 : 0x02);
      CPU::setAL(0x12);
      break;

    // cursor emulation (AL = 0 enable, 1 disable)
    case 0x34:
      bda8(BDA_VIDCTL) = (bda8(BDA_VIDCTL) & ~0x01) | (CPU::AL() & 1);
      CPU::setAL(0x12);
      break;

    // display switch
    case 0x35:
      CPU::setAL(0x12);
      break;

    // video refresh (AL = 0 enable, 1 disable)
    case 0x36:
      setSeq(1, (m_ga->VGAReadPort((out(0x3c4, 1), 0x3c5)) & ~0x20) | ((CPU::AL() & 1) << 5));
      CPU::setAL(0x12);
      break;

  }
}


void VGABIOS::writeString()
{
  uint8_t  flags = CPU::AL();
  int      page  = CPU::BH() & 7;
  uint32_t str   = (CPU::ES() << 4) + CPU::BP();
  int      count = CPU::CX();
  auto     md    = currentMode();

  int savedCol = bda8(BDA_CURPOS + page * 2);
  int savedRow = bda8(BDA_CURPOS + page * 2 + 1);

  setCursorPos(page, CPU::DH(), CPU::DL());

  for (int i = 0; i < count; ++i) {
    uint8_t ch   = rd8(str++);
    uint8_t attr = (flags & 2) ? rd8(str++) : CPU::BL();
    if (ch == 0x07 || ch == 0x08 || ch == 0x0a || ch == 0x0d)
      teletype(ch, page, attr);
    else {
      // like teletype, but with the attribute also in text modes
      int col = bda8(BDA_CURPOS + page * 2);
      int row = bda8(BDA_CURPOS + page * 2 + 1);
      writeChar(page, row, col, ch, attr, true);
      if (++col >= bda16(BDA_COLS)) {
        col = 0;
        if (++row > bda8(BDA_ROWS)) {
          row = bda8(BDA_ROWS);
          scroll(true, 1, md->model == MM_Text ? attr : 0, 0, 0, row, bda16(BDA_COLS) - 1);
        }
      }
      setCursorPos(page, row, col);
    }
  }

  if ((flags & 1) == 0)
    setCursorPos(page, savedRow, savedCol);
}


void VGABIOS::functionalityInfo()
{
  if (CPU::BX() != 0)
    return;
  auto md = currentMode();
  uint32_t buf = (CPU::ES() << 4) + CPU::DI();
  wr8(buf + 0, VROM_STATIC & 0xff);
  wr8(buf + 1, VROM_STATIC >> 8);
  wr8(buf + 2, VGAROM_SEG & 0xff);
  wr8(buf + 3, VGAROM_SEG >> 8);
  for (int i = 0; i < 30; ++i)
    wr8(buf + 4 + i, bda8(BDA_MODE + i));
  wr8(buf + 0x22, bda8(BDA_ROWS) + 1);
  wr8(buf + 0x23, bda8(BDA_CHARHEIGHT));
  wr8(buf + 0x24, 0);
  wr8(buf + 0x25, crtcPort() == 0x3b4 ? 0x07 : 0x08);
  wr8(buf + 0x26, 0);
  int colors = 16;
  switch (md->mode) {
    case 0x04: case 0x05: colors = 4;   break;
    case 0x06: case 0x11: colors = 2;   break;
    case 0x07: case 0x0f: colors = 0;   break;
    case 0x13:            colors = 256; break;
  }
  wr8(buf + 0x27, colors & 0xff);
  wr8(buf + 0x28, colors >> 8);
  int pages = md->model == MM_Text ? 8 : (md->mode == 0x0d ? 8 : (md->mode == 0x0e ? 4 : (md->mode == 0x0f || md->mode == 0x10 ? 2 : 1)));
  wr8(buf + 0x29, pages);
  int lines = md->model == MM_Text ? 2 : (md->height == 350 ? 1 : (md->height == 480 ? 3 : 0));
  wr8(buf + 0x2a, lines);
  wr8(buf + 0x2b, 0);
  wr8(buf + 0x2c, 0);
  wr8(buf + 0x2d, ((getAttr(0x10) & 0x08) ? 0x20 : 0x00) | ((bda8(BDA_MODESET) & 0x02) ? 0x02 : 0x00));
  for (int i = 0x2e; i < 0x40; ++i)
    wr8(buf + i, 0);
  wr8(buf + 0x31, 3);   // 256 KB
  CPU::setAL(0x1b);
}


// INT 10h, AH = 1Ch. Buffer: three words with the offsets of the sections (0 = not saved), then the sections
void VGABIOS::saveRestoreState()
{
  constexpr int HDRSIZE = 0x20;
  constexpr int HWSIZE  = 0x60;
  constexpr int BDASIZE = 0x40;
  constexpr int DACSIZE = 0x310;

  int flags = CPU::CX() & 7;
  uint8_t al = CPU::AL();

  if (al == 0) {
    int size = HDRSIZE + ((flags & 1) ? HWSIZE : 0) + ((flags & 2) ? BDASIZE : 0) + ((flags & 4) ? DACSIZE : 0);
    CPU::setBX((size + 63) / 64);
    CPU::setAL(0x1c);
    return;
  }
  if (al != 1 && al != 2)
    return;

  bool save = al == 1;
  uint32_t buf = (CPU::ES() << 4) + CPU::BX();
  int port = crtcPort();

  auto rw = [&](uint32_t addr, uint8_t & v) {
    if (save)
      wr8(addr, v);
    else
      v = rd8(addr);
  };

  int pos = HDRSIZE;
  for (int s = 0; s < 3; ++s) {
    uint16_t sectionOff = 0;
    if (flags & (1 << s)) {
      sectionOff = pos;
      pos += s == 0 ? HWSIZE : (s == 1 ? BDASIZE : DACSIZE);
    }
    if (save) {
      wr8(buf + s * 2, sectionOff & 0xff);
      wr8(buf + s * 2 + 1, sectionOff >> 8);
    } else
      sectionOff = rd8(buf + s * 2) | (rd8(buf + s * 2 + 1) << 8);
    if (sectionOff == 0)
      continue;
    uint32_t p = buf + sectionOff;

    if (s == 0) {
      // video hardware state
      uint8_t seqIdx = in(0x3c4), gcIdx = in(0x3ce), crtcIdx = in(port), misc = in(0x3cc);
      in(port + 6);
      uint8_t attrIdx = in(0x3c0);
      rw(p++, seqIdx); rw(p++, gcIdx); rw(p++, crtcIdx); rw(p++, attrIdx); rw(p++, misc);
      if (!save) {
        out(0x3c2, misc);
        port = crtcPort();
      }
      for (int i = 0; i < 5; ++i) {
        uint8_t v = 0;
        if (save) {
          out(0x3c4, i);
          v = in(0x3c5);
        }
        rw(p++, v);
        if (!save && i > 0)
          setSeq(i, v);
      }
      if (!save)
        setSeq(0, 0x03);
      if (!save) {
        out(port, 0x11);
        out(port + 1, 0x00);
      }
      for (int i = 0; i < 25; ++i) {
        uint8_t v = 0;
        if (save) {
          out(port, i);
          v = in(port + 1);
        }
        rw(p++, v);
        if (!save && i != 0x11) {
          out(port, i);
          out(port + 1, v);
        }
      }
      if (!save) {
        uint8_t v = rd8(p - 25 + 0x11);
        out(port, 0x11);
        out(port + 1, v);
      }
      for (int i = 0; i < 21; ++i) {
        uint8_t v = 0;
        if (save) {
          in(port + 6);
          out(0x3c0, i);
          v = in(0x3c1);
        }
        rw(p++, v);
        if (!save) {
          in(port + 6);
          out(0x3c0, i);
          out(0x3c0, v);
        }
      }
      for (int i = 0; i < 9; ++i) {
        uint8_t v = 0;
        if (save) {
          out(0x3ce, i);
          v = in(0x3cf);
        }
        rw(p++, v);
        if (!save) {
          out(0x3ce, i);
          out(0x3cf, v);
        }
      }
      // restore indexes
      out(0x3c4, seqIdx);
      out(0x3ce, gcIdx);
      out(port, crtcIdx);
      in(port + 6);
      out(0x3c0, attrIdx | 0x20);
    } else if (s == 1) {
      // BIOS data area and font vectors
      for (int i = 0; i < 30; ++i)
        rw(p++, bda8(BDA_MODE + i));
      for (int i = 0; i < 7; ++i)
        rw(p++, bda8(BDA_ROWS + i));
      for (int i = 0; i < 4; ++i)
        rw(p++, bda8(BDA_SAVEPTR + i));
      for (int i = 0; i < 4; ++i)
        rw(p++, m_memory[0x1f * 4 + i]);
      for (int i = 0; i < 4; ++i)
        rw(p++, m_memory[0x43 * 4 + i]);
    } else {
      // DAC
      uint8_t state = in(0x3c7), windex = in(0x3c8), mask = in(0x3c6);
      rw(p++, state); rw(p++, windex); rw(p++, mask);
      if (!save)
        out(0x3c6, mask);
      for (int i = 0; i < 256; ++i) {
        uint8_t c[3] = { 0, 0, 0 };
        if (save)
          getDAC(i, &c[0], &c[1], &c[2]);
        rw(p++, c[0]); rw(p++, c[1]); rw(p++, c[2]);
        if (!save)
          setDAC(i, c[0], c[1], c[2]);
      }
      if (!save) {
        out(state == 3 ? 0x3c7 : 0x3c8, state == 3 ? windex - 1 : windex);
        out(0x3c8, windex);
      }
    }
  }
  CPU::setAL(0x1c);
}


void VGABIOS::int10h()
{
  auto md = currentMode();

  switch (CPU::AH()) {

    // set video mode
    case 0x00:
      setMode(CPU::AL() & 0x7f, (CPU::AL() & 0x80) == 0);
      break;

    // set cursor shape
    case 0x01:
      setCursorShape(CPU::CH(), CPU::CL());
      break;

    // set cursor position
    case 0x02:
      setCursorPos(CPU::BH(), CPU::DH(), CPU::DL());
      break;

    // get cursor position and shape
    case 0x03:
    {
      int page = CPU::BH() & 7;
      CPU::setDL(bda8(BDA_CURPOS + page * 2));
      CPU::setDH(bda8(BDA_CURPOS + page * 2 + 1));
      CPU::setCX(bda16(BDA_CURSHAPE));
      break;
    }

    // light pen (not triggered)
    case 0x04:
      CPU::setAH(0);
      break;

    // set active page
    case 0x05:
      setActivePage(CPU::AL());
      break;

    // scroll up/down window
    case 0x06:
    case 0x07:
      scroll(CPU::AH() == 0x06, CPU::AL(), CPU::BH(), CPU::CH(), CPU::CL(), CPU::DH(), CPU::DL());
      break;

    // read character and attribute at cursor
    case 0x08:
    {
      int page = CPU::BH() & 7;
      uint8_t ch, attr;
      readChar(page, bda8(BDA_CURPOS + page * 2 + 1), bda8(BDA_CURPOS + page * 2), &ch, &attr);
      CPU::setAL(ch);
      CPU::setAH(attr);
      break;
    }

    // write character (and attribute) at cursor
    case 0x09:
    case 0x0a:
    {
      int page = CPU::BH() & 7;
      int col  = bda8(BDA_CURPOS + page * 2);
      int row  = bda8(BDA_CURPOS + page * 2 + 1);
      int cols = bda16(BDA_COLS);
      bool useAttr = CPU::AH() == 0x09 || md->model != MM_Text;
      for (int i = 0; i < CPU::CX(); ++i) {
        writeChar(page, row, col, CPU::AL(), CPU::BL(), useAttr);
        if (++col >= cols) {
          if (md->model != MM_Text)
            break;
          col = 0;
          if (++row > bda8(BDA_ROWS))
            break;
        }
      }
      break;
    }

    // set CGA palette
    case 0x0b:
    {
      uint8_t bl = CPU::BL();
      if (CPU::BH() == 0) {
        // background (graphics) or border color
        uint8_t c = (bl & 0x07) | ((bl & 0x08) << 1);
        if (md->model == MM_Text) {
          static const uint8_t EGA16[16] = { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f };
          setAttr(0x11, EGA16[bl & 0x0f]);
        } else {
          setAttr(0x11, c);
          if (md->model == MM_CGA4 || md->model == MM_Planar) {
            setAttr(0x00, c);
            if (md->model == MM_CGA4)
              for (int i = 1; i < 4; ++i)
                setAttr(i, (getAttr(i) & 0xef) | (bl & 0x10));
          }
        }
        bda8(BDA_PALETTE) = (bda8(BDA_PALETTE) & 0xe0) | (bl & 0x1f);
      } else if (md->model == MM_CGA4) {
        // palette select
        int pal = bl & 1;
        for (int i = 1; i < 4; ++i)
          setAttr(i, (getAttr(i) & 0x10) | (2 * i + pal));
        bda8(BDA_PALETTE) = (bda8(BDA_PALETTE) & ~0x20) | (pal << 5);
      }
      break;
    }

    // write pixel
    case 0x0c:
      putPixel(CPU::BH(), CPU::CX(), CPU::DX(), CPU::AL());
      break;

    // read pixel
    case 0x0d:
      CPU::setAL(getPixel(CPU::BH(), CPU::CX(), CPU::DX()));
      break;

    // teletype output
    case 0x0e:
      teletype(CPU::AL(), bda8(BDA_PAGE), CPU::BL());
      break;

    // get video mode
    case 0x0f:
      CPU::setAL(bda8(BDA_MODE) | (bda8(BDA_VIDCTL) & 0x80));
      CPU::setAH(bda16(BDA_COLS));
      CPU::setBH(bda8(BDA_PAGE));
      break;

    // palette registers
    case 0x10:
      paletteServices();
      break;

    // character generator
    case 0x11:
      fontServices();
      break;

    // alternate select
    case 0x12:
      altSelect();
      break;

    // write string
    case 0x13:
      writeString();
      break;

    // display combination code
    case 0x1a:
      if (CPU::AL() == 0x00) {
        CPU::setBX(crtcPort() == 0x3b4 ? 0x0007 : 0x0008);
        CPU::setAL(0x1a);
      } else if (CPU::AL() == 0x01)
        CPU::setAL(0x1a);
      break;

    // functionality/state information
    case 0x1b:
      functionalityInfo();
      break;

    // save/restore video state
    case 0x1c:
      saveRestoreState();
      break;

    // others (VESA included): not supported, registers unchanged
    default:
      break;

  }
}
