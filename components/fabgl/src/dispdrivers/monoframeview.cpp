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


#include "fabglconf.h"

#if FABGL_HAS_TFT

#include <string.h>
#include <stdlib.h>

#include "esp_heap_caps.h"

#include "fabutils.h"
#include "dispdrivers/monoframeview.h"


#pragma GCC optimize ("O2")


namespace fabgl {


static int gcd(int a, int b)
{
  while (b) {
    int t = a % b;
    a = b;
    b = t;
  }
  return a;
}


static void * allocInternal(size_t size)
{
  void * p = heap_caps_malloc(size, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  return p ? p : heap_caps_malloc(size, MALLOC_CAP_8BIT);
}


MonoFrameView::MonoFrameView()
  : m_display(nullptr),
    m_enabled(false),
    m_reset(true),
    m_task(nullptr),
    m_mutex(nullptr),
    m_frame(nullptr),
    m_focusX(-1),
    m_focusY(-1),
    m_shown(nullptr),
    m_changed(nullptr),
    m_fitX(nullptr),
    m_fitWX(nullptr),
    m_fitY(nullptr),
    m_fitWY(nullptr),
    m_panX(0),
    m_panY(0)
{
  for (int i = 0; i < HCACHE; ++i)
    m_hRows[i] = nullptr;
}


MonoFrameView::~MonoFrameView()
{
  if (m_task) {
    disable();
    vTaskDelete(m_task);
  }
  if (m_mutex)
    vSemaphoreDelete(m_mutex);
  free(m_shown);
  free(m_changed);
  free(m_fitX);
  free(m_fitWX);
  free(m_fitY);
  free(m_fitWY);
  for (int i = 0; i < HCACHE; ++i)
    free(m_hRows[i]);
}


bool MonoFrameView::begin(TFT16Controller * display, int width, int height, bool setBitIsBlack, MonoFrameViewMode mode)
{
  m_display       = display;
  m_srcW          = width & ~7;
  m_srcH          = height;
  m_rowBytes      = m_srcW / 8;
  m_dstW          = display->getViewPortWidth();
  m_dstH          = display->getViewPortHeight();
  m_setBitIsBlack = setBitIsBlack;
  m_mode          = mode;
  m_canFit        = m_srcW >= m_dstW && m_srcW < 2 * m_dstW && m_srcH >= m_dstH && m_srcH < 2 * m_dstH;

  m_shown   = (uint8_t *) allocInternal(m_rowBytes * m_srcH);
  m_changed = (bool *) allocInternal(m_srcH);
  if (!m_shown || !m_changed)
    return false;
  if (m_canFit) {
    m_fitX  = (uint16_t *) allocInternal(m_dstW * sizeof(uint16_t));
    m_fitWX = (uint8_t (*)[3]) allocInternal(m_dstW * 3);
    m_fitY  = (uint16_t *) allocInternal(m_dstH * sizeof(uint16_t));
    m_fitWY = (uint16_t (*)[3]) allocInternal(m_dstH * 3 * sizeof(uint16_t));
    for (int i = 0; i < HCACHE; ++i)
      m_hRows[i] = (uint16_t *) allocInternal(m_dstW * sizeof(uint16_t));
    if (!m_fitX || !m_fitWX || !m_fitY || !m_fitWY || !m_hRows[HCACHE - 1])
      return false;
  }
  initTables();

  m_mutex = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(taskFunc, "monoview", 3072, this, 5, &m_task, CoreUsage::quietCore() >= 0 ? CoreUsage::quietCore() : 0);
  return true;
}


void MonoFrameView::initTables()
{
  if (m_canFit) {
    // horizontal: a source column = dstW / g units, an output column = srcW / g units
    int g  = gcd(m_srcW, m_dstW);
    int us = m_dstW / g;
    m_unitsX = m_srcW / g;
    // weights must fit 8 bits: reduce the precision when needed
    int div = 1;
    while (us / div > 255)
      ++div;
    for (int x = 0; x < m_dstW; ++x) {
      int a  = x * m_unitsX;
      int b  = a + m_unitsX;
      int s0 = a / us;
      m_fitX[x] = s0;
      for (int i = 0; i < 3; ++i) {
        int s = s0 + i;
        int w = imin(b, (s + 1) * us) - imax(a, s * us);
        m_fitWX[x][i] = (s < m_srcW && w > 0) ? w / div : 0;
      }
    }
    m_unitsX /= div;
    // vertical: a source row = dstH / g units, an output row = srcH / g units
    g  = gcd(m_srcH, m_dstH);
    us = m_dstH / g;
    m_unitsY = m_srcH / g;
    for (int y = 0; y < m_dstH; ++y) {
      int a  = y * m_unitsY;
      int b  = a + m_unitsY;
      int r0 = a / us;
      m_fitY[y] = r0;
      for (int i = 0; i < 3; ++i) {
        int r = r0 + i;
        int w = imin(b, (r + 1) * us) - imax(a, r * us);
        m_fitWY[y][i] = (r < m_srcH && w > 0) ? w : 0;
      }
    }
  }
  // OneToOne: black = palette index 0, white = 15. Left pixel in the high nibble
  for (int v = 0; v < 256; ++v) {
    int bv = m_setBitIsBlack ? v : (v ^ 0xff);
    uint8_t b[4];
    for (int k = 0; k < 4; ++k) {
      int p0 = (bv & (0x80 >> (2 * k))) ? 0 : 15;
      int p1 = (bv & (0x40 >> (2 * k))) ? 0 : 15;
      b[k] = (p0 << 4) | p1;
    }
    memcpy(&m_byteToPixels[v], b, 4);
  }
  // a frame smaller than the display is centered (horizontally on 8 pixel boundaries)
  m_offX = m_srcW < m_dstW ? ((m_dstW - m_srcW) / 2) & ~7 : 0;
  m_offY = m_srcH < m_dstH ? (m_dstH - m_srcH) / 2 : 0;
}


void MonoFrameView::setMode(MonoFrameViewMode mode)
{
  m_mode  = mode;
  m_reset = true;
}


void MonoFrameView::present(uint8_t const * frame, int focusX, int focusY)
{
  m_frame  = frame;
  m_focusX = focusX;
  m_focusY = focusY;
  if (m_task)
    xTaskNotifyGive(m_task);
}


void MonoFrameView::enable()
{
  for (int i = 0; i < 16; ++i)
    m_display->setPaletteItem(i, RGB888(i * 17, i * 17, i * 17));
  m_reset   = true;
  m_enabled = true;
}


void MonoFrameView::disable()
{
  xSemaphoreTake(m_mutex, portMAX_DELAY);
  m_enabled = false;
  xSemaphoreGive(m_mutex);
}


void MonoFrameView::taskFunc(void * arg)
{
  auto view = (MonoFrameView *) arg;
  while (true) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    xSemaphoreTake(view->m_mutex, portMAX_DELAY);
    if (view->m_enabled && view->m_frame)
      view->update();
    xSemaphoreGive(view->m_mutex);
  }
}


// coverage of the black pixels (0..m_unitsX) of each output column for the source row r
uint16_t const * MonoFrameView::hFilteredRow(int r)
{
  int slot = r % HCACHE;
  uint16_t * dst = m_hRows[slot];
  if (m_hRowTag[slot] != r) {
    m_hRowTag[slot] = r;
    uint8_t const * src = m_shown + r * m_rowBytes;
    uint8_t inv = m_setBitIsBlack ? 0 : 0xff;
    for (int x = 0; x < m_dstW; ++x) {
      int s = m_fitX[x];
      int c = 0;
      for (int i = 0; i < 3; ++i) {
        int w = m_fitWX[x][i];
        if (w) {
          int si = s + i;
          c += (((src[si >> 3] ^ inv) >> (7 - (si & 7))) & 1) * w;
        }
      }
      dst[x] = c;
    }
  }
  return dst;
}


void MonoFrameView::convertFitRow(int y)
{
  int scale = m_unitsX * m_unitsY;
  uint16_t const * h[3];
  int w[3];
  int n = 0;
  for (int i = 0; i < 3; ++i)
    if (m_fitWY[y][i]) {
      h[n] = hFilteredRow(m_fitY[y] + i);
      w[n] = m_fitWY[y][i];
      ++n;
    }
  uint8_t * dst = m_display->getScanline(y);
  for (int x = 0; x < m_dstW; x += 2) {
    int c0 = 0, c1 = 0;
    for (int i = 0; i < n; ++i) {
      c0 += h[i][x] * w[i];
      if (x + 1 < m_dstW)
        c1 += h[i][x + 1] * w[i];
    }
    int g0 = 15 - (c0 * 15 + scale / 2) / scale;
    int g1 = 15 - (c1 * 15 + scale / 2) / scale;
    dst[x >> 1] = (g0 << 4) | g1;
  }
}


void MonoFrameView::convertOneToOneRow(int y)
{
  int sy = y - m_offY + m_panY;
  uint8_t const * src = m_shown + sy * m_rowBytes + m_panX;
  uint8_t * dst = m_display->getScanline(y) + m_offX / 2;
  int bytes = imin(m_srcW, m_dstW) / 8;
  for (int i = 0; i < bytes; ++i, dst += 4)
    memcpy(dst, &m_byteToPixels[src[i]], 4);
}


// moves the OneToOne window when the point of interest gets near its borders. Returns true when it moved
bool MonoFrameView::updatePan()
{
  constexpr int MARGIN = 32;
  int fx = m_focusX, fy = m_focusY;
  if (fx < 0 || fy < 0)
    return false;
  fx = tclamp(fx, 0, m_srcW - 1);
  fy = tclamp(fy, 0, m_srcH - 1);
  int px = m_panX, py = m_panY;
  if (m_srcW > m_dstW) {
    if (fx < m_panX * 8 + MARGIN)
      px = (fx - MARGIN) / 8;
    else if (fx >= m_panX * 8 + m_dstW - MARGIN)
      px = (fx - (m_dstW - MARGIN) + 8) / 8;
    px = tclamp(px, 0, (m_srcW - m_dstW) / 8);
  }
  if (m_srcH > m_dstH) {
    if (fy < m_panY + MARGIN)
      py = fy - MARGIN;
    else if (fy >= m_panY + m_dstH - MARGIN)
      py = fy - (m_dstH - MARGIN) + 1;
    py = tclamp(py, 0, m_srcH - m_dstH);
  }
  bool moved = px != m_panX || py != m_panY;
  m_panX = px;
  m_panY = py;
  return moved;
}


void MonoFrameView::markRows(int y1, int y2)
{
  if (y1 <= y2)
    m_display->markDirty(Rect(0, y1, m_dstW - 1, y2));
}


void MonoFrameView::update()
{
  bool all = m_reset;
  m_reset = false;

  // compare and copy the changed lines (the frame may be written meanwhile: compare a copy)
  uint8_t const * frame = m_frame;
  bool any = all;
  uint32_t line[64];   // up to 2048 pixels per row
  int rowBytes = imin(m_rowBytes, (int) sizeof(line));
  for (int r = 0; r < m_srcH; ++r) {
    memcpy(line, frame + r * m_rowBytes, rowBytes);
    uint8_t * shown = m_shown + r * m_rowBytes;
    m_changed[r] = all || memcmp(line, shown, rowBytes) != 0;
    if (m_changed[r]) {
      memcpy(shown, line, rowBytes);
      any = true;
    }
  }

  bool fit = m_mode == MonoFrameViewMode::Fit && m_canFit;

  if (!fit) {
    if (updatePan())
      all = any = true;
    if (!any)
      return;
    int y1 = m_offY;
    int y2 = m_offY + imin(m_srcH, m_dstH);
    if (all && (m_offX || m_offY || m_srcW < m_dstW)) {
      // background around a small frame: white
      for (int y = 0; y < m_dstH; ++y)
        memset(m_display->getScanline(y), 0xff, (m_dstW + 1) / 2);
      markRows(0, m_dstH - 1);
    }
    int runStart = -1;
    for (int y = y1; y < y2; ++y) {
      if (all || m_changed[y - m_offY + m_panY]) {
        convertOneToOneRow(y);
        if (runStart < 0)
          runStart = y;
      } else if (runStart >= 0) {
        markRows(runStart, y - 1);
        runStart = -1;
      }
    }
    if (runStart >= 0)
      markRows(runStart, y2 - 1);
  } else {
    if (!any)
      return;
    for (int i = 0; i < HCACHE; ++i)
      m_hRowTag[i] = -1;
    int runStart = -1;
    for (int y = 0; y < m_dstH; ++y) {
      int r = m_fitY[y];
      bool changed = m_changed[r] || (m_fitWY[y][1] && m_changed[r + 1]) || (m_fitWY[y][2] && m_changed[r + 2]);
      if (changed) {
        convertFitRow(y);
        if (runStart < 0)
          runStart = y;
      } else if (runStart >= 0) {
        markRows(runStart, y - 1);
        runStart = -1;
      }
    }
    if (runStart >= 0)
      markRows(runStart, m_dstH - 1);
  }
}


} // namespace fabgl

#endif  // FABGL_HAS_TFT
