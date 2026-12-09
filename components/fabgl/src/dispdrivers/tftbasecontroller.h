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
 * @brief This file contains the fabgl::TFTBaseController definition.
 */


#include <stdint.h>
#include <stddef.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"

#include "fabglconf.h"
#include "fabutils.h"
#include "displaycontroller.h"
#include "dispdrivers/tftpanel.h"



/** @brief TFT resolution: landscape 480x320 (for example ST7796 rotated) */
#define TFT_480x320 "480x320"

/** @brief TFT resolution: portrait 320x480 (ST7796 native orientation) */
#define TFT_320x480 "320x480"

/** @brief TFT resolution: landscape 320x240 (for example ILI9341 or ST7789 rotated) */
#define TFT_320x240 "320x240"

/** @brief TFT resolution: portrait 240x320 */
#define TFT_240x320 "240x320"



namespace fabgl {



/**
 * @brief SPI bus and pins of a TFT display
 *
 * Use one of the board presets (for example TFTBusConfig::FreenoveFNK0104()) or fill the fields.
 *
 * @ingroup display
 */
struct TFTBusConfig {
  spi_host_device_t host            = SPI2_HOST;        /**< SPI peripheral (initialized by the controller, not shared) */
  gpio_num_t        MOSI            = GPIO_NUM_NC;      /**< SPI data out */
  gpio_num_t        SCLK            = GPIO_NUM_NC;      /**< SPI clock */
  gpio_num_t        CS              = GPIO_NUM_NC;      /**< Chip select (GPIO_NUM_NC = always selected) */
  gpio_num_t        DC              = GPIO_NUM_NC;      /**< Data/command select */
  gpio_num_t        RESET           = GPIO_NUM_NC;      /**< Hardware reset (GPIO_NUM_NC = software reset) */
  gpio_num_t        backlight       = GPIO_NUM_NC;      /**< Backlight (PWM, see TFTBaseController::setBacklight()) */
  bool              backlightActiveHigh = true;         /**< Backlight polarity */
  int               clock           = 40000000;         /**< SPI clock in Hz */

  /** @brief Freenove ESP32-S3 Display FNK0104 (4" ST7796 320x480): MOSI 11, SCLK 12, CS 10, DC 46, backlight 45, 80 MHz */
  static TFTBusConfig FreenoveFNK0104();
};



/**
 * @brief Base class of the TFT display controllers (SPI panels with a MIPI DCS command set)
 *
 * The frame buffer is in the ESP32 memory, in a compact format (for example 4 bits per pixel). Drawing works like
 * the VGA controllers (primitives queued by fabgl::Canvas and executed in the background), then a task converts the
 * changed areas to RGB565 and sends them to the panel with DMA. Only the changed areas (blocks of 16 columns of each
 * row, grouped in rectangles) are sent, and the drawing goes on while the DMA sends. There is no vertical sync with
 * the panel: fast animations can show some tearing.
 *
 * Applications use a derived class, such as fabgl::TFT16Controller.
 *
 * @ingroup display
 */
class TFTBaseController : public GenericBitmappedDisplayController {

public:

  TFTBaseController(int bitsPerPixel);
  ~TFTBaseController();

  // unwanted methods
  TFTBaseController(TFTBaseController const&) = delete;
  void operator=(TFTBaseController const&)    = delete;

  /**
   * @brief Initializes the SPI bus and the panel
   *
   * @param panel Panel description (for example fabgl::TFTPanel_ST7796)
   * @param bus SPI bus and pins (for example TFTBusConfig::FreenoveFNK0104())
   */
  void begin(TFTPanelInfo const & panel, TFTBusConfig const & bus);

  /**
   * @brief Initializes the Freenove ESP32-S3 Display (FNK0104): ST7796 panel, TFTBusConfig::FreenoveFNK0104()
   */
  void begin();

  /**
   * @brief Stops the background task, frees the frame buffer and the SPI bus
   */
  void end();

  /**
   * @brief Sets the resolution and allocates the frame buffer
   *
   * @param modeline Screen size as "WIDTHxHEIGHT" (for example TFT_480x320). A width larger than the height selects
   *                 the landscape orientation. It must match the panel size (rotated or not).
   * @param viewPortWidth Width of the frame buffer (-1 = screen width). Smaller viewports are centered.
   * @param viewPortHeight Height of the frame buffer (-1 = screen height).
   * @param doubleBuffered True to allocate two frame buffers (see Canvas::swapBuffers()).
   *
   * Example:
   *
   *     fabgl::TFT16Controller DisplayController;
   *     DisplayController.begin();
   *     DisplayController.setResolution(TFT_480x320);
   */
  void setResolution(char const * modeline, int viewPortWidth = -1, int viewPortHeight = -1, bool doubleBuffered = false);

  /**
   * @brief Rotates the screen by 180 degrees
   *
   * @param value True = upside down
   */
  void setUpsideDown(bool value);

  /**
   * @brief Returns the current orientation of the panel
   */
  TFTOrientation orientation()                  { return m_orientation; }

  /**
   * @brief Sets the backlight brightness
   *
   * @param level 0 (off) to 255 (maximum)
   */
  void setBacklight(int level);

  /**
   * @brief Selects the memory of the frame buffer
   *
   * Must be called before setResolution(). The default is internal RAM (fast drawing). MALLOC_CAP_SPIRAM puts it in
   * PSRAM (slower drawing, the DMA reads from internal buffers anyway).
   *
   * @param caps heap_caps_malloc() capabilities
   */
  void setFrameBufferCaps(uint32_t caps)        { m_frameBufferCaps = caps; }

