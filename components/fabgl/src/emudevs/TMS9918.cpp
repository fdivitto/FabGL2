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

#include "esp_heap_caps.h"

#include "TMS9918.h"



namespace fabgl {


// sprite attribute Y value that ends the sprite list
static constexpr int SPRITE_END = 208;


const uint8_t TMS9918::Palette[16][3] = {
  {   0,   0,   0 },   //  0 transparent
  {   0,   0,   0 },   //  1 black
  {  33, 200,  66 },   //  2 medium green
  {  94, 220, 120 },   //  3 light green
  {  84,  85, 237 },   //  4 dark blue
  { 125, 118, 252 },   //  5 light blue
  { 212,  82,  77 },   //  6 dark red
  {  66, 235, 245 },   //  7 cyan
  { 252,  85,  84 },   //  8 medium red
  { 255, 121, 120 },   //  9 light red
  { 212, 193,  84 },   // 10 dark yellow
  { 230, 206, 128 },   // 11 light yellow
  {  33, 176,  59 },   // 12 dark green
  { 201,  91, 186 },   // 13 magenta
  { 204, 204, 204 },   // 14 gray
  { 255, 255, 255 },   // 15 white
};


TMS9918::TMS9918()
  : m_VRAM(nullptr),
    m_VRAMAllocated(false)
{
  memset(m_reg, 0, sizeof(m_reg));
  m_status     = 0;
  m_address    = 0;
  m_readAhead  = 0;
  m_latch      = 0;
  m_secondByte = false;
}


TMS9918::~TMS9918()
{
  end();
}


bool TMS9918::begin(uint8_t * VRAM)
{
  end();
  if (VRAM) {
    m_VRAM = VRAM;
  } else {
    m_VRAM = (uint8_t *) heap_caps_malloc(VRAMSize, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    if (!m_VRAM)
      return false;
    m_VRAMAllocated = true;
  }
  reset();
  return true;
}


void TMS9918::end()
{
  if (m_VRAMAllocated)
    heap_caps_free(m_VRAM);
  m_VRAM = nullptr;
  m_VRAMAllocated = false;
}


void TMS9918::reset()
{
  memset(m_reg, 0, sizeof(m_reg));
  m_status     = 0;
  m_address    = 0;
  m_readAhead  = 0;
  m_latch      = 0;
  m_secondByte = false;
  if (m_VRAM)
    memset(m_VRAM, 0, VRAMSize);
}


void TMS9918::writeData(uint8_t value)
{
  m_VRAM[m_address] = value;
  m_readAhead  = value;
  m_address    = (m_address + 1) & (VRAMSize - 1);
  m_secondByte = false;
}


uint8_t TMS9918::readData()
{
  uint8_t value = m_readAhead;
  m_readAhead  = m_VRAM[m_address];
  m_address    = (m_address + 1) & (VRAMSize - 1);
  m_secondByte = false;
  return value;
}


void TMS9918::writeControl(uint8_t value)
{
  if (!m_secondByte) {
    m_latch = value;
    // the low byte of the address changes at once
    m_address = (m_address & 0x3f00) | value;
    m_secondByte = true;
    return;
  }
  m_secondByte = false;
  if (value & 0x80) {
    // register write
    writeRegister(value & 7, m_latch);
  } else {
    m_address = ((value & 0x3f) << 8) | m_latch;
    if ((value & 0x40) == 0) {
      // read setup: the first byte is read ahead
      m_readAhead = m_VRAM[m_address];
      m_address   = (m_address + 1) & (VRAMSize - 1);
    }
  }
}


uint8_t TMS9918::readStatus()
{
  uint8_t value = m_status;
  m_status    &= 0x1f;
  m_secondByte = false;
  return value;
}


void TMS9918::writeRegister(int reg, uint8_t value)
{
  m_reg[reg & 7] = value;
}


TMS9918::Mode TMS9918::mode()
{
  if (m_reg[1] & 0x10)
    return Mode::Text;
  if (m_reg[1] & 0x08)
    return Mode::Multicolor;
  if (m_reg[0] & 0x02)
    return Mode::Graphics2;
  return Mode::Graphics1;
}


void TMS9918::endOfActiveDisplay()
{
  evaluateSprites();
  m_status |= 0x80;
}


// fifth sprite and collision flags of the whole frame (the chip sets them while it draws the lines). The fifth sprite
// number is the one of the first line with five sprites, otherwise the last sprite of the list
void TMS9918::evaluateSprites()
{
  if (!(m_reg[1] & 0x40) || (m_reg[1] & 0x10))
    return;   // display off or text mode: no sprites

  const int size   = (m_reg[1] & 0x02) ? 16 : 8;
  const int mag    = m_reg[1] & 0x01;
  const int height = size << mag;
  uint8_t const * sat = m_VRAM + (m_reg[5] & 0x7f) * 0x80;
  uint8_t const * spg = m_VRAM + (m_reg[6] & 0x07) * 0x800;

  // sprites in the list
  int count = 0;
  while (count < 32 && sat[count * 4] != SPRITE_END)
    ++count;

  const bool hadFifth = (m_status & 0x40) != 0;   // not read yet: its number stays
  bool fifth     = hadFifth;
  int  fifthNum  = count < 32 ? count : 31;
  bool collision = (m_status & 0x20) != 0;

  uint8_t occupied[256];
  for (int y = 0; y < Height && !(fifth && collision); ++y) {
    int onLine[4];
    int n = 0;
    for (int i = 0; i < count; ++i) {
      int dy = (y - sat[i * 4] - 1) & 0xff;
      if (dy < height) {
        if (n == 4) {
          if (!fifth) {
            fifth    = true;
            fifthNum = i;
          }
          break;
        }
        onLine[n++] = i;
      }
    }
    if (n < 2 || collision)
      continue;
    // collision: two sprites with a pixel in the same place (also transparent sprites)
    memset(occupied, 0, sizeof(occupied));
    for (int k = 0; k < n && !collision; ++k) {
      auto attr = sat + onLine[k] * 4;
      int dy  = (y - attr[0] - 1) & 0xff;
      int row = dy >> mag;
      int pat = size == 16 ? (attr[2] & 0xfc) : attr[2];
      int bits = spg[pat * 8 + row] << 8;
      if (size == 16)
        bits |= spg[pat * 8 + row + 16];
      int x = attr[1] - ((attr[3] & 0x80) ? 32 : 0);
      for (int px = 0; px < (size << mag); ++px) {
        int X = x + px;
        if (X >= 0 && X < Width && (bits & (0x8000 >> (px >> mag)))) {
          if (occupied[X]) {
            collision = true;
            break;
          }
          occupied[X] = 1;
        }
      }
    }
  }

  int number = hadFifth ? (m_status & 0x1f) : fifthNum;
  m_status = (m_status & 0x80) | (fifth ? 0x40 : 0) | (collision ? 0x20 : 0) | number;
}


void TMS9918::renderLine(int y, uint8_t * dest)
{
  uint8_t const * vram = m_VRAM;
  const uint8_t r0 = m_reg[0];
  const uint8_t r1 = m_reg[1];
  const int backdrop = m_reg[7] & 15;

  if (!(r1 & 0x40) || !vram) {
    memset(dest, backdrop, Width);
    return;
  }

  if (r1 & 0x10) {

    // Text: 40 characters of 6 pixels, 8 pixels of border on both sides, colors from register 7, no sprites
    int fg = m_reg[7] >> 4;
    if (fg == 0)
      fg = backdrop;
    memset(dest, backdrop, 8);
    memset(dest + 248, backdrop, 8);
    uint8_t const * names = vram + (m_reg[2] & 0x0f) * 0x400 + (y >> 3) * 40;
    uint8_t const * patts = vram + (m_reg[4] & 0x07) * 0x800 + (y & 7);
    auto d = dest + 8;
    for (int col = 0; col < 40; ++col, d += 6) {
      int p = patts[names[col] * 8];
      d[0] = (p & 0x80) ? fg : backdrop;
      d[1] = (p & 0x40) ? fg : backdrop;
      d[2] = (p & 0x20) ? fg : backdrop;
      d[3] = (p & 0x10) ? fg : backdrop;
      d[4] = (p & 0x08) ? fg : backdrop;
      d[5] = (p & 0x04) ? fg : backdrop;
    }
    return;

  }

  uint8_t const * names = vram + (m_reg[2] & 0x0f) * 0x400 + (y >> 3) * 32;

  if (r1 & 0x08) {

    // Multicolor: each name selects 2 bytes per row of characters, each byte = two 4x4 blocks
    uint8_t const * patts = vram + (m_reg[4] & 0x07) * 0x800 + ((y >> 3) & 3) * 2 + ((y >> 2) & 1);
    auto d = dest;
    for (int col = 0; col < 32; ++col, d += 8) {
      int c = patts[names[col] * 8];
      int left  = c >> 4;
      int right = c & 15;
      if (!left)
        left = backdrop;
      if (!right)
        right = backdrop;
      d[0] = d[1] = d[2] = d[3] = left;
      d[4] = d[5] = d[6] = d[7] = right;
    }

  } else {

    uint8_t const * patts;
    uint8_t const * colors;
    int pmask, cmask, third;
    if (r0 & 0x02) {
      // Graphics II: three tables of 256 characters (one per third of the screen), masked by registers 3 and 4
      patts  = vram + ((m_reg[4] & 0x04) << 11) + (y & 7);
      colors = vram + ((m_reg[3] & 0x80) << 6) + (y & 7);
      pmask  = ((m_reg[4] & 0x03) << 8) | 0xff;
      cmask  = ((m_reg[3] & 0x7f) << 3) | 0x07;
      third  = (y >> 6) << 8;
    } else {
      // Graphics I: 256 characters, a color byte per 8 characters
      patts  = vram + (m_reg[4] & 0x07) * 0x800 + (y & 7);
      colors = vram + m_reg[3] * 0x40;
      pmask  = 0;
      cmask  = 0;
      third  = -1;
    }
    auto d = dest;
    for (int col = 0; col < 32; ++col, d += 8) {
      int name = names[col];
      int p, c;
      if (third >= 0) {
        int ch = third | name;
        p = patts[(ch & pmask) << 3];
        c = colors[(ch & cmask) << 3];
      } else {
        p = patts[name << 3];
        c = colors[name >> 3];
      }
      int fg = c >> 4;
      int bg = c & 15;
      if (!fg)
        fg = backdrop;
      if (!bg)
        bg = backdrop;
      d[0] = (p & 0x80) ? fg : bg;
      d[1] = (p & 0x40) ? fg : bg;
      d[2] = (p & 0x20) ? fg : bg;
      d[3] = (p & 0x10) ? fg : bg;
      d[4] = (p & 0x08) ? fg : bg;
      d[5] = (p & 0x04) ? fg : bg;
      d[6] = (p & 0x02) ? fg : bg;
      d[7] = (p & 0x01) ? fg : bg;
    }

  }

  // sprites: at most four on a line, the lower numbers in front
  const int size   = (r1 & 0x02) ? 16 : 8;
  const int mag    = r1 & 0x01;
  const int height = size << mag;
  uint8_t const * sat = vram + (m_reg[5] & 0x7f) * 0x80;
  uint8_t const * spg = vram + (m_reg[6] & 0x07) * 0x800;
  int onLine[4];
  int n = 0;
  for (int i = 0; i < 32 && n < 4; ++i) {
    int sy = sat[i * 4];
    if (sy == SPRITE_END)
      break;
    if (((y - sy - 1) & 0xff) < height)
      onLine[n++] = i;
  }
  while (n-- > 0) {
    auto attr = sat + onLine[n] * 4;
    int color = attr[3] & 15;
    if (!color)
      continue;
    int row  = ((y - attr[0] - 1) & 0xff) >> mag;
    int pat  = size == 16 ? (attr[2] & 0xfc) : attr[2];
    int bits = spg[pat * 8 + row] << 8;
    if (size == 16)
      bits |= spg[pat * 8 + row + 16];
    if (!bits)
      continue;
    int x = attr[1] - ((attr[3] & 0x80) ? 32 : 0);
    for (int px = 0; px < (size << mag); ++px) {
      if (bits & (0x8000 >> (px >> mag))) {
        int X = x + px;
        if (X >= 0 && X < Width)
          dest[X] = color;
      }
    }
  }
}



} // namespace fabgl
