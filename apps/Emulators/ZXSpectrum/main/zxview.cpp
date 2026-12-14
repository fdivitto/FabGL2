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


#include "zxview.h"

#if FABGL_DISPLAY16_IS_TFT

#include <string.h>


namespace zx {


ZXView::ZXView()
  : m_display(nullptr),
    m_mode(ViewMode::Large),
    m_task(nullptr),
    m_mutex(nullptr),
    m_enabled(false),
    m_reset(true),
    m_screen(nullptr),
    m_border(nullptr),
    m_flash(false),
    m_shownFlash(false)
{
}


void ZXView::begin(fabgl::TFT16Controller * display, ViewMode mode)
{
  m_display = display;
  for (int b = 0; b < 256; ++b) {
    // 1.5x: output pixel d shows Spectrum pixel d * 2 / 3 (pixels 0, 2, 4, 6 doubled)
    uint8_t n[12];
    for (int d = 0; d < 12; ++d)
      n[d] = (b & (0x80 >> (d * 2 / 3))) ? 0x0f : 0x00;
    for (int k = 0; k < 6; ++k)
      m_lut3[b][k] = (n[k * 2] << 4) | n[k * 2 + 1];
    for (int k = 0; k < 4; ++k)
      m_lut2[b][k] = ((b & (0x80 >> (k * 2))) ? 0xf0 : 0) | ((b & (0x40 >> (k * 2))) ? 0x0f : 0);
    for (int k = 0; k < 8; ++k)
      m_lut4[b][k] = (b & (0x80 >> k)) ? 0xff : 0x00;
  }
  m_viewW = fabgl::imin(display->getViewPortWidth(), MAX_VIEW_W) & ~1;
  m_viewH = fabgl::imin(display->getViewPortHeight(), MAX_VIEW_H);
  setMode(mode);
  m_mutex = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(taskFunc, "zxview", 3072, this, 5, &m_task, fabgl::CoreUsage::quietCore());
}


void ZXView::setMode(ViewMode mode)
{
  m_mode  = mode;
  // Large: 2x when the screen fits (FNK0115 640x480 view), else 1.5x (480x320)
  m_scale = mode == ViewMode::OneToOne ? 2 : (m_viewW >= 512 && m_viewH >= 384 ? 4 : 3);
  m_offX  = ((m_viewW - 256 * m_scale / 2) / 2) & ~1;
  m_offY  = (m_viewH - 192 * m_scale / 2) / 2;
  m_reset = true;
}


void ZXView::enable()
{
  for (int i = 0; i < 16; ++i) {
    int level = (i & 8) ? 255 : 215;
    m_display->setPaletteItem(i, RGB888((i & 2) ? level : 0, (i & 4) ? level : 0, (i & 1) ? level : 0));
  }
  m_reset   = true;
  m_enabled = true;
}


void ZXView::disable()
{
  xSemaphoreTake(m_mutex, portMAX_DELAY);
  m_enabled = false;
  xSemaphoreGive(m_mutex);
}


void ZXView::present(uint8_t const * screen, uint8_t const * border, bool flash)
{
  m_screen = screen;
  m_border = border;
  m_flash  = flash;
  if (m_task)
    xTaskNotifyGive(m_task);
}


void ZXView::taskFunc(void * arg)
{
  auto view = (ZXView *) arg;
  while (true) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    xSemaphoreTake(view->m_mutex, portMAX_DELAY);
    if (view->m_enabled && view->m_screen)
      view->update();
    xSemaphoreGive(view->m_mutex);
  }
}


// the border parts of a display row (the whole row above and below the screen)
void ZXView::paintBorderRow(int y, int color)
{
  uint8_t c = color * 0x11;
  uint8_t * row = m_display->getScanline(y);
  int screenH = 192 * m_scale / 2;
  if (y < m_offY || y >= m_offY + screenH)
    memset(row, c, m_viewW / 2);
  else {
    int screenW = 256 * m_scale / 2;
    memset(row, c, m_offX / 2);
    memset(row + (m_offX + screenW) / 2, c, (m_viewW - m_offX - screenW) / 2);
  }
}


