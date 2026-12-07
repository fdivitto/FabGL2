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
#if FABGL_HAS_TFT   // SPI TFT panels (esp_lcd), not in the FabGL Emulator



#include <string.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_lcd_io_spi.h"
#include "driver/ledc.h"

#include "fabutils.h"
#include "tftbasecontroller.h"



#pragma GCC optimize ("O2")



namespace fabgl {


static const char * TAG = "TFT";


// MIPI DCS commands
static constexpr uint8_t TFT_SWRESET = 0x01;
static constexpr uint8_t TFT_SLPOUT  = 0x11;
static constexpr uint8_t TFT_INVOFF  = 0x20;
static constexpr uint8_t TFT_INVON   = 0x21;
static constexpr uint8_t TFT_DISPON  = 0x29;
static constexpr uint8_t TFT_CASET   = 0x2A;
static constexpr uint8_t TFT_RASET   = 0x2B;
static constexpr uint8_t TFT_RAMWR   = 0x2C;
static constexpr uint8_t TFT_MADCTL  = 0x36;
static constexpr uint8_t TFT_COLMOD  = 0x3A;

// size of each DMA bounce buffer, in pixels (2 bytes each)
static constexpr int BOUNCE_PIXELS = 480 * 12;

// backlight PWM
static constexpr ledc_mode_t      BACKLIGHT_MODE    = LEDC_LOW_SPEED_MODE;
static constexpr ledc_timer_t     BACKLIGHT_TIMER   = LEDC_TIMER_3;
static constexpr ledc_channel_t   BACKLIGHT_CHANNEL = LEDC_CHANNEL_7;

// render task
static constexpr int RENDERTASK_STACK_SIZE = 3072;
static constexpr int RENDERTASK_PRIORITY   = 5;
static constexpr int RENDERTASK_IDLE_MS    = 10;   // maximum delay of the changes made outside the render task



TFTBusConfig TFTBusConfig::FreenoveFNK0104()
{
  TFTBusConfig bus;
  bus.host      = SPI2_HOST;
  bus.MOSI      = (gpio_num_t) 11;
  bus.SCLK      = (gpio_num_t) 12;
  bus.CS        = (gpio_num_t) 10;
  bus.DC        = (gpio_num_t) 46;
  bus.RESET     = GPIO_NUM_NC;
  bus.backlight = (gpio_num_t) 45;
  bus.backlightActiveHigh = true;
  bus.clock     = 80000000;
  return bus;
}



TFTBaseController::TFTBaseController(int bitsPerPixel)
  : m_viewPort(nullptr),
    m_viewPortVisible(nullptr),
    m_viewPorts { nullptr, nullptr },
    m_frameMem { nullptr, nullptr },
    m_panel(nullptr),
    m_io(nullptr),
    m_orientation(TFTOrientation::Landscape),
    m_upsideDown(false),
    m_bitsPerPixel(bitsPerPixel),
    m_rowBytes(0),
    m_frameBufferCaps(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
    m_backlightReady(false),
    m_viewPortX(0),
    m_viewPortY(0),
    m_bounce { },
    m_bouncePixels(0),
    m_nextBounce(0),
    m_bounceFree(nullptr),
    m_dirtyX1(nullptr),
    m_dirtyX2(nullptr),
    m_sendX1(nullptr),
    m_sendX2(nullptr),
    m_dirty(false),
    m_dirtyLock(portMUX_INITIALIZER_UNLOCKED),
    m_renderTask(nullptr),
    m_drawMutex(nullptr),
    m_drawingBudgetUS(12000),
    m_stats { }
{
}


TFTBaseController::~TFTBaseController()
{
  end();
}


void TFTBaseController::begin()
{
  begin(TFTPanel_ST7796, TFTBusConfig::FreenoveFNK0104());
}


void TFTBaseController::begin(TFTPanelInfo const & panel, TFTBusConfig const & bus)
{
  m_panel = &panel;
  m_bus   = bus;

  // backlight off until the first frame has been sent
  if (m_bus.backlight != GPIO_NUM_NC) {
    gpio_reset_pin(m_bus.backlight);
    gpio_set_direction(m_bus.backlight, GPIO_MODE_OUTPUT);
    gpio_set_level(m_bus.backlight, m_bus.backlightActiveHigh ? 0 : 1);
  }

  m_bouncePixels = BOUNCE_PIXELS;

  spi_bus_config_t buscfg = { };
  buscfg.mosi_io_num     = m_bus.MOSI;
  buscfg.miso_io_num     = GPIO_NUM_NC;
  buscfg.sclk_io_num     = m_bus.SCLK;
  buscfg.quadwp_io_num   = GPIO_NUM_NC;
  buscfg.quadhd_io_num   = GPIO_NUM_NC;
  buscfg.max_transfer_sz = m_bouncePixels * 2;
  ESP_ERROR_CHECK(spi_bus_initialize(m_bus.host, &buscfg, SPI_DMA_CH_AUTO));

  esp_lcd_panel_io_spi_config_t iocfg = { };
  iocfg.cs_gpio_num         = m_bus.CS;
  iocfg.dc_gpio_num         = m_bus.DC;
  iocfg.spi_mode            = 0;
  iocfg.pclk_hz             = m_bus.clock;
  iocfg.trans_queue_depth   = BOUNCE_BUFFERS + 2;
  iocfg.on_color_trans_done = colorTransDone;
  iocfg.user_ctx            = this;
  iocfg.lcd_cmd_bits        = 8;
  iocfg.lcd_param_bits      = 8;
  ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t) m_bus.host, &iocfg, &m_io));

  for (int i = 0; i < BOUNCE_BUFFERS; ++i)
    m_bounce[i] = (uint16_t*) heap_caps_malloc(m_bouncePixels * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  m_bounceFree = xSemaphoreCreateCounting(BOUNCE_BUFFERS, BOUNCE_BUFFERS);

  m_drawMutex = xSemaphoreCreateRecursiveMutex();

  // hardware or software reset
  if (m_bus.RESET != GPIO_NUM_NC) {
    gpio_reset_pin(m_bus.RESET);
    gpio_set_direction(m_bus.RESET, GPIO_MODE_OUTPUT);
    gpio_set_level(m_bus.RESET, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(m_bus.RESET, 1);
  } else {
    sendCommand(TFT_SWRESET);
  }
  vTaskDelay(pdMS_TO_TICKS(120));
  sendCommand(TFT_SLPOUT);
  vTaskDelay(pdMS_TO_TICKS(120));

  for (int i = 0; i < m_panel->initCommandsCount; ++i) {
    auto const & c = m_panel->initCommands[i];
    sendCommand(c.cmd, c.data, c.len);
    if (c.delayMS)
      vTaskDelay(pdMS_TO_TICKS(c.delayMS));
  }

  uint8_t colmod = 0x55;  // 16 bits per pixel
  sendCommand(TFT_COLMOD, &colmod, 1);
  sendCommand(m_panel->invertColors ? TFT_INVON : TFT_INVOFF);
}


void TFTBaseController::end()
{
  if (m_renderTask) {
    xSemaphoreTakeRecursive(m_drawMutex, portMAX_DELAY);
    vTaskDelete(m_renderTask);
    m_renderTask = nullptr;
    xSemaphoreGiveRecursive(m_drawMutex);
  }
  if (m_io) {
    setBacklight(0);
    esp_lcd_panel_io_del(m_io);
    m_io = nullptr;
    spi_bus_free(m_bus.host);
  }
  if (m_backlightReady) {
    ledc_stop(BACKLIGHT_MODE, BACKLIGHT_CHANNEL, m_bus.backlightActiveHigh ? 0 : 1);
    m_backlightReady = false;
  }
  for (int i = 0; i < BOUNCE_BUFFERS; ++i) {
    heap_caps_free(m_bounce[i]);
    m_bounce[i] = nullptr;
  }
  if (m_bounceFree) {
    vSemaphoreDelete(m_bounceFree);
    m_bounceFree = nullptr;
  }
  if (m_drawMutex) {
    vSemaphoreDelete(m_drawMutex);
    m_drawMutex = nullptr;
  }
  freeViewPort();
}


void TFTBaseController::sendCommand(uint8_t cmd, uint8_t const * data, int len)
{
  esp_lcd_panel_io_tx_param(m_io, cmd, data, len);
}


void TFTBaseController::setupOrientation()
{
  int o = (int) m_orientation;
  uint8_t madctl = m_panel->madctl[o];
  sendCommand(TFT_MADCTL, &madctl, 1);
}


void TFTBaseController::setResolution(char const * modeline, int viewPortWidth, int viewPortHeight, bool doubleBuffered)
{
  if (!m_io) {
    ESP_LOGE(TAG, "setResolution() called before begin()");
    return;
  }

  int width = m_panel->height, height = m_panel->width;   // default: landscape
  if (modeline)
    sscanf(modeline, "%dx%d", &width, &height);
  bool landscape = width > height;
  if ((landscape ? height : width) != m_panel->width || (landscape ? width : height) != m_panel->height) {
    ESP_LOGW(TAG, "resolution %dx%d doesn't match the panel %dx%d", width, height, m_panel->width, m_panel->height);
    width  = landscape ? m_panel->height : m_panel->width;
    height = landscape ? m_panel->width  : m_panel->height;
  }

  if (m_renderTask) {
    // stop drawing and sending (a new resolution while running)
    xSemaphoreTakeRecursive(m_drawMutex, portMAX_DELAY);
    vTaskDelete(m_renderTask);
    m_renderTask = nullptr;
    xSemaphoreGiveRecursive(m_drawMutex);
  }
  freeViewPort();

  m_orientation = landscape ? (m_upsideDown ? TFTOrientation::LandscapeInverted : TFTOrientation::Landscape)
                            : (m_upsideDown ? TFTOrientation::PortraitInverted  : TFTOrientation::Portrait);
  setupOrientation();

  setScreenSize(width, height);
  m_viewPortWidth  = (viewPortWidth  < 0 ? width  : imin(viewPortWidth,  width)) & ~1;
  m_viewPortHeight =  viewPortHeight < 0 ? height : imin(viewPortHeight, height);
  m_viewPortX      = (width  - m_viewPortWidth)  / 2;
  m_viewPortY      = (height - m_viewPortHeight) / 2;

  setDoubleBuffered(doubleBuffered);
  allocateViewPort(doubleBuffered);

  resetPaintState();
  setupDefaultPalette();

  // black screen (the area outside the viewport stays black), then display on
  fillScreen();
  markAllDirty();
  sendDirtyRows();
  sendCommand(TFT_DISPON);
  setBacklight(255);

  xTaskCreatePinnedToCore(renderTask, "TFT", RENDERTASK_STACK_SIZE, this, RENDERTASK_PRIORITY, &m_renderTask, CoreUsage::quietCore());
}


void TFTBaseController::setUpsideDown(bool value)
{
  if (value != m_upsideDown) {
    m_upsideDown = value;
    if (m_renderTask) {
      xSemaphoreTakeRecursive(m_drawMutex, portMAX_DELAY);
      switch (m_orientation) {
        case TFTOrientation::Portrait:          m_orientation = TFTOrientation::PortraitInverted;  break;
        case TFTOrientation::PortraitInverted:  m_orientation = TFTOrientation::Portrait;          break;
        case TFTOrientation::Landscape:         m_orientation = TFTOrientation::LandscapeInverted; break;
        case TFTOrientation::LandscapeInverted: m_orientation = TFTOrientation::Landscape;         break;
      }
      setupOrientation();
      fillScreen();
      markAllDirty();
      xSemaphoreGiveRecursive(m_drawMutex);
    }
  }
}


void TFTBaseController::setBacklight(int level)
{
  if (m_bus.backlight == GPIO_NUM_NC)
    return;
  level = iclamp(level, 0, 255);
  if (!m_backlightReady) {
    ledc_timer_config_t tcfg = { };
    tcfg.speed_mode      = BACKLIGHT_MODE;
    tcfg.duty_resolution = LEDC_TIMER_8_BIT;
    tcfg.timer_num       = BACKLIGHT_TIMER;
    tcfg.freq_hz         = 5000;
    tcfg.clk_cfg         = LEDC_AUTO_CLK;
    ledc_timer_config(&tcfg);
    ledc_channel_config_t ccfg = { };
    ccfg.gpio_num   = m_bus.backlight;
    ccfg.speed_mode = BACKLIGHT_MODE;
    ccfg.channel    = BACKLIGHT_CHANNEL;
    ccfg.timer_sel  = BACKLIGHT_TIMER;
    ccfg.duty       = 0;
    ccfg.flags.output_invert = m_bus.backlightActiveHigh ? 0 : 1;
    ledc_channel_config(&ccfg);
    m_backlightReady = true;
  }
  ledc_set_duty(BACKLIGHT_MODE, BACKLIGHT_CHANNEL, level == 255 ? 256 : level);  // 256 = always on
  ledc_update_duty(BACKLIGHT_MODE, BACKLIGHT_CHANNEL);
}


void TFTBaseController::allocateViewPort(bool doubleBuffered)
{
  m_rowBytes = (m_viewPortWidth * m_bitsPerPixel + 7) / 8;
  int buffers = doubleBuffered ? 2 : 1;
  for (int b = 0; b < buffers; ++b) {
    auto rows = (uint8_t**) heap_caps_malloc(sizeof(uint8_t*) * m_viewPortHeight, MALLOC_CAP_32BIT | MALLOC_CAP_INTERNAL);
    auto mem  = (uint8_t*) heap_caps_malloc(m_rowBytes * m_viewPortHeight, m_frameBufferCaps);
    if (!mem) {
      ESP_LOGW(TAG, "not enough memory for the frame buffer (%d bytes), trying PSRAM", m_rowBytes * m_viewPortHeight);
      mem = (uint8_t*) heap_caps_malloc(m_rowBytes * m_viewPortHeight, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    }
    if (!mem) {
      ESP_LOGE(TAG, "no memory for the frame buffer");
      abort();
    }
    memset(mem, 0, m_rowBytes * m_viewPortHeight);
    for (int y = 0; y < m_viewPortHeight; ++y)
      rows[y] = mem + y * m_rowBytes;
    m_viewPorts[b] = rows;
    m_frameMem[b]  = mem;
  }
  m_viewPort        = m_viewPorts[0];
  m_viewPortVisible = doubleBuffered ? m_viewPorts[1] : m_viewPorts[0];

  m_dirtyX1 = (int16_t*) heap_caps_malloc(sizeof(int16_t) * m_viewPortHeight * 4, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  m_dirtyX2 = m_dirtyX1 + m_viewPortHeight;
  m_sendX1  = m_dirtyX2 + m_viewPortHeight;
  m_sendX2  = m_sendX1  + m_viewPortHeight;
  for (int y = 0; y < m_viewPortHeight; ++y) {
    m_dirtyX1[y] = SHRT_MAX;
    m_dirtyX2[y] = SHRT_MIN;
  }
  m_dirty = false;
}


void TFTBaseController::freeViewPort()
{
  for (int b = 0; b < 2; ++b) {
    // the row pointers may have been swapped (VScroll): free the blocks
    heap_caps_free(m_frameMem[b]);
    heap_caps_free(m_viewPorts[b]);
    m_frameMem[b]  = nullptr;
    m_viewPorts[b] = nullptr;
  }
  m_viewPort = m_viewPortVisible = nullptr;
  heap_caps_free(m_dirtyX1);
  m_dirtyX1 = m_dirtyX2 = m_sendX1 = m_sendX2 = nullptr;
}


void TFTBaseController::markDirty(Rect const & rect)
{
  int x1 = imax(rect.X1, 0);
  int x2 = imin(rect.X2, m_viewPortWidth - 1);
  int y1 = imax(rect.Y1, 0);
  int y2 = imin(rect.Y2, m_viewPortHeight - 1);
  if (x1 > x2 || y1 > y2 || !m_dirtyX1)
    return;
  portENTER_CRITICAL(&m_dirtyLock);
  for (int y = y1; y <= y2; ++y) {
    if (x1 < m_dirtyX1[y])
      m_dirtyX1[y] = x1;
    if (x2 > m_dirtyX2[y])
      m_dirtyX2[y] = x2;
  }
  m_dirty = true;
  portEXIT_CRITICAL(&m_dirtyLock);
}


void TFTBaseController::markAllDirty()
{
  markDirty(Rect(0, 0, m_viewPortWidth - 1, m_viewPortHeight - 1));
}


void TFTBaseController::rectUpdated(Rect const & updateRect)
{
  markDirty(updateRect);
}


void TFTBaseController::sendWindow(int x1, int y1, int x2, int y2)
{
  uint8_t d[4];
  d[0] = x1 >> 8; d[1] = x1 & 0xff; d[2] = x2 >> 8; d[3] = x2 & 0xff;
  sendCommand(TFT_CASET, d, 4);
  d[0] = y1 >> 8; d[1] = y1 & 0xff; d[2] = y2 >> 8; d[3] = y2 & 0xff;
  sendCommand(TFT_RASET, d, 4);
}


bool IRAM_ATTR TFTBaseController::colorTransDone(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_io_event_data_t * edata, void * user_ctx)
{
  auto ctrl = (TFTBaseController *) user_ctx;
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(ctrl->m_bounceFree, &woken);
  return woken == pdTRUE;
}


// fills the whole screen (outside of the viewport too) with black
void TFTBaseController::fillScreen()
{
  int o = (int) m_orientation;
  int w = m_screenWidth, h = m_screenHeight;
  sendWindow(m_panel->offsetX[o], m_panel->offsetY[o], m_panel->offsetX[o] + w - 1, m_panel->offsetY[o] + h - 1);
  int rowsPerBuffer = m_bouncePixels / w;
  bool first = true;
  for (int y = 0; y < h; y += rowsPerBuffer) {
    int rows = imin(rowsPerBuffer, h - y);
    xSemaphoreTake(m_bounceFree, portMAX_DELAY);
    auto buf = m_bounce[m_nextBounce];
    m_nextBounce = (m_nextBounce + 1) % BOUNCE_BUFFERS;
    memset(buf, 0, rows * w * 2);
    esp_lcd_panel_io_tx_color(m_io, first ? TFT_RAMWR : -1, buf, rows * w * 2);
    first = false;
  }
  // wait for the last transfers
  for (int i = 0; i < BOUNCE_BUFFERS; ++i)
    xSemaphoreTake(m_bounceFree, portMAX_DELAY);
  for (int i = 0; i < BOUNCE_BUFFERS; ++i)
    xSemaphoreGive(m_bounceFree);
}


// sends the changed rows of the visible frame buffer: consecutive changed rows are sent as one window as wide as
// the union of their changed columns
void TFTBaseController::sendDirtyRows()
{
  if (!m_dirty)
    return;

  auto t0 = esp_timer_get_time();

  // take the changes
  portENTER_CRITICAL(&m_dirtyLock);
  for (int y = 0; y < m_viewPortHeight; ++y) {
    m_sendX1[y]  = m_dirtyX1[y];
    m_sendX2[y]  = m_dirtyX2[y];
    m_dirtyX1[y] = SHRT_MAX;
    m_dirtyX2[y] = SHRT_MIN;
  }
  m_dirty = false;
  portEXIT_CRITICAL(&m_dirtyLock);

  int o = (int) m_orientation;
  int offX = m_panel->offsetX[o] + m_viewPortX;
  int offY = m_panel->offsetY[o] + m_viewPortY;
  uint32_t pixels = 0;

  for (int y = 0; y < m_viewPortHeight; ) {
    if (m_sendX1[y] > m_sendX2[y]) {
      ++y;
      continue;
    }
    // run of changed rows
    int y1 = y, x1 = m_sendX1[y], x2 = m_sendX2[y];
    for (++y; y < m_viewPortHeight && m_sendX1[y] <= m_sendX2[y]; ++y) {
      x1 = imin(x1, m_sendX1[y]);
      x2 = imax(x2, m_sendX2[y]);
    }
    int y2 = y - 1;
    x1 &= ~1;   // even..odd: 4 bit formats convert pixel pairs
    x2 |= 1;
    if (x2 >= m_viewPortWidth)
      x2 = m_viewPortWidth - 1;
    int w = x2 - x1 + 1;

    sendWindow(offX + x1, offY + y1, offX + x2, offY + y2);
    int rowsPerBuffer = m_bouncePixels / w;
    bool first = true;
    for (int ry = y1; ry <= y2; ry += rowsPerBuffer) {
      int rows = imin(rowsPerBuffer, y2 - ry + 1);
      xSemaphoreTake(m_bounceFree, portMAX_DELAY);
      // buffers are released in the order they are sent: the free one is the next
      auto buf = m_bounce[m_nextBounce];
      m_nextBounce = (m_nextBounce + 1) % BOUNCE_BUFFERS;
      auto dest = buf;
      for (int r = 0; r < rows; ++r, dest += w)
        convertRow(m_viewPortVisible[ry + r], x1, x2, dest);
      esp_lcd_panel_io_tx_color(m_io, first ? TFT_RAMWR : -1, buf, rows * w * 2);
      first = false;
    }
    pixels += w * (y2 - y1 + 1);
  }

  // wait for the last transfers (the next sendWindow() would wait anyway)
  for (int i = 0; i < BOUNCE_BUFFERS; ++i)
    xSemaphoreTake(m_bounceFree, portMAX_DELAY);
  for (int i = 0; i < BOUNCE_BUFFERS; ++i)
    xSemaphoreGive(m_bounceFree);

  m_stats.updates    += 1;
  m_stats.pixels     += pixels;
  m_stats.sendTimeUS += esp_timer_get_time() - t0;
}


void TFTBaseController::renderTask(void * arg)
{
  auto ctrl = (TFTBaseController *) arg;

  while (true) {

    // wait for primitives (or for changes made outside of this task)
    if (ctrl->primitivesHeld())
      vTaskDelay(1);
    else if (!ctrl->m_dirty)
      ctrl->waitForPrimitives(RENDERTASK_IDLE_MS);

    xSemaphoreTakeRecursive(ctrl->m_drawMutex, portMAX_DELAY);

    auto t0 = esp_timer_get_time();
    Primitive prim;
    bool drawn = false;
    while (ctrl->getPrimitive(&prim, 0)) {
      Rect updateRect = Rect(SHRT_MAX, SHRT_MAX, SHRT_MIN, SHRT_MIN);
      ctrl->execPrimitive(prim, updateRect, false);
      ctrl->markDirty(updateRect);
      drawn = true;
      if (esp_timer_get_time() - t0 >= ctrl->m_drawingBudgetUS)
        break;
    }
    if (drawn) {
      Rect updateRect = Rect(SHRT_MAX, SHRT_MAX, SHRT_MIN, SHRT_MIN);
      ctrl->showSprites(updateRect);
      ctrl->markDirty(updateRect);
      ctrl->m_stats.drawTimeUS += esp_timer_get_time() - t0;
    }

    ctrl->sendDirtyRows();

    xSemaphoreGiveRecursive(ctrl->m_drawMutex);
  }
}


void TFTBaseController::suspendBackgroundPrimitiveExecution()
{
  if (m_drawMutex)
    xSemaphoreTakeRecursive(m_drawMutex, portMAX_DELAY);
}


void TFTBaseController::resumeBackgroundPrimitiveExecution()
{
  if (m_drawMutex)
    xSemaphoreGiveRecursive(m_drawMutex);
}


void TFTBaseController::waitUpdate()
{
  primitivesExecutionWait();
  // the render task has taken the last primitive: wait until it has drawn and sent it
  if (m_drawMutex && m_renderTask) {
    xSemaphoreTakeRecursive(m_drawMutex, portMAX_DELAY);
    sendDirtyRows();
    xSemaphoreGiveRecursive(m_drawMutex);
  }
}


void TFTBaseController::swapBuffers()
{
  tswap(m_viewPort, m_viewPortVisible);
  markAllDirty();
}


bool TFTBaseController::suspendDoubleBuffering(bool value)
{
  auto prevValue = BitmappedDisplayController::suspendDoubleBuffering(value);
  if (prevValue != value && isDoubleBuffered()) {
    xSemaphoreTakeRecursive(m_drawMutex, portMAX_DELAY);
    if (value) {
      m_viewPorts[0]    = m_viewPort;
      m_viewPorts[1]    = m_viewPortVisible;
      m_viewPort        = m_viewPortVisible;
    } else {
      m_viewPort        = m_viewPorts[0];
      m_viewPortVisible = m_viewPorts[1];
    }
    markAllDirty();
    xSemaphoreGiveRecursive(m_drawMutex);
  }
  return prevValue;
}



} // end of namespace


#endif  // FABGL_HAS_TFT
