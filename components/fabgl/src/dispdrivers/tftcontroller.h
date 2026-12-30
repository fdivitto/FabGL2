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



#pragma once



/**
 * @file
 *
 * @brief This file contains the fabgl::TFTController definition.
 */


#include <stdint.h>
#include <stddef.h>

#include "fabglconf.h"
#include "fabutils.h"
#include "displaycontroller.h"
#include "dispdrivers/tftbasecontroller.h"



namespace fabgl {



/**
* @brief TFT bitmapped display controller with 65536 colors
*
* Each pixel of the frame buffer is a 16 bit RGB565 color: a 480x320 frame buffer requires 300 KB, a 800x480 one 750 KB.
* The frame buffer is in PSRAM, unless setFrameBufferCaps() selects another memory. Every fabgl::RGB888 color is
* shown with the precision of the panel, without a palette. fabgl::Terminal uses it to show the colors selected with the 256
* color and true color escape sequences.
*
* Pixels are in the byte order of the panel (see RGB565BigEndian()): this is also the format of the bitmaps with
* PixelFormat::Native.
*
* Use fabgl::TFT16Controller when 16 colors are enough: its frame buffer takes a quarter of the memory.
*
* This example initializes the display of the board (Freenove FNK0104 or FNK0115) in landscape orientation:
*
*     fabgl::TFTController DisplayController;
*     DisplayController.begin();
*     DisplayController.setResolution(nullptr);   // the whole panel
*
* @see @ref guide_display
*
* @ingroup display
*/
class TFTController : public TFTBaseController {

public:

  TFTController();

  // unwanted methods
  TFTController(TFTController const&) = delete;
  void operator=(TFTController const&)  = delete;

  /**
   * @brief Returns the singleton instance of the TFTController class
   *
   * @return A pointer to the TFTController singleton
   */
  static TFTController * instance() { return s_instance; }

  // abstract method of BitmappedDisplayController
  NativePixelFormat nativePixelFormat()                 { return NativePixelFormat::RGB565; }

  int colorsCount()                                     { return 65536; }

  void readScreen(Rect const & rect, RGB888 * destBuf);


protected:

  void setupDefaultPalette()                            { }

  void convertRow(uint8_t const * row, int x1, int x2, uint16_t * dest);


private:

  uint16_t preparePixel(RGB888 const & rgb);

  uint16_t preparePixel(uint8_t RGBA2222);

  uint16_t * rowPtr(int y)                              { return (uint16_t*) m_viewPort[y]; }

  // abstract method of BitmappedDisplayController
  void setPixelAt(PixelDesc const & pixelDesc, Rect & updateRect);

  // abstract method of BitmappedDisplayController
  void drawEllipse(Size const & size, Rect & updateRect);

  // abstract method of BitmappedDisplayController
  void clear(Rect & updateRect);

  // abstract method of BitmappedDisplayController
  void VScroll(int scroll, Rect & updateRect);

  // abstract method of BitmappedDisplayController
  void HScroll(int scroll, Rect & updateRect);

  // abstract method of BitmappedDisplayController
  void drawGlyph(Glyph const & glyph, GlyphOptions glyphOptions, RGB888 penColor, RGB888 brushColor, Rect & updateRect);

  // abstract method of BitmappedDisplayController
  void invertRect(Rect const & rect, Rect & updateRect);

  // abstract method of BitmappedDisplayController
  void copyRect(Rect const & source, Rect & updateRect);

  // abstract method of BitmappedDisplayController
  void swapFGBG(Rect const & rect, Rect & updateRect);

  // abstract method of BitmappedDisplayController
  void rawDrawBitmap_Native(int destX, int destY, Bitmap const * bitmap, int X1, int Y1, int XCount, int YCount);

  // abstract method of BitmappedDisplayController
  void rawDrawBitmap_Mask(int destX, int destY, Bitmap const * bitmap, void * saveBackground, int X1, int Y1, int XCount, int YCount);

  // abstract method of BitmappedDisplayController
  void rawDrawBitmap_RGBA2222(int destX, int destY, Bitmap const * bitmap, void * saveBackground, int X1, int Y1, int XCount, int YCount);

  // abstract method of BitmappedDisplayController
  void rawDrawBitmap_RGBA8888(int destX, int destY, Bitmap const * bitmap, void * saveBackground, int X1, int Y1, int XCount, int YCount);

  // abstract method of BitmappedDisplayController
  void rawFillRow(int y, int x1, int x2, RGB888 color);
  void rawFillRow(int y, int x1, int x2, uint16_t pixel);

  void rawInvertRow(int y, int x1, int x2);

  void swapRows(int yA, int yB, int x1, int x2);

  // abstract method of BitmappedDisplayController
  void absDrawLine(int X1, int Y1, int X2, int Y2, RGB888 color);

  // abstract method of BitmappedDisplayController
  int getBitmapSavePixelSize() { return 2; }


  static TFTController * s_instance;

};



} // end of namespace
