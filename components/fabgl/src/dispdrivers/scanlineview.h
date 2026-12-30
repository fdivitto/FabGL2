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
 * @brief This file contains the fabgl::ScanlineView definition.
 */


#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "fabglconf.h"
#include "fabutils.h"
#include "dispdrivers/tftbasecontroller.h"



namespace fabgl {


#if !FABGL_HAS_VGA

/**
 * @brief Draws scanlines of raw pixels (see fabgl::ScanlineView and fabgl::VGADirectController)
 *
 * @param arg The arg parameter passed to setDrawScanlineCallback()
 * @param dest Where to write the raw pixels (scanlinesPerCallback lines of the source width, one after the other)
 * @param scanLine First line to draw (0 = top)
 */
typedef void (*DrawScanlineCallback)(void * arg, uint8_t * dest, int scanLine);

#endif



/**
 * @brief Shows on a TFT display the picture generated line by line by a callback (emulated video adapters)
 *
 * It has the drawing contract of fabgl::VGADirectController: a callback fills one or more lines of raw pixels
 * (createRawPixel(), 64 colors, bytes swapped in pairs of 16 bit words like the VGA DMA: pixel x is at x ^ 2), called
 * in order from line 0 at every frame. A task renders the frames (up to 30 per second) and copies the changed lines
 * into a frame shown with TFTBaseController::setExternalFrame(), so the panel is shared with the user interface
 * drawn by the controller (run() shows the view, end() shows the controller frame buffer again).
 *
 * The picture fits the viewport of the controller: when its display size (setResolution()) fits, pixels are
 * repeated (integer scaling, for example 320x200 shown as 640x400); when only the source fits, it is shown 1:1;
 * otherwise it is reduced keeping the aspect ratio of the display size, with a box filter (each output pixel is the
 * average of the source pixels it covers: small text stays readable). setActiveArea() selects the part of the source
 * that contains the picture (for example the 400 lines of a text mode inside 640x480).
 *
 * fabgl::GraphicsAdapter uses it on the targets without VGA (ESP32-S3).
 *
 * @ingroup display
 */
class ScanlineView {

public:

  /** Internal RAM taken by the buffers of the view (box filter of 640 or 720 source pixels per line) */
  static constexpr int INTERNAL_RAM_NEEDED = 40000;

  ScanlineView();
  ~ScanlineView();

  // unwanted methods
  ScanlineView(ScanlineView const&)    = delete;
  void operator=(ScanlineView const&)  = delete;

  /**
   * @brief Selects the display
   *
   * The display must be started and have its resolution set. The view uses the whole viewport of the controller.
   *
   * @param display The TFT controller (for example a fabgl::TFT16Controller also used by the user interface)
   */
  void setDisplay(TFTBaseController * display);

  /**
   * @brief Returns the display (see setDisplay())
   */
  TFTBaseController * display()                    { return m_display; }

  /**
   * @brief Sets the callback that draws the lines
   *
   * @param drawScanlineCallback The callback
   * @param arg Passed to the callback
   */
  void setDrawScanlineCallback(DrawScanlineCallback drawScanlineCallback, void * arg = nullptr);

  /**
   * @brief Sets the number of lines drawn by each call of the callback
   *
   * @param value Lines (1, 2, 4, 8 or 16)
   */
  void setScanlinesPerCallBack(int value);

  /**
   * @brief Sets the size of the source picture and its display size
   *
   * @param width Width of the lines drawn by the callback
   * @param height Number of lines
   * @param displayWidth Width of the picture as shown on a monitor (for example 640 for 320 pixel modes)
   * @param displayHeight Height of the picture as shown on a monitor (for example 400 for 200 line modes)
   */
  void setResolution(int width, int height, int displayWidth = -1, int displayHeight = -1);

  /**
   * @brief Selects the part of the source that contains the picture
   *
   * The rest is not shown. The display size of the area is proportional to the display size of the whole source.
   * Can be called while running.
   *
   * @param x Left column
   * @param y Top line
   * @param width Width (-1 = whole source)
   * @param height Height (-1 = whole source)
   */
  void setActiveArea(int x, int y, int width, int height);

  /** @brief Width of the source (setResolution()) */
  int getViewPortWidth()                           { return m_srcW; }

  /** @brief Height of the source (setResolution()) */
  int getViewPortHeight()                          { return m_srcH; }

  /**
   * @brief Creates a raw pixel (the format written by the callback)
   *
   * @param rgb Color (64 colors)
   *
   * @return The raw pixel
   */
  static uint8_t createRawPixel(RGB222 rgb)        { return (rgb.R & 3) | ((rgb.G & 3) << 2) | ((rgb.B & 3) << 4); }

  /** @brief Black raw pixel */
  static uint8_t createBlankRawPixel()             { return 0; }

  /**
   * @brief Returns true for about 1.2 ms every 16.7 ms (vertical retrace timing of a 60 Hz monitor)
   */
  bool VSync();

  /**
   * @brief Shows the view on the display and starts rendering
   */
  void run();

