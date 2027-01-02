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
 * @brief This file contains the fabgl::VGAPalettedController definition.
 */


#include <stdint.h>
#include <stddef.h>
#include <atomic>

#include "driver/gpio.h"

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#include "fabglconf.h"
#include "fabutils.h"
#include "devdrivers/swgenerator.h"
#include "displaycontroller.h"
#include "dispdrivers/vgabasecontroller.h"




namespace fabgl {






/**
* @brief Base class for palette-based bitmapped controllers, such as VGA16Controller, VGA8Controller, etc.
*
* @ingroup display
*/
class VGAPalettedController : public VGABaseController {

public:

  // line buffers used when the frame buffer is in PSRAM: the video interrupt converts half of them at a time, so
  // the slow periods of the PSRAM (another core drawing into it, Bluetooth running code from flash: flash and PSRAM
  // share the SPI bus) are absorbed by the lines prepared in advance. 16 were not enough with Bluetooth.
  static constexpr int PSRAMLinesCount = 32;

  VGAPalettedController(int linesCount, int columnsQuantum, NativePixelFormat nativePixelFormat, int viewPortRatioDiv, int viewPortRatioMul, intr_handler_t isrHandler);
  ~VGAPalettedController();

  // unwanted methods
  VGAPalettedController(VGAPalettedController const&) = delete;
  void operator=(VGAPalettedController const&)        = delete;

  void end();

  // abstract method of BitmappedDisplayController
  void suspendBackgroundPrimitiveExecution();

  // import "modeline" version of setResolution
  using VGABaseController::setResolution;

  void setResolution(VGATimings const& timings, int viewPortWidth = -1, int viewPortHeight = -1, bool doubleBuffered = false);

  int getPaletteSize();

  virtual int colorsCount()      { return getPaletteSize(); }

  /**
   * @brief Determines the maximum time allowed to process primitives
   *
   * Primitive processing always starts at the beginning of the vertical blank.
   * Since this period is short, not all primitives may be processed, and processing them all may take several frames.
   * Allowing up to half a frame increases drawing speed, but may cause some flickering.
   *
   * The default is false (fast drawing, possible flickering).
   *
   * @param value True = processing time is limited to the vertical blank (slower, no flickering). False = processing time can extend to half a frame (faster, may flicker).
   */
  void setProcessPrimitivesOnBlank(bool value)          { m_processPrimitivesOnBlank = value; }

  /**
   * @brief Scrolls a group of rows exchanging their pointers, without copying the pixels
   *
   * The rows that leave the group on one side come back on the other one: the application draws them again. To use
   * only when nothing else is drawing (no double buffering).
   *
   * @param y First row
   * @param height Number of rows
   * @param dy Movement in rows, positive = down
   */
  void rotateRows(int y, int height, int dy);

  /**
   * @brief With two frame buffers: shows the one that has been drawn, from the first row of the next picture
   *
   * For the applications that write the frame buffer directly (getScanline()). The other buffer can be drawn only when
   * framePending() returns false.
   */
  void showFrame();

  /** @brief Rows of the frame to draw, or of the one shown (the same with a single frame buffer) */
  volatile uint8_t * * frameRows(bool visible)  { return visible ? m_viewPortVisible : m_viewPort; }

  /** @brief True until the frame of showFrame() is on the screen */
  static bool framePending()                    { return s_viewPortNext != nullptr; }

  /** @brief Returns the row that the video interrupt is going to prepare (a little ahead of the one on the screen) */
  static int currentScanLine()                  { return s_scanLine; }

  // returns "static" version of m_viewPort
  static uint8_t * sgetScanline(int y)                  { return (uint8_t*) s_viewPort[y]; }

  // abstract method of BitmappedDisplayController
  NativePixelFormat nativePixelFormat()                 { return m_nativePixelFormat; }
  
  virtual bool suspendDoubleBuffering(bool value);

  /**
   * @brief Sets the memory where the frame buffer is allocated
   *
   * Must be called before setResolution(). The default is internal RAM (MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL).
   * MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT puts the frame buffer in PSRAM (requires CONFIG_SPIRAM_USE_MALLOC or
   * CONFIG_SPIRAM_USE_CAPS_ALLOC): the video DMA still reads only a few line buffers in internal RAM, filled by the
   * video interrupt from the frame buffer, so higher resolutions use almost no internal RAM.
   * Costs: the video interrupt reads the PSRAM (more CPU time on its core, PSRAM at 80 MHz recommended), the drawing
   * is slower, PSRAMLinesCount line buffers are used instead of the default (more internal RAM, absorb the PSRAM
   * stalls), and while the flash cache is disabled (NVS/SPIFFS accesses) the video interrupt doesn't run: the last
   * prepared lines are shown again (flickering during many flash accesses in a row: do them before setResolution()).
   * On ESP32 with two cores the frame buffer goes to the PSRAM half cached with the video core, and the primitives
   * are drawn on the video core (accesses to the PSRAM from the other core slowed down the video interrupt).
   * If the PSRAM is not available the frame buffer goes to internal RAM.
   *
   * @param caps Heap capabilities of the frame buffer (see heap_caps_malloc()).
   */
  void setFrameBufferCaps(uint32_t caps)                { m_frameBufferCaps = caps; }

