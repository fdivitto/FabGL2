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
 * @brief This file contains fabgl::MonoFrameView.
 */


#include "fabglconf.h"

#if FABGL_HAS_TFT

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "dispdrivers/tft16controller.h"


namespace fabgl {


/** @brief How fabgl::MonoFrameView shows a frame larger than the display */
enum class MonoFrameViewMode {
  Fit,        /**< Scaled down to the display with gray levels (box filter) */
  OneToOne,   /**< One pixel per pixel: the view follows a point of interest (e.g. the mouse pointer) */
};


/**
 * @brief Shows a 1 bit per pixel frame buffer (e.g. the screen of an emulated machine) on a TFT display
 *
 * A task (on CoreUsage::quietCore()) compares the frame with the last one shown and converts only the changed lines
 * into the 16 color frame buffer of the fabgl::TFT16Controller, which then sends the changed rows to the panel. The
 * palette is set to 16 gray levels while the view is enabled.
 *
 * In Fit mode a frame larger than the display (up to twice its size in each direction) is scaled down with a box
 * filter: the gray levels keep thin lines and text readable. In OneToOne mode the view shows a display-sized window of
 * the frame, moved to keep the point of interest (see present()) at least 32 pixels away from the borders.
 * A frame smaller than the display is centered.
 *
 * The display can be used by other code (e.g. a menu) between disable() and enable().
 *
 * Example (MacEmulator, 512x342 frame on a 480x320 display):
 *
 *     fabgl::MonoFrameView view;
 *     view.begin(&tft, 512, 342);
 *     view.enable();
 *     while (true) {
 *       machine->runFrame();
 *       view.present(machine->frameBuffer(), pointerX, pointerY);
 *     }
 *
 * See the MacEmulator app.
 *
 * @ingroup display
 */
class MonoFrameView {

public:

  MonoFrameView();
  ~MonoFrameView();

  /**
   * @brief Prepares the view and starts its task
   *
   * @param display The display (already started)
   * @param width Width of the frame in pixels (multiple of 8; a row is width / 8 bytes, leftmost pixel in bit 7)
   * @param height Height of the frame
   * @param setBitIsBlack True: bit 1 = black (Macintosh), false: bit 1 = white
   * @param mode Initial mode
   *
   * @return False if there is not enough memory
   */
  bool begin(TFT16Controller * display, int width, int height, bool setBitIsBlack = true, MonoFrameViewMode mode = MonoFrameViewMode::Fit);

  /** @brief Changes the mode (the whole frame is converted again) */
  void setMode(MonoFrameViewMode mode);

  MonoFrameViewMode mode()                       { return m_mode; }

  /**
   * @brief Shows a frame (non-blocking: the task converts it)
   *
   * The frame is read by the task while the caller may write it: a line written meanwhile is shown at the next call.
   *
   * @param frame The frame buffer (must stay valid)
   * @param focusX Point of interest (OneToOne mode, frame coordinates; -1 = don't move the view)
   * @param focusY Point of interest
   */
  void present(uint8_t const * frame, int focusX = -1, int focusY = -1);

  /** @brief Sets the gray palette and starts showing the frames (the whole frame is converted at the next present()) */
  void enable();

  /** @brief Stops showing the frames (waits for the conversion in progress): the display can be used by other code */
  void disable();

private:

  static void taskFunc(void * arg);
  void update();
  void initTables();
  uint16_t const * hFilteredRow(int r);
  void convertFitRow(int y);
  void convertOneToOneRow(int y);
  bool updatePan();
  void markRows(int y1, int y2);

  static constexpr int HCACHE = 4;

  TFT16Controller *     m_display;
  int                   m_srcW, m_srcH, m_rowBytes;
  int                   m_dstW, m_dstH;
  bool                  m_setBitIsBlack;
  bool                  m_canFit;
  MonoFrameViewMode     m_mode;
  volatile bool         m_enabled;
  volatile bool         m_reset;
  TaskHandle_t          m_task;
  SemaphoreHandle_t     m_mutex;
  uint8_t const * volatile m_frame;
  volatile int          m_focusX, m_focusY;

  uint8_t *             m_shown;       // frame as converted the last time
  bool *                m_changed;     // changed lines of the last update

  // Fit: output column x covers source columns m_fitX[x]..+2 with weights m_fitWX[x][] (sum = m_unitsX)
  uint16_t *            m_fitX;
  uint8_t  (*m_fitWX)[3];
  int                   m_unitsX;
  // Fit: output row y covers source rows m_fitY[y]..+2 with weights m_fitWY[y][] (sum = m_unitsY)
  uint16_t *            m_fitY;
  uint16_t (*m_fitWY)[3];
  int                   m_unitsY;
  // Fit: cache of horizontally filtered rows (coverage of each output column, 0..m_unitsX)
  uint16_t *            m_hRows[HCACHE];
  int                   m_hRowTag[HCACHE];

  // OneToOne: window position (X in bytes, Y in lines) or centering offsets, source byte -> 8 pixels (4 bytes)
  int                   m_panX, m_panY;
  int                   m_offX, m_offY;
  uint32_t              m_byteToPixels[256];
};


} // namespace fabgl

#endif  // FABGL_HAS_TFT
