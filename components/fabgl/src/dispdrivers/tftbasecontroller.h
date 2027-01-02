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
#include "esp_lcd_types.h"

#include "fabglconf.h"
#if FABGL_HAS_RGB_PANEL
  #include "esp_lcd_panel_rgb.h"
#endif
#include "fabutils.h"
#include "displaycontroller.h"
#include "dispdrivers/tftpanel.h"



/** @brief TFT resolution: landscape 480x320 (for example ST7796 rotated) */
#define TFT_480x320 "480x320"

/** @brief TFT resolution: portrait 320x480 (ST7796 native orientation) */
#define TFT_320x480 "320x480"

/** @brief TFT resolution: landscape 800x480 (RGB parallel panels) */
#define TFT_800x480 "800x480"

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
 * @brief Timings and pins of an RGB parallel panel (ESP32-S3 LCD peripheral, 16 bit RGB565 bus)
 *
 * Use one of the board presets (for example TFTRGBPanelConfig::FreenoveFNK0115()) or fill the fields.
 *
 * @ingroup display
 */
struct TFTRGBPanelConfig {
  int16_t           width           = 800;              /**< Horizontal resolution */
  int16_t           height          = 480;              /**< Vertical resolution */
  uint32_t          pixelClock      = 13000000;         /**< Pixel clock in Hz */
  uint16_t          HSyncPulse      = 4;                /**< Horizontal sync width (pixel clocks) */
  uint16_t          HBackPorch      = 8;                /**< Horizontal back porch (pixel clocks) */
  uint16_t          HFrontPorch     = 4;                /**< Horizontal front porch (pixel clocks) */
  uint16_t          VSyncPulse      = 4;                /**< Vertical sync width (lines) */
  uint16_t          VBackPorch      = 8;                /**< Vertical back porch (lines) */
  uint16_t          VFrontPorch     = 4;                /**< Vertical front porch (lines) */
  bool              pixelClockActiveNeg = true;         /**< Data clocked out on the falling edge of the pixel clock */
  gpio_num_t        HSYNC           = GPIO_NUM_NC;      /**< Horizontal sync */
  gpio_num_t        VSYNC           = GPIO_NUM_NC;      /**< Vertical sync */
  gpio_num_t        DE              = GPIO_NUM_NC;      /**< Data enable (GPIO_NUM_NC = not used) */
  gpio_num_t        PCLK            = GPIO_NUM_NC;      /**< Pixel clock */
  gpio_num_t        data[16]        = { };              /**< Data lines: B0..B4, G0..G5, R0..R4 */
  gpio_num_t        backlight       = GPIO_NUM_NC;      /**< Backlight (PWM, see TFTBaseController::setBacklight()) */
  bool              backlightActiveHigh = true;         /**< Backlight polarity */
  int16_t           bounceLines     = 10;               /**< Lines of each of the two internal DMA bounce buffers (must divide the height) */

  /** @brief Freenove ESP32-S3 Display FNK0115 (5" and 4.3" IPS 800x480): 13 MHz, backlight GPIO 2 */
  static TFTRGBPanelConfig FreenoveFNK0115();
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
 * RGB parallel panels (ESP32-S3, see begin(TFTRGBPanelConfig const &)) are refreshed continuously by the LCD peripheral:
 * an interrupt converts the frame buffer to RGB565 into two small internal bounce buffers, line by line, so the
 * frame buffer (in PSRAM by default) keeps its compact format and the changes are shown at the next refresh.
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
   * @brief Initializes an RGB parallel panel (ESP32-S3 only)
   *
   * Only the landscape orientation of the panel is supported (no rotation, no upside down).
   *
   * @param panel Timings and pins (for example TFTRGBPanelConfig::FreenoveFNK0115())
   */
  void begin(TFTRGBPanelConfig const & panel);

  /**
   * @brief Initializes the display of the board (see fabgl::Board)
   *
   * Freenove FNK0115: RGB panel 800x480 (TFTRGBPanelConfig::FreenoveFNK0115()). Other boards: Freenove FNK0104,
   * ST7796 panel 480x320 (TFTBusConfig::FreenoveFNK0104()).
   */
  void begin();

  /**
   * @brief Returns true when the display is an RGB parallel panel
   */
  bool isRGBPanel()                             { return m_rgbPanel != nullptr; }

