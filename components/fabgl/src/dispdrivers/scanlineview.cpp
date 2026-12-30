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

#if FABGL_HAS_TFT && !FABGL_HAS_VGA

#include <string.h>

#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

#include "scanlineview.h"


#pragma GCC optimize ("O2")


namespace fabgl {


static const char * TAG = "ScanlineView";

static constexpr int TASK_STACK_SIZE = 3072;
static constexpr int TASK_PRIORITY   = 4;     // below the TFT render task (5): the changed rows are sent promptly


ScanlineView::ScanlineView()
  : m_display(nullptr),
    m_callback(nullptr),
    m_callbackArg(nullptr),
    m_linesPerCall(1),
    m_srcW(0),
    m_srcH(0),
    m_dispW(0),
    m_dispH(0),
    m_areaX(0),
    m_areaY(0),
    m_areaW(-1),
    m_areaH(-1),
    m_format(Format::RGB565),
    m_frameW(0),
    m_frameH(0),
    m_frameMem(nullptr),
    m_frameRows(nullptr),
    m_mappingChanged(true),
    m_scaling(Scaling::Integer),
    m_outX(0),
    m_outY(0),
    m_outW(0),
    m_outH(0),
    m_scaleX(1),
    m_scaleY(1),
    m_colTaps(nullptr),
    m_rowTaps(nullptr),
    m_rowLast(nullptr),
    m_nextRow(0),
    m_areaRect(),
    m_lineBuf(nullptr),
    m_lineHash(nullptr),
    m_ringChanged(),
    m_hsum(nullptr),
    m_forceAll(true),
    m_task(nullptr),
    m_mutex(nullptr),
    m_running(false),
    m_framePeriodUS(1000000 / 30),
    m_frames(0),
    m_startTime(0)
{
  // packed channels: R in bits 0..9, G in bits 10..19, B in bits 20..29, each 0..3
  for (int i = 0; i < 64; ++i)
    m_packed[i] = (i & 3) | (((i >> 2) & 3) << 10) | (((i >> 4) & 3) << 20);
  // a channel after the two passes of the box filter is 0..3 * WEIGHTSUM * WEIGHTSUM
  constexpr int MAXV = 3 * WEIGHTSUM * WEIGHTSUM;
  for (int v = 0; v <= MAXV; ++v) {
    m_level2[v] = (v * 3  + MAXV / 2) / MAXV;
    m_level5[v] = (v * 31 + MAXV / 2) / MAXV;
    m_level6[v] = (v * 63 + MAXV / 2) / MAXV;
  }
  m_mutex     = xSemaphoreCreateMutex();
  m_startTime = esp_timer_get_time();
}


ScanlineView::~ScanlineView()
{
  end(false);
  if (m_task)
    vTaskDelete(m_task);
  freeBuffers();
  if (m_frameMem) {
    heap_caps_free(m_frameMem);
    heap_caps_free(m_frameRows);
  }
  vSemaphoreDelete(m_mutex);
}


void ScanlineView::setDisplay(TFTBaseController * display)
{
  m_display = display;
}


void ScanlineView::setDrawScanlineCallback(DrawScanlineCallback drawScanlineCallback, void * arg)
{
  xSemaphoreTake(m_mutex, portMAX_DELAY);
  m_callback    = drawScanlineCallback;
  m_callbackArg = arg;
  xSemaphoreGive(m_mutex);
}


void ScanlineView::setScanlinesPerCallBack(int value)
{
  xSemaphoreTake(m_mutex, portMAX_DELAY);
  m_linesPerCall   = imax(1, imin(value, 16));
  m_mappingChanged = true;
  freeBuffers();
  xSemaphoreGive(m_mutex);
}


void ScanlineView::setResolution(int width, int height, int displayWidth, int displayHeight)
{
  xSemaphoreTake(m_mutex, portMAX_DELAY);
  freeBuffers();
  m_srcW  = width;
  m_srcH  = height;
  m_dispW = displayWidth  > 0 ? displayWidth  : width;
  m_dispH = displayHeight > 0 ? displayHeight : height;
  m_areaX = m_areaY = 0;
  m_areaW = m_areaH = -1;
  m_mappingChanged = true;
  xSemaphoreGive(m_mutex);
}


void ScanlineView::setActiveArea(int x, int y, int width, int height)
{
  if (x != m_areaX || y != m_areaY || width != m_areaW || height != m_areaH) {
    xSemaphoreTake(m_mutex, portMAX_DELAY);
    m_areaX = x;
    m_areaY = y;
    m_areaW = width;
    m_areaH = height;
    m_mappingChanged = true;
    xSemaphoreGive(m_mutex);
  }
}


bool ScanlineView::VSync()
{
  return (esp_timer_get_time() - m_startTime) % 16683 >= 15400;
}


void ScanlineView::freeBuffers()
{
  heap_caps_free(m_lineBuf);
  heap_caps_free(m_lineHash);
  heap_caps_free(m_colTaps);
  heap_caps_free(m_rowTaps);
  heap_caps_free(m_rowLast);
  heap_caps_free(m_hsum);
  m_lineBuf  = nullptr;
  m_lineHash = nullptr;
  m_colTaps  = nullptr;
  m_rowTaps  = nullptr;
  m_rowLast  = nullptr;
  m_hsum     = nullptr;
}


// the frame has the size of the viewport of the display. RGB panels read it continuously: 8 bits per pixel halve
// the PSRAM traffic. SPI panels send only the changed rows: 16 bits per pixel keep the colors of the box filter
void ScanlineView::allocateFrame()
{
  int w = m_display->getViewPortWidth();
  int h = m_display->getViewPortHeight();
  Format format = m_display->isRGBPanel() ? Format::RGB222 : Format::RGB565;
  if (m_frameMem && w == m_frameW && h == m_frameH && format == m_format)
    return;
  if (m_frameMem) {
    heap_caps_free(m_frameMem);
    heap_caps_free(m_frameRows);
  }
  m_format = format;
  m_frameW = w;
  m_frameH = h;
  int rowBytes = w * (m_format == Format::RGB222 ? 1 : 2);
  m_frameMem  = (uint8_t *) heap_caps_malloc(rowBytes * h, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  if (!m_frameMem)
    m_frameMem = (uint8_t *) heap_caps_malloc(rowBytes * h, MALLOC_CAP_8BIT);
  m_frameRows = (uint8_t * *) heap_caps_malloc(sizeof(uint8_t *) * h, MALLOC_CAP_32BIT | MALLOC_CAP_INTERNAL);
  for (int y = 0; y < h; ++y)
    m_frameRows[y] = m_frameMem + y * rowBytes;
  memset(m_frameMem, 0, rowBytes * h);

  bool bigEndian = m_display->RGB565BigEndian();
  for (int i = 0; i < 64; ++i) {
    int r = (i & 3) * 31 / 3, g = ((i >> 2) & 3) * 63 / 3, b = ((i >> 4) & 3) * 31 / 3;
    uint16_t c = (r << 11) | (g << 5) | b;
    m_RGB565[i] = bigEndian ? (uint16_t) ((c >> 8) | (c << 8)) : c;
  }
  ESP_LOGI(TAG, "frame %dx%d, %d bits per pixel", w, h, rowBytes / w * 8);
}


// box filter taps: output item o covers [o * srcSize, (o + 1) * srcSize) in units of 1 / count of a source item
void ScanlineView::computeTaps(Taps * taps, int count, int srcStart, int srcSize, int srcTotalSize)
{
  for (int o = 0; o < count; ++o) {
    auto & t = taps[o];
    memset(&t, 0, sizeof(Taps));
    int start = o * srcSize, end = (o + 1) * srcSize;
    int first = start / count, last = (end - 1) / count;
    int n = last - first + 1;
    int weights[MAXTAPS] = { };
    int idx[MAXTAPS] = { };
    if (n <= MAXTAPS) {
      for (int i = 0; i < n; ++i) {
        int s = first + i;
        idx[i]     = s;
        weights[i] = imin(end, (s + 1) * count) - imax(start, s * count);
      }
    } else {
      // reduction more than MAXTAPS:1, equal weights on items spread over the span
      for (int i = 0; i < MAXTAPS; ++i) {
        idx[i]     = first + (n * (2 * i + 1)) / (2 * MAXTAPS);
        weights[i] = 1;
      }
      n = MAXTAPS;
    }
    int total = 0;
    for (int i = 0; i < n; ++i)
      total += weights[i];
    // weights scaled to WEIGHTSUM (rounded, the error goes to the largest)
    int sum = 0, largest = 0;
    for (int i = 0; i < n; ++i) {
      int w = (weights[i] * WEIGHTSUM * 2 + total) / (total * 2);
      t.weight[i] = w;
      sum += w;
      if (weights[i] > weights[largest])
        largest = i;
    }
    t.weight[largest] += WEIGHTSUM - sum;
    for (int i = 0; i < n; ++i)
      t.index[i] = imin(srcStart + idx[i], srcTotalSize - 1);
  }
}


// output rectangle and scaling from the active area, its display size and the frame size
void ScanlineView::setupMapping()
{
  m_mappingChanged = false;
  freeBuffers();

  int areaX = imax(0, imin(m_areaX, m_srcW - 1));
  int areaY = imax(0, imin(m_areaY, m_srcH - 1));
  int areaW = m_areaW < 0 ? m_srcW - areaX : imin(m_areaW, m_srcW - areaX);
  int areaH = m_areaH < 0 ? m_srcH - areaY : imin(m_areaH, m_srcH - areaY);
  int dispW = m_dispW * areaW / m_srcW;
  int dispH = m_dispH * areaH / m_srcH;

  if (dispW <= m_frameW && dispH <= m_frameH && dispW % areaW == 0 && dispH % areaH == 0) {
    // the display size fits: repeated pixels
    m_scaling = Scaling::Integer;
    m_scaleX  = dispW / areaW;
    m_scaleY  = dispH / areaH;
  } else if (areaW <= m_frameW && areaH <= m_frameH) {
    // the source fits: 1:1
    m_scaling = Scaling::Integer;
    m_scaleX  = m_scaleY = 1;
  } else
    m_scaling = Scaling::Box;

  if (m_scaling == Scaling::Integer) {
    m_outW = areaW * m_scaleX;
    m_outH = areaH * m_scaleY;
  } else if (dispW * m_frameH <= m_frameW * dispH) {
    // limited by the height
    m_outH = m_frameH;
    m_outW = imin(m_frameW, (dispW * m_frameH + dispH / 2) / dispH);
  } else {
    m_outW = m_frameW;
    m_outH = imin(m_frameH, (dispH * m_frameW + dispW / 2) / dispW);
  }
  m_outX = ((m_frameW - m_outW) / 2) & ~1;
  m_outY = (m_frameH - m_outH) / 2;

  // source lines: the ring of the box filter, or the lines of one call
  int lines = m_scaling == Scaling::Box ? RINGLINES : m_linesPerCall;
  // internal RAM when available (faster), else PSRAM
  auto alloc = [](size_t size) {
    void * p = heap_caps_malloc(size, MALLOC_CAP_32BIT | MALLOC_CAP_INTERNAL);
    return p ? p : heap_caps_malloc(size, MALLOC_CAP_32BIT | MALLOC_CAP_SPIRAM);
  };
  m_lineBuf  = (uint8_t *) alloc(m_srcW * lines);
  m_lineHash = (uint32_t *) alloc(m_srcH * sizeof(uint32_t));
  bool ok = m_lineBuf && m_lineHash;
  if (ok)
    memset(m_lineHash, 0, m_srcH * sizeof(uint32_t));

  if (ok && m_scaling == Scaling::Box) {
    m_colTaps = (Taps *) alloc(sizeof(Taps) * m_outW);
    m_rowTaps = (Taps *) alloc(sizeof(Taps) * m_outH);
    m_rowLast = (int16_t *) alloc(sizeof(int16_t) * m_outH);
    m_hsum    = (uint32_t *) alloc(sizeof(uint32_t) * m_outW * MAXTAPS);
    ok = m_colTaps && m_rowTaps && m_rowLast && m_hsum;
  }
  if (!ok) {
    // out of memory: nothing is shown, retried at the next mapping change
    freeBuffers();
    ESP_LOGE(TAG, "not enough memory for %dx%d", m_srcW, m_srcH);
    return;
  }

  if (m_scaling == Scaling::Box) {
    computeTaps(m_colTaps, m_outW, areaX, areaW, m_srcW);
    computeTaps(m_rowTaps, m_outH, areaY, areaH, m_srcH);
    for (int x = 0; x < m_outW; ++x)
      for (int i = 0; i < MAXTAPS; ++i)
        m_colTaps[x].index[i] ^= 2;   // DMA byte order of the raw pixels
    for (auto & v : m_hsumValid)
      v = false;
    for (int y = 0; y < m_outH; ++y) {
      int last = 0;
      for (int i = 0; i < MAXTAPS; ++i)
        if (m_rowTaps[y].weight[i])
          last = imax(last, m_rowTaps[y].index[i]);
      m_rowLast[y] = last;
    }
  }

  m_areaRect[0] = areaX;
  m_areaRect[1] = areaY;
  m_areaRect[2] = areaW;
  m_areaRect[3] = areaH;

  m_forceAll = true;
  clearFrame();
  ESP_LOGI(TAG, "source %dx%d, area %d,%d %dx%d -> %s %dx%d at %d,%d", m_srcW, m_srcH, areaX, areaY, areaW, areaH,
           m_scaling == Scaling::Box ? "box filter" : "repeated", m_outW, m_outH, m_outX, m_outY);
}


void ScanlineView::clearFrame()
{
  if (m_frameMem) {
    memset(m_frameMem, 0, m_frameH * m_frameW * (m_format == Format::RGB222 ? 1 : 2));
    markDirty(0, 0, m_frameW - 1, m_frameH - 1);
  }
}


void ScanlineView::markDirty(int x1, int y1, int x2, int y2)
{
  m_display->markDirty(Rect(x1, y1, x2, y2));
}


void IRAM_ATTR ScanlineView::convertRow8(void * context, uint8_t const * row, int x1, int x2, uint16_t * dest)
{
  auto view  = (ScanlineView *) context;
  auto lut   = view->m_RGB565;
  auto src   = row + x1;
  int  count = x2 - x1 + 1;
  // up to a 32 bit boundary
  for (; count > 0 && ((uintptr_t) src & 3); --count)
    *dest++ = lut[*src++ & 0x3f];
  // 4 pixels per (PSRAM) read
  auto src32 = (uint32_t const *) src;
  for (; count >= 4; count -= 4) {
    uint32_t w = *src32++;
    dest[0] = lut[w & 0x3f];
    dest[1] = lut[(w >> 8) & 0x3f];
    dest[2] = lut[(w >> 16) & 0x3f];
    dest[3] = lut[(w >> 24) & 0x3f];
    dest += 4;
  }
  src = (uint8_t const *) src32;
  for (; count > 0; --count)
    *dest++ = lut[*src++ & 0x3f];
}


void IRAM_ATTR ScanlineView::convertRow16(void * context, uint8_t const * row, int x1, int x2, uint16_t * dest)
{
  memcpy(dest, row + x1 * 2, (x2 - x1 + 1) * 2);
}


int ScanlineView::taskCore()
{
  return m_display && m_display->isRGBPanel() ? CoreUsage::busiestCore() : CoreUsage::quietCore();
}


void ScanlineView::run()
{
  if (!m_display || m_running)
    return;
  xSemaphoreTake(m_mutex, portMAX_DELAY);
  allocateFrame();
  m_mappingChanged = true;
  m_display->setExternalFrame(m_frameRows, m_format == Format::RGB222 ? convertRow8 : convertRow16, this);
  m_running = true;
  xSemaphoreGive(m_mutex);
  if (!m_task)
    xTaskCreatePinnedToCore(taskFunc, "ScanlineView", TASK_STACK_SIZE, this, TASK_PRIORITY, &m_task, taskCore());
  else
    xTaskNotifyGive(m_task);
}


void ScanlineView::end(bool blank)
{
  if (!m_running)
    return;
  m_running = false;
  // waits for the frame being rendered
  xSemaphoreTake(m_mutex, portMAX_DELAY);
  if (blank)
    clearFrame();
  xSemaphoreGive(m_mutex);
}


void ScanlineView::taskFunc(void * arg)
{
  auto view = (ScanlineView *) arg;
  while (true) {
    if (!view->m_running) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    int64_t t0 = esp_timer_get_time();
    xSemaphoreTake(view->m_mutex, portMAX_DELAY);
    if (view->m_running && view->m_callback && view->m_srcW > 0) {
      if (view->m_mappingChanged || !view->m_lineBuf)
        view->setupMapping();
      if (view->m_lineBuf)
        view->renderFrame();
      view->m_frames = view->m_frames + 1;
    }
    xSemaphoreGive(view->m_mutex);
    // the rest of the frame period, at least one tick
    int waitMS = imax(1, (int) (view->m_framePeriodUS - (esp_timer_get_time() - t0)) / 1000);
    vTaskDelay(imax(1, (int) pdMS_TO_TICKS(waitMS)));
  }
}


// true when the line differs from the previous frame
bool ScanlineView::lineChanged(int line, uint8_t const * pixels)
{
  auto words = (uint32_t const *) pixels;
  uint32_t h = 0x811c9dc5;
  for (int i = m_srcW / 4; i > 0; --i)
    h = (h ^ *words++) * 0x01000193;
  bool changed = h != m_lineHash[line] || m_forceAll;
  m_lineHash[line] = h;
  return changed;
}


void ScanlineView::renderFrame()
{
  int lpc = m_linesPerCall;
  m_nextRow = 0;
  for (int s = 0; s < m_srcH; s += lpc) {
    uint8_t * buf = m_scaling == Scaling::Box ? m_lineBuf + (s % RINGLINES) * m_srcW : m_lineBuf;
    m_callback(m_callbackArg, buf, s);
    int count = imin(lpc, m_srcH - s);
    for (int i = 0; i < count; ++i) {
      int line = s + i;
      auto pixels = buf + i * m_srcW;
      if (m_scaling == Scaling::Box) {
        m_ringChanged[line % RINGLINES] = lineChanged(line, pixels);
      } else if (line >= m_areaRect[1] && line < m_areaRect[1] + m_areaRect[3]) {
        integerLine(line, pixels, lineChanged(line, pixels));
      }
    }
    if (m_scaling == Scaling::Box)
      boxRows(s + count - 1);
  }
  m_forceAll = false;
}


// repeated pixels: writes the output rows of a source line
void ScanlineView::integerLine(int line, uint8_t const * pixels, bool changed)
{
  if (!changed)
    return;
  int areaX = m_areaRect[0], areaW = m_areaRect[2];
  int sx = m_scaleX, sy = m_scaleY;
  int y  = m_outY + (line - m_areaRect[1]) * sy;
  int x1 = m_frameW, x2 = -1;   // changed output columns
  if (m_format == Format::RGB222) {
    uint8_t * dst = m_frameRows[y] + m_outX;
    for (int x = 0; x < areaW; ++x) {
      uint8_t v = pixels[(areaX + x) ^ 2] & 0x3f;
      for (int k = 0; k < sx; ++k, ++dst) {
        if (*dst != v) {
          *dst = v;
          int ox = x * sx + k;
          x1 = imin(x1, ox);
          x2 = ox;
        }
      }
    }
    for (int r = 1; r < sy; ++r)
      memcpy(m_frameRows[y + r] + m_outX, m_frameRows[y] + m_outX, m_outW);
  } else {
    uint16_t * dst = (uint16_t *) m_frameRows[y] + m_outX;
    auto lut = m_RGB565;
    for (int x = 0; x < areaW; ++x) {
      uint16_t v = lut[pixels[(areaX + x) ^ 2] & 0x3f];
      for (int k = 0; k < sx; ++k, ++dst) {
        if (*dst != v) {
          *dst = v;
          int ox = x * sx + k;
          x1 = imin(x1, ox);
          x2 = ox;
        }
      }
    }
    for (int r = 1; r < sy; ++r)
      memcpy((uint16_t *) m_frameRows[y + r] + m_outX, (uint16_t *) m_frameRows[y] + m_outX, m_outW * 2);
  }
  if (x2 >= 0)
    markDirty(m_outX + x1, y, m_outX + x2, y + sy - 1);
}


// box filter: completes the output rows whose source lines are all in the ring (up to lastLine), recomputing only
// the rows that use a changed line
void ScanlineView::boxRows(int lastLine)
{
  int outW = m_outW;
  while (m_nextRow < m_outH && m_rowLast[m_nextRow] <= lastLine) {

    int y = m_nextRow++;
    auto & rt = m_rowTaps[y];

    bool changed = false;
    for (int i = 0; i < MAXTAPS; ++i)
      if (rt.weight[i] && m_ringChanged[rt.index[i] % RINGLINES])
        changed = true;
    if (!changed)
      continue;

    // horizontal sums of each line of the row (fields 0..3 * WEIGHTSUM). The sums of the last lines are kept: a line may be
    // used by two rows, and many emulated screens show each line twice (equal lines, same hash: their weights are added)
    int taps = 0;
    uint32_t * hs[MAXTAPS];
    uint8_t    wv[MAXTAPS];
    int8_t     slotTap[MAXTAPS] = { -1, -1, -1, -1 };   // item of hs that uses each block of m_hsum
    for (int i = 0; i < MAXTAPS; ++i) {
      if (!rt.weight[i])
        continue;
      uint32_t hash = m_lineHash[rt.index[i]];
      int slot = 0;
      while (slot < MAXTAPS && !(m_hsumValid[slot] && m_hsumHash[slot] == hash))
        ++slot;
      if (slot < MAXTAPS) {
        if (slotTap[slot] >= 0) {
          wv[slotTap[slot]] += rt.weight[i];
        } else {
          slotTap[slot] = taps;
          hs[taps] = m_hsum + slot * outW;
          wv[taps] = rt.weight[i];
          ++taps;
        }
        continue;
      }
      // a block not used by this row, preferably without a line needed by its next items
      int best = -1;
      for (slot = 0; slot < MAXTAPS; ++slot) {
        if (slotTap[slot] >= 0)
          continue;
        bool needed = false;
        for (int j = i + 1; j < MAXTAPS; ++j)
          needed = needed || (rt.weight[j] && m_hsumValid[slot] && m_hsumHash[slot] == m_lineHash[rt.index[j]]);
        if (best < 0 || !needed)
          best = slot;
        if (!needed)
          break;
      }
      slot = best;
      slotTap[slot]     = taps;
      m_hsumHash[slot]  = hash;
      m_hsumValid[slot] = true;
      uint8_t const * line = m_lineBuf + (rt.index[i] % RINGLINES) * m_srcW;
      uint32_t * h = m_hsum + slot * outW;
      auto packed = m_packed;
      auto ct = m_colTaps;
      for (int x = 0; x < outW; ++x, ++ct) {
        h[x] = ct->weight[0] * packed[line[ct->index[0]] & 0x3f] +
               ct->weight[1] * packed[line[ct->index[1]] & 0x3f] +
               ct->weight[2] * packed[line[ct->index[2]] & 0x3f] +
               ct->weight[3] * packed[line[ct->index[3]] & 0x3f];
      }
      hs[taps] = h;
      wv[taps] = rt.weight[i];
      ++taps;
    }

    // vertical sums (fields 0..3 * WEIGHTSUM * WEIGHTSUM) and conversion (pixels like the one on the left aren't converted again)
    int fy = m_outY + y;
    int x1 = m_frameW, x2 = -1;
    const bool bigEndian = m_display->RGB565BigEndian();
    auto writeRow = [&](auto dst, auto sum) __attribute__((always_inline)) {
      uint32_t last = sum(0) + 1;
      uint32_t c    = 0;
      for (int x = 0; x < outW; ++x) {
        uint32_t acc = sum(x);
        if (acc != last) {
          last = acc;
          int r = acc & 0x3ff, g = (acc >> 10) & 0x3ff, b = (acc >> 20) & 0x3ff;
          if (sizeof(*dst) == 1) {
            c = m_level2[r] | (m_level2[g] << 2) | (m_level2[b] << 4);
          } else {
            c = (m_level5[r] << 11) | (m_level6[g] << 5) | m_level5[b];
            if (bigEndian)
              c = ((c >> 8) | (c << 8)) & 0xffff;
          }
        }
        if (dst[x] != c) {
          dst[x] = c;
          if (x2 < 0)
            x1 = x;
          x2 = x;
        }
      }
    };
    auto writePixels = [&](auto dst) __attribute__((always_inline)) {
      uint32_t const * h0 = hs[0];
      const uint32_t w0 = wv[0];
      if (taps == 1) {
        writeRow(dst, [=](int x) { return w0 * h0[x]; });
      } else if (taps == 2) {
        uint32_t const * h1 = hs[1];
        const uint32_t w1 = wv[1];
        writeRow(dst, [=](int x) { return w0 * h0[x] + w1 * h1[x]; });
      } else {
        writeRow(dst, [&](int x) {
          uint32_t acc = 0;
          for (int t = 0; t < taps; ++t)
            acc += wv[t] * hs[t][x];
          return acc;
        });
      }
    };
    if (m_format == Format::RGB222)
      writePixels(m_frameRows[fy] + m_outX);
    else
      writePixels((uint16_t *) m_frameRows[fy] + m_outX);
    if (x2 >= 0)
      markDirty(m_outX + x1, fy, m_outX + x2, fy);
  }
}


} // end of namespace


#endif  // FABGL_HAS_TFT && !FABGL_HAS_VGA