  /**
   * @brief Marks an area of the frame buffer as changed, to send it to the display
   *
   * Required only when the application writes the frame buffer directly (see getScanline()). Drawing through
   * fabgl::Canvas marks the changed areas automatically.
   *
   * @param rect Changed area (viewport coordinates)
   */
  void markDirty(Rect const & rect);

  /**
   * @brief Marks the whole frame buffer as changed
   */
  void markAllDirty();

  /**
   * @brief Returns a row of the frame buffer being drawn
   *
   * After writing it, call markDirty().
   *
   * @param y Row (0 = top of the viewport)
   *
   * @return Pointer to the row
   */
  uint8_t * getScanline(int y)                  { return m_viewPort[y]; }

  /**
   * @brief Sets the maximum time spent drawing primitives before the changed areas are sent to the display
   *
   * @param value Time in microseconds (default 12000)
   */
  void setDrawingBudget(int value)              { m_drawingBudgetUS = value; }

  // abstract method of BitmappedDisplayController
  void suspendBackgroundPrimitiveExecution();

  // abstract method of BitmappedDisplayController
  void resumeBackgroundPrimitiveExecution();

  bool suspendDoubleBuffering(bool value);

  /**
   * @brief Counters of the display updates (see stats())
   */
  struct Stats {
    uint32_t updates;      /**< Number of updates sent to the display */
    uint32_t pixels;       /**< Pixels sent */
    uint32_t windows;      /**< Rectangles (panel windows) sent */
    uint32_t sendTimeUS;   /**< Time spent converting and sending rows (DMA wait included) */
    uint32_t drawTimeUS;   /**< Time spent drawing primitives in the background task */
  };

  /**
   * @brief Returns the display update counters (for performance measurements)
   */
  Stats stats()                                 { return m_stats; }

  /** @brief Resets the display update counters */
  void resetStats()                             { m_stats = { }; }

  /**
   * @brief Waits until the changed areas have been sent to the display
   *
   * Waits also for the queued primitives.
   */
  void waitUpdate();


protected:

  // converts pixels x1..x2 (x1 even, x2 odd) of a frame buffer row to RGB565 big endian
  virtual void convertRow(uint8_t const * row, int x1, int x2, uint16_t * dest) = 0;

  virtual void setupDefaultPalette() = 0;

  // abstract method of BitmappedDisplayController
  void swapBuffers();

  void rectUpdated(Rect const & updateRect);

  // frame buffer, drawing rows
  uint8_t * *             m_viewPort;

  // frame buffer, displayed rows (== m_viewPort when not double buffered)
  uint8_t * *             m_viewPortVisible;

  // the two frame buffers of double buffering (to restore them after suspendDoubleBuffering())
  uint8_t * *             m_viewPorts[2];

private:

  // memory blocks of the frame buffers
  uint8_t *               m_frameMem[2];


private:

  void sendCommand(uint8_t cmd, uint8_t const * data = nullptr, int len = 0);
  void queueTransaction(void const * data, int len, bool isData);
  bool retireTransaction(TickType_t timeout);
  void waitTransactions();
  void setupOrientation();
  void allocateViewPort(bool doubleBuffered);
  void freeViewPort();
  void sendWindow(int x1, int y1, int x2, int y2);
  void sendColor(uint16_t * buf, int bytes);
  void sendDirtyRows(bool drawWhileSending = false);
  bool drawPrimitives(int64_t budgetUS);
  uint16_t * takeBounceBuffer(bool drawWhileSending);
  void fillScreen();
  static void renderTask(void * arg);
  static void preTransfer(spi_transaction_t * t);

  TFTPanelInfo const *       m_panel;
  TFTBusConfig               m_bus;
  spi_device_handle_t        m_spi;
  TFTOrientation             m_orientation;
  bool                       m_upsideDown;
  int                        m_bitsPerPixel;
  int                        m_rowBytes;
  uint32_t                   m_frameBufferCaps;
  bool                       m_backlightReady;

  // viewport position on the screen
  int16_t                    m_viewPortX;
  int16_t                    m_viewPortY;

  // SPI transactions, all queued (commands too: no wait for the pending transfers), retired in order
  static constexpr int       TRANSACTIONS = 16;
  spi_transaction_t          m_trans[TRANSACTIONS];
  uint32_t                   m_transQueued;    // number of queued transactions
  uint32_t                   m_transRetired;   // number of completed transactions taken back

  // DMA bounce buffers (RGB565)
  static constexpr int       BOUNCE_BUFFERS = 2;
  uint16_t *                 m_bounce[BOUNCE_BUFFERS];
  uint32_t                   m_bounceTrans[BOUNCE_BUFFERS];  // transaction sending the buffer (m_transQueued value + 1, 0 = none)
  int                        m_bouncePixels;
  int                        m_nextBounce;

  // changed blocks of columns of each row (bit N = columns N << m_dirtyShift .. ((N + 1) << m_dirtyShift) - 1),
  // protected by m_dirtyLock
  uint32_t *                 m_dirtyMask;
  uint32_t *                 m_sendMask;   // copy taken by sendDirtyRows()
  int                        m_dirtyShift;
  volatile bool              m_dirty;
  portMUX_TYPE               m_dirtyLock;

  // background drawing
  TaskHandle_t               m_renderTask;
  SemaphoreHandle_t          m_drawMutex;  // held by the render task while drawing/sending, and by suspendBackgroundPrimitiveExecution()
  int                        m_drawingBudgetUS;

  Stats                      m_stats;
};



} // end of namespace
