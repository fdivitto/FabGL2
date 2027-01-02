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


#pragma once


/**
 * @file
 *
 * @brief FabTouch: helpers of the displays, to send less pixels. No dependency on ESP-IDF
 */


#include <stdint.h>
#include <algorithm>

#include "ftrender.h"


namespace fabgl {
namespace touch {


/** @addtogroup touch
 *  @{ */


/** @brief Maximum number of areas drawn in a frame */
constexpr int MaxAreas = 16;


/** @brief Movement of the rows of an area: dy pixels, positive = down. The rows that appear are drawn again */
struct Motion {
  Area region;
  int  dy = 0;
};


/** @brief Moves rows by exchanging their pointers (or other values): the ones that leave come back on the other side */
template <typename T>
void rotateRows(T * rows, int y, int height, int dy)
{
  int k = ((-dy % height) + height) % height;
  // three reversals. Not std::rotate(): the pointers may be in memory that accepts only 32 bit accesses
  auto reverse = [rows, y] (int a, int b) {
    for (--b; a < b; ++a, --b)
      std::swap(rows[y + a], rows[y + b]);
  };
  reverse(0, k);
  reverse(k, height);
  reverse(0, height);
}


/**
 * @brief Row of the dithering pattern (0..3) of each row of the screen, after a movement of the content
 *
 * It moves with the content. The rows that appear go on with the pattern of the nearest one. A container that scrolls inside
 * another one leaves different patterns in its area and around it.
 */
template <typename T>
void movePattern(T * pattern, int y, int height, int dy)
{
  int const n = dy < 0 ? -dy : dy;
  if (!n || n >= height)
    return;
  rotateRows(pattern, y, height, dy);
  if (dy > 0)
    for (int i = y + n - 1; i >= y; --i)
      pattern[i] = (pattern[i + 1] - 1) & 3;
  else
    for (int i = y + height - n; i < y + height; ++i)
      pattern[i] = (pattern[i - 1] + 1) & 3;
}


/**
 * @brief Two frames: one on the screen, the other one being drawn
 *
 * At every frame the one to draw receives what has changed in the previous one.
 */
class DoubleFrame {

public:

  /**
   * @brief pixels = two frames, rows = height * 2 pointers
   *
   * busy = true while the display reads its frame (nullptr = never): nothing is written in the meantime, the memory is shared.
   */
  void begin(RGB565 * const * pixels, RGB565 * * rows, int width, int height, bool volatile const * busy = nullptr);

  /**
   * @brief The same with the rows of two frames that already exist, and any size of the pixels
   *
   * back = the first one to be drawn. With less than 8 bits for each pixel, the areas start and end at whole bytes.
   */
  void begin(uint8_t * * back, uint8_t * * front, int bitsPerPixel, bool volatile const * busy = nullptr);

  void beginFrame(Area const * areas, int count, Motion const & motion);

  void push(Area const & area, RGB565 const * pixels);

  /** @brief The frame is complete: returns its rows. The other frame must be no more on the screen at the next beginFrame() */
  RGB565 * const * endFrame();

  /** @brief Rows of the frame being drawn */
  RGB565 * const * rows() const  { return (RGB565 * const *) m_rows[m_back]; }

private:

  void waitMemory() const  { while (m_busy && *m_busy) ; }

  bool volatile const * m_busy = nullptr;
  uint8_t * * m_rows[2]  = { };
  int        m_bits      = 16;
  int        m_back      = 0;
  Area       m_last[MaxAreas];
  int        m_lastCount = 0;
  Motion     m_lastMotion;
};


/**
 * @brief Finds the blocks of a strip that differ from the ones on the screen
 *
 * It keeps a 32 bit code for each block of 16x4 pixels, not the pixels. Two different blocks have the same code once in
 * four billion times: that block would be wrong until the next change.
 */
class BlockFilter {

public:

  static constexpr int BlockWidth  = 16;
  static constexpr int BlockHeight = 4;

  /** @brief Codes needed for a display, set to zero */
  static int codesCount(int width, int height)  { return (width / BlockWidth) * (height / BlockHeight); }

  void begin(uint32_t * codes, int width)       { m_codes = codes; m_columns = width / BlockWidth; }

  /** @brief Calls send(Area const &, RGB565 const * pixels, int stride) for the parts to send. area = multiple of the blocks */
  template <typename F>
  void filter(Area const & area, RGB565 const * pixels, F send)
  {
    // near rows are sent together when this adds less pixels than a window costs
    int rows = area.h / BlockHeight;
    uint64_t group = 0;
    int first = 0;
    for (int r = 0; r < rows; ++r) {
      uint64_t mask = changed(area, pixels + r * BlockHeight * area.w, area.y / BlockHeight + r);
      uint64_t both = group | mask;
      int extra = (__builtin_popcountll(both) * (r + 1 - first) - __builtin_popcountll(group) * (r - first) - __builtin_popcountll(mask)) * BlockWidth * BlockHeight;
      if (group && mask && extra <= WindowCost)
        group = both;
      else {
        sendRows(area, pixels, group, first, r, send);
        group = mask;
        first = r;
      }
    }
    sendRows(area, pixels, group, first, rows, send);
  }

private:

  // measured: the commands of a window take as long as about 300 pixels
  static constexpr int WindowCost = 300;

  // merges the changed blocks of some rows
  template <typename F>
  void sendRows(Area const & area, RGB565 const * pixels, uint64_t mask, int r1, int r2, F send)
  {
    int h   = (r2 - r1) * BlockHeight;
    int gap = h ? WindowCost / (BlockWidth * h) : 0;
    while (mask) {
      int b1 = __builtin_ctzll(mask), b2 = b1;
      mask &= mask - 1;
      while (mask && __builtin_ctzll(mask) - b2 - 1 <= gap) {
        b2 = __builtin_ctzll(mask);
        mask &= mask - 1;
      }
      int x = b1 * BlockWidth, y = r1 * BlockHeight;
      send(Area(area.x + x, area.y + y, (b2 - b1 + 1) * BlockWidth, h), pixels + y * area.w + x, area.w);
    }
  }

  // bit n = block n of the strip
  uint64_t changed(Area const & area, RGB565 const * pixels, int row);

  uint32_t * m_codes   = nullptr;
  int        m_columns = 0;
};


/** @} */


} } // end of namespaces
