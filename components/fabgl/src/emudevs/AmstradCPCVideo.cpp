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

#include "AmstradCPCVideo.h"


#pragma GCC optimize ("O2")


namespace fabgl {


// position of the captured picture: microseconds after the start of HSYNC, lines after the start of VSYNC. The standard
// screen (R0 = 63, R1 = 40, R2 = 46, R4 = 38, R6 = 25, R7 = 30) is in the middle
static constexpr int FIRST_COLUMN = 13;
static constexpr int FIRST_LINE   = 32;

// the monitor ignores the sync signals that come too early, and starts by itself a new line (or a new picture) when they
// don't come
static constexpr int MIN_HPOS     = 48;
static constexpr int MAX_HPOS     = 80;
static constexpr int MIN_VPOS     = 240;
static constexpr int MAX_VPOS     = 360;


// colors of the Gate Array -> colors of BASIC (green * 9 + red * 3 + blue, each one 0..2)
static const uint8_t BASICColors[33] = {
  13, 13, 19, 25,  1,  7, 10, 16,  7, 25, 24, 26,  6,  8, 15, 17,
   1, 19, 18, 20,  0,  2,  9, 11,  4, 22, 21, 23,  3,  5, 12, 14,
   0,
};


// writable bits of the CRTC registers
static const uint8_t CRTCMask[16] = {
  0xff, 0xff, 0xff, 0xff, 0x7f, 0x1f, 0x7f, 0x7f, 0xff, 0x1f, 0x7f, 0x1f, 0x3f, 0xff, 0x3f, 0xff,
};


int AmstradCPCVideo::BASICColor(int color)
{
  return BASICColors[color];
}


void AmstradCPCVideo::colorLevels(int color, uint8_t * rgb)
{
  int n  = BASICColors[color];
  rgb[0] = (n / 3) % 3;
  rgb[1] = n / 9;
  rgb[2] = n % 3;
}


AmstradCPCVideo::AmstradCPCVideo()
  : m_bank(),
    m_type(0),
    m_line(nullptr),
    m_data(nullptr),
    m_frames(),
    m_frameCaps(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
    m_back(nullptr),
    m_front(nullptr),
    m_frameCount(0),
    m_frameSkip(0),
    m_skipLeft(0)
{
  reset();
}


AmstradCPCVideo::~AmstradCPCVideo()
{
  end();
}


bool AmstradCPCVideo::begin()
{
  if (!m_frames[0]) {
    for (auto & f : m_frames) {
      f = (Frame *) heap_caps_calloc(1, sizeof(Frame), m_frameCaps);
      if (!f)
        f = (Frame *) heap_caps_calloc(1, sizeof(Frame), MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    }
    if (!m_frames[0]) {
      m_frames[0] = m_frames[1];
      m_frames[1] = nullptr;
    }
    if (!m_frames[0])
      return false;
    for (auto f : m_frames)
      if (f) {
        m_back = f;
        clearLines(0);
      }
    m_front = m_frames[0];
    m_back  = m_frames[1] ? m_frames[1] : m_frames[0];
  }
  return true;
}


void AmstradCPCVideo::end()
{
  m_front = m_back = nullptr;
  m_line  = nullptr;
  for (auto & f : m_frames) {
    heap_caps_free(f);
    f = nullptr;
  }
}


void AmstradCPCVideo::setMemory(uint8_t * const * banks)
{
  for (int i = 0; i < 4; ++i)
    m_bank[i] = banks[i];
}


void AmstradCPCVideo::reset()
{
  // the CRTC has no defined power on values: these ones give a stable picture until the firmware programs it
  static const uint8_t regs[18] = { 63, 40, 46, 0x8e, 38, 0, 25, 30, 0, 7, 0, 0, 0x30, 0, 0, 0, 0, 0 };
  memcpy(m_reg, regs, sizeof(m_reg));
  m_regIndex    = 0;
  m_hcc         = 0;
  m_vcc         = 0;
  m_ra          = 0;
  m_adjusting   = false;
  m_adjustCount = 0;
  m_rowMA       = 0;
  m_nextRowMA   = 0;
  m_lineMA      = 0;
  m_hdisp       = true;
  m_vdisp       = true;
  m_hsync       = false;
  m_hsyncCount  = 0;
  m_vsync       = false;
  m_vsyncCount  = 0;
  m_vsyncDone   = false;
  m_pen         = 0;
  memset(m_ink, 20, sizeof(m_ink));   // black
  m_RMR         = 0;
  m_mode        = 0;
  m_R52         = 0;
  m_vsyncDelay  = 0;
  m_irq         = false;
  m_hpos        = 0;
  m_vpos        = 0;
  m_line        = nullptr;
  m_data        = nullptr;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// registers


void AmstradCPCVideo::setInk(int pen, int color)
{
  if (m_ink[pen] == color)
    return;
  m_ink[pen] = color;
  if (!m_line)
    return;
  int column = m_hpos - FIRST_COLUMN;
  if (column <= 0)
    m_line->ink[pen] = color;
  else if (column < Columns && m_back->eventCount < MaxEvents) {
    m_back->event[m_back->eventCount++] = { (uint8_t) column, (uint8_t) pen, (uint8_t) color };
    ++m_line->eventCount;
  }
}


void AmstradCPCVideo::writeGateArray(uint8_t value)
{
  switch (value >> 6) {
    case 0:
      m_pen = (value & 0x10) ? BorderPen : (value & 0x0f);
      break;
    case 1:
      setInk(m_pen, value & 0x1f);
      break;
    case 2:
      m_RMR = value & 0x1f;
      if (value & 0x10) {
        m_R52 = 0;
        m_irq = false;
      }
      break;
    default:
      break;     // RAM configuration: only on the CPC 6128
  }
}


void AmstradCPCVideo::writeCRTC(int port, uint8_t value)
{
  if (port == 0)
    m_regIndex = value & 0x1f;
  else if (port == 1 && m_regIndex < 16) {
    m_reg[m_regIndex] = value & CRTCMask[m_regIndex];
    if (m_regIndex == 7 && m_vcc == m_reg[7] && !m_vsync && !m_vsyncDone)
      startVSync();
  }
}


uint8_t AmstradCPCVideo::readCRTC(int port) const
{
  if (port == 2 && m_type == 1)
    return m_vdisp ? 0x00 : 0x20;             // status register: vertical blanking
  if (port == 3) {
    if (m_regIndex >= (m_type == 0 ? 12 : 14) && m_regIndex < 18)
      return m_reg[m_regIndex];
    return m_type == 1 && m_regIndex == 31 ? 0xff : 0x00;
  }
  return 0xff;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// monitor


// the lines from "from" receive no picture
void AmstradCPCVideo::clearLines(int from)
{
  for (int i = from; i < Lines; ++i) {
    auto & l = m_back->line[i];
    memset(&l, 0, sizeof(l));
    memset(l.ink, Black, sizeof(l.ink));
  }
}


void AmstradCPCVideo::monitorNewFrame()
{
  bool captured = m_skipLeft == 0;
  m_skipLeft = captured ? m_frameSkip : (m_frameSkip ? m_skipLeft - 1 : 0);
  if (m_back && captured) {
    // lines not reached
    clearLines(m_vpos < FIRST_LINE ? 0 : m_vpos - FIRST_LINE + 1);
    if (m_frames[1]) {
      auto t  = m_front;
      m_front = m_back;
      m_back  = t;
    }
    m_back->eventCount = 0;
  }
  m_frameCount = m_frameCount + 1;
  m_vpos = 0;
  m_line = nullptr;
}


void AmstradCPCVideo::monitorNewLine()
{
  m_hpos = 0;
  if (++m_vpos >= MAX_VPOS)
    monitorNewFrame();
  int row = m_vpos - FIRST_LINE;
  if (row < 0 || row >= Lines || !m_back || m_skipLeft) {
    m_line = nullptr;
    return;
  }
  m_line = m_back->line + row;
  m_data = m_back->data[row];
  m_line->shown[0]   = 0;
  m_line->shown[1]   = 0;
  m_line->firstEvent = m_back->eventCount;
  m_line->eventCount = 0;
  m_line->mode       = m_mode;
  memcpy(m_line->ink, m_ink, sizeof(m_ink));
}


// "count" characters of video memory from the current position
void AmstradCPCVideo::capture(int count)
{
  int column = m_hpos - FIRST_COLUMN;
  int ma     = m_lineMA + m_hcc;
  if (column < 0) {
    count += column;
    ma    -= column;
    column = 0;
  }
  if (column + count > Columns)
    count = Columns - column;
  if (count <= 0)
    return;

  uint64_t bits = ((1ULL << count) - 1) << column;
  m_line->shown[0] |= (uint32_t) bits;
  m_line->shown[1] |= (uint32_t) (bits >> 32);

  auto dst = m_data + column;
  int  ra  = (m_ra & 7) << 10;
  while (count > 0) {
    // the address wraps inside a block of 2 KB
    int offset = ma & 0x3ff;
    int n      = 0x400 - offset;
    if (n > count)
      n = count;
    auto src = (uint16_t const *) m_bank[(ma >> 12) & 3] + ra + offset;
    for (int i = 0; i < n; ++i)
      dst[i] = src[i];
    dst   += n;
    ma    += n;
    count -= n;
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// timing


void AmstradCPCVideo::startVSync()
{
  m_vsync      = true;
  m_vsyncDone  = true;
  m_vsyncCount = 0;
  m_vsyncDelay = 2;
  if (m_vpos >= MIN_VPOS)
    monitorNewFrame();
}


// a new line of the CRTC begins: comparisons of the row counter
void AmstradCPCVideo::rowChecks()
{
  if (m_vcc == m_reg[6])
    m_vdisp = false;
  if (m_vcc == m_reg[7]) {
    if (!m_vsync && !m_vsyncDone && m_ra == 0)
      startVSync();
  } else
    m_vsyncDone = false;
}


void AmstradCPCVideo::lineEnd()
{
  m_hcc = 0;

  if (m_vsync) {
    int width = m_type == 0 ? m_reg[3] >> 4 : 0;
    if (++m_vsyncCount >= (width ? width : 16))
      m_vsync = false;
  }

  bool newFrame = false;
  if (m_adjusting) {
    m_ra = (m_ra + 1) & 31;
    newFrame = ++m_adjustCount >= m_reg[5];
  } else if (m_ra == m_reg[9]) {
    m_ra    = 0;
    m_rowMA = m_nextRowMA;
    if (m_vcc == m_reg[4]) {
      if (m_reg[5]) {
        m_adjusting   = true;
        m_adjustCount = 0;
        m_vcc         = (m_vcc + 1) & 0x7f;
      } else
        newFrame = true;
    } else
      m_vcc = (m_vcc + 1) & 0x7f;
  } else
    m_ra = (m_ra + 1) & 31;

  if (newFrame) {
    m_adjusting = false;
    m_vcc       = 0;
    m_ra        = 0;
    m_vdisp     = true;
    m_rowMA     = m_nextRowMA = ((m_reg[12] & 0x3f) << 8) | m_reg[13];
  } else if (m_type == 1 && m_vcc == 0)
    m_rowMA     = m_nextRowMA = ((m_reg[12] & 0x3f) << 8) | m_reg[13];

  m_lineMA = m_rowMA;
  m_hdisp  = true;
  rowChecks();
}


// comparisons of the horizontal counter, at the start of each character
void AmstradCPCVideo::charStart()
{
  if (m_hcc == m_reg[1]) {
    m_hdisp = false;
    if (m_ra == m_reg[9])
      m_nextRowMA = m_lineMA + m_hcc;
  }
  if (m_hcc == m_reg[2] && !m_hsync && (m_reg[3] & 15)) {
    m_hsync      = true;
    m_hsyncCount = 0;
    if (m_hpos >= MIN_HPOS)
      monitorNewLine();
  }
}


void AmstradCPCVideo::hsyncEnd()
{
  m_hsync = false;
  ++m_R52;
  if (m_vsyncDelay && --m_vsyncDelay == 0) {
    if (m_R52 >= 32)
      m_irq = true;
    m_R52 = 0;
  } else if (m_R52 == 52) {
    m_R52 = 0;
    m_irq = true;
  }
}


void AmstradCPCVideo::run(int us)
{
  while (us > 0) {
    // characters without events
    int n = m_hcc <= m_reg[0] ? m_reg[0] + 1 - m_hcc : 256 - m_hcc;
    if (m_reg[1] > m_hcc && m_reg[1] - m_hcc < n)
      n = m_reg[1] - m_hcc;
    if (m_reg[2] > m_hcc && m_reg[2] - m_hcc < n)
      n = m_reg[2] - m_hcc;
    if (m_hsync) {
      int w = m_reg[3] & 15;
      int d = m_hsyncCount < 2 && w > 2 ? 2 - m_hsyncCount : w - m_hsyncCount;
      if (d < 1)
        d = 1;
      if (d < n)
        n = d;
    }
    if (MAX_HPOS - m_hpos < n)
      n = MAX_HPOS - m_hpos;
    if (us < n)
      n = us;

    // R8 = 3x: display disabled
    if (m_line && m_hdisp && m_vdisp && (m_type != 0 || (m_reg[8] & 0x30) != 0x30))
      capture(n);

    us     -= n;
    m_hcc  += n;
    m_hpos += n;
    if (m_hsync) {
      int before = m_hsyncCount;
      m_hsyncCount += n;
      if (before < 2 && m_hsyncCount >= 2) {
        // the Gate Array reads the mode during HSYNC
        m_mode = m_RMR & 3;
        if (m_line && m_hpos < FIRST_COLUMN)
          m_line->mode = m_mode;
      }
      if (m_hsyncCount >= (m_reg[3] & 15))
        hsyncEnd();
    }
    if (m_hpos >= MAX_HPOS)
      monitorNewLine();
    if (m_hcc == m_reg[0] + 1)
      lineEnd();
    else if (m_hcc > 255)
      m_hcc = 0;
    charStart();
  }
}


int AmstradCPCVideo::timeToInterrupt() const
{
  int w = m_reg[3] & 15;
  int n;
  if (m_hsync)
    n = w - m_hsyncCount;
  else if (m_reg[2] > m_hcc && m_reg[2] <= m_reg[0])
    n = m_reg[2] - m_hcc + w;
  else
    n = (m_hcc <= m_reg[0] ? m_reg[0] + 1 - m_hcc : 256 - m_hcc) + m_reg[2] + w;
  return n < 1 ? 1 : n > 64 ? 64 : n;
}



int AmstradCPCVideo::stableVSyncTime() const
{
  int lines;
  if (m_vsync) {
    int width = m_type == 0 ? m_reg[3] >> 4 : 0;
    lines = (width ? width : 16) - m_vsyncCount;
  } else if (m_adjusting)
    return 0;
  else {
    // the row of the VSYNC, or the last one of the frame
    int row = m_vcc < m_reg[7] ? m_reg[7] : m_reg[4];
    if (row > m_reg[4])
      row = m_reg[4];
    lines = (row - m_vcc) * (m_reg[9] + 1) - m_ra;
  }
  // the current line has already started
  return lines > 1 && m_hcc <= m_reg[0] ? (lines - 1) * (m_reg[0] + 1) : 0;
}



} // namespace fabgl
