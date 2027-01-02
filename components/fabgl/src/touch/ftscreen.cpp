/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2027 Fabrizio Di Vittorio.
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

#include "ftscreen.h"


#pragma GCC optimize ("O2")


namespace fabgl {
namespace touch {


void DoubleFrame::begin(RGB565 * const * pixels, RGB565 * * rows, int width, int height, bool volatile const * busy)
{
  for (int i = 0; i < 2; ++i)
    for (int y = 0; y < height; ++y)
      rows[i * height + y] = pixels[i] + y * width;
  begin((uint8_t * *) rows, (uint8_t * *) (rows + height), 16, busy);
}


void DoubleFrame::begin(uint8_t * * back, uint8_t * * front, int bitsPerPixel, bool volatile const * busy)
{
  m_busy    = busy;
  m_bits    = bitsPerPixel;
  m_rows[0] = back;
  m_rows[1] = front;
}


void DoubleFrame::beginFrame(Area const * areas, int count, Motion const & motion)
{
  auto back  = m_rows[m_back];
  auto front = m_rows[m_back ^ 1];
  if (m_lastMotion.dy)
    rotateRows(back, m_lastMotion.region.y, m_lastMotion.region.h, m_lastMotion.dy);
  for (int i = 0; i < m_lastCount; ++i) {
    auto const & a = m_last[i];
    // where it will be after the movement of this frame
    Area now = a;
    if (motion.dy && a.touches(motion.region)) {
      if (motion.region.contains(a)) {
        now = a.moved(0, motion.dy).clipped(motion.region);
        if (now.empty())
          continue;
      } else
        now = Area(0, 0, 1 << 20, 1 << 20);      // partly moved: always copied
    }
    bool redrawn = false;
    for (int j = 0; j < count && !redrawn; ++j)
      redrawn = areas[j].contains(now);
    if (!redrawn)
      for (int y = a.y; y < a.bottom(); ++y) {
        waitMemory();
        memcpy(back[y] + a.x * m_bits / 8, front[y] + a.x * m_bits / 8, a.w * m_bits / 8);
      }
  }
  if (motion.dy)
    rotateRows(back, motion.region.y, motion.region.h, motion.dy);
  m_lastMotion = motion;
  m_lastCount  = count;
  for (int i = 0; i < count; ++i)
    m_last[i] = areas[i];
}


void DoubleFrame::push(Area const & area, RGB565 const * pixels)
{
  auto back = (RGB565 * *) m_rows[m_back];
  for (int i = 0; i < area.h; ++i) {
    waitMemory();
    memcpy(back[area.y + i] + area.x, pixels + i * area.w, area.w * sizeof(RGB565));
  }
}


RGB565 * const * DoubleFrame::endFrame()
{
  auto r = rows();
  m_back ^= 1;
  return r;
}


uint64_t BlockFilter::changed(Area const & area, RGB565 const * pixels, int row)
{
  uint64_t mask = 0;
  auto codes = m_codes + row * m_columns + area.x / BlockWidth;
  for (int b = 0; b < area.w / BlockWidth; ++b, pixels += BlockWidth) {
    uint32_t h = 0x9e3779b9;
    auto p = (uint32_t const *) pixels;
    for (int y = 0; y < BlockHeight; ++y, p += area.w / 2)
      for (int x = 0; x < BlockWidth / 2; ++x) {
        h = ((h << 5) | (h >> 27)) ^ p[x];
        h *= 0x85ebca6b;
      }
    h |= 1;       // 0 = never sent
    if (codes[b] != h) {
      codes[b] = h;
      mask |= 1ull << b;
    }
  }
  return mask;
}


} } // end of namespaces
