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
#if FABGL_HAS_TFT   // SPI TFT panels, not in the FabGL Emulator



#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_heap_caps.h"

#include "fabutils.h"
#include "tftcontroller.h"



#pragma GCC optimize ("O2")




namespace fabgl {



// frame buffer pixels: RGB565 in the byte order of the panel

static inline __attribute__((always_inline)) void TFT_SETPIXELINROW(uint16_t * row, int x, uint16_t value) {
  row[x] = value;
}

static inline __attribute__((always_inline)) uint16_t TFT_GETPIXELINROW(uint16_t * row, int x) {
  return row[x];
}



/*************************************************************************************/
/* TFTController definitions */


TFTController * TFTController::s_instance = nullptr;



TFTController::TFTController()
  : TFTBaseController(16)
{
  s_instance = this;
}


uint16_t TFTController::preparePixel(RGB888 const & rgb)
{
  uint16_t v = ((rgb.R & 0xf8) << 8) | ((rgb.G & 0xfc) << 3) | (rgb.B >> 3);
  return rgb565BigEndian() ? __builtin_bswap16(v) : v;
}


// RGBA2222: two bits per channel, 0..3 -> 0..255
uint16_t TFTController::preparePixel(uint8_t RGBA2222)
{
  return preparePixel(RGB888((RGBA2222 & 3) * 85, ((RGBA2222 >> 2) & 3) * 85, ((RGBA2222 >> 4) & 3) * 85));
}


void IRAM_ATTR TFTController::convertRow(uint8_t const * row, int x1, int x2, uint16_t * dest)
{
  // already in the format of the panel. x1 is even: whole 32 bit words
  auto src  = (uint32_t const *) ((uint16_t const *) row + x1);
  auto dst  = (uint32_t *) dest;
  int count = (x2 - x1 + 1) / 2;
  for (; count >= 4; count -= 4, src += 4, dst += 4) {
    auto p0 = src[0], p1 = src[1], p2 = src[2], p3 = src[3];
    dst[0] = p0;
    dst[1] = p1;
    dst[2] = p2;
    dst[3] = p3;
  }
  for (; count > 0; --count)
    *dst++ = *src++;
}


void TFTController::setPixelAt(PixelDesc const & pixelDesc, Rect & updateRect)
{
  genericSetPixelAt(pixelDesc, updateRect,
                    [&] (RGB888 const & color)          { return preparePixel(color); },
                    [&] (int x, int y, uint16_t value)  { rowPtr(y)[x] = value; }
                   );
}


// coordinates are absolute values (not relative to origin)
// line clipped on current absolute clipping rectangle
void TFTController::absDrawLine(int X1, int Y1, int X2, int Y2, RGB888 color)
{
  genericAbsDrawLine(X1, Y1, X2, Y2, color,
                     [&] (RGB888 const & color)                  { return preparePixel(color); },
                     [&] (int Y, int X1, int X2, uint16_t pixel) { rawFillRow(Y, X1, X2, pixel); },
                     [&] (int Y, int X1, int X2)                 { rawInvertRow(Y, X1, X2); },
                     [&] (int x, int y, uint16_t value)          { rowPtr(y)[x] = value; },
                     [&] (int X, int Y)                          { rowPtr(Y)[X] ^= 0xffff; }
                     );
}


// parameters not checked
void TFTController::rawFillRow(int y, int x1, int x2, RGB888 color)
{
  rawFillRow(y, x1, x2, preparePixel(color));
}


// parameters not checked
void TFTController::rawFillRow(int y, int x1, int x2, uint16_t pixel)
{
  auto row = rowPtr(y);
  int x = x1;
  if ((x & 1) && x <= x2)
    row[x++] = pixel;
  // two pixels at a time
  uint32_t pair = pixel | ((uint32_t)pixel << 16);
  auto dst = (uint32_t *) (row + x);
  for (; x + 7 <= x2; x += 8, dst += 4)
    dst[0] = dst[1] = dst[2] = dst[3] = pair;
  for (; x + 1 <= x2; x += 2)
    *dst++ = pair;
  if (x <= x2)
    row[x] = pixel;
}


// parameters not checked
void TFTController::rawInvertRow(int y, int x1, int x2)
{
  auto row = rowPtr(y);
  for (int x = x1; x <= x2; ++x)
    row[x] ^= 0xffff;
}


void TFTController::swapRows(int yA, int yB, int x1, int x2)
{
  auto rowA = rowPtr(yA);
  auto rowB = rowPtr(yB);
  for (int x = x1; x <= x2; ++x)
    tswap(rowA[x], rowB[x]);
}


void TFTController::drawEllipse(Size const & size, Rect & updateRect)
{
  genericDrawEllipse(size, updateRect,
                     [&] (RGB888 const & color)         { return preparePixel(color); },
                     [&] (int x, int y, uint16_t value) { rowPtr(y)[x] = value; }
                    );
}


void TFTController::clear(Rect & updateRect)
{
  hideSprites(updateRect);
  auto pixel = preparePixel(getActualBrushColor());
  for (int y = 0; y < m_viewPortHeight; ++y)
    rawFillRow(y, 0, m_viewPortWidth - 1, pixel);
}


// scroll < 0 -> scroll UP
// scroll > 0 -> scroll DOWN
void TFTController::VScroll(int scroll, Rect & updateRect)
{
  genericVScroll(scroll, updateRect,
                 [&] (int yA, int yB, int x1, int x2)        { swapRows(yA, yB, x1, x2); },              // swapRowsCopying
                 [&] (int yA, int yB)                        { tswap(m_viewPort[yA], m_viewPort[yB]); }, // swapRowsPointers
                 [&] (int y, int x1, int x2, RGB888 color)   { rawFillRow(y, x1, x2, color); }           // rawFillRow
                );
}


void TFTController::HScroll(int scroll, Rect & updateRect)
{
  hideSprites(updateRect);
  auto pixel = preparePixel(getActualBrushColor());

  int Y1 = paintState().scrollingRegion.Y1;
  int Y2 = paintState().scrollingRegion.Y2;
  int X1 = paintState().scrollingRegion.X1;
  int X2 = paintState().scrollingRegion.X2;

  int width = X2 - X1 + 1;
  int count = imin(abs(scroll), width);

  for (int y = Y1; y <= Y2; ++y) {
    auto row = rowPtr(y) + X1;
    if (scroll < 0) {
      memmove(row, row + count, (width - count) * sizeof(uint16_t));
      rawFillRow(y, X2 - count + 1, X2, pixel);
    } else if (scroll > 0) {
      memmove(row + count, row, (width - count) * sizeof(uint16_t));
      rawFillRow(y, X1, X1 + count - 1, pixel);
    }
  }
}


void TFTController::drawGlyph(Glyph const & glyph, GlyphOptions glyphOptions, RGB888 penColor, RGB888 brushColor, Rect & updateRect)
{
  genericDrawGlyph(glyph, glyphOptions, penColor, brushColor, updateRect,
                   [&] (RGB888 const & color) { return preparePixel(color); },
                   [&] (int y)                { return rowPtr(y); },
                   TFT_SETPIXELINROW
                  );
}


void TFTController::invertRect(Rect const & rect, Rect & updateRect)
{
  genericInvertRect(rect, updateRect,
                    [&] (int Y, int X1, int X2) { rawInvertRow(Y, X1, X2); }
                   );
}


void TFTController::swapFGBG(Rect const & rect, Rect & updateRect)
{
  genericSwapFGBG(rect, updateRect,
                  [&] (RGB888 const & color) { return preparePixel(color); },
                  [&] (int y)                { return rowPtr(y); },
                  TFT_GETPIXELINROW,
                  TFT_SETPIXELINROW
                 );
}


// Slow operation!
// supports overlapping of source and dest rectangles
void TFTController::copyRect(Rect const & source, Rect & updateRect)
{
  genericCopyRect(source, updateRect,
                  [&] (int y) { return rowPtr(y); },
                  TFT_GETPIXELINROW,
                  TFT_SETPIXELINROW
                 );
}


// no bounds check is done!
void TFTController::readScreen(Rect const & rect, RGB888 * destBuf)
{
  for (int y = rect.Y1; y <= rect.Y2; ++y) {
    auto row = rowPtr(y);
    for (int x = rect.X1; x <= rect.X2; ++x, ++destBuf) {
      uint16_t v = rgb565BigEndian() ? __builtin_bswap16(row[x]) : row[x];
      int r = v >> 11, g = (v >> 5) & 0x3f, b = v & 0x1f;
      *destBuf = RGB888((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2));
    }
  }
}


void TFTController::rawDrawBitmap_Native(int destX, int destY, Bitmap const * bitmap, int X1, int Y1, int XCount, int YCount)
{
  genericRawDrawBitmap_Native(destX, destY, (uint16_t*) bitmap->data, bitmap->width, X1, Y1, XCount, YCount,
                              [&] (int y) { return rowPtr(y); },
                              TFT_SETPIXELINROW
                             );
}


void TFTController::rawDrawBitmap_Mask(int destX, int destY, Bitmap const * bitmap, void * saveBackground, int X1, int Y1, int XCount, int YCount)
{
  auto pixel = preparePixel(bitmap->foregroundColor);
  genericRawDrawBitmap_Mask(destX, destY, bitmap, (uint16_t*)saveBackground, X1, Y1, XCount, YCount,
                            [&] (int y)                 { return rowPtr(y); },
                            TFT_GETPIXELINROW,
                            [&] (uint16_t * row, int x) { row[x] = pixel; }
                           );
}


void TFTController::rawDrawBitmap_RGBA2222(int destX, int destY, Bitmap const * bitmap, void * saveBackground, int X1, int Y1, int XCount, int YCount)
{
  genericRawDrawBitmap_RGBA2222(destX, destY, bitmap, (uint16_t*)saveBackground, X1, Y1, XCount, YCount,
                                [&] (int y)                              { return rowPtr(y); },
                                TFT_GETPIXELINROW,
                                [&] (uint16_t * row, int x, uint8_t src) { row[x] = preparePixel(src); }
                               );
}


void TFTController::rawDrawBitmap_RGBA8888(int destX, int destY, Bitmap const * bitmap, void * saveBackground, int X1, int Y1, int XCount, int YCount)
{
  genericRawDrawBitmap_RGBA8888(destX, destY, bitmap, (uint16_t*)saveBackground, X1, Y1, XCount, YCount,
                                 [&] (int y)                                       { return rowPtr(y); },
                                 TFT_GETPIXELINROW,
                                 [&] (uint16_t * row, int x, RGBA8888 const & src) { row[x] = preparePixel(RGB888(src.R, src.G, src.B)); }
                                );
}



} // end of namespace


#endif  // FABGL_HAS_TFT