  /**
   * @brief Stops rendering
   *
   * The display keeps showing the view (black when blank is true) until TFTBaseController::setExternalFrame(nullptr)
   * shows the frame buffer of the display controller again, or run() restarts the view.
   *
   * @param blank True to clear the view
   */
  void end(bool blank = true);

  /**
   * @brief Returns true while the view is shown (see run())
   */
  bool isRunning()                                 { return m_running; }

  /**
   * @brief Sets the maximum number of frames rendered per second
   *
   * @param value Frames per second (default 30)
   */
  void setMaxFrameRate(int value)                  { m_framePeriodUS = 1000000 / imax(1, value); }

  /**
   * @brief Returns the core of the rendering task
   * The core of the display interrupt with an RGB panel (it converts the frame continuously: fabgl::CoreUsage::busiestCore()),
   * otherwise the quiet core. Heavy work such as an emulated CPU should run on the other core.
   */
  int taskCore();

  /**
   * @brief Returns the number of frames rendered since the start
   */
  uint32_t frameCount()                            { return m_frames; }



private:

  // pixels of the frame
  enum class Format { RGB222, RGB565 };

  // how the source is mapped to the frame
  enum class Scaling { Integer, Box };

  static constexpr int MAXTAPS    = 4;    // source pixels (or lines) averaged by an output pixel (or row)
  static constexpr int RINGLINES  = 32;   // source lines kept for the box filter
  static constexpr int WEIGHTSUM  = 16;   // sum of the weights of the box filter (per axis)

  struct Taps {
    uint16_t index[MAXTAPS];
    uint8_t  weight[MAXTAPS];
  };

  static void taskFunc(void * arg);
  static void convertRow8(void * context, uint8_t const * row, int x1, int x2, uint16_t * dest);
  static void convertRow16(void * context, uint8_t const * row, int x1, int x2, uint16_t * dest);
  void allocateFrame();
  void freeBuffers();
  void setupMapping();
  void renderFrame();
  bool lineChanged(int line, uint8_t const * pixels);
  void integerLine(int line, uint8_t const * pixels, bool changed);
  void boxRows(int lastLine);
  void clearFrame();
  void markDirty(int x1, int y1, int x2, int y2);
  static void computeTaps(Taps * taps, int count, int srcStart, int srcSize, int srcTotalSize);

  TFTBaseController *      m_display;
  DrawScanlineCallback     m_callback;
  void *                   m_callbackArg;
  int                      m_linesPerCall;

  // source and its display size
  int16_t                  m_srcW;
  int16_t                  m_srcH;
  int16_t                  m_dispW;
  int16_t                  m_dispH;
  // active area of the source
  int16_t                  m_areaX;
  int16_t                  m_areaY;
  int16_t                  m_areaW;
  int16_t                  m_areaH;

  // frame (size of the viewport of the display)
  Format                   m_format;
  int16_t                  m_frameW;
  int16_t                  m_frameH;
  uint8_t *                m_frameMem;
  uint8_t * *              m_frameRows;
  uint16_t                 m_RGB565[64];   // raw pixel -> RGB565 in the panel byte order

  // mapping (setupMapping())
  volatile bool            m_mappingChanged;
  Scaling                  m_scaling;
  int16_t                  m_outX;         // output rectangle inside the frame
  int16_t                  m_outY;
  int16_t                  m_outW;
  int16_t                  m_outH;
  int8_t                   m_scaleX;       // integer scaling
  int8_t                   m_scaleY;
  Taps *                   m_colTaps;      // box filter, for each output column
  Taps *                   m_rowTaps;      // box filter, for each output row
  int16_t *                m_rowLast;      // last source line used by each output row
  int16_t                  m_nextRow;      // next output row to complete in this frame
  int16_t                  m_areaRect[4];  // active area used by the mapping: x, y, width, height

  // source lines
  uint8_t *                m_lineBuf;      // RINGLINES source lines (box filter) or the lines of one call
  uint32_t *               m_lineHash;     // hash of every source line in the previous frame
  bool                     m_ringChanged[RINGLINES];
  uint32_t *               m_hsum;         // horizontal sums of the source lines of an output row (box filter)
  uint32_t                 m_hsumHash[MAXTAPS];   // hash of the source line of each block of m_hsum
  bool                     m_hsumValid[MAXTAPS];
  bool                     m_forceAll;

  // packed channels (10 bits each) of the raw pixels, and the final conversion (see boxRows())
  uint32_t                 m_packed[64];
  uint8_t                  m_level2[WEIGHTSUM * WEIGHTSUM * 3 + 1];
  uint8_t                  m_level5[WEIGHTSUM * WEIGHTSUM * 3 + 1];
  uint8_t                  m_level6[WEIGHTSUM * WEIGHTSUM * 3 + 1];

  TaskHandle_t             m_task;
  SemaphoreHandle_t        m_mutex;
  volatile bool            m_running;
  int                      m_framePeriodUS;
  volatile uint32_t        m_frames;
  int64_t                  m_startTime;
};



} // end of namespace