void ZXView::paintCell(int cx, int cy, uint8_t const * screen, int attr, bool flash)
{
  int bright = (attr & 0x40) >> 3;
  int ink    = (attr & 7) | bright;
  int paper  = ((attr >> 3) & 7) | bright;
  if ((attr & 0x80) && flash) {
    int t = ink;
    ink   = paper;
    paper = t;
  }
  uint8_t inkB   = ink * 0x11;
  uint8_t paperB = paper * 0x11;
  int cellSize = 8 * m_scale / 2;     // 16, 12 or 8 output pixels
  int x0 = (m_offX + cx * cellSize) / 2;
  int y0 = m_offY + cy * cellSize;
  // bitmap address of the first line of the cell
  int base = ((cy & 0x18) << 8) | ((cy & 0x07) << 5) | cx;
  for (int d = 0; d < cellSize; ++d) {
    int r = d * 2 / m_scale;                     // Spectrum line inside the cell
    int b = screen[base + (r << 8)];
    uint8_t * dst = m_display->getScanline(y0 + d) + x0;
    if (m_scale == 4) {
      for (int k = 0; k < 8; ++k)
        dst[k] = (m_lut4[b][k] & inkB) | (~m_lut4[b][k] & paperB);
    } else if (m_scale == 3) {
      for (int k = 0; k < 6; ++k)
        dst[k] = (m_lut3[b][k] & inkB) | (~m_lut3[b][k] & paperB);
    } else {
      for (int k = 0; k < 4; ++k)
        dst[k] = (m_lut2[b][k] & inkB) | (~m_lut2[b][k] & paperB);
    }
  }
}


void ZXView::update()
{
  uint8_t const * screen = m_screen;
  uint8_t const * border = m_border;
  bool flash  = m_flash;
  bool reset  = m_reset;
  m_reset = false;

  // border: display row -> Spectrum line
  int dirtyTop = m_viewH, dirtyBottom = -1;
  for (int y = 0; y < m_viewH; ++y) {
    int line = BORDER_TOP + ((y - m_offY) * 2 - (y < m_offY ? m_scale - 1 : 0)) / m_scale;
    line = line < 0 ? 0 : (line >= DISPLAY_LINES ? DISPLAY_LINES - 1 : line);
    int color = border ? (border[line] & 7) : 0;
    if (reset || color != m_shownRow[y]) {
      m_shownRow[y] = color;
      paintBorderRow(y, color);
      if (y < dirtyTop)
        dirtyTop = y;
      dirtyBottom = y;
    }
  }
  if (dirtyBottom >= 0)
    m_display->markDirty(Rect(0, dirtyTop, m_viewW - 1, dirtyBottom));

  // character cells
  bool flashChanged = flash != m_shownFlash;
  m_shownFlash = flash;
  int cellSize = 8 * m_scale / 2;
  for (int cy = 0; cy < 24; ++cy) {
    int minX = 32, maxX = -1;
    int base = ((cy & 0x18) << 8) | ((cy & 0x07) << 5);
    for (int cx = 0; cx < 32; ++cx) {
      int attrOff = 6144 + cy * 32 + cx;
      int attr = screen[attrOff];
      bool changed = reset || attr != m_shown[attrOff] || (flashChanged && (attr & 0x80));
      for (int r = 0; r < 8 && !changed; ++r)
        changed = screen[base + cx + (r << 8)] != m_shown[base + cx + (r << 8)];
      if (!changed)
        continue;
      m_shown[attrOff] = attr;
      for (int r = 0; r < 8; ++r)
        m_shown[base + cx + (r << 8)] = screen[base + cx + (r << 8)];
      paintCell(cx, cy, m_shown, attr, flash);
      if (cx < minX)
        minX = cx;
      maxX = cx;
    }
    if (maxX >= 0) {
      int y0 = m_offY + cy * cellSize;
      m_display->markDirty(Rect(m_offX + minX * cellSize, y0, m_offX + (maxX + 1) * cellSize - 1, y0 + cellSize - 1));
    }
  }
}


}   // namespace zx


#endif  // FABGL_DISPLAY16_IS_TFT