  /**
   * @brief Returns the native size of the panel, in the landscape orientation
   *
   * Valid after begin(). For example 480x320 (FNK0104) or 800x480 (FNK0115).
   *
   * @param width Receives the width
   * @param height Receives the height
   */
  void getPanelSize(int * width, int * height);

  /**
   * @brief Stops the background task, frees the frame buffer and the SPI bus
   */
  void end();

  /**
   * @brief Sets the resolution and allocates the frame buffer
   *
   * @param modeline Screen size as "WIDTHxHEIGHT" (for example TFT_480x320). A width larger than the height selects
   *                 the landscape orientation. It must match the panel size (rotated or not). nullptr = native
   *                 landscape size of the panel. RGB panels: always the panel size.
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
   * @brief Enlarges the viewport to fill the panel
   *
   * Must be called before setResolution(). A viewport smaller than the panel is shown with the largest enlargement that fits:
   * 1.5 (the added pixels have the mean color of their neighbors), 2, 3 or 4 times, centered. For example 320x200
   * becomes 480x300 on a 480x320 panel and 640x400 on a 800x480 one. The application draws in the coordinates of the
   * viewport and the frame buffer keeps its size: games written for a VGA resolution can keep their layout.
   * The touch screen coordinates (fabgl::TouchScreen) are not adapted.
   *
   * @param value True = enlarge, false = one pixel of the panel for each pixel of the viewport (default)
   *
   * Example:
   *
   *     fabgl::TFTController DisplayController;
   *     DisplayController.begin();
   *     DisplayController.setAutoZoom(true);
   *     DisplayController.setResolution(nullptr, 320, 200);
   */
  void setAutoZoom(bool value)                  { m_autoZoom = value; }

  /**
   * @brief Returns the enlargement of the viewport (see setAutoZoom())
   *
   * @return 1, 1.5, 2, 3 or 4
   */
  float zoom()                                  { return m_zoom / 2.0f; }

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
   * Must be called before setResolution(). The default is internal RAM (fast drawing) for SPI panels and PSRAM for
   * RGB panels (800x480 at 4 bits per pixel = 192 KB) and for fabgl::TFTController (480x320 at 16 bits per pixel = 300 KB). MALLOC_CAP_SPIRAM puts it in PSRAM (slower drawing, the
   * DMA reads from internal buffers anyway).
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

  /**
   * @brief Converts pixels x1..x2 of a row of an external frame (see setExternalFrame()) to RGB565
   *
   * The pixels must be written in the byte order of the panel (see RGB565BigEndian()). It may run in an interrupt
   * (RGB panels): put it in IRAM and don't touch flash memory.
   */
  typedef void (*ExternalRowConverter)(void * context, uint8_t const * row, int x1, int x2, uint16_t * dest);

  /**
   * @brief Shows an external frame instead of the frame buffer of the controller
   *
   * The display shows rows of memory owned by the application (in any pixel format), converted to RGB565 by the
   * converter. The frame has the size of the viewport. After changing it, call markDirty(). The frame buffer of the
   * controller (and the drawing of fabgl::Canvas) is kept: setExternalFrame(nullptr) shows it again.
   * Used by fabgl::ScanlineView (emulated video adapters) to share the panel with the user interface.
   *
   * @param rows One pointer for each row of the viewport (nullptr = show the frame buffer of the controller)
   * @param converter Converts a part of a row to RGB565
   * @param context Passed to the converter
   */
  void setExternalFrame(uint8_t * const * rows, ExternalRowConverter converter = nullptr, void * context = nullptr);

  /**
   * @brief Returns the byte order of the RGB565 pixels sent to the panel
   *
   * @return True = big endian (SPI panels), false = little endian (RGB panels)
   */
  bool RGB565BigEndian()                        { return m_rgbPanel == nullptr; }

  /**
   * @brief Starts the direct mode: the application sends finished RGB565 pixels, without frame buffer nor primitives
   *
   * To call after begin(), instead of setResolution(): landscape orientation, native size of the panel. The backlight stays
   * off until setBacklight(). fabgl::Canvas can't be used. Only one task may send. Used by FabTouch (touch/fabtouch.h).
   *
   * SPI panels: directBuffer() then directSend(). RGB panels: directShow().
   */
  void beginDirect();

