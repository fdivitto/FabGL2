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
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "hal/gpio_ll.h"
#include "driver/ledc.h"
#if FABGL_HAS_RGB_PANEL
  #include "esp_lcd_panel_ops.h"
  #include "esp_lcd_panel_rgb.h"
#endif

#include "fabutils.h"
#include "tftbasecontroller.h"
#include "boards.h"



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

// changed runs of a row separated by up to MERGE_GAP unchanged blocks are sent as one window
static constexpr int MERGE_GAP = 2;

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



TFTRGBPanelConfig TFTRGBPanelConfig::FreenoveFNK0115()
{
  TFTRGBPanelConfig cfg;
  cfg.width       = 800;
  cfg.height      = 480;
  cfg.pixelClock  = 13000000;
  cfg.HSyncPulse  = 4;
  cfg.HBackPorch  = 8;
  cfg.HFrontPorch = 4;
  cfg.VSyncPulse  = 4;
  cfg.VBackPorch  = 8;
  cfg.VFrontPorch = 4;
  cfg.pixelClockActiveNeg = true;
  cfg.HSYNC = (gpio_num_t) 39;
  cfg.VSYNC = (gpio_num_t) 41;
  cfg.DE    = (gpio_num_t) 40;
  cfg.PCLK  = (gpio_num_t) 42;
  static const uint8_t data[16] = { 8, 3, 46, 9, 1,          // B0..B4
                                    5, 6, 7, 15, 16, 4,      // G0..G5
                                    45, 48, 47, 21, 14 };    // R0..R4
  for (int i = 0; i < 16; ++i)
    cfg.data[i] = (gpio_num_t) data[i];
  cfg.backlight = (gpio_num_t) 2;
  cfg.backlightActiveHigh = true;
  cfg.bounceLines = 10;
  return cfg;
}



TFTBaseController::TFTBaseController(int bitsPerPixel)
  : m_viewPort(nullptr),
    m_viewPortVisible(nullptr),
    m_viewPorts { nullptr, nullptr },
    m_frameMem { nullptr, nullptr },
    m_panel(nullptr),
    m_spi(nullptr),
    m_orientation(TFTOrientation::Landscape),
    m_upsideDown(false),
    m_bitsPerPixel(bitsPerPixel),
    m_rowBytes(0),
    m_frameBufferCaps(0),
    m_backlightReady(false),
    m_viewPortX(0),
    m_viewPortY(0),
    m_autoZoom(false),
    m_zoom(2),
    m_zoomRow(nullptr),
    m_transQueued(0),
    m_transRetired(0),
    m_bounce { },
    m_bounceTrans { },
    m_bouncePixels(0),
    m_nextBounce(0),
    m_dirtyMask(nullptr),
    m_sendMask(nullptr),
    m_dirtyShift(4),
    m_dirty(false),
    m_dirtyLock(portMUX_INITIALIZER_UNLOCKED),
    m_renderTask(nullptr),
    m_drawMutex(nullptr),
    m_drawingBudgetUS(12000),
    m_stats { },
    m_rgbPanel(nullptr),
    m_vsync(nullptr),
    m_extRows(nullptr),
    m_extConverter(nullptr),
    m_extContext(nullptr),
    m_direct(false),
    m_directArea { -1, -1, -1, -1 },
    m_directFrame(nullptr),
    m_directBusy(false),
    m_directNext(nullptr)
{
}


TFTBaseController::~TFTBaseController()
{
  end();
}


void TFTBaseController::begin()
{
  #if FABGL_HAS_RGB_PANEL
  if (Board::model() == BoardModel::FreenoveFNK0115) {
    begin(TFTRGBPanelConfig::FreenoveFNK0115());
    return;
  }
  #endif
  begin(TFTPanel_ST7796, TFTBusConfig::FreenoveFNK0104());
}


void TFTBaseController::getPanelSize(int * width, int * height)
{
  if (m_rgbPanel) {
    *width  = m_rgbConfig.width;
    *height = m_rgbConfig.height;
  } else if (m_panel) {
    *width  = imax(m_panel->width, m_panel->height);
    *height = imin(m_panel->width, m_panel->height);
  } else
    *width = *height = 0;
}


#if FABGL_HAS_RGB_PANEL

