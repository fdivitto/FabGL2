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


#include "MOS6561.h"

#if FABGL_HAS_VGA || FABGL_HAS_TFT

#include <string.h>

#include "esp_heap_caps.h"


#pragma GCC optimize ("O2")


namespace fabgl {


/////////////////////////////////////////////////////////////////////////////////////////////
// VIC (6561 - Video Interface Chip)


static const RGB222 COLORS[16] = { {0, 0, 0},   // black
                                   {3, 3, 3},   // white
                                   {3, 0, 0},   // red
                                   {0, 2, 2},   // cyan
                                   {2, 0, 2},   // magenta
                                   {0, 2, 0},   // green
                                   {0, 0, 2},   // blue
                                   {2, 2, 0},   // yellow
                                   {2, 1, 0},   // orange
                                   {3, 2, 0},   // light orange
                                   {3, 2, 2},   // pink
                                   {0, 3, 3},   // light cyan
                                   {3, 0, 3},   // light magenta
                                   {0, 3, 0},   // light green
                                   {0, 0, 3},   // light blue
                                   {3, 3, 0} }; // light yellow

static uint8_t RAWCOLORS[16];


// 4 hi-res pixels (bit 3 = leftmost) -> mask of the foreground pixels, in the byte order of the frame buffer (2, 3, 0, 1)
#define PIXELSMASK(n) (((n) & 8 ? 0x00ff0000 : 0) | ((n) & 4 ? 0xff000000 : 0) | ((n) & 2 ? 0x000000ff : 0) | ((n) & 1 ? 0x0000ff00 : 0))

static const uint32_t PIXELS2MASK[16] = { PIXELSMASK(0),  PIXELSMASK(1),  PIXELSMASK(2),  PIXELSMASK(3),
                                          PIXELSMASK(4),  PIXELSMASK(5),  PIXELSMASK(6),  PIXELSMASK(7),
                                          PIXELSMASK(8),  PIXELSMASK(9),  PIXELSMASK(10), PIXELSMASK(11),
                                          PIXELSMASK(12), PIXELSMASK(13), PIXELSMASK(14), PIXELSMASK(15) };


MOS6561::MOS6561(Display * displayController)
  : m_context(nullptr),
    m_readVideo(nullptr),
    m_readColor(nullptr),
    m_readCharDefs(nullptr),
    m_displayController(displayController)
{
  for (int i = 0; i < 16; ++i)
    #if FABGL_HAS_VGA
    RAWCOLORS[i] = m_displayController->createRawPixel(COLORS[i]);
    #else
    RAWCOLORS[i] = ScanlineView::createRawPixel(COLORS[i]);
    #endif

  #if !FABGL_HAS_VGA
  constexpr int FrameSize = PictureWidth * ScreenHeight;
  for (auto & frame : m_frames) {
    frame = (uint8_t *) heap_caps_malloc(FrameSize, MALLOC_CAP_32BIT | MALLOC_CAP_SPIRAM);
    if (!frame)
      frame = (uint8_t *) heap_caps_malloc(FrameSize, MALLOC_CAP_32BIT);
    memset(frame, 0, FrameSize);
  }
  m_drawFrame = 0;
  m_lastFrame = 1;
  m_viewFrame = 2;
  portMUX_INITIALIZE(&m_framesMux);
  m_view.setDisplay(displayController);
  m_view.setDrawScanlineCallback(drawScanline, this);
  m_view.setScanlinesPerCallBack(4);
  // the pixels of the VIC are twice as wide as high
  if (displayController->getViewPortHeight() < 2 * ScreenHeight && displayController->getViewPortWidth() >= 640) {
    // enlarged to the height of the display (each line is given twice, so the view reduces them)
    m_viewRepeat = 2;
    m_view.setResolution(PictureWidth, 2 * ScreenHeight, 4 * PictureWidth, 2 * ScreenHeight);
  } else {
    m_viewRepeat = 1;
    m_view.setResolution(PictureWidth, ScreenHeight, 2 * PictureWidth, ScreenHeight);
    m_view.setMaxFrameRate(50);
  }
  #endif

  m_soundGen.attach(&m_sqGen1);
  m_soundGen.attach(&m_sqGen2);
  m_soundGen.attach(&m_sqGen3);
  m_soundGen.attach(&m_noGen);
  m_sqGen1.setVolume(60);
  m_sqGen2.setVolume(60);
  m_sqGen3.setVolume(60);
  m_noGen.setVolume(60);
  enableAudio(true);

  reset();
}


MOS6561::~MOS6561()
{
  #if !FABGL_HAS_VGA
  show(false);
  m_view.setDrawScanlineCallback(nullptr);
  for (auto frame : m_frames)
    heap_caps_free(frame);
  #endif
}


void MOS6561::show(bool value)
{
  #if !FABGL_HAS_VGA
  if (value) {
    m_view.run();
  } else if (m_view.isRunning()) {
    m_view.end(false);
    m_displayController->setExternalFrame(nullptr);
  }
  #endif
}


#if !FABGL_HAS_VGA

// called by the task of the view
void MOS6561::drawScanline(void * arg, uint8_t * dest, int scanLine)
{
  auto vic = (MOS6561 *) arg;
  if (scanLine == 0) {
    portENTER_CRITICAL(&vic->m_framesMux);
    vic->m_viewFrame = vic->m_lastFrame;
    portEXIT_CRITICAL(&vic->m_framesMux);
  }
  uint8_t const * frame = vic->m_frames[vic->m_viewFrame];
  for (int i = 0; i < 4; ++i, dest += PictureWidth)
    memcpy(dest, frame + (scanLine + i) / vic->m_viewRepeat * PictureWidth, PictureWidth);
}


// the frame being drawn is complete: selects one that is neither shown nor waiting to be shown
void MOS6561::nextFrame()
{
  portENTER_CRITICAL(&m_framesMux);
  m_lastFrame = m_drawFrame;
  do {
    m_drawFrame = (m_drawFrame + 1) % FramesCount;
  } while (m_drawFrame == m_lastFrame || m_drawFrame == m_viewFrame);
  portEXIT_CRITICAL(&m_framesMux);
}

#endif


void MOS6561::reset()
{
  memset(m_regs, 0, 16);
  m_colCount        = 0;
  m_rowCount        = 23;
  m_charHeight      = 8;
  m_videoMatrixAddr = 0x0000;
  m_charTableAddr   = 0x0000;
  m_scanX           = 0;
  m_scanY           = 0;
  m_Y               = 0;
  m_charRow         = 0;
  m_charColumn      = 0;
  m_inCharRow       = 0;
  m_topPos          = 0;
  m_leftPos         = 0;
  m_isVBorder       = false;
  m_drawLine        = false;
  m_colorLine       = nullptr;
  m_videoLine       = nullptr;
  m_charInvertMask  = 0x00;
  m_auxColor        = RAWCOLORS[0];
  m_mcolors[3]      = m_auxColor;
  m_sqGen1.enable(false);
  m_sqGen2.enable(false);
  m_sqGen3.enable(false);
  m_noGen.enable(false);
}


// converts VIC char table address to CPU address
// this produces (m_charTableAddr+addr) with correct wrappings at 0x9C00 and 0x1C00
inline int CHARTABLE_VIC2CPU(int addr)
{
  return ((addr & 0x1fff) | (~((addr & 0x2000) << 2) & 0x8000));
}


// called by tick() when there are pixels to draw or the line ends
// prevX = horizontal position before the last CPU instruction
void MOS6561::advance(int prevX)
{
  // the pixels drawn are at the positions multiple of 4 from FirstX to FrameWidth - 4
  constexpr int FirstX = FirstPixel;

  while (true) {
    if (m_drawLine) {
      int first = fabgl::imax(prevX + 4, FirstX);
      int last  = fabgl::imin(m_scanX, FrameWidth - 4);
      if (last >= first)
        drawPixels(first - FirstX, (last - first) / 4 + 1);
    }
    if (m_scanX < FrameWidth)
      break;
    // next line
    m_scanX -= FrameWidth;
    prevX    = 0;
    beginLine();
  }
}


void MOS6561::beginLine()
{
  ++m_scanY;

  if (m_scanY == FrameHeight) {
    // starting from invisible area (vertical blanking)
    m_scanY     = 0;
    m_isVBorder = false;
    m_videoLine = nullptr;
    #if !FABGL_HAS_VGA
    nextFrame();
    #endif
  } else if (m_scanY >= VerticalBlanking) {
    // visible area, including vertical borders
    m_Y            = m_scanY - VerticalBlanking;
    #if FABGL_HAS_VGA
    m_destScanline = (uint32_t*) (m_displayController->getScanline(ScreenOffsetY + m_Y) + ScreenOffsetX);
    #else
    m_destScanline = (uint32_t*) (m_frames[m_drawFrame] + m_Y * PictureWidth);
    #endif
    m_isVBorder    = (m_Y < m_topPos || m_Y >= m_topPos + m_charAreaHeight);
    if (!m_isVBorder) {
      // char area, including horizontal borders
      m_charColumn = m_leftPos < 0 ? -m_leftPos / 8 : 0;
      m_charRow    = (m_Y - m_topPos) / m_charHeight;
      m_inCharRow  = (m_Y - m_topPos) % m_charHeight;
      int vaddr    = m_videoMatrixAddr + m_charRow * m_colCount;
      m_videoLine  = m_readVideo(m_context, vaddr);
      m_colorLine  = m_readColor(m_context, 0x9400 + (vaddr & 0x3ff));
      m_loadChar   = true;
    }
  }

  m_drawLine = m_videoLine || m_isVBorder;
}


// draw the next count * 4 pixels
// x = column to draw relative to frame buffer (multiple of 4)
void MOS6561::drawPixels(int x, int count)
{
  uint32_t * dest = m_destScanline;

  for (; count > 0; --count, x += 4) {

    if (m_isVBorder || x < m_leftPos || x >= m_rightPos) {

      //// top/bottom/left/right borders

      *dest++ = m_borderColor4;

    } else {

      //// chars area

      // which nibble to draw?
      if (m_loadChar) {
        m_loadChar = false;

        // character pixels from char table
        int charIndex = m_videoLine[m_charColumn];
        int cv = m_readCharDefs(m_context, CHARTABLE_VIC2CPU(m_charTableAddr + charIndex * m_charHeight + m_inCharRow));

        // character foreground color from color RAM
        int foregroundColorCode = m_colorLine[m_charColumn];
        uint32_t foregroundColor = RAWCOLORS[foregroundColorCode & 7];

        if (foregroundColorCode & 0x8) {

          // Multicolor

          m_mcolors[2] = foregroundColor;

          // pack high and low 4 pixels (2 pairs) in raw 32 bit words
          m_hiNibble = ((m_mcolors[(cv >> 6) & 3] << 16) | m_mcolors[(cv >> 4) & 3]) * 0x0101u;
          m_loNibble = ((m_mcolors[(cv >> 2) & 3] << 16) | m_mcolors[(cv     ) & 3]) * 0x0101u;

        } else {

          // HI-RES

          // invert foreground and background colors?
          cv ^= m_charInvertMask;

          // pack high and low 4 pixels in raw 32 bit words
          uint32_t diff = m_backColor4 ^ (foregroundColor * 0x01010101u);
          m_hiNibble = m_backColor4 ^ (diff & PIXELS2MASK[(cv >> 4) & 0xf]);
          m_loNibble = m_backColor4 ^ (diff & PIXELS2MASK[cv & 0xf]);

        }

      }

      if (~(m_leftPos + x) & 0x4) {
        // draw high nibble (left part of the char)
        *dest++ = m_hiNibble;
      } else {
        // draw low nibble (right part of the char)
        *dest++ = m_loNibble;
        // advance to the next column
        ++m_charColumn;
        m_loadChar = true;
      }

    }
  }

  m_destScanline = dest;
}


void MOS6561::writeReg(int reg, int value)
{
  if (m_regs[reg] != value) {
    m_regs[reg] = value;
    switch (reg) {
      case 0x0:
        m_leftPos  = ((m_regs[0] & 0x7f) - 7) * 4;
        m_rightPos = m_leftPos + m_colCount * CharWidth;
        break;
      case 0x1:
        m_topPos = (m_regs[1] - 14) * 2;
        break;
      case 0x2:
        m_videoMatrixAddr = ((m_regs[2] & 0x80) << 2) | ((m_regs[5] & 0x70) << 6) | ((~m_regs[5] & 0x80) << 8);
        m_colCount        = fabgl::imin(m_regs[2] & 0x7f, MaxTextColumns);
        m_rightPos        = m_leftPos + m_colCount * CharWidth;
        break;
      case 0x3:
        m_charHeight     = m_regs[3] & 1 ? 16 : 8;
        m_rowCount       = (m_regs[3] >> 1) & 0x3f;
        m_charAreaHeight = m_rowCount * m_charHeight;
        break;
      case 0x5:
        m_charTableAddr   = ((m_regs[5] & 0xf) << 10);
        m_videoMatrixAddr = ((m_regs[2] & 0x80) << 2) | ((m_regs[5] & 0x70) << 6) | ((~m_regs[5] & 0x80) << 8);
        break;
      case 0xe:
        m_auxColor        = RAWCOLORS[(m_regs[0xe] >> 4) & 0xf];
        m_mcolors[3]      = m_auxColor;
        m_soundGen.setVolume((m_regs[0xe] & 0xf) << 3);
        break;
      case 0xa:
        m_sqGen1.enable(value & 0x80);
        m_sqGen1.setFrequency(PHI2 / 64 / 16 / (128 - ((value + 1) & 0x7f)));
        break;
      case 0xb:
        m_sqGen2.enable(value & 0x80);
        m_sqGen2.setFrequency(PHI2 / 32 / 16 / (128 - ((value + 1) & 0x7f)));
        break;
      case 0xc:
        m_sqGen3.enable(value & 0x80);
        m_sqGen3.setFrequency(PHI2 / 16 / 16 / (128 - ((value + 1) & 0x7f)));
        break;
      case 0xd:
        m_noGen.enable(value & 0x80);
        m_noGen.setFrequency(value & 0x7f);
        break;
      case 0xf:
      {
        int backColorCode   = (m_regs[0xf] >> 4) & 0xf;
        m_charInvertMask    = (m_regs[0xf] & 0x8) == 0 ? 0xff : 0x00;
        uint8_t borderColor = RAWCOLORS[m_regs[0xf] & 7];
        m_borderColor4      = borderColor | (borderColor << 8) | (borderColor << 16) | (borderColor << 24);
        m_mcolors[1]        = borderColor;
        m_mcolors[0]        = RAWCOLORS[backColorCode];
        m_backColor4        = RAWCOLORS[backColorCode] * 0x01010101u;
        break;
      }
    }
  }
}


int MOS6561::readReg(int reg)
{
  switch (reg) {
    case 0x3:
      m_regs[0x3] = (m_regs[0x3] & 0x7f) | ((m_scanY & 1) << 7);
      break;
    case 0x4:
      m_regs[0x4] = (m_scanY >> 1) & 0xff;
      break;
  }
  #if DEBUG6561
  printf("VIC, read reg 0x%02x, val = 0x%02x\n", reg, m_regs[reg]);
  #endif
  return m_regs[reg];
}


} // end of namespace

#endif  // FABGL_HAS_VGA || FABGL_HAS_TFT