  /**
   * @brief Returns the value set with setFrameBufferCaps()
   */
  uint32_t frameBufferCaps()                            { return m_frameBufferCaps; }

  /**
   * @brief Makes the drawing colors select the most similar entries of the current palette
   *
   * setPaletteItem() changes only what an entry shows: the drawing colors are still mapped to the entries of the default
   * palette. Call this after setting a new palette to map them to it.
   */
  void updateColorMapping()                             { updateRGB2PaletteLUT(); }

  /**
   * @brief Returns true when the frame buffer has been allocated in PSRAM
   */
  bool isFrameBufferInPSRAM()                           { return m_frameBufferExternal; }


protected:

  void init();

  virtual void setupDefaultPalette() = 0;

  void updateRGB2PaletteLUT();
  void calculateAvailableCyclesForDrawings();
  static void primitiveExecTask(void * arg);

  uint8_t RGB888toPaletteIndex(RGB888 const & rgb) {
    return m_packedRGB222_to_PaletteIndex[RGB888toPackedRGB222(rgb)];
  }

  uint8_t RGB2222toPaletteIndex(uint8_t value) {
    return m_packedRGB222_to_PaletteIndex[value & 0b00111111];
  }

  uint8_t RGB8888toPaletteIndex(RGBA8888 value) {
    return RGB888toPaletteIndex(RGB888(value.R, value.G, value.B));
  }

  // abstract method of BitmappedDisplayController
  void swapBuffers();


  TaskHandle_t                m_primitiveExecTask;

  volatile uint8_t * *        m_lines;

  // optimization: clones of m_viewPort and m_viewPortVisible
  static volatile uint8_t * * s_viewPort;
  static volatile uint8_t * * s_viewPortVisible;

  // frame that replaces s_viewPortVisible at the first row of the next picture (nullptr = none)
  static volatile uint8_t * * volatile s_viewPortNext;

  // called by the video interrupt with the first row that it is going to read
  static inline __attribute__((always_inline)) void checkNextFrame(int scanLine) {
    if (scanLine == 0 && s_viewPortNext) {
      s_viewPortVisible = s_viewPortNext;
      s_viewPortNext    = nullptr;
    }
  }

  static lldesc_t volatile *  s_frameResetDesc;

  // distance (in descriptors) between two consecutive EOF descriptors (every linesCount / 2 visible rows)
  static volatile int         s_eofStride;

  // sets s_scanLine to the visible row of an EOF descriptor (from its position in the chain), so a lost EOF
  // interrupt doesn't shift the following lines until the end of the frame
  static inline __attribute__((always_inline)) void syncScanLine(lldesc_t const volatile * desc, int halfLines) {
    int const d = desc - s_frameResetDesc;
    int const stride = s_eofStride;
    if (d == 0)
      s_scanLine = 0;
    else if (stride > 0 && d > 0 && d % stride == 0)
      s_scanLine = d / stride * halfLines;
  }

  static volatile int         s_scanLine;

  RGB222 *                    m_palette;

  // number of line buffers (DMA): the default of the controller, PSRAMLinesCount with the frame buffer in PSRAM
  int                         m_linesCount;

  // frame buffer in PSRAM: the video interrupt is not an IRAM interrupt (it must not run while the flash cache is disabled)
  volatile bool               m_frameBufferExternal;


private:

  void allocateViewPort();
  void freeViewPort();
  void checkViewPortSize();
  void guardMousePointer(Rect & updateRect, uint32_t startCycle);
  void onSetupDMABuffer(lldesc_t volatile * buffer, bool isStartOfVertFrontPorch, int scan, bool isVisible, int visibleRow);

  // Maximum time (in CPU cycles) available for primitives drawing
  volatile uint32_t           m_primitiveExecTimeoutCycles;

  volatile bool               m_taskProcessingPrimitives;

  // true = allowed time to process primitives is limited to the vertical blank. Slow, but avoid flickering
  // false = allowed time is the half of an entire frame. Fast, but may flick
  bool                        m_processPrimitivesOnBlank;

  uint8_t                     m_packedRGB222_to_PaletteIndex[64];

  // configuration
  int                         m_defaultLinesCount;   // viewport height must be divisible by m_linesCount
  int                         m_columnsQuantum; // viewport width must be divisble by m_columnsQuantum
  NativePixelFormat           m_nativePixelFormat;
  int                         m_viewPortRatioDiv;
  int                         m_viewPortRatioMul;
  intr_handler_t              m_isrHandler;
  uint32_t                    m_frameBufferCaps;


};



} // end of namespace