// LCD interrupt: fills a bounce buffer (whole lines) converting the visible frame buffer
bool TFTBaseController::RGBBounceEmpty(esp_lcd_panel_handle_t panel, void * buffer, int posPixels, int bytes, void * ctx)
{
  auto ctrl = (TFTBaseController *) ctx;
  int W     = ctrl->m_rgbConfig.width;
  int y     = posPixels / W;
  int lines = bytes / (W * 2);
  auto dest = (uint16_t *) buffer;
  if (ctrl->m_direct) {
    if (posPixels == 0 && ctrl->m_directNext) {
      ctrl->m_directFrame = ctrl->m_directNext;
      ctrl->m_directNext  = nullptr;
    }
    ctrl->m_directBusy = true;
    if (ctrl->m_directFrame)
      for (int i = 0; i < lines; ++i, dest += W)
        memcpy(dest, ctrl->m_directFrame[y + i], W * 2);
    else
      memset(dest, 0, bytes);
    ctrl->m_directBusy = false;
    return false;
  }
  auto rows = ctrl->m_viewPortVisible;
  auto ext  = ctrl->m_extRows;
  int vpX   = ctrl->m_viewPortX, vpY = ctrl->m_viewPortY;
  int zoom  = ctrl->m_zoom;
  int vpW   = ctrl->m_viewPortWidth * zoom / 2, vpH = ctrl->m_viewPortHeight * zoom / 2;
  for (int i = 0; i < lines; ++i, ++y, dest += W) {
    int ry = y - vpY;
    if (!rows || ry < 0 || ry >= vpH) {
      memset(dest, 0, W * 2);
      continue;
    }
    if (vpX > 0) {
      memset(dest, 0, vpX * 2);
      memset(dest + vpX + vpW, 0, (W - vpX - vpW) * 2);
    }
    if (zoom != 2) {
      int factor = zoom / 2;
      if (!(zoom & 1) && i > 0 && ry % factor)
        memcpy(dest + vpX, dest + vpX - W, vpW * 2);    // same source row of the previous line
      else
        ctrl->convertZoomedRow(ry, 0, ctrl->m_viewPortWidth - 1, dest + vpX);
    } else if (ext)
      ctrl->m_extConverter(ctrl->m_extContext, ext[ry], 0, vpW - 1, dest + vpX);
    else
      ctrl->convertRow(rows[ry], 0, vpW - 1, dest + vpX);
  }
  return false;
}


bool TFTBaseController::RGBVSync(esp_lcd_panel_handle_t panel, esp_lcd_rgb_panel_event_data_t const * edata, void * ctx)
{
  auto ctrl = (TFTBaseController *) ctx;
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(ctrl->m_vsync, &woken);
  return woken == pdTRUE;
}


// runs esp_lcd_new_rgb_panel() on the video core (the LCD interrupt is allocated on the calling core)
struct RGBPanelCreate {
  esp_lcd_rgb_panel_config_t const * config;
  esp_lcd_panel_handle_t             panel;
  esp_err_t                          result;
  TaskHandle_t                       caller;
};

static void RGBPanelCreateTask(void * arg)
{
  auto c = (RGBPanelCreate *) arg;
  c->result = esp_lcd_new_rgb_panel(c->config, &c->panel);
  xTaskNotifyGive(c->caller);
  vTaskDelete(nullptr);
}

#endif