  /**
   * @brief SPI panels: returns a free DMA buffer (internal RAM), waiting for the transfers in progress if needed
   *
   * @param pixels Receives the size of the buffer, in pixels
   */
  uint16_t * directBuffer(int * pixels);

  /**
   * @brief SPI panels: sends pixels of the last buffer taken with directBuffer() to an area of the screen, without waiting
   *
   * It can be called more than once for the same buffer, for areas with their pixels one after the other.
   *
   * @param x Left column
   * @param y Top row
   * @param width Columns
   * @param height Rows
   * @param pixels Inside the buffer: width * height big endian RGB565 pixels, an even number
   */
  void directSend(int x, int y, int width, int height, uint16_t * pixels);

  /**
   * @brief RGB panels: shows a frame (little endian RGB565 pixels, size of the panel) from the next refresh
   *
   * @param rows A pointer for each row, in internal RAM
   *
   * The previous frame is read until directWaitShown() returns.
   */
  void directShow(uint16_t * const * rows);

  /** @brief RGB panels: waits until the frame passed to directShow() is the one on the screen */
  void directWaitShown();

  /**
   * @brief RGB panels: true while the LCD interrupt copies some rows of the frame from the PSRAM
   *
   * The panel can't wait: whoever writes in the PSRAM from the other core should stop in the meantime (at most a row of pixels at a
   * time), otherwise the copy takes too long and the picture flickers. Never wait for it in the core of the interrupt.
   */
  bool volatile const * directBusy() const      { return &m_directBusy; }



protected:

  // converts pixels x1..x2 (x1 even, x2 odd) of a frame buffer row to RGB565, big endian (SPI panels) or little
  // endian (RGB panels, see rgb565BigEndian())
  virtual void convertRow(uint8_t const * row, int x1, int x2, uint16_t * dest) = 0;

  virtual void setupDefaultPalette() = 0;

  // abstract method of BitmappedDisplayController
  void swapBuffers();

  void rectUpdated(Rect const & updateRect);

  // byte order of the RGB565 pixels made by convertRow(): true = big endian (SPI panels)
  bool rgb565BigEndian()                        { return m_rgbPanel == nullptr; }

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
  void createRenderTask();
  void convertVisibleRow(int y, int x1, int x2, uint16_t * dest);
  void convertZoomedRow(int y, int x1, int x2, uint16_t * dest);
  void markSpritesDirty();
  #if FABGL_HAS_RGB_PANEL
  static bool RGBBounceEmpty(esp_lcd_panel_handle_t panel, void * buffer, int posPixels, int bytes, void * ctx);
  static bool RGBVSync(esp_lcd_panel_handle_t panel, esp_lcd_rgb_panel_event_data_t const * edata, void * ctx);
  #endif

  TFTPanelInfo const *       m_panel;
  TFTBusConfig               m_bus;
  spi_device_handle_t        m_spi;
  TFTOrientation             m_orientation;
  bool                       m_upsideDown;
  int                        m_bitsPerPixel;
  int                        m_rowBytes;
  uint32_t                   m_frameBufferCaps;   // 0 = default
  bool                       m_backlightReady;

  // viewport position on the screen
  int16_t                    m_viewPortX;
  int16_t                    m_viewPortY;

  // enlargement of the viewport, in halves (2 = 1x, 3 = 1.5x, 4 = 2x...)
  bool                       m_autoZoom;
  int                        m_zoom;
  uint16_t *                 m_zoomRow;    // work buffer of convertZoomedRow() (1.5x)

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

  // RGB parallel panel (nullptr = SPI panel)
  esp_lcd_panel_handle_t     m_rgbPanel;
  TFTRGBPanelConfig          m_rgbConfig;
  SemaphoreHandle_t          m_vsync;      // given at every vertical sync (RGB panels)

  // external frame (see setExternalFrame())
  uint8_t * const * volatile m_extRows;
  ExternalRowConverter       m_extConverter;
  void *                     m_extContext;

  // direct mode (see beginDirect())
  bool                        m_direct;
  int16_t                     m_directArea[4];   // window of the panel: x1, x2, y1, y2
  uint16_t * const * volatile m_directFrame;     // RGB panels: frame on the screen
  bool volatile               m_directBusy;      // the interrupt is reading m_directFrame
  uint16_t * const * volatile m_directNext;      // frame to show from the next refresh, nullptr = none
};



} // end of namespace
