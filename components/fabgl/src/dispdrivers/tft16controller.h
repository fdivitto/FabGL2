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
 * @brief This file contains the fabgl::TFT16Controller definition.
 */


#include <stdint.h>
#include <stddef.h>

#include "fabglconf.h"
#include "fabutils.h"
#include "displaycontroller.h"
#include "dispdrivers/tftbasecontroller.h"



namespace fabgl {



/**
* @brief TFT bitmapped display controller with 16 colors
*
* Each pixel of the frame buffer is a 4 bit index into a palette of 16 colors (two pixels per byte), like
* fabgl::VGA16Controller: a 480x320 frame buffer requires 75 KB. The palette colors are converted to 16 bit RGB565
* when the rows are sent to the panel, so any color can be assigned to a palette item.
*
* The default palette contains the 16 colors of fabgl::Color.
*
* This example initializes the Freenove ESP32-S3 Display (FNK0104) in landscape orientation:
*
*     fabgl::TFT16Controller DisplayController;
*     DisplayController.begin();   // ST7796, MOSI 11, SCLK 12, CS 10, DC 46, backlight 45
*     DisplayController.setResolution(TFT_480x320);
*
* Other panels and pins:
*
*     auto bus = fabgl::TFTBusConfig::FreenoveFNK0104();
*     bus.clock = 40000000;
*     DisplayController.begin(fabgl::TFTPanel_ST7796, bus);
*
* @see @ref guide_display
*
* @ingroup display
*/
class TFT16Controller : public TFTBaseController {

public:

  TFT16Controller();

  // unwanted methods
  TFT16Controller(TFT16Controller const&) = delete;
  void operator=(TFT16Controller const&)  = delete;

  /**
   * @brief Returns the singleton instance of the TFT16Controller class
   *
   * @return A pointer to the TFT16Controller singleton
   */
  static TFT16Controller * instance() { return s_instance; }

  // abstract method of BitmappedDisplayController
  NativePixelFormat nativePixelFormat()                 { return NativePixelFormat::PALETTE16; }

  int colorsCount()                                     { return 16; }

  void readScreen(Rect const & rect, RGB888 * destBuf);

  /**
   * @brief Sets the color of the specified palette item
   *
   * The screen is updated with the new color. Drawing colors keep selecting the items of the default palette
   * (like fabgl::VGA16Controller): for example Color::Red draws with item 1, whatever its color.
   *
   * @param index Palette item (0..15)
   * @param color Color to assign to the item
   *
   * Example:
   *
   *     // Set palette item 0 to pure red
   *     displayController.setPaletteItem(0, RGB888(255, 0, 0));
   */
  void setPaletteItem(int index, RGB888 const & color);


protected:

  void setupDefaultPalette();

  void convertRow(uint8_t const * row, int x1, int x2, uint16_t * dest);


private:

  uint8_t RGB888toPaletteIndex(RGB888 const & rgb);

  uint8_t RGB2222toPaletteIndex(uint8_t value) {
    return m_packedRGB222_to_PaletteIndex[value & 0b00111111];
  }

  uint8_t RGB8888toPaletteIndex(RGBA8888 value) {
    return RGB888toPaletteIndex(RGB888(value.R, value.G, value.B));
  }

  void updateRGB2PaletteLUT();

  void setPixel(int x, int y, int value);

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
  void rawFillRow(int y, int x1, int x2, uint8_t colorIndex);

  void rawInvertRow(int y, int x1, int x2);

  void rawCopyRow(int x1, int x2, int srcY, int dstY);

  void swapRows(int yA, int yB, int x1, int x2);

  // abstract method of BitmappedDisplayController
  void absDrawLine(int X1, int Y1, int X2, int Y2, RGB888 color);

  // abstract method of BitmappedDisplayController
  int getBitmapSavePixelSize() { return 1; }


  static TFT16Controller * s_instance;

  RGB888                   m_palette[16];

  // two RGB565 big endian pixels for each frame buffer byte (high nibble = first pixel)
  uint32_t *               m_pairLUT;

  uint8_t                  m_packedRGB222_to_PaletteIndex[64];

};



} // end of namespace