void TFTBaseController::begin(TFTRGBPanelConfig const & panel)
{
  #if FABGL_HAS_RGB_PANEL
  m_rgbConfig = panel;
  m_panel     = nullptr;
  m_bus       = TFTBusConfig();
  m_bus.backlight           = panel.backlight;
  m_bus.backlightActiveHigh = panel.backlightActiveHigh;

  // backlight off until setResolution()
  if (m_bus.backlight != GPIO_NUM_NC) {
    gpio_reset_pin(m_bus.backlight);
    gpio_set_direction(m_bus.backlight, GPIO_MODE_OUTPUT);
    gpio_set_level(m_bus.backlight, m_bus.backlightActiveHigh ? 0 : 1);
  }

  m_drawMutex = xSemaphoreCreateRecursiveMutex();
  m_vsync     = xSemaphoreCreateBinary();

  int bounceLines = panel.bounceLines;
  while (bounceLines > 1 && panel.height % bounceLines)
    --bounceLines;

  esp_lcd_rgb_panel_config_t cfg = { };
  cfg.clk_src                    = LCD_CLK_SRC_DEFAULT;
  cfg.timings.pclk_hz            = panel.pixelClock;
  cfg.timings.h_res              = panel.width;
  cfg.timings.v_res              = panel.height;
  cfg.timings.hsync_pulse_width  = panel.HSyncPulse;
  cfg.timings.hsync_back_porch   = panel.HBackPorch;
  cfg.timings.hsync_front_porch  = panel.HFrontPorch;
  cfg.timings.vsync_pulse_width  = panel.VSyncPulse;
  cfg.timings.vsync_back_porch   = panel.VBackPorch;
  cfg.timings.vsync_front_porch  = panel.VFrontPorch;
  cfg.timings.flags.pclk_active_neg = panel.pixelClockActiveNeg;
  cfg.data_width                 = 16;
  cfg.in_color_format            = LCD_COLOR_FMT_RGB565;
  cfg.bounce_buffer_size_px      = panel.width * bounceLines;
  cfg.hsync_gpio_num             = panel.HSYNC;
  cfg.vsync_gpio_num             = panel.VSYNC;
  cfg.de_gpio_num                = panel.DE;
  cfg.pclk_gpio_num              = panel.PCLK;
  cfg.disp_gpio_num              = GPIO_NUM_NC;
  for (int i = 0; i < 16; ++i)
    cfg.data_gpio_nums[i] = panel.data[i];
  cfg.flags.no_fb                = 1;   // the bounce buffers are filled from our frame buffer

  RGBPanelCreate create = { &cfg, nullptr, ESP_FAIL, xTaskGetCurrentTaskHandle() };
  xTaskCreatePinnedToCore(RGBPanelCreateTask, "", 3072, &create, uxTaskPriorityGet(nullptr), nullptr, FABGLIB_VIDEO_CPUINTENSIVE_TASKS_CORE);
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  ESP_ERROR_CHECK(create.result);
  m_rgbPanel = create.panel;

  esp_lcd_rgb_panel_event_callbacks_t cbs = { };
  cbs.on_bounce_empty = RGBBounceEmpty;
  cbs.on_vsync        = RGBVSync;
  ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(m_rgbPanel, &cbs, this));
  ESP_ERROR_CHECK(esp_lcd_panel_reset(m_rgbPanel));
  ESP_ERROR_CHECK(esp_lcd_panel_init(m_rgbPanel));
  ESP_LOGI(TAG, "RGB panel %dx%d, pixel clock %d KHz, bounce buffers 2 x %d lines", panel.width, panel.height,
           (int) (panel.pixelClock / 1000), bounceLines);
  #else
  ESP_LOGE(TAG, "RGB panels are not supported on this target");
  #endif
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

  // DC is set by preTransfer() from the transaction user field
  gpio_reset_pin(m_bus.DC);
  gpio_set_direction(m_bus.DC, GPIO_MODE_OUTPUT);

  spi_device_interface_config_t devcfg = { };
  devcfg.mode           = 0;
  devcfg.clock_speed_hz = m_bus.clock;
  devcfg.spics_io_num   = m_bus.CS;
  devcfg.flags          = SPI_DEVICE_HALFDUPLEX | SPI_DEVICE_NO_DUMMY;
  devcfg.queue_size     = TRANSACTIONS;
  devcfg.pre_cb         = preTransfer;
  ESP_ERROR_CHECK(spi_bus_add_device(m_bus.host, &devcfg, &m_spi));
  int khz = 0;
  spi_device_get_actual_freq(m_spi, &khz);
  ESP_LOGI(TAG, "SPI clock %d KHz", khz);
  m_transQueued = m_transRetired = 0;

  for (int i = 0; i < BOUNCE_BUFFERS; ++i) {
    m_bounce[i] = (uint16_t*) heap_caps_malloc(m_bouncePixels * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    m_bounceTrans[i] = 0;
  }
  m_nextBounce = 0;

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
  m_direct = false;
  if (m_spi) {
    setBacklight(0);
    waitTransactions();
    spi_bus_remove_device(m_spi);
    m_spi = nullptr;
    spi_bus_free(m_bus.host);
  }
  #if FABGL_HAS_RGB_PANEL
  if (m_rgbPanel) {
    setBacklight(0);
    esp_lcd_panel_del(m_rgbPanel);
    m_rgbPanel = nullptr;
  }
  if (m_vsync) {
    vSemaphoreDelete(m_vsync);
    m_vsync = nullptr;
  }
  #endif
  if (m_backlightReady) {
    ledc_stop(BACKLIGHT_MODE, BACKLIGHT_CHANNEL, m_bus.backlightActiveHigh ? 0 : 1);
    m_backlightReady = false;
  }
  for (int i = 0; i < BOUNCE_BUFFERS; ++i) {
    heap_caps_free(m_bounce[i]);
    m_bounce[i] = nullptr;
  }
  if (m_drawMutex) {
    vSemaphoreDelete(m_drawMutex);
    m_drawMutex = nullptr;
  }
  freeViewPort();
}


// DC from the transaction user field: bits 1.. = GPIO, bit 0 = level (1 = data)
void IRAM_ATTR TFTBaseController::preTransfer(spi_transaction_t * t)
{
  auto u = (uint32_t) (uintptr_t) t->user;
  gpio_ll_set_level(&GPIO, u >> 1, u & 1);
}


