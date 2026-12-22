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
 * @brief This file contains fabgl::DisplayModes, the change of the screen size and of the number of colors at run time
 */


#include "fabglconf.h"
#include "fabutils.h"
#include "displaycontroller.h"
#include "dispdrivers/display16.h"

#if FABGL_HAS_VGA
#include "dispdrivers/vgabasecontroller.h"
#endif


#if FABGL_HAS_VGA || FABGL_HAS_TFT


namespace fabgl {


#if FABGL_HAS_VGA
class VGAPalettedController;
#endif


/** @brief A screen mode of fabgl::DisplayModes */
struct DisplayMode {
  int16_t width;    /**< Width in pixels */
  int16_t height;   /**< Height in pixels */
  int16_t colors;   /**< Number of colors: 2, 4, 8 or 16 */

  bool operator==(DisplayMode const & r) const { return width == r.width && height == r.height && colors == r.colors; }
};


/**
 * @brief Changes the screen size and the number of colors at run time, then goes back to the starting mode
 *
 * It borrows the 16 color display of an application (fabgl::Display16Controller, already started). On ESP32 the modes
 * with 2, 4 and 8 colors stop that controller, free its frame buffer and use a temporary VGA2Controller,
 * VGA4Controller or VGA8Controller on the same GPIOs: fewer colors need less memory and less time of the video
 * interrupt, so the resolution can be higher, up to 1280x768 with 2 colors. The frame buffer goes to internal RAM when
 * there is room, otherwise to PSRAM. On ESP32-S3 (TFT) the modes are the sizes contained in the panel, centered, and
 * the colors are limited by the palette.
 *
 * After set() and restore() the display() may be another object: recreate the fabgl::Canvas. While a mode is active
 * don't draw on the display given to the constructor. The content of the screen is lost at every change.
 *
 * Example:
 *
 *     fabgl::DisplayModes modes(&DisplayController);
 *     if (modes.set(1024, 768, 2)) {
 *       fabgl::Canvas cv(modes.display());
 *       cv.drawEllipse(512, 384, 700, 700);
 *       cv.waitCompletion();
 *       vTaskDelay(pdMS_TO_TICKS(5000));
 *     }
 *     modes.restore();
 *
 * @ingroup display
 */
class DisplayModes {

public:

  /** @brief Creates the object. The display can be started later, but before set() */
  DisplayModes(Display16Controller * display);

  /** @brief Calls restore() */
  ~DisplayModes();

  DisplayModes(DisplayModes const &) = delete;
  void operator=(DisplayModes const &) = delete;

  /**
   * @brief Number of modes of this board
   */
  int count();

  /**
   * @brief Gets a mode
   *
   * @param index 0..count() - 1
   */
  DisplayMode get(int index);

  /**
   * @brief Changes the mode
   *
   * With the frame buffer in PSRAM the height is a multiple of 32: a mode of 600 lines may have 576. Read the
   * actual size from display(). The mode in use is not set again: only its palette goes back to the default one.
   *
   * @param width Width in pixels
   * @param height Height in pixels
   * @param colors Minimum number of colors (up to 16), 0 = the most available with this size
   *
   * @return False when the mode doesn't exist (nothing changes) or there isn't enough memory (the starting mode is
   *   restored)
   */
  bool set(int width, int height, int colors = 0);

  /** @brief Goes back to the mode found by the first set(). Does nothing if the mode has not been changed */
  void restore();

  /** @brief True after set(), until restore() */
  bool changed()                          { return m_changed; }

  /** @brief The current mode. The height is the one of the list also when the frame buffer has a few lines less */
  DisplayMode current();

  /** @brief Width of the starting mode, the one restore() goes back to */
  int startWidth()                        { saveStart(); return m_startWidth; }

  /** @brief Height of the starting mode */
  int startHeight()                       { saveStart(); return m_startHeight; }

  /** @brief The display of the current mode */
  BitmappedDisplayController * display();

  /**
   * @brief Internal RAM to keep free when a frame buffer could go to internal RAM (ESP32, default 60 KB)
   *
   * If less would remain, the frame buffer goes to PSRAM (when there is one). Raise it in applications that need a lot
   * of internal RAM, for example for WiFi and HTTPS.
   *
   * @param bytes Number of bytes
   */
  void setInternalReserve(int bytes)      { m_internalReserve = bytes; }

  /** @brief Number of colors of the current mode */
  int colors()                            { return m_colors; }

  /**
   * @brief Sets a palette entry of the current mode
   *
   * @param index 0..colors() - 1 (others are ignored)
   * @param color The color
   */
  void setPaletteItem(int index, RGB888 const & color);

  /** @brief Sets the default palette of the current mode */
  void resetPalette();

  /**
   * @brief The color to draw with (for example in Canvas::setPenColor()) to use a palette entry
   *
   * It doesn't change with setPaletteItem().
   */
  RGB888 drawingColor(int index);

  /**
   * @brief The palette entry that best shows one of the 16 standard colors
   *
   * With 2 colors every color but black is 1; with 4 colors: black, red, green, white; with 8 colors the dark and
   * the bright version of a color are the same.
   *
   * @param color 0..15 (see fabgl::Color)
   */
  int nearestIndex(int color);

  /** @brief The entry of the starting palette of the mode that is most similar to a color */
  int nearestIndex(RGB888 const & color);

  /** @brief The palette entry with this color (read from the screen), -1 if there is none */
  int indexOf(RGB888 const & color);

private:

  int  collect(DisplayMode * modes, int size);
  void saveStart();
  void stopCurrent();

  Display16Controller *   m_main;
  bool                    m_changed;
  int16_t                 m_width;             // current mode, when m_changed
  int16_t                 m_height;
  int                     m_colors;
  int                     m_internalReserve;
  RGB888                  m_palette[16];       // current palette

  // starting mode
  int16_t                 m_startWidth;
  int16_t                 m_startHeight;

  #if FABGL_HAS_VGA
  bool begin(VGAPalettedController * ctrl, char const * modeline, int height, uint32_t caps);

  VGAPalettedController * m_small;             // 2, 4, 8 colors
  VGATimings              m_startTimings;
  uint32_t                m_startCaps;
  #endif
};


} // end of namespace


#endif