// queues a transaction (waits only if all the transaction slots are in use)
// data up to 4 bytes is copied, otherwise it must stay valid until the transaction is retired (DMA capable memory)
void TFTBaseController::queueTransaction(void const * data, int len, bool isData)
{
  if (m_transQueued - m_transRetired >= TRANSACTIONS)
    retireTransaction(portMAX_DELAY);
  auto t = &m_trans[m_transQueued % TRANSACTIONS];
  memset(t, 0, sizeof(spi_transaction_t));
  t->length = len * 8;
  t->user   = (void*) (uintptr_t) ((m_bus.DC << 1) | (isData ? 1 : 0));
  if (len <= 4) {
    t->flags = SPI_TRANS_USE_TXDATA;
    memcpy(t->tx_data, data, len);
  } else
    t->tx_buffer = data;
  ESP_ERROR_CHECK(spi_device_queue_trans(m_spi, t, portMAX_DELAY));
  ++m_transQueued;
}


// takes back the oldest completed transaction, returns false on timeout or if none is pending
bool TFTBaseController::retireTransaction(TickType_t timeout)
{
  if (m_transQueued == m_transRetired)
    return false;
  spi_transaction_t * t;
  if (spi_device_get_trans_result(m_spi, &t, timeout) != ESP_OK)
    return false;
  ++m_transRetired;
  return true;
}


void TFTBaseController::waitTransactions()
{
  while (retireTransaction(portMAX_DELAY))
    ;
}


void TFTBaseController::sendCommand(uint8_t cmd, uint8_t const * data, int len)
{
  queueTransaction(&cmd, 1, false);
  if (len > 4) {
    // longer parameter lists (panel init tables, maybe in flash): DMA capable copy
    auto buf = heap_caps_malloc(len, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    memcpy(buf, data, len);
    queueTransaction(buf, len, true);
    waitTransactions();
    heap_caps_free(buf);
  } else if (len > 0)
    queueTransaction(data, len, true);
  if (!m_renderTask && !m_direct)
    waitTransactions();   // init: the delays of the init table follow
}


void TFTBaseController::setupOrientation()
{
  if (m_rgbPanel)
    return;
  int o = (int) m_orientation;
  uint8_t madctl = m_panel->madctl[o];
  sendCommand(TFT_MADCTL, &madctl, 1);
}


void TFTBaseController::setResolution(char const * modeline, int viewPortWidth, int viewPortHeight, bool doubleBuffered)
{
  if (!m_spi && !m_rgbPanel) {
    ESP_LOGE(TAG, "setResolution() called before begin()");
    return;
  }

  int width, height;
  getPanelSize(&width, &height);     // default: landscape
  if (modeline)
    sscanf(modeline, "%dx%d", &width, &height);
  bool landscape = width > height;
  if (m_rgbPanel) {
    // RGB panels: always the native size (no rotation)
    if (width != m_rgbConfig.width || height != m_rgbConfig.height)
      ESP_LOGI(TAG, "resolution %dx%d: the RGB panel is %dx%d", width, height, m_rgbConfig.width, m_rgbConfig.height);
    width     = m_rgbConfig.width;
    height    = m_rgbConfig.height;
    landscape = true;
  } else if ((landscape ? height : width) != m_panel->width || (landscape ? width : height) != m_panel->height) {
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

  if (m_rgbPanel)
    m_upsideDown = false;
  m_orientation = landscape ? (m_upsideDown ? TFTOrientation::LandscapeInverted : TFTOrientation::Landscape)
                            : (m_upsideDown ? TFTOrientation::PortraitInverted  : TFTOrientation::Portrait);
  setupOrientation();

  setScreenSize(width, height);
  m_viewPortWidth  = (viewPortWidth  < 0 ? width  : imin(viewPortWidth,  width)) & ~1;
  m_viewPortHeight =  viewPortHeight < 0 ? height : imin(viewPortHeight, height);
  m_zoom           = 2;
  if (m_autoZoom) {
    // 1.5x works on groups of 2 pixels (converted as 32 bit words) and 2 rows
    static const uint8_t ZOOMS[] = { 8, 6, 4, 3 };
    for (int z : ZOOMS)
      if (m_viewPortWidth * z / 2 <= width && m_viewPortHeight * z / 2 <= height && (z != 3 || (!(m_viewPortWidth & 3) && !(m_viewPortHeight & 1)))) {
        m_zoom = z;
        break;
      }
    if (m_zoom == 3)
      m_zoomRow = (uint16_t*) heap_caps_malloc(m_viewPortWidth * 2, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    if (m_zoom == 3 && !m_zoomRow)
      m_zoom = 2;
  }
  m_viewPortX      = (width  - m_viewPortWidth  * m_zoom / 2) / 2;
  m_viewPortY      = (height - m_viewPortHeight * m_zoom / 2) / 2;

  setDoubleBuffered(doubleBuffered);
  allocateViewPort(doubleBuffered);

  resetPaintState();
  setupDefaultPalette();

  if (!m_rgbPanel) {
    // black screen (the area outside the viewport stays black), then display on
    fillScreen();
    markAllDirty();
    sendDirtyRows();
    sendCommand(TFT_DISPON);
  } else {
    // RGB panel: the bounce buffers are already filled from the new frame buffer, wait one frame
    xSemaphoreTake(m_vsync, 0);
    xSemaphoreTake(m_vsync, pdMS_TO_TICKS(100));
  }
  setBacklight(255);

  createRenderTask();
}


void TFTBaseController::createRenderTask()
{
  xTaskCreatePinnedToCore(renderTask, "TFT", RENDERTASK_STACK_SIZE, this, RENDERTASK_PRIORITY, &m_renderTask, CoreUsage::quietCore());
}


void TFTBaseController::setUpsideDown(bool value)
{
  if (m_rgbPanel) {
    ESP_LOGW(TAG, "upside down not supported on RGB panels");
    return;
  }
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
    uint32_t caps = m_frameBufferCaps ? m_frameBufferCaps
                                      : (m_rgbPanel || m_bitsPerPixel > 8 ? MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM : MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    auto mem  = (uint8_t*) heap_caps_malloc(m_rowBytes * m_viewPortHeight, caps);
    if (!mem) {
      ESP_LOGW(TAG, "not enough memory for the frame buffer (%d bytes), trying another memory", m_rowBytes * m_viewPortHeight);
      mem = (uint8_t*) heap_caps_malloc(m_rowBytes * m_viewPortHeight, MALLOC_CAP_8BIT);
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

  // RGB panels are refreshed continuously: no changed areas to track
  if (m_rgbPanel)
    return;

  // blocks of at least 16 columns, at most 32 blocks per row
  m_dirtyShift = 4;
  while (((m_viewPortWidth - 1) >> m_dirtyShift) >= 32)
    ++m_dirtyShift;
  m_dirtyMask = (uint32_t*) heap_caps_calloc(m_viewPortHeight * 2, sizeof(uint32_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_32BIT);
  m_sendMask  = m_dirtyMask + m_viewPortHeight;
  m_dirty = false;
}


void TFTBaseController::freeViewPort()
{
  if (m_rgbPanel && m_viewPortVisible) {
    // the LCD interrupt converts black lines from now on: let it finish the bounce buffer in progress
    m_viewPortVisible = nullptr;
    vTaskDelay(pdMS_TO_TICKS(2) + 1);
  }
  for (int b = 0; b < 2; ++b) {
    // the row pointers may have been swapped (VScroll): free the blocks
    heap_caps_free(m_frameMem[b]);
    heap_caps_free(m_viewPorts[b]);
    m_frameMem[b]  = nullptr;
    m_viewPorts[b] = nullptr;
  }
  m_viewPort = m_viewPortVisible = nullptr;
  heap_caps_free(m_zoomRow);
  m_zoomRow = nullptr;
  heap_caps_free(m_dirtyMask);
  m_dirtyMask = m_sendMask = nullptr;
}


void TFTBaseController::markDirty(Rect const & rect)
{
  int x1 = imax(rect.X1, 0);
  int x2 = imin(rect.X2, m_viewPortWidth - 1);
  int y1 = imax(rect.Y1, 0);
  int y2 = imin(rect.Y2, m_viewPortHeight - 1);
  if (x1 > x2 || y1 > y2 || !m_dirtyMask)
    return;
  int b1 = x1 >> m_dirtyShift, b2 = x2 >> m_dirtyShift;
  uint32_t mask = (b2 == 31 ? 0xffffffffu : ((2u << b2) - 1)) & ~((1u << b1) - 1);
  portENTER_CRITICAL(&m_dirtyLock);
  for (int y = y1; y <= y2; ++y)
    m_dirtyMask[y] |= mask;
  m_dirty = true;
  portEXIT_CRITICAL(&m_dirtyLock);
}


// a row of the external frame or of the visible frame buffer
void IRAM_ATTR TFTBaseController::convertVisibleRow(int y, int x1, int x2, uint16_t * dest)
{
  auto ext = m_extRows;
  if (ext)
    m_extConverter(m_extContext, ext[y], x1, x2, dest);
  else
    convertRow(m_viewPortVisible[y], x1, x2, dest);
}


// mean color of two pairs of RGB565 pixels
static inline __attribute__((always_inline)) uint32_t meanRGB565(uint32_t a, uint32_t b, bool bigEndian)
{
  if (a == b)
    return a;
  if (bigEndian) {
    a = ((a >> 8) & 0x00ff00ff) | ((a & 0x00ff00ff) << 8);
    b = ((b >> 8) & 0x00ff00ff) | ((b & 0x00ff00ff) << 8);
  }
  uint32_t m = (a & b) + (((a ^ b) & 0xf7def7de) >> 1);
  return bigEndian ? ((m >> 8) & 0x00ff00ff) | ((m & 0x00ff00ff) << 8) : m;
}


// converts pixels x1..x2 (viewport coordinates) of a row of the enlarged picture (y = 0..viewport height * zoom - 1)
void IRAM_ATTR TFTBaseController::convertZoomedRow(int y, int x1, int x2, uint16_t * dest)
{
  int count = x2 - x1 + 1;

  if (m_zoom == 2) {

    convertVisibleRow(y, x1, x2, dest);

  } else if (m_zoom == 3) {

    // 2x2 pixels become 3x3: the middle row and column have the mean color of the others
    bool bigEndian = rgb565BigEndian();
    int  row       = y / 3 * 2;
    int  phase     = y % 3;
    auto src = dest + count / 2;    // converted at the end of the destination, then expanded in place
    convertVisibleRow(phase == 2 ? row + 1 : row, x1, x2, src);
    if (phase == 1) {
      convertVisibleRow(row + 1, x1, x2, m_zoomRow);
      auto s1 = (uint32_t *) src;
      auto s2 = (uint32_t const *) m_zoomRow;
      for (int i = 0; i < count / 2; ++i)
        s1[i] = meanRGB565(s1[i], s2[i], bigEndian);
    }
    for (int i = 0; i < count; i += 2) {
      uint16_t a = *src++, b = *src++;
      *dest++ = a;
      *dest++ = meanRGB565(a, b, bigEndian);
      *dest++ = b;
    }

  } else {

    int factor = m_zoom / 2;
    auto src = dest + count * (factor - 1);
    convertVisibleRow(y / factor, x1, x2, src);
    for (int i = 0; i < count; ++i) {
      uint16_t p = *src++;
      for (int j = 0; j < factor; ++j)
        *dest++ = p;
    }

  }
}


void TFTBaseController::setExternalFrame(uint8_t * const * rows, ExternalRowConverter converter, void * context)
{
  if (m_drawMutex)
    xSemaphoreTakeRecursive(m_drawMutex, portMAX_DELAY);
  // the RGB panel interrupt reads m_extRows first: set it last, clear it first
  m_extRows      = nullptr;
  m_extConverter = converter;
  m_extContext   = context;
  m_extRows      = rows;
  if (m_drawMutex)
    xSemaphoreGiveRecursive(m_drawMutex);
  markAllDirty();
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


void TFTBaseController::beginDirect()
{
  if (!m_spi && !m_rgbPanel) {
    ESP_LOGE(TAG, "beginDirect() called before begin()");
    return;
  }
  int width, height;
  getPanelSize(&width, &height);
  m_orientation = TFTOrientation::Landscape;
  setupOrientation();
  setScreenSize(width, height);
  m_viewPortWidth  = width;
  m_viewPortHeight = height;
  m_viewPortX      = 0;
  m_viewPortY      = 0;
  m_zoom           = 2;
  m_directFrame    = nullptr;
  m_directNext     = nullptr;
  m_directArea[0]  = m_directArea[2] = -1;
  if (!m_rgbPanel) {
    fillScreen();
    sendCommand(TFT_DISPON);
  }
  m_direct = true;
}


uint16_t * TFTBaseController::directBuffer(int * pixels)
{
  *pixels = m_bouncePixels;
  return takeBounceBuffer(false);
}


void TFTBaseController::directSend(int x, int y, int width, int height, uint16_t * pixels)
{
  int o = (int) m_orientation;
  x += m_panel->offsetX[o];
  y += m_panel->offsetY[o];
  // columns and rows are sent only when they change
  auto setRange = [&] (uint8_t cmd, int16_t * last, int v1, int v2) {
    if (last[0] == v1 && last[1] == v2)
      return;
    last[0] = v1;
    last[1] = v2;
    uint8_t d[4] = { (uint8_t) (v1 >> 8), (uint8_t) v1, (uint8_t) (v2 >> 8), (uint8_t) v2 };
    sendCommand(cmd, d, 4);
  };
  setRange(TFT_CASET, m_directArea, x, x + width - 1);
  setRange(TFT_RASET, m_directArea + 2, y, y + height - 1);
  sendCommand(TFT_RAMWR);
  bool first = pixels >= m_bounce[0] && pixels < m_bounce[0] + m_bouncePixels;
  m_bounceTrans[first ? 0 : 1] = m_transQueued + 1;
  queueTransaction(pixels, width * height * 2, true);
  m_stats.windows += 1;
  m_stats.pixels  += width * height;
}


void TFTBaseController::directShow(uint16_t * const * rows)
{
  m_directNext = rows;
}


void TFTBaseController::directWaitShown()
{
  // about 30 refreshes per second: m_vsync is given at every one
  for (int i = 0; m_directNext && i < 10; ++i)
    xSemaphoreTake(m_vsync, pdMS_TO_TICKS(50));
}


// fills the whole screen (outside of the viewport too) with black
void TFTBaseController::fillScreen()
{
  int o = (int) m_orientation;
  int w = m_screenWidth, h = m_screenHeight;
  sendWindow(m_panel->offsetX[o], m_panel->offsetY[o], m_panel->offsetX[o] + w - 1, m_panel->offsetY[o] + h - 1);
  int rowsPerBuffer = m_bouncePixels / w;
  sendCommand(TFT_RAMWR);
  for (int y = 0; y < h; y += rowsPerBuffer) {
    int rows = imin(rowsPerBuffer, h - y);
    auto buf = takeBounceBuffer(false);
    memset(buf, 0, rows * w * 2);
    sendColor(buf, rows * w * 2);
  }
  waitTransactions();
}


// sends a bounce buffer (just taken with takeBounceBuffer())
void TFTBaseController::sendColor(uint16_t * buf, int bytes)
{
  m_bounceTrans[buf == m_bounce[0] ? 0 : 1] = m_transQueued + 1;
  queueTransaction(buf, bytes, true);
}


// marks the areas of the sprites on the screen one by one: their bounding box may be most of the screen
void TFTBaseController::markSpritesDirty()
{
  auto mark = [&] (Sprite * s) {
    if (s->savedBackgroundWidth > 0)
      markDirty(Rect(s->savedX, s->savedY, s->savedX + s->savedBackgroundWidth - 1, s->savedY + s->savedBackgroundHeight - 1));
  };
  if (!isDoubleBuffered())
    for (int i = 0; i < spritesCount(); ++i)
      mark(getSprite(i));
  mark(mouseCursor());
}


// draws the queued primitives for about budgetUS microseconds (at least one), then shows the sprites
// returns true if something has been drawn
bool TFTBaseController::drawPrimitives(int64_t budgetUS)
{
  auto t0 = esp_timer_get_time();
  Primitive prim;
  bool drawn = false;
  while (getPrimitive(&prim, 0)) {
    // hide the sprites here: inside execPrimitive() their area would be merged with the primitive area (a mouse
    // pointer far from a small primitive would mark the whole rectangle between them)
    Rect updateRect = Rect(SHRT_MAX, SHRT_MAX, SHRT_MIN, SHRT_MIN);
    if (!drawn)
      markSpritesDirty();
    hideSprites(updateRect);
    // RefreshSprites: they are shown again below
    if (prim.cmd != PrimitiveCmd::RefreshSprites) {
      updateRect = Rect(SHRT_MAX, SHRT_MAX, SHRT_MIN, SHRT_MIN);
      execPrimitive(prim, updateRect, false);
      markDirty(updateRect);
    }
    drawn = true;
    if (esp_timer_get_time() - t0 >= budgetUS)
      break;
  }
  if (drawn) {
    Rect updateRect = Rect(SHRT_MAX, SHRT_MAX, SHRT_MIN, SHRT_MIN);
    showSprites(updateRect);
    markSpritesDirty();
    m_stats.drawTimeUS += esp_timer_get_time() - t0;
  }
  return drawn;
}


// returns the next free bounce buffer (buffers are released in the order they are sent)
// drawWhileSending: draws the queued primitives while the DMA is busy (render task only)
uint16_t * TFTBaseController::takeBounceBuffer(bool drawWhileSending)
{
  // the buffer is free when the transaction sending it has been retired
  auto & trans = m_bounceTrans[m_nextBounce];
  bool drawn = false;
  while (trans && (int32_t) (m_transRetired - trans) < 0) {
    if (retireTransaction(0))
      continue;
    // the bus is busy (about 1 ms per buffer): draw meanwhile (what is drawn now is marked dirty and sent with the
    // next update, if not already in the rows still to convert). Only once per wait (1 ms = one buffer), then block: with a continuous
    // flow of primitives the task would never leave the CPU (idle task watchdog)
    if (drawWhileSending && !drawn) {
      drawn = true;
      if (drawPrimitives(1000))
        continue;
    }
    if (!retireTransaction(portMAX_DELAY))
      break;
  }
  trans = 0;
  auto buf = m_bounce[m_nextBounce];
  m_nextBounce = (m_nextBounce + 1) % BOUNCE_BUFFERS;
  return buf;
}


// sends the changed areas of the visible frame buffer. Each row has a mask of changed blocks of columns: the masks
// are covered by rectangles (runs of blocks extended down while the next rows have at least half of them changed),
// each sent as a window
void TFTBaseController::sendDirtyRows(bool drawWhileSending)
{
  if (!m_dirty)
    return;

  auto t0 = esp_timer_get_time();

  // take the changes
  portENTER_CRITICAL(&m_dirtyLock);
  memcpy(m_sendMask, m_dirtyMask, sizeof(uint32_t) * m_viewPortHeight);
  memset(m_dirtyMask, 0, sizeof(uint32_t) * m_viewPortHeight);
  m_dirty = false;
  portEXIT_CRITICAL(&m_dirtyLock);

  int o = (int) m_orientation;
  int offX = m_panel->offsetX[o] + m_viewPortX;
  int offY = m_panel->offsetY[o] + m_viewPortY;
  uint32_t pixels = 0, windows = 0;
  auto mask = m_sendMask;

  for (int y = 0; y < m_viewPortHeight; ++y) {
    while (mask[y]) {

      // first run of changed blocks (gaps up to MERGE_GAP blocks included: a window costs more than a few pixels)
      uint32_t m = mask[y];
      int b1 = __builtin_ctz(m);
      int b2 = b1;
      while (true) {
        uint32_t rest = ~(m >> b2);
        int end = rest ? b2 + __builtin_ctz(rest) - 1 : 31;   // last block of this run
        b2 = end;
        if (end >= 31)
          break;
        uint32_t next = m >> (end + 1);
        if (!next || __builtin_ctz(next) > MERGE_GAP)
          break;
        b2 = end + 1 + __builtin_ctz(next);                  // first block of the next run
      }
      uint32_t run = (b2 == 31 ? 0xffffffffu : ((2u << b2) - 1)) & ~((1u << b1) - 1);
      int runBlocks = b2 - b1 + 1;

      // extend down
      int y2 = y;
      while (y2 + 1 < m_viewPortHeight && __builtin_popcount(mask[y2 + 1] & run) * 2 >= runBlocks)
        ++y2;
      for (int ry = y; ry <= y2; ++ry)
        mask[ry] &= ~run;

      int x1 = b1 << m_dirtyShift;
      int x2 = imin(((b2 + 1) << m_dirtyShift) - 1, m_viewPortWidth - 1) | 1;   // x1 even, x2 odd (pixel pairs)
      if (x2 >= m_viewPortWidth)
        x2 = m_viewPortWidth - 1;
      // area of the panel (1.5x: whole groups of 2 rows)
      int w  = (x2 - x1 + 1) * m_zoom / 2;
      int px = x1 * m_zoom / 2;
      int p1 = (m_zoom == 3 ? y & ~1 : y) * m_zoom / 2;
      int p2 = ((m_zoom == 3 ? y2 | 1 : y2) + 1) * m_zoom / 2 - 1;

      // all transactions are queued: the window commands follow the previous pixels without waiting
      int rowsPerBuffer = m_bouncePixels / w;
      for (int ry = p1; ry <= p2; ry += rowsPerBuffer) {
        int rows = imin(rowsPerBuffer, p2 - ry + 1);
        auto buf  = takeBounceBuffer(drawWhileSending);
        auto dest = buf;
        for (int r = 0; r < rows; ++r, dest += w)
          convertZoomedRow(ry + r, x1, x2, dest);
        if (ry == p1) {
          sendWindow(offX + px, offY + p1, offX + px + w - 1, offY + p2);
          sendCommand(TFT_RAMWR);
        }
        sendColor(buf, rows * w * 2);
      }
      pixels += w * (p2 - p1 + 1);
      ++windows;
    }
  }

  // wait for the last transfers (drawing meanwhile)
  for (int i = 0; i < BOUNCE_BUFFERS; ++i)
    takeBounceBuffer(drawWhileSending);
  waitTransactions();

  m_stats.updates    += 1;
  m_stats.pixels     += pixels;
  m_stats.windows    += windows;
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

    ctrl->drawPrimitives(ctrl->m_drawingBudgetUS);

    // double buffered: the queue has only SwapBuffers, which must not be executed while sending
    ctrl->sendDirtyRows(!ctrl->isDoubleBuffered());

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
  if (m_rgbPanel) {
    // swap at the vertical sync. The first lines of the next frame may be already converted (bounce buffers)
    xSemaphoreTake(m_vsync, 0);
    xSemaphoreTake(m_vsync, pdMS_TO_TICKS(100));
  }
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
