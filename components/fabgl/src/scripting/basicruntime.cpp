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


#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_chip_info.h"
#include "esp_system.h"
#include "esp_mac.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "driver/uart.h"
#ifndef FABGL_EMULATED
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#endif

#include "basicruntime.h"
#include "fabfonts.h"
#include "codepages.h"
#include "dispdrivers/displaymodes.h"
#include "devdrivers/keyboard.h"
#include "devdrivers/mouse.h"
#include "devdrivers/soundgen.h"
#include "network/netutils.h"
#include "network/downloader.h"
#include "network/webserver.h"
#include "network/mqttclient.h"
#include "network/llmclient.h"
#include "comdrivers/tsi2c.h"


namespace fabgl {


// bit set in the color values made by RGB()
static constexpr int RGBFlag = 0x1000000;


// dst = a + "/" + b (truncated to size)
// "." and ".." (listed by some file systems)
static bool isDotEntry(char const * name)
{
  return name[0] == '.' && (name[1] == 0 || (name[1] == '.' && name[2] == 0));
}


static void joinPath(char * dst, size_t size, char const * a, char const * b)
{
  strlcpy(dst, a, size);
  strlcat(dst, "/", size);
  strlcat(dst, b, size);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// key names


struct KeyName {
  char const * name;
  VirtualKey   vk;
  VirtualKey   vk2;   // alternative key (keypad, right modifier)
};


static const KeyName KeyNames[] = {
  { "UP",        VK_UP,          VK_KP_UP },
  { "DOWN",      VK_DOWN,        VK_KP_DOWN },
  { "LEFT",      VK_LEFT,        VK_KP_LEFT },
  { "RIGHT",     VK_RIGHT,       VK_KP_RIGHT },
  { "ENTER",     VK_RETURN,      VK_KP_ENTER },
  { "ESC",       VK_ESCAPE,      VK_NONE },
  { "SPACE",     VK_SPACE,       VK_NONE },
  { "TAB",       VK_TAB,         VK_NONE },
  { "BACKSPACE", VK_BACKSPACE,   VK_NONE },
  { "DEL",       VK_DELETE,      VK_KP_DELETE },
  { "INS",       VK_INSERT,      VK_KP_INSERT },
  { "HOME",      VK_HOME,        VK_KP_HOME },
  { "END",       VK_END,         VK_KP_END },
  { "PGUP",      VK_PAGEUP,      VK_KP_PAGEUP },
  { "PGDN",      VK_PAGEDOWN,    VK_KP_PAGEDOWN },
  { "SHIFT",     VK_LSHIFT,      VK_RSHIFT },
  { "CTRL",      VK_LCTRL,       VK_RCTRL },
  { "ALT",       VK_LALT,        VK_RALT },
  { "F1",        VK_F1,          VK_NONE },
  { "F2",        VK_F2,          VK_NONE },
  { "F3",        VK_F3,          VK_NONE },
  { "F4",        VK_F4,          VK_NONE },
  { "F5",        VK_F5,          VK_NONE },
  { "F6",        VK_F6,          VK_NONE },
  { "F7",        VK_F7,          VK_NONE },
  { "F8",        VK_F8,          VK_NONE },
  { "F9",        VK_F9,          VK_NONE },
  { "F10",       VK_F10,         VK_NONE },
  { "F11",       VK_F11,         VK_NONE },
  { "F12",       VK_F12,         VK_NONE },
};


// name of a non printable key, nullptr if it has no name
static char const * keyName(VirtualKey vk)
{
  for (auto const & k : KeyNames)
    if (k.vk == vk || (k.vk2 != VK_NONE && k.vk2 == vk))
      return k.name;
  return nullptr;
}


// virtual keys of a name ("A", "5", "LEFT"...), false if unknown
static bool keyFromName(char const * name, VirtualKey * vk1, VirtualKey * vk2)
{
  *vk2 = VK_NONE;
  if (name[0] && name[1] == 0) {
    char c = toupper((uint8_t) name[0]);
    if (c >= 'A' && c <= 'Z') {
      *vk1 = (VirtualKey) (VK_a + (c - 'A'));
      *vk2 = (VirtualKey) (VK_A + (c - 'A'));
      return true;
    }
    if (c >= '0' && c <= '9') {
      *vk1 = (VirtualKey) (VK_0 + (c - '0'));
      *vk2 = (VirtualKey) (VK_KP_0 + (c - '0'));
      return true;
    }
    if (c == ' ') {
      *vk1 = VK_SPACE;
      return true;
    }
  }
  for (auto const & k : KeyNames)
    if (strcasecmp(k.name, name) == 0) {
      *vk1 = k.vk;
      *vk2 = k.vk2;
      return true;
    }
  return false;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// BasicHardware: state of the GPIO, PWM, I2C and SPI commands


// PWM uses LEDC low speed timers 0..2 and channels 0..6 (timer 3 and channel 7 drive the TFT backlight)
static constexpr int BasicPWMTimers   = 3;
static constexpr int BasicPWMChannels = 7;
static constexpr int BasicSPIMaxSize  = 4096;
static constexpr int BasicUARTs       = UART_NUM_MAX;   // port 0 is the console: programs use 1..UART_NUM_MAX-1
static constexpr int BasicUARTLine    = 256;            // longest line returned by UARTREADLINE


struct BasicHardware {

  uint64_t            pinsUsed = 0;           // pins configured by the program: reset at the end

  // PWM
  int8_t              pwmPin[BasicPWMChannels];
  int8_t              pwmTimer[BasicPWMChannels];
  uint32_t            timerFreq[BasicPWMTimers];
  uint8_t             timerBits[BasicPWMTimers];

  // I2C
  I2C *               i2c = nullptr;
  bool                i2cOwned = false;
  int                 i2cFreq = 100000;

  // SPI
  spi_device_handle_t spi = nullptr;
  spi_host_device_t   spiHost = SPI3_HOST;
  uint8_t *           spiBuffer = nullptr;   // DMA capable, BasicSPIMaxSize * 2

  // UART
  uint8_t             uartUsed = 0;          // bit per port
  char *              uartLine[BasicUARTs] = { };   // partial line of UARTREADLINE
  int                 uartLineLen[BasicUARTs] = { };

  BasicHardware()
  {
    for (int i = 0; i < BasicPWMChannels; ++i)
      pwmPin[i] = pwmTimer[i] = -1;
    for (int i = 0; i < BasicPWMTimers; ++i)
      timerFreq[i] = timerBits[i] = 0;
  }

  ~BasicHardware()
  {
    for (int i = 0; i < BasicPWMChannels; ++i)
      if (pwmPin[i] >= 0)
        ledc_stop(LEDC_LOW_SPEED_MODE, (ledc_channel_t) i, 0);
    for (int i = 0; i < BasicPWMTimers; ++i)
      if (timerFreq[i]) {
        ledc_timer_pause(LEDC_LOW_SPEED_MODE, (ledc_timer_t) i);
        ledc_timer_config_t cfg = { };
        cfg.speed_mode = LEDC_LOW_SPEED_MODE;
        cfg.timer_num  = (ledc_timer_t) i;
        cfg.deconfigure = true;
        ledc_timer_config(&cfg);
      }
    endI2C();
    endSPI();
    for (int port = 0; port < BasicUARTs; ++port)
      endUART(port);
    for (int pin = 0; pin < 64; ++pin)
      if (pinsUsed & (1ULL << pin))
        gpio_reset_pin((gpio_num_t) pin);
  }

  void endI2C()
  {
    if (i2c && i2cOwned)
      delete i2c;
    i2c = nullptr;
  }

  void endUART(int port)
  {
    if (uartUsed & (1 << port)) {
      uart_wait_tx_done((uart_port_t) port, pdMS_TO_TICKS(500));
      uart_driver_delete((uart_port_t) port);
      uartUsed &= ~(1 << port);
    }
    free(uartLine[port]);
    uartLine[port] = nullptr;
    uartLineLen[port] = 0;
  }

  void endSPI()
  {
    if (spi) {
      spi_bus_remove_device(spi);
      spi_bus_free(spiHost);
      spi = nullptr;
    }
    heap_caps_free(spiBuffer);
    spiBuffer = nullptr;
  }
};


////////////////////////////////////////////////////////////////////////////////////////////////////
// BasicRuntime


BasicRuntime::BasicRuntime()
  : m_display(nullptr),
    m_canvas(nullptr),
    m_keyboard(nullptr),
    m_screenOn(false),
    m_mouse(nullptr),
    m_sound(nullptr),
    m_wifi(nullptr),
    m_web(nullptr),
    m_mqtt(nullptr),
    m_llm(nullptr),
    m_modes(nullptr),
    m_ownModes(false),
    m_startWidth(0),
    m_startHeight(0),
    m_startColors(0),
    m_hw(nullptr),
    m_paletteSize(0),
    m_outputCodePage(1252),
    m_codePage(1252),
    m_userConsoleFont(nullptr),
    m_consoleFont(&FONT_9x15),
    m_cols(80),
    m_rows(25),
    m_row(0),
    m_col(0),
    m_textFont(&FONT_8x16),
    m_textScale(1),
    m_canvasFill(-1),
    m_canvasPenValid(false),
    m_canvasBrushValid(false),
    m_spritesCount(0),
    m_spritesDirty(false),
    m_mouseOn(false),
    m_lastYield(0),
    m_lastNetService(0),
    m_httpStatus(0)
{
  for (auto & b : m_bitmaps)
    b = nullptr;
  setBasePath("/SD");
  m_basic.setHost(this);
  registerNatives();
}


BasicRuntime::~BasicRuntime()
{
  end();
  for (auto & b : m_bitmaps) {
    delete b;
    b = nullptr;
  }
  delete m_canvas;
  #if FABGL_HAS_VGA || FABGL_HAS_TFT
  if (m_ownModes)
    delete m_modes;
  #endif
}


void BasicRuntime::setDisplay(BitmappedDisplayController * display)
{
  m_display = display;
  delete m_canvas;
  m_canvas = display ? new Canvas(display) : nullptr;
}


#if FABGL_HAS_VGA || FABGL_HAS_TFT
void BasicRuntime::setModesDisplay(Display16Controller * display)
{
  setDisplayModes(display ? new DisplayModes(display) : nullptr);
  m_ownModes = display != nullptr;
}


void BasicRuntime::setDisplayModes(DisplayModes * modes)
{
  if (m_ownModes)
    delete m_modes;
  m_modes    = modes;
  m_ownModes = false;
}
#endif


int BasicRuntime::screenColors()
{
  #if FABGL_HAS_VGA || FABGL_HAS_TFT
  if (m_modes)
    return m_modes->colors();
  #endif
  return m_display ? m_display->colorsCount() : 0;
}


// changes the screen mode (width = 0: goes back to the one found by begin()) and starts with a clear screen.
// The mode must exist. False = not enough memory (the starting mode is back)
bool BasicRuntime::changeMode(int width, int height, int colors)
{
  #if FABGL_HAS_VGA || FABGL_HAS_TFT
  if (!m_modes || !m_screenOn)
    return false;
  bool const mouseOn = m_mouseOn;
  setMousePointer(false);
  removeSprites();
  m_canvas->waitCompletion(false);
  bool ok = true;
  if (width == 0)
    ok = m_modes->set(m_startWidth, m_startHeight, m_startColors);
  else
    ok = m_modes->set(width, height, colors);
  setDisplay(m_modes->display());
  setupScreen();
  setMousePointer(mouseOn);
  return ok;
  #else
  return false;
  #endif
}


void BasicRuntime::setBasePath(char const * path)
{
  snprintf(m_basePath, sizeof(m_basePath), "%s", path ? path : "");
  snprintf(m_curDir, sizeof(m_curDir), "%s", m_basePath);
}


void BasicRuntime::resolvePath(char const * path, char * buffer, int size)
{
  if (path[0] == '/')
    strlcpy(buffer, path, size);
  else if (strcmp(path, ".") == 0)
    strlcpy(buffer, m_curDir, size);
  else
    joinPath(buffer, size, m_curDir, path);
}


BasicResult BasicRuntime::run()
{
  begin();
  m_basic.restart();
  BasicResult r = m_basic.run();
  end();
  return r;
}


void BasicRuntime::begin(bool screen, bool keepFolder)
{
  if (!keepFolder || !m_curDir[0])
    snprintf(m_curDir, sizeof(m_curDir), "%s", m_basePath);
  m_httpStatus = 0;
  #if FABGL_HAS_VGA || FABGL_HAS_TFT
  if (m_modes) {
    // the application may have changed the mode
    if (m_modes->display() != m_display || !m_canvas)
      setDisplay(m_modes->display());
    auto const mode = m_modes->current();
    m_startWidth  = mode.width;
    m_startHeight = mode.height;
    m_startColors = mode.colors;
  }
  #endif
  m_screenOn = screen && m_canvas;
  if (!m_screenOn) {
    m_codePage = m_outputCodePage;
    if (m_keyboard)
      m_keyboard->setCodePage(CodePages::get(m_codePage));
  } else
    setupScreen();
  if (m_keyboard)
    m_keyboard->emptyVirtualKeyQueue();
}


// clear screen, default colors, palette and fonts
void BasicRuntime::setupScreen()
{
  resetDefaultPalette();
  m_canvas->reset();
  invalidateCanvasState();
  m_fg = m_penColor   = color(15);
  m_bg = m_brushColor = color(0);
  m_canvas->setPenWidth(1);
  m_canvas->setScrollingRegion(0, 0, m_canvas->getWidth() - 1, m_canvas->getHeight() - 1);
  int const h = m_canvas->getHeight();
  setupConsole(m_userConsoleFont ? m_userConsoleFont : (h >= 400 ? &FONT_9x15 : (h >= 280 ? &FONT_8x13 : &FONT_6x10)));
  m_textFont  = m_consoleFont;
  m_textScale = 1;
  m_lastYield = esp_timer_get_time();
}


// sets the font of the console and clears the screen
void BasicRuntime::setupConsole(FontInfo const * font)
{
  m_consoleFont = font;
  m_codePage    = font->codepage;
  if (m_keyboard)
    m_keyboard->setCodePage(CodePages::get(m_codePage));    // accented letters of input, inkey, getkey
  m_cols = imax(1, m_canvas->getWidth()  / font->width);
  m_rows = imax(1, m_canvas->getHeight() / font->height);
  consoleClear();
}


void BasicRuntime::removeSprites()
{
  if (m_spritesCount) {
    m_display->removeSprites();
    for (auto & s : m_sprites) {
      s.clearBitmaps();
      s.visible = false;
      s.savedBackgroundWidth = s.savedBackgroundHeight = 0;
    }
    m_spritesCount = 0;
  }
  m_spritesDirty = false;
}


void BasicRuntime::setMousePointer(bool value)
{
  if (value == m_mouseOn)
    return;
  m_mouseOn = value;
  if (value) {
    if (m_mouse && m_mouse->isMouseAvailable()) {
      m_mouse->setupAbsolutePositioner(m_canvas->getWidth(), m_canvas->getHeight(), false, m_display);
      m_display->setMouseCursor(CursorName::CursorPointerSimpleReduced);
    }
  } else {
    if (m_mouse)
      m_mouse->terminateAbsolutePositioner();
    m_display->setMouseCursor(nullptr);
  }
}


void BasicRuntime::end()
{
  m_basic.closeFiles();
  delete m_web;
  m_web = nullptr;
  delete m_mqtt;
  m_mqtt = nullptr;
  delete m_llm;
  m_llm = nullptr;
  delete m_hw;       // stops PWM, closes I2C/SPI, resets the pins used by the program
  m_hw = nullptr;
  if (m_sound)
    m_sound->clear();
  if (m_display) {
    removeSprites();
    setMousePointer(false);
  }
  for (auto & b : m_bitmaps) {
    delete b;
    b = nullptr;
  }
  if (m_canvas && m_screenOn) {
    m_screenOn = false;
    m_canvas->waitCompletion(false);
    #if FABGL_HAS_VGA || FABGL_HAS_TFT
    if (m_modes) {
      // does nothing if the program has not changed it
      m_modes->set(m_startWidth, m_startHeight, m_startColors);
      setDisplay(m_modes->display());
    }
    #endif
    resetDefaultPalette();
    m_canvas->reset();
    invalidateCanvasState();
  }
}


void BasicRuntime::resetDefaultPalette()
{
  #if FABGL_HAS_VGA || FABGL_HAS_TFT
  if (m_modes && m_modes->changed()) {
    m_modes->resetPalette();
    return;
  }
  #endif
  if (onSetPalette)
    for (int i = 0; i < imin(16, m_paletteSize); ++i)
      onSetPalette(i, RGB888((Color) i));
}


RGB888 BasicRuntime::color(BasicValue const & value)
{
  int v = value.toInt();
  #if FABGL_HAS_VGA || FABGL_HAS_TFT
  if (m_modes && m_modes->colors() < 16) {
    // few colors: the most similar entry of the palette
    return m_modes->drawingColor(v & RGBFlag ? m_modes->nearestIndex(RGB888((v >> 16) & 255, (v >> 8) & 255, v & 255))
                                             : m_modes->nearestIndex(v));
  }
  #endif
  if (v & RGBFlag)
    return RGB888((v >> 16) & 255, (v >> 8) & 255, v & 255);
  return RGB888((Color) (v & 15));
}


void BasicRuntime::invalidateCanvasState()
{
  m_canvasPenValid   = false;
  m_canvasBrushValid = false;
  m_canvasFill       = -1;
}


void BasicRuntime::setPen(RGB888 const & color)
{
  if (!m_canvasPenValid || m_canvasPen != color) {
    m_canvas->setPenColor(color);
    m_canvasPen = color;
    m_canvasPenValid = true;
  }
}


void BasicRuntime::setBrush(RGB888 const & color)
{
  if (!m_canvasBrushValid || m_canvasBrush != color) {
    m_canvas->setBrushColor(color);
    m_canvasBrush = color;
    m_canvasBrushValid = true;
  }
}


void BasicRuntime::setFillBackground(bool value)
{
  if (m_canvasFill != (int8_t) value) {
    m_canvas->setGlyphOptions(GlyphOptions().FillBackground(value));
    m_canvasFill = value;
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// console


void BasicRuntime::consoleClear()
{
  setBrush(m_bg);
  m_canvas->fillRectangle(0, 0, m_canvas->getWidth() - 1, m_canvas->getHeight() - 1);
  m_row = m_col = 0;
}


void BasicRuntime::consoleScroll()
{
  int fh = m_consoleFont->height;
  setBrush(m_bg);
  m_canvas->scroll(0, -fh);
  m_canvas->fillRectangle(0, (m_rows - 1) * fh, m_canvas->getWidth() - 1, m_canvas->getHeight() - 1);
}


void BasicRuntime::consoleNewLine()
{
  m_col = 0;
  if (++m_row >= m_rows) {
    m_row = m_rows - 1;
    consoleScroll();
  }
}


void BasicRuntime::consolePutChar(char c)
{
  if (c == '\n') {
    consoleNewLine();
    return;
  }
  if (c == '\r') {
    m_col = 0;
    return;
  }
  if (m_col >= m_cols)
    consoleNewLine();
  setPen(m_fg);
  setBrush(m_bg);
  setFillBackground(true);
  int fw = m_consoleFont->width, fh = m_consoleFont->height;
  m_canvas->drawGlyph(m_col * fw, m_row * fh, fw, fh, m_consoleFont->data, (uint8_t) c);
  ++m_col;
}


void BasicRuntime::consoleCursor(bool show)
{
  int fw = m_consoleFont->width, fh = m_consoleFont->height;
  int col = imin(m_col, m_cols - 1);
  setBrush(show ? m_fg : m_bg);
  m_canvas->fillRectangle(col * fw, m_row * fh + fh - 2, col * fw + fw - 1, m_row * fh + fh - 1);
}


void BasicRuntime::write(char const * text, int length)
{
  if (onOutput) {
    onOutput(text, length);
    return;
  }
  if (!m_canvas)
    return;
  for (int i = 0; i < length; ++i)
    consolePutChar(text[i]);
}


bool BasicRuntime::readLine(char * buffer, int size)
{
  int len = 0;
  buffer[0] = 0;
  if (onReadLine) {
    bool ok = false;
    onReadLine(buffer, size, &ok);
    return ok;
  }
  if (!m_keyboard || !m_canvas)
    return false;
  bool cursorOn = false;
  int64_t blink = 0;
  while (true) {
    int64_t now = esp_timer_get_time();
    if (now - blink > 300000) {
      cursorOn = !cursorOn;
      consoleCursor(cursorOn);
      blink = now;
    }
    VirtualKeyItem item;
    if (!getKey(&item, 50)) {
      if (breakPressed()) {
        consoleCursor(false);
        return false;
      }
      continue;
    }
    consoleCursor(false);
    cursorOn = false;
    blink = 0;
    if (item.CTRL && (item.vk == VK_c || item.vk == VK_C))
      return false;
    switch (item.vk) {
      case VK_RETURN:
      case VK_KP_ENTER:
        buffer[len] = 0;
        consoleNewLine();
        return true;
      case VK_BACKSPACE:
        if (len > 0) {
          --len;
          if (m_col == 0 && m_row > 0) {
            --m_row;
            m_col = m_cols;
          }
          --m_col;
          consolePutChar(' ');
          --m_col;
        }
        break;
      case VK_ESCAPE:
        while (len > 0) {
          --len;
          if (m_col == 0 && m_row > 0) {
            --m_row;
            m_col = m_cols;
          }
          --m_col;
          consolePutChar(' ');
          --m_col;
        }
        break;
      default:
        if (item.ASCII >= 0x20 && item.ASCII != 0x7f && len < size - 1) {
          buffer[len++] = item.ASCII;
          consolePutChar(item.ASCII);
        }
        break;
    }
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// fonts


static constexpr int MaxTextScale = 32;


struct FontFamily {
  char const *     name;
  FontInfo const * fonts[13];   // from the smallest, nullptr = end

  int count() const {
    int n = 0;
    while (n < 13 && fonts[n])
      ++n;
    return n;
  }

  // The font for a height in pixels. scale != nullptr: small fonts can be enlarged by a whole number, better if small
  FontInfo const * best(int height, int * scale) const {
    FontInfo const * bestFont = fonts[0];
    int bestScale = 1, bestCost = -1;
    for (int i = 0, n = count(); i < n; ++i)
      for (int k = 1; k <= (scale ? MaxTextScale : 1); ++k) {
        int const cost = abs(height - fonts[i]->height * k) + 3 * k;
        if (bestCost < 0 || cost < bestCost) {
          bestFont  = fonts[i];
          bestScale = k;
          bestCost  = cost;
        }
      }
    if (scale)
      *scale = bestScale;
    return bestFont;
  }
};


static const FontFamily FontFamilies[] = {
  { "sans",      { &FONT_std_12, &FONT_std_14, &FONT_std_15, &FONT_std_16, &FONT_std_17, &FONT_std_18, &FONT_std_22, &FONT_std_24 } },
  { "fixed",     { &FONT_5x7, &FONT_5x8, &FONT_6x9, &FONT_6x10, &FONT_6x12, &FONT_8x13, &FONT_7x14, &FONT_9x15, &FONT_9x18, &FONT_10x20 } },
  { "vga",       { &FONT_4x6, &FONT_8x8, &FONT_8x9, &FONT_8x14, &FONT_8x16, &FONT_8x19 } },
  { "sansfixed", { &FONT_SANSERIF_8x14, &FONT_SANSERIF_8x16 } },
  { "serif",     { &FONT_BIGSERIF_8x14, &FONT_BIGSERIF_8x16 } },
  { "courier",   { &FONT_COURIER_8x14 } },
  { "slant",     { &FONT_SLANT_8x14 } },
  { "computer",  { &FONT_COMPUTER_8x14 } },
  { "lcd",       { &FONT_LCD_8x14 } },
  { "block",     { &FONT_BLOCK_8x14 } },
  { "broadway",  { &FONT_BROADWAY_8x14 } },
  { "gothic",    { &FONT_OLDENGL_8x16 } },
  { "wiggly",    { &FONT_WIGGLY_8x16 } },
};


static FontFamily const * findFontFamily(char const * name)
{
  for (auto const & f : FontFamilies)
    if (strcasecmp(f.name, name) == 0)
      return &f;
  return nullptr;
}


// text with the font of the FONT command, transparent background
void BasicRuntime::drawText(int x, int y, char const * text, RGB888 const & color)
{
  if (m_textScale == 1) {
    setPen(color);
    setFillBackground(false);
    m_canvas->drawText(m_textFont, x, y, text);
    return;
  }
  setBrush(color);
  for (; *text; ++text) {
    uint8_t const * data;
    int width = m_textFont->width;
    if (m_textFont->chptr) {
      data  = m_textFont->data + m_textFont->chptr[(uint8_t) *text];
      width = *data++;
    } else
      data = m_textFont->data + (uint8_t) *text * m_textFont->height * ((width + 7) / 8);
    if (x + width * m_textScale > 0 && x < m_canvas->getWidth())
      drawScaledGlyph(x, y, width, data);
    x += width * m_textScale;
  }
}


// Character enlarged m_textScale times, drawn with rectangles of the brush color (no memory for the bitmap). The
// steps of the diagonals are smoothed: small triangles fill the corners of two pixels that touch only by a vertex.
void BasicRuntime::drawScaledGlyph(int x, int y, int width, uint8_t const * data)
{
  constexpr int MaxWidth = 32;
  struct Run { int16_t x1, x2; };
  Run runs[2][MaxWidth * 2];
  int counts[2] = { 0, 0 };
  int cur = 0, startY = 0;
  int const scale  = m_textScale;
  int const corner = scale / 2;
  int const height = m_textFont->height;
  int const stride = (width + 7) / 8;
  width = imin(width, MaxWidth);

  auto pixel = [&](int px, int py) -> bool {
    return px >= 0 && px < width && py >= 0 && py < height && (data[py * stride + (px >> 3)] & (0x80 >> (px & 7)));
  };

  for (int row = 0; row <= height * scale; ++row) {
    // the horizontal runs of this row (none after the last one)
    int const next = cur ^ 1;
    Run * r = runs[next];
    int n = 0;
    auto add = [&](int x1, int x2) {
      if (x1 > x2)
        return;
      if (n > 0 && r[n - 1].x2 + 1 == x1)
        r[n - 1].x2 = x2;
      else if (n < MaxWidth * 2)
        r[n++] = { (int16_t) x1, (int16_t) x2 };
    };
    if (row < height * scale) {
      int const py = row / scale, sub = row % scale;
      int const top = corner - sub, bottom = corner - (scale - 1 - sub);   // lengths of the corners, <= 0 none
      for (int px = 0; px < width; ++px) {
        int const x1 = px * scale, x2 = x1 + scale - 1;
        if (pixel(px, py)) {
          add(x1, x2);
          continue;
        }
        int const side = top > 0 ? py - 1 : py + 1;
        int const len  = imax(top, bottom);
        if (len <= 0 || !pixel(px, side))
          continue;
        if (pixel(px - 1, py) && !pixel(px - 1, side))
          add(x1, x1 + len - 1);
        if (pixel(px + 1, py) && !pixel(px + 1, side))
          add(x2 - len + 1, x2);
      }
    }
    if (row > 0 && row < height * scale && n == counts[cur] && memcmp(r, runs[cur], n * sizeof(Run)) == 0)
      continue;   // like the previous rows: same rectangles, one row taller
    for (int i = 0; i < counts[cur]; ++i)
      m_canvas->fillRectangle(x + runs[cur][i].x1, y + startY, x + runs[cur][i].x2, y + row - 1);
    cur = next;
    counts[cur] = n;
    startY = row;
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// keyboard, time, polling


bool BasicRuntime::getKey(VirtualKeyItem * item, int timeOutMS)
{
  if (!m_keyboard)
    return false;
  int64_t start = esp_timer_get_time();
  while (true) {
    if (!m_keyboard->getNextVirtualKey(item, timeOutMS < 0 ? 50 : imin(timeOutMS, 50)))
      item->down = 0;
    else if (item->down)
      return true;
    else
      continue;   // key released: look at the next one
    if (timeOutMS >= 0 && esp_timer_get_time() - start >= (int64_t) timeOutMS * 1000)
      return false;
    if (timeOutMS < 0 && breakPressed())
      return false;
    updateSprites();
    onPoll();
  }
}


VirtualKey BasicRuntime::waitKey()
{
  VirtualKeyItem item;
  while (true) {
    if (getKey(&item, 100))
      return item.vk;
    if (breakPressed()) {
      m_basic.stop();
      return VK_NONE;
    }
  }
}


bool BasicRuntime::breakPressed()
{
  if (m_basic.stopRequested())
    return true;
  if (!m_keyboard)
    return false;
  if (m_keyboard->isVKDown(VK_BREAK))
    return true;
  return (m_keyboard->isVKDown(VK_LCTRL) || m_keyboard->isVKDown(VK_RCTRL)) &&
         (m_keyboard->isVKDown(VK_c) || m_keyboard->isVKDown(VK_C));
}


void BasicRuntime::updateSprites()
{
  if (m_spritesDirty && m_display) {
    m_spritesDirty = false;
    m_display->refreshSprites();
  }
}


// keeps the MQTT connection alive (PINGREQ) and reads its messages while the program runs
void BasicRuntime::serviceNetwork()
{
  if (m_mqtt) {
    int64_t now = esp_timer_get_time();
    if (now - m_lastNetService > 100000) {
      m_lastNetService = now;
      m_mqtt->service();
    }
  }
}


bool BasicRuntime::poll()
{
  updateSprites();
  serviceNetwork();
  onPoll();
  int64_t now = esp_timer_get_time();
  if (now - m_lastYield > 100000) {
    // let the lower priority tasks run (watchdog, drawing)
    m_lastYield = now;
    vTaskDelay(1);
  }
  return !breakPressed();
}


// waits ms milliseconds, false if stopped
bool BasicRuntime::waitMS(int ms)
{
  updateSprites();
  int64_t end = esp_timer_get_time() + (int64_t) ms * 1000;
  while (true) {
    int64_t left = end - esp_timer_get_time();
    if (left <= 0)
      break;
    vTaskDelay(pdMS_TO_TICKS(imax(1, imin(10, (int) (left / 1000)))));
    if (breakPressed())
      return false;
    updateSprites();
    serviceNetwork();
    onPoll();
  }
  m_lastYield = esp_timer_get_time();
  return true;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// natives


#define NATIVE(name) static bool name(FabBasic * basic, BasicValue * a, int argc, BasicValue & r, void * ctx)
#define RT ((BasicRuntime *) ctx)
#define NEED_CANVAS() if (!RT->m_canvas) { basic->setError("No display"); return false; }
#define NEED_NUMBER(i) if (!a[i].isNumber()) { basic->setError("Argument %d must be a number", (i) + 1); return false; }
#define NEED_STRING(i) if (!a[i].isString()) { basic->setError("Argument %d must be a string", (i) + 1); return false; }
#define NEED_NUMBERS(n) for (int i_ = 0; i_ < (n) && i_ < argc; ++i_) { NEED_NUMBER(i_) }


struct BasicRuntimeNatives {

  static int I(BasicValue const & v)   { return v.toInt(); }

  // console

  NATIVE(CLS)
  {
    if (RT->onClear) {
      RT->onClear();
      return true;
    }
    NEED_CANVAS();
    RT->consoleClear();
    return true;
  }

  NATIVE(LOCATE)
  {
    NEED_CANVAS();
    NEED_NUMBERS(2);
    RT->m_row = iclamp(I(a[0]) - 1, 0, RT->m_rows - 1);
    RT->m_col = iclamp(I(a[1]) - 1, 0, RT->m_cols - 1);
    return true;
  }

  NATIVE(COLOR)
  {
    NEED_NUMBERS(argc);
    RT->m_fg = RT->color(a[0]);
    if (argc > 1)
      RT->m_bg = RT->color(a[1]);
    return true;
  }

  NATIVE(CSRLIN)  { r = RT->m_row + 1; return true; }
  NATIVE(POS)     { r = RT->m_col + 1; return true; }
  NATIVE(ROWS)    { r = RT->m_rows; return true; }
  NATIVE(COLUMNS) { r = RT->m_cols; return true; }

  static void keyResult(VirtualKeyItem const & item, BasicValue & r)
  {
    char const * name = keyName(item.vk);
    if (name)
      r = BasicValue(name);
    else if (item.ASCII >= 0x20 && item.ASCII != 0x7f) {
      char s[2] = { (char) item.ASCII, 0 };
      r = BasicValue(s);
    } else
      r = BasicValue("");
  }

  NATIVE(INKEY_)
  {
    RT->updateSprites();
    VirtualKeyItem item;
    if (RT->getKey(&item, 0))
      keyResult(item, r);
    else
      r = BasicValue("");
    return true;
  }

  NATIVE(GETKEY_)
  {
    VirtualKeyItem item;
    while (true) {
      if (RT->getKey(&item, 100)) {
        keyResult(item, r);
        return true;
      }
      if (RT->breakPressed()) {
        basic->stop();
        return false;
      }
    }
  }

  NATIVE(KEYDOWN)
  {
    NEED_STRING(0);
    VirtualKey vk1, vk2;
    if (!keyFromName(a[0].str(), &vk1, &vk2)) {
      basic->setError("Unknown key name \"%s\"", a[0].str());
      return false;
    }
    bool down = RT->m_keyboard && (RT->m_keyboard->isVKDown(vk1) || (vk2 != VK_NONE && RT->m_keyboard->isVKDown(vk2)));
    r = down ? -1 : 0;
    return true;
  }

  // colors

  #define COLORFUNC(name, c) NATIVE(name) { r = (int) c; return true; }
  COLORFUNC(BLACK, Color::Black)
  COLORFUNC(RED, Color::Red)
  COLORFUNC(GREEN, Color::Green)
  COLORFUNC(YELLOW, Color::Yellow)
  COLORFUNC(BLUE, Color::Blue)
  COLORFUNC(MAGENTA, Color::Magenta)
  COLORFUNC(CYAN, Color::Cyan)
  COLORFUNC(WHITE, Color::White)
  COLORFUNC(GRAY, Color::BrightBlack)
  COLORFUNC(BRIGHTRED, Color::BrightRed)
  COLORFUNC(BRIGHTGREEN, Color::BrightGreen)
  COLORFUNC(BRIGHTYELLOW, Color::BrightYellow)
  COLORFUNC(BRIGHTBLUE, Color::BrightBlue)
  COLORFUNC(BRIGHTMAGENTA, Color::BrightMagenta)
  COLORFUNC(BRIGHTCYAN, Color::BrightCyan)
  COLORFUNC(BRIGHTWHITE, Color::BrightWhite)

  NATIVE(RGB)
  {
    NEED_NUMBERS(3);
    r = RGBFlag | (iclamp(I(a[0]), 0, 255) << 16) | (iclamp(I(a[1]), 0, 255) << 8) | iclamp(I(a[2]), 0, 255);
    return true;
  }

  NATIVE(PALETTE)
  {
    NEED_NUMBERS(4);
    int i = I(a[0]);
    if (i < 0 || i > 15) {
      basic->setError("Palette index must be 0..15");
      return false;
    }
    RGB888 const c(iclamp(I(a[1]), 0, 255), iclamp(I(a[2]), 0, 255), iclamp(I(a[3]), 0, 255));
    #if FABGL_HAS_VGA || FABGL_HAS_TFT
    if (RT->m_modes && RT->m_modes->changed()) {
      RT->m_modes->setPaletteItem(i, c);
      return true;
    }
    #endif
    if (RT->onSetPalette && i < RT->m_paletteSize)
      RT->onSetPalette(i, c);
    return true;
  }

  // screen modes

  // SCREEN [width, height [, colors]]: without arguments the starting mode
  NATIVE(SCREEN)
  {
    NEED_CANVAS();
    NEED_NUMBERS(argc);
    if (argc == 1) {
      basic->setError("SCREEN needs the width and the height");
      return false;
    }
    int w = argc ? I(a[0]) : 0, h = argc ? I(a[1]) : 0, c = argc > 2 ? I(a[2]) : 0;
    if (argc && (w < 1 || h < 1 || c < 0 || !hasMode(RT, w, h, c))) {
      if (c)
        basic->setError("Screen mode %d x %d with %d colors not available", w, h, c);
      else
        basic->setError("Screen mode %d x %d not available", w, h);
      return false;
    }
    if (!RT->changeMode(w, h, c) && argc) {
      basic->setError("Not enough memory for this screen mode");
      return false;
    }
    return true;
  }

  static bool hasMode(BasicRuntime * rt, int w, int h, int colors)
  {
    #if FABGL_HAS_VGA || FABGL_HAS_TFT
    for (int i = 0, n = rt->m_modes ? rt->m_modes->count() : 0; i < n; ++i) {
      auto const mode = rt->m_modes->get(i);
      if (mode.width == w && mode.height == h && mode.colors >= colors)
        return true;
    }
    #endif
    return false;
  }

  NATIVE(SCREENCOLORS) { r = RT->screenColors(); return true; }

  // SCREENMODES: array of strings "WIDTHxHEIGHTxCOLORS"
  NATIVE(SCREENMODES)
  {
    #if FABGL_HAS_VGA || FABGL_HAS_TFT
    int n = RT->m_modes ? RT->m_modes->count() : 0;
    #else
    int n = 0;
    #endif
    int size = imax(1, n);
    r = BasicValue::newArray(1, &size, true);
    char s[24];
    if (n == 0) {
      snprintf(s, sizeof(s), "%dx%dx%d", RT->m_canvas ? RT->m_canvas->getWidth() : 0, RT->m_canvas ? RT->m_canvas->getHeight() : 0, RT->screenColors());
      r.setItem(0, BasicValue(s));
    }
    #if FABGL_HAS_VGA || FABGL_HAS_TFT
    for (int i = 0; i < n; ++i) {
      auto const mode = RT->m_modes->get(i);
      snprintf(s, sizeof(s), "%dx%dx%d", mode.width, mode.height, mode.colors);
      r.setItem(i, BasicValue(s));
    }
    #endif
    return true;
  }

  // graphics

  NATIVE(PEN)      { NEED_NUMBER(0); RT->m_penColor = RT->color(a[0]); return true; }
  NATIVE(BRUSH)    { NEED_NUMBER(0); RT->m_brushColor = RT->color(a[0]); return true; }
  NATIVE(PENWIDTH) { NEED_CANVAS(); NEED_NUMBER(0); RT->m_canvas->setPenWidth(imax(1, I(a[0]))); return true; }
  NATIVE(WIDTH)    { r = RT->m_canvas ? RT->m_canvas->getWidth() : 0; return true; }
  NATIVE(HEIGHT)   { r = RT->m_canvas ? RT->m_canvas->getHeight() : 0; return true; }

  // optional color argument: sets the pen
  static void penArg(BasicRuntime * rt, BasicValue * a, int argc, int index)
  {
    rt->setPen(argc > index ? rt->color(a[index]) : rt->m_penColor);
  }

  static void brushArg(BasicRuntime * rt, BasicValue * a, int argc, int index)
  {
    rt->setBrush(argc > index ? rt->color(a[index]) : rt->m_brushColor);
  }

  NATIVE(PSET)
  {
    NEED_CANVAS();
    NEED_NUMBERS(argc);
    penArg(RT, a, argc, 2);
    RT->m_canvas->setPixel(I(a[0]), I(a[1]));
    return true;
  }

  NATIVE(POINT)
  {
    NEED_CANVAS();
    NEED_NUMBERS(2);
    RT->m_canvas->waitCompletion(false);
    RGB888 c = RT->m_canvas->getPixel(I(a[0]), I(a[1]));
    #if FABGL_HAS_VGA || FABGL_HAS_TFT
    if (RT->m_modes && RT->m_modes->colors() < 16) {
      // few colors: always the number of the palette entry
      r = imax(0, RT->m_modes->indexOf(c));
      return true;
    }
    #endif
    // the 16 standard colors give their index, the others an RGB() value
    // (VGA keeps the two high bits of each component)
    for (int i = 0; i < 16; ++i) {
      RGB888 const s((Color) i);
      if (s == c || RGB888((s.R >> 6) * 85, (s.G >> 6) * 85, (s.B >> 6) * 85) == c) {
        r = i;
        return true;
      }
    }
    r = RGBFlag | (c.R << 16) | (c.G << 8) | c.B;
    return true;
  }

  NATIVE(LINE)
  {
    NEED_CANVAS();
    NEED_NUMBERS(argc);
    penArg(RT, a, argc, 4);
    RT->m_canvas->drawLine(I(a[0]), I(a[1]), I(a[2]), I(a[3]));
    return true;
  }

  NATIVE(MOVETO)
  {
    NEED_CANVAS();
    NEED_NUMBERS(2);
    RT->m_canvas->moveTo(I(a[0]), I(a[1]));
    return true;
  }

  NATIVE(LINETO)
  {
    NEED_CANVAS();
    NEED_NUMBERS(argc);
    penArg(RT, a, argc, 2);
    RT->m_canvas->lineTo(I(a[0]), I(a[1]));
    return true;
  }

  NATIVE(RECT)
  {
    NEED_CANVAS();
    NEED_NUMBERS(argc);
    penArg(RT, a, argc, 4);
    RT->m_canvas->drawRectangle(I(a[0]), I(a[1]), I(a[2]), I(a[3]));
    return true;
  }

  NATIVE(FILLRECT)
  {
    NEED_CANVAS();
    NEED_NUMBERS(argc);
    brushArg(RT, a, argc, 4);
    RT->m_canvas->fillRectangle(I(a[0]), I(a[1]), I(a[2]), I(a[3]));
    return true;
  }

  NATIVE(CIRCLE)
  {
    NEED_CANVAS();
    NEED_NUMBERS(argc);
    penArg(RT, a, argc, 3);
    int d = I(a[2]) * 2;
    RT->m_canvas->drawEllipse(I(a[0]), I(a[1]), d, d);
    return true;
  }

  NATIVE(FILLCIRCLE)
  {
    NEED_CANVAS();
    NEED_NUMBERS(argc);
    brushArg(RT, a, argc, 3);
    int d = I(a[2]) * 2;
    RT->m_canvas->fillEllipse(I(a[0]), I(a[1]), d, d);
    return true;
  }

  NATIVE(ELLIPSE)
  {
    NEED_CANVAS();
    NEED_NUMBERS(argc);
    penArg(RT, a, argc, 4);
    RT->m_canvas->drawEllipse(I(a[0]), I(a[1]), I(a[2]), I(a[3]));
    return true;
  }

  NATIVE(FILLELLIPSE)
  {
    NEED_CANVAS();
    NEED_NUMBERS(argc);
    brushArg(RT, a, argc, 4);
    RT->m_canvas->fillEllipse(I(a[0]), I(a[1]), I(a[2]), I(a[3]));
    return true;
  }

  static bool polygon(FabBasic * basic, BasicValue * a, int argc, void * ctx, bool fill)
  {
    NEED_CANVAS();
    if (!a[0].isArray() || !a[1].isArray()) {
      basic->setError("Expected two arrays (X and Y coordinates)");
      return false;
    }
    int n = imin(a[0].count(), a[1].count());
    if (n < 2)
      return true;
    auto pts = (Point *) malloc(n * sizeof(Point));
    if (!pts) {
      basic->setError("Out of memory");
      return false;
    }
    for (int i = 0; i < n; ++i)
      pts[i] = Point(a[0].item(i).toInt(), a[1].item(i).toInt());
    if (fill) {
      brushArg(RT, a, argc, 2);
      RT->m_canvas->fillPath(pts, n);
    } else {
      penArg(RT, a, argc, 2);
      RT->m_canvas->drawPath(pts, n);
    }
    // the path is executed later: wait before freeing the points
    RT->m_canvas->waitCompletion(false);
    free(pts);
    return true;
  }

  NATIVE(POLYGON)     { return polygon(basic, a, argc, ctx, false); }
  NATIVE(FILLPOLYGON) { return polygon(basic, a, argc, ctx, true); }

  static FontInfo const * fontByIndex(int i)
  {
    static FontInfo const * fonts[] = { &FONT_4x6, &FONT_6x8, &FONT_8x8, &FONT_8x14, &FONT_8x16, &FONT_10x20, &FONT_std_16, &FONT_std_24 };
    return fonts[iclamp(i, 0, (int) (sizeof(fonts) / sizeof(fonts[0])) - 1)];
  }

  // FONT number [, size], FONT name [, size]: size = height in pixels, sizes over the ones of the font enlarge it
  NATIVE(FONT)
  {
    if (argc > 1) {
      NEED_NUMBER(1);
      if (I(a[1]) < 1) {
        basic->setError("Invalid font size");
        return false;
      }
    }
    if (a[0].isString()) {
      auto family = findFontFamily(a[0].str());
      if (!family) {
        basic->setError("Unknown font \"%s\"", a[0].str());
        return false;
      }
      RT->m_textFont = family->best(argc > 1 ? I(a[1]) : 16, &RT->m_textScale);
    } else {
      NEED_NUMBER(0);
      RT->m_textFont  = fontByIndex(I(a[0]));
      int const h     = RT->m_textFont->height;
      RT->m_textScale = argc > 1 ? iclamp((I(a[1]) + h / 2) / h, 1, MaxTextScale) : 1;
    }
    return true;
  }

  // CONSOLEFONT name [, size]: font of the console (print, input), clears the screen
  NATIVE(CONSOLEFONT)
  {
    NEED_CANVAS();
    NEED_STRING(0);
    if (argc > 1)
      NEED_NUMBER(1);
    auto family = findFontFamily(a[0].str());
    if (!family) {
      basic->setError("Unknown font \"%s\"", a[0].str());
      return false;
    }
    if (family->fonts[0]->chptr) {
      basic->setError("The console needs a fixed width font");
      return false;
    }
    RT->setupConsole(family->best(argc > 1 ? I(a[1]) : 16, nullptr));
    return true;
  }

  // FONTNAMES: array with the names of the fonts
  NATIVE(FONTNAMES)
  {
    int n = sizeof(FontFamilies) / sizeof(FontFamilies[0]);
    r = BasicValue::newArray(1, &n, true);
    for (int i = 0; i < n; ++i)
      r.setItem(i, BasicValue(FontFamilies[i].name));
    return true;
  }

  // FONTSIZES(name): array with the heights drawn without enlarging
  NATIVE(FONTSIZES)
  {
    NEED_STRING(0);
    auto family = findFontFamily(a[0].str());
    if (!family) {
      basic->setError("Unknown font \"%s\"", a[0].str());
      return false;
    }
    int n = family->count();
    r = BasicValue::newArray(1, &n);
    for (int i = 0; i < n; ++i)
      r.setItem(i, (int) family->fonts[i]->height);
    return true;
  }

  NATIVE(TEXT)
  {
    NEED_CANVAS();
    NEED_NUMBER(0);
    NEED_NUMBER(1);
    char buf[24];
    char const * s;
    if (a[2].isString())
      s = a[2].str();
    else {
      a[2].format(buf, sizeof(buf));
      s = buf;
    }
    RT->drawText(I(a[0]), I(a[1]), s, argc > 3 ? RT->color(a[3]) : RT->m_penColor);
    return true;
  }

  // CTEXT y, text [, color]: TEXT centered horizontally on the screen
  NATIVE(CTEXT)
  {
    NEED_CANVAS();
    NEED_NUMBER(0);
    char buf[24];
    char const * s;
    if (a[1].isString())
      s = a[1].str();
    else {
      a[1].format(buf, sizeof(buf));
      s = buf;
    }
    int x = (RT->m_canvas->getWidth() - RT->m_canvas->textExtent(RT->m_textFont, s) * RT->m_textScale) / 2;
    RT->drawText(x, I(a[0]), s, argc > 2 ? RT->color(a[2]) : RT->m_penColor);
    return true;
  }

  NATIVE(TEXTWIDTH)
  {
    NEED_CANVAS();
    NEED_STRING(0);
    r = RT->m_canvas->textExtent(RT->m_textFont, a[0].str()) * RT->m_textScale;
    return true;
  }

  NATIVE(TEXTHEIGHT)
  {
    r = RT->m_textFont->height * RT->m_textScale;
    return true;
  }

  NATIVE(SCROLL)
  {
    NEED_CANVAS();
    NEED_NUMBERS(2);
    RT->setBrush(RT->m_brushColor);
    RT->m_canvas->scroll(I(a[0]), I(a[1]));
    return true;
  }

  NATIVE(WAITVSYNC)
  {
    NEED_CANVAS();
    RT->updateSprites();
    RT->m_canvas->waitCompletion(true);
    return !RT->breakPressed() || (basic->stop(), false);
  }

  // sprites

  static bool checkSprite(FabBasic * basic, BasicValue const & v, int * n)
  {
    if (!v.isNumber()) {
      basic->setError("Sprite number must be a number");
      return false;
    }
    *n = v.toInt();
    if (*n < 0 || *n >= BasicRuntime::MaxSprites) {
      basic->setError("Sprite number must be 0..%d", BasicRuntime::MaxSprites - 1);
      return false;
    }
    return true;
  }

  static bool checkBitmap(FabBasic * basic, BasicRuntime * rt, BasicValue const & v, int * n, bool mustExist)
  {
    if (!v.isNumber()) {
      basic->setError("Bitmap number must be a number");
      return false;
    }
    *n = v.toInt();
    if (*n < 0 || *n >= BasicRuntime::MaxBitmaps) {
      basic->setError("Bitmap number must be 0..%d", BasicRuntime::MaxBitmaps - 1);
      return false;
    }
    if (mustExist && !rt->m_bitmaps[*n]) {
      basic->setError("Bitmap %d not defined", *n);
      return false;
    }
    return true;
  }

  // BITMAP n, width, height, data: one character per pixel, row after row: "." or space = transparent,
  // "0".."9" "A".."F" = color 0..15
  NATIVE(BITMAP)
  {
    int n;
    if (!checkBitmap(basic, RT, a[0], &n, false))
      return false;
    NEED_NUMBER(1);
    NEED_NUMBER(2);
    NEED_STRING(3);
    int w = I(a[1]), h = I(a[2]);
    if (w < 1 || h < 1 || w > 320 || h > 240) {
      basic->setError("Invalid bitmap size");
      return false;
    }
    if (a[3].strLength() < w * h) {
      basic->setError("Bitmap data needs %d characters", w * h);
      return false;
    }
    for (auto & s : RT->m_sprites)
      for (int i = 0; i < s.framesCount; ++i)
        if (RT->m_bitmaps[n] && s.frames[i] == RT->m_bitmaps[n]) {
          basic->setError("Bitmap %d is used by a sprite", n);
          return false;
        }
    auto data = (uint8_t *) malloc(w * h);
    if (!data) {
      basic->setError("Out of memory");
      return false;
    }
    char const * s = a[3].str();
    for (int i = 0; i < w * h; ++i) {
      char c = toupper((uint8_t) s[i]);
      int idx = (c >= '0' && c <= '9') ? c - '0' : ((c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1);
      if (idx < 0)
        data[i] = 0;
      else {
        RGB888 rgb = RT->color(BasicValue(idx));
        data[i] = (3 << 6) | ((rgb.B >> 6) << 4) | ((rgb.G >> 6) << 2) | (rgb.R >> 6);   // RGBA2222
      }
    }
    delete RT->m_bitmaps[n];
    RT->m_bitmaps[n] = new Bitmap(w, h, data, PixelFormat::RGBA2222, true);
    free(data);
    return true;
  }

  NATIVE(DRAWBITMAP)
  {
    NEED_CANVAS();
    int n;
    if (!checkBitmap(basic, RT, a[0], &n, true))
      return false;
    NEED_NUMBER(1);
    NEED_NUMBER(2);
    RT->m_canvas->drawBitmap(I(a[1]), I(a[2]), RT->m_bitmaps[n]);
    return true;
  }

  // SPRITE n, bitmap [, bitmap...]: defines the frames of a sprite and shows it
  NATIVE(SPRITE)
  {
    NEED_CANVAS();
    int n;
    if (!checkSprite(basic, a[0], &n))
      return false;
    for (int i = 1; i < argc; ++i) {
      int b;
      if (!checkBitmap(basic, RT, a[i], &b, true))
        return false;
    }
    auto & s = RT->m_sprites[n];
    s.clearBitmaps();
    for (int i = 1; i < argc; ++i)
      s.addBitmap(RT->m_bitmaps[a[i].toInt()]);
    s.currentFrame = 0;
    s.visible = true;
    RT->m_spritesCount = imax(RT->m_spritesCount, n + 1);
    // allocates the background buffers
    RT->m_display->setSprites(RT->m_sprites, RT->m_spritesCount);
    RT->m_spritesDirty = true;
    return true;
  }

  static Sprite * definedSprite(FabBasic * basic, BasicRuntime * rt, BasicValue const & v)
  {
    int n;
    if (!checkSprite(basic, v, &n))
      return nullptr;
    if (rt->m_sprites[n].framesCount == 0) {
      basic->setError("Sprite %d not defined", n);
      return nullptr;
    }
    return &rt->m_sprites[n];
  }

  NATIVE(SPRITEPOS)
  {
    NEED_NUMBER(1);
    NEED_NUMBER(2);
    auto s = definedSprite(basic, RT, a[0]);
    if (!s)
      return false;
    s->moveTo(I(a[1]), I(a[2]));
    RT->m_spritesDirty = true;
    return true;
  }

  NATIVE(SPRITESHOW)
  {
    NEED_NUMBER(1);
    auto s = definedSprite(basic, RT, a[0]);
    if (!s)
      return false;
    s->visible = I(a[1]) != 0;
    RT->m_spritesDirty = true;
    return true;
  }

  NATIVE(SPRITEFRAME)
  {
    NEED_NUMBER(1);
    auto s = definedSprite(basic, RT, a[0]);
    if (!s)
      return false;
    int f = I(a[1]);
    if (f < 0)
      s->nextFrame();
    else
      s->setFrame(f % s->framesCount);
    RT->m_spritesDirty = true;
    return true;
  }

  NATIVE(SPRITEX)
  {
    auto s = definedSprite(basic, RT, a[0]);
    if (!s)
      return false;
    r = (int) s->x;
    return true;
  }

  NATIVE(SPRITEY)
  {
    auto s = definedSprite(basic, RT, a[0]);
    if (!s)
      return false;
    r = (int) s->y;
    return true;
  }

  // SPRITEHIT(a, b): true when the rectangles of two visible sprites overlap
  NATIVE(SPRITEHIT)
  {
    auto s1 = definedSprite(basic, RT, a[0]);
    auto s2 = s1 ? definedSprite(basic, RT, a[1]) : nullptr;
    if (!s1 || !s2)
      return false;
    bool hit = s1->visible && s2->visible &&
               s1->x < s2->x + s2->getWidth() && s2->x < s1->x + s1->getWidth() &&
               s1->y < s2->y + s2->getHeight() && s2->y < s1->y + s1->getHeight();
    r = hit ? -1 : 0;
    return true;
  }

  // sound

  static bool startSound(BasicRuntime * rt, int wave, int freq, int ms, int volume)
  {
    auto sg = rt->m_sound;
    if (!sg || freq <= 0 || ms <= 0)
      return false;
    volume = iclamp(volume, 0, 127);
    switch (wave) {
      case 1:  sg->playSound(SquareWaveformGenerator(), freq, ms, volume); break;
      case 2:  sg->playSound(TriangleWaveformGenerator(), freq, ms, volume); break;
      case 3:  sg->playSound(SawtoothWaveformGenerator(), freq, ms, volume); break;
      case 4:  sg->playSound(NoiseWaveformGenerator(), freq, ms, volume); break;
      default: sg->playSound(SineWaveformGenerator(), freq, ms, volume); break;
    }
    return true;
  }

  // SOUND frequency, duration [, volume 0..127 [, wave 0..4]]: does not wait
  NATIVE(SOUND)
  {
    NEED_NUMBERS(argc);
    startSound(RT, argc > 3 ? I(a[3]) : 0, I(a[0]), I(a[1]), argc > 2 ? I(a[2]) : 100);
    return true;
  }

  NATIVE(BEEP)
  {
    startSound(RT, 1, 880, 120, 60);
    return true;
  }

  NATIVE(SILENCE)
  {
    if (RT->m_sound)
      RT->m_sound->clear();
    return true;
  }

  // PLAY "T120 O4 L4 C D E F G2": music macro language, waits the end
  //   A..G note (+ or # sharp, - flat, then length and dots), R or P rest, N0..84 note number,
  //   O octave 0..7, < > octave down/up, L length (1 = whole, 4 = quarter...), T tempo (quarters per minute),
  //   V volume 0..15, W wave 0..4, MS / MN / ML staccato / normal / legato
  NATIVE(PLAY)
  {
    NEED_STRING(0);
    char const * s = a[0].str();
    int octave = 4, length = 4, tempo = 120, volume = 12, wave = 0;
    int articulation = 7;   // eighths of the note length that sound
    static const int8_t noteSemitone[7] = { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
    auto number = [&](int def) -> int {
      if (!isdigit((uint8_t) *s))
        return def;
      int v = 0;
      while (isdigit((uint8_t) *s))
        v = v * 10 + (*s++ - '0');
      return v;
    };
    while (*s) {
      char c = toupper((uint8_t) *s++);
      int semitone = -1;     // -1 no note, -2 rest
      if (c >= 'A' && c <= 'G') {
        semitone = noteSemitone[c - 'A'] + octave * 12;
        if (*s == '+' || *s == '#') {
          ++semitone;
          ++s;
        } else if (*s == '-') {
          --semitone;
          ++s;
        }
      } else if (c == 'R' || c == 'P')
        semitone = -2;
      else if (c == 'N') {
        int n = number(0);
        semitone = n == 0 ? -2 : n - 1;
      } else if (c == 'O')
        octave = iclamp(number(4), 0, 7);
      else if (c == '<')
        octave = imax(0, octave - 1);
      else if (c == '>')
        octave = imin(7, octave + 1);
      else if (c == 'L')
        length = iclamp(number(4), 1, 64);
      else if (c == 'T')
        tempo = iclamp(number(120), 32, 255);
      else if (c == 'V')
        volume = iclamp(number(12), 0, 15);
      else if (c == 'W')
        wave = iclamp(number(0), 0, 4);
      else if (c == 'M') {
        char m = toupper((uint8_t) *s);
        if (m) {
          ++s;
          articulation = (m == 'S') ? 4 : (m == 'L' ? 8 : 7);
        }
      } else if (c == ' ' || c == ',' || c == ';')
        continue;
      else {
        basic->setError("Invalid character '%c' in PLAY", c);
        return false;
      }
      if (semitone == -1)
        continue;
      int len = (c == 'N') ? length : number(length);
      len = iclamp(len, 1, 64);
      int ms = 240000 / (tempo * len);   // whole note = 4 quarters
      int dotMS = ms;
      while (*s == '.') {
        dotMS /= 2;
        ms += dotMS;
        ++s;
      }
      if (semitone >= 0) {
        // C4 = semitone 48 = 261.63 Hz; A4 (57) = 440 Hz
        int freq = (int) (440.0f * powf(2.0f, (semitone - 57) / 12.0f) + 0.5f);
        startSound(RT, wave, freq, ms * articulation / 8, volume * 127 / 15);
      }
      if (!RT->waitMS(ms)) {
        basic->stop();
        return false;
      }
    }
    return true;
  }

  // mouse

  NATIVE(MOUSE)
  {
    NEED_CANVAS();
    NEED_NUMBER(0);
    RT->setMousePointer(I(a[0]) != 0);
    return true;
  }

  NATIVE(MOUSEX) { r = (RT->m_mouse && RT->m_mouseOn) ? (int) RT->m_mouse->status().X : 0; return true; }
  NATIVE(MOUSEY) { r = (RT->m_mouse && RT->m_mouseOn) ? (int) RT->m_mouse->status().Y : 0; return true; }

  NATIVE(MOUSEB)
  {
    int b = 0;
    if (RT->m_mouse && RT->m_mouseOn) {
      auto & st = RT->m_mouse->status();
      b = (st.buttons.left ? 1 : 0) | (st.buttons.right ? 2 : 0) | (st.buttons.middle ? 4 : 0);
    }
    r = b;
    return true;
  }

  // time

  NATIVE(DELAY)
  {
    NEED_NUMBER(0);
    if (!RT->waitMS(I(a[0]))) {
      basic->stop();
      return false;
    }
    return true;
  }

  // files

  static void fullPath(BasicRuntime * rt, BasicValue const & v, char * buf, int size)
  {
    rt->resolvePath(v.str(), buf, size);
  }

  // FILES [folder]: lists a folder on the console
  NATIVE(FILES)
  {
    char path[160];
    if (argc > 0) {
      NEED_STRING(0);
      fullPath(RT, a[0], path, sizeof(path));
    } else
      snprintf(path, sizeof(path), "%s", RT->m_curDir);
    DIR * dir = opendir(path);
    if (!dir) {
      basic->setError("Folder not found: %s", path);
      return false;
    }
    char line[32];
    int count = 0;
    while (auto e = readdir(dir)) {
      if (isDotEntry(e->d_name))
        continue;
      char fp[320];
      joinPath(fp, sizeof(fp), path, e->d_name);
      struct stat st;
      bool isDir = (stat(fp, &st) == 0 && S_ISDIR(st.st_mode));
      RT->print(e->d_name);
      for (int i = strlen(e->d_name); i < 32; ++i)
        RT->print(" ");
      if (isDir)
        snprintf(line, sizeof(line), "   <DIR>\n");
      else
        snprintf(line, sizeof(line), " %10ld\n", (long) st.st_size);
      RT->print(line);
      ++count;
      if ((count & 15) == 0 && !RT->poll()) {
        closedir(dir);
        basic->stop();
        return false;
      }
    }
    closedir(dir);
    return true;
  }

  // DIRLIST([folder]): array of the names (folders end with "/")
  NATIVE(DIRLIST)
  {
    char path[160];
    if (argc > 0) {
      NEED_STRING(0);
      fullPath(RT, a[0], path, sizeof(path));
    } else
      snprintf(path, sizeof(path), "%s", RT->m_curDir);
    DIR * dir = opendir(path);
    if (!dir) {
      basic->setError("Folder not found: %s", path);
      return false;
    }
    int count = 0;
    while (auto e = readdir(dir))
      if (!isDotEntry(e->d_name))
        ++count;
    rewinddir(dir);
    r = BasicValue::newArray(1, &count, true);
    int i = 0;
    while (auto e = readdir(dir)) {
      if (isDotEntry(e->d_name))
        continue;
      if (i >= count)
        break;
      char fp[320];
      joinPath(fp, sizeof(fp), path, e->d_name);
      struct stat st;
      bool isDir = (stat(fp, &st) == 0 && S_ISDIR(st.st_mode));
      char name[300];
      strlcpy(name, e->d_name, sizeof(name));
      if (isDir)
        strlcat(name, "/", sizeof(name));
      r.setItem(i++, BasicValue(name));
    }
    closedir(dir);
    return true;
  }

  NATIVE(MKDIR)
  {
    NEED_STRING(0);
    char path[160];
    fullPath(RT, a[0], path, sizeof(path));
    if (mkdir(path, 0777) != 0) {
      basic->setError("Cannot create %s", path);
      return false;
    }
    return true;
  }

  NATIVE(RMDIR)
  {
    NEED_STRING(0);
    char path[160];
    fullPath(RT, a[0], path, sizeof(path));
    if (rmdir(path) != 0) {
      basic->setError("Cannot remove %s", path);
      return false;
    }
    return true;
  }

  NATIVE(CHDIR)
  {
    NEED_STRING(0);
    char path[160];
    if (strcmp(a[0].str(), "..") == 0) {
      snprintf(path, sizeof(path), "%s", RT->m_curDir);
      char * p = strrchr(path, '/');
      if (p && p != path)
        *p = 0;
    } else
      fullPath(RT, a[0], path, sizeof(path));
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) {
      basic->setError("Folder not found: %s", path);
      return false;
    }
    strlcpy(RT->m_curDir, path, sizeof(RT->m_curDir));
    return true;
  }

  NATIVE(CURDIR_)
  {
    r = BasicValue(RT->m_curDir);
    return true;
  }

  // network

  static bool needNetwork(FabBasic * basic, BasicRuntime * rt)
  {
    if (!rt->m_wifi) {
      basic->setError("Network not available");
      return false;
    }
    if (!rt->m_wifi->connected() && !rt->m_wifi->connect()) {
      basic->setError("Network not connected (use WIFI)");
      return false;
    }
    return true;
  }

  // WIFI [ssid, password]: connects (with the saved network when no arguments)
  NATIVE(WIFI)
  {
    if (!RT->m_wifi) {
      basic->setError("Network not available");
      return false;
    }
    if (argc == 1) {
      basic->setError("WIFI needs the network name and the password");
      return false;
    }
    if (argc == 2) {
      NEED_STRING(0);
      NEED_STRING(1);
    }
    if (!(argc == 2 ? RT->m_wifi->connect(a[0].str(), a[1].str()) : RT->m_wifi->connect())) {
      basic->setError("Network connection failed");
      return false;
    }
    return true;
  }

  NATIVE(NETCONNECTED)
  {
    r = (RT->m_wifi && RT->m_wifi->connected()) ? -1 : 0;
    return true;
  }

  NATIVE(IP_)
  {
    r = BasicValue((RT->m_wifi && RT->m_wifi->connected()) ? RT->m_wifi->connection().IPString() : "");
    return true;
  }

  // HTTPGET(url [, maxLength]): the body of an HTTP(S) page ("" on errors, see HTTPSTATUS)
  NATIVE(HTTPGET_)
  {
    NEED_STRING(0);
    int maxLength = argc > 1 ? iclamp(I(a[1]), 1, 1024 * 1024) : 32768;
    if (!needNetwork(basic, RT))
      return false;
    HTTPRequest req;
    int status = req.open(a[0].str());
    RT->m_httpStatus = status;
    if (status < 200 || status >= 300) {
      req.close();
      r = BasicValue("");
      return true;
    }
    int size = 0, cap = 1024;
    auto buf = (char *) malloc(cap);
    while (buf && size < maxLength) {
      if (size == cap) {
        int ncap = imin(cap * 2, maxLength);
        auto nb = (char *) realloc(buf, ncap);
        if (!nb)
          break;
        buf = nb;
        cap = ncap;
      }
      int n = req.read(buf + size, cap - size);
      if (n <= 0)
        break;
      size += n;
      if (!RT->poll())
        break;
    }
    req.close();
    r = buf ? BasicValue(buf, size) : BasicValue("");
    free(buf);
    if (RT->breakPressed()) {
      basic->stop();
      return false;
    }
    return true;
  }

  // web server

  static WebServer * webServer(FabBasic * basic, BasicRuntime * rt)
  {
    if (!rt->m_web || !rt->m_web->isRunning()) {
      basic->setError("Web server not started (use WEBSTART)");
      return nullptr;
    }
    return rt->m_web;
  }

  static WebServer * webRequest(FabBasic * basic, BasicRuntime * rt)
  {
    auto web = webServer(basic, rt);
    if (web && !web->hasRequest()) {
      basic->setError("No request to answer (use WEBREQUEST)");
      return nullptr;
    }
    return web;
  }

  // WEBSTART [port]: starts the web server (port 80 by default)
  NATIVE(WEBSTART)
  {
    int port = 80;
    if (argc > 0) {
      NEED_NUMBER(0);
      port = I(a[0]);
    }
    if (port < 1 || port > 65535) {
      basic->setError("Invalid port %d", port);
      return false;
    }
    if (!needNetwork(basic, RT))
      return false;
    if (!RT->m_web)
      RT->m_web = new WebServer;
    if (!RT->m_web->begin(port)) {
      basic->setError("Can't open the port %d", port);
      return false;
    }
    return true;
  }

  NATIVE(WEBSTOP)
  {
    delete RT->m_web;
    RT->m_web = nullptr;
    return true;
  }

  // WEBREQUEST([timeout ms]): TRUE when a request has been received (an unanswered previous request gets 404)
  NATIVE(WEBREQUEST)
  {
    auto web = webServer(basic, RT);
    if (!web)
      return false;
    int timeOut = 0;
    if (argc > 0) {
      NEED_NUMBER(0);
      timeOut = imax(0, I(a[0]));
    }
    // waits in slices: CTRL+C stops the program
    int64_t end = esp_timer_get_time() + (int64_t) timeOut * 1000;
    while (true) {
      int left = (int) ((end - esp_timer_get_time()) / 1000);
      if (web->waitRequest(imax(0, imin(left, 50)))) {
        r = -1;
        break;
      }
      if (!RT->poll()) {
        basic->stop();
        return false;
      }
      if (left <= 50) {
        r = 0;
        break;
      }
    }
    return true;
  }

  NATIVE(WEBMETHOD)  { r = BasicValue(RT->m_web ? RT->m_web->method() : ""); return true; }
  NATIVE(WEBPATH)    { r = BasicValue(RT->m_web ? RT->m_web->path() : ""); return true; }
  NATIVE(WEBQUERY)   { r = BasicValue(RT->m_web ? RT->m_web->query() : ""); return true; }
  NATIVE(WEBCLIENT)  { r = BasicValue(RT->m_web ? RT->m_web->clientIP() : ""); return true; }

  NATIVE(WEBBODY)
  {
    r = RT->m_web ? BasicValue(RT->m_web->body(), RT->m_web->bodyLength()) : BasicValue("");
    return true;
  }

  // WEBPARAM(name): parameter of the query string or of a form (POST), "" when missing
  NATIVE(WEBPARAM)
  {
    NEED_STRING(0);
    r = BasicValue(RT->m_web ? RT->m_web->param(a[0].str()) : "");
    return true;
  }

  // WEBPARAMS: array of the parameter names
  NATIVE(WEBPARAMS)
  {
    int n = RT->m_web ? RT->m_web->paramsCount() : 0;
    r = BasicValue::newArray(1, &n, true);
    for (int i = 0; i < n; ++i)
      r.setItem(i, BasicValue(RT->m_web->paramName(i)));
    return true;
  }

  NATIVE(WEBHEADER)
  {
    NEED_STRING(0);
    char const * v = RT->m_web ? RT->m_web->header(a[0].str()) : nullptr;
    r = BasicValue(v ? v : "");
    return true;
  }

  // WEBRESPOND text [, status [, content type]]
  NATIVE(WEBRESPOND)
  {
    auto web = webRequest(basic, RT);
    if (!web)
      return false;
    int status = 200;
    if (argc > 1) {
      NEED_NUMBER(1);
      status = I(a[1]);
    }
    if (argc > 2)
      NEED_STRING(2);
    if (a[0].isString())
      web->respondData(a[0].str(), a[0].strLength(), status, argc > 2 ? a[2].str() : nullptr);
    else {
      char buf[24];
      a[0].format(buf, sizeof(buf));
      web->respond(buf, status, argc > 2 ? a[2].str() : nullptr);
    }
    return true;
  }

  // WEBRESPONDFILE path [, content type]: sends a file (404 when it doesn't exist)
  NATIVE(WEBRESPONDFILE)
  {
    NEED_STRING(0);
    if (argc > 1)
      NEED_STRING(1);
    auto web = webRequest(basic, RT);
    if (!web)
      return false;
    char path[160];
    fullPath(RT, a[0], path, sizeof(path));
    web->respondFile(path, argc > 1 ? a[1].str() : nullptr);
    return true;
  }

  // WEBREDIRECT url: answers "303 See Other" (the browser loads url, e.g. after a form)
  NATIVE(WEBREDIRECT)
  {
    NEED_STRING(0);
    auto web = webRequest(basic, RT);
    if (!web)
      return false;
    char hdr[200];
    snprintf(hdr, sizeof(hdr), "Location: %s\r\n", a[0].str());
    web->respondData("", 0, 303, "text/plain", hdr);
    return true;
  }

  // system

  // memory type argument: none = all, "INTERNAL", "PSRAM"; false (error set) when unknown
  static bool memoryCaps(FabBasic * basic, int argc, BasicValue * a, uint32_t * caps)
  {
    *caps = MALLOC_CAP_8BIT;
    if (argc == 0)
      return true;
    if (!a[0].isString()) {
      basic->setError("Memory type must be \"INTERNAL\" or \"PSRAM\"");
      return false;
    }
    if (strcasecmp(a[0].str(), "INTERNAL") == 0)
      *caps = MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL;
    else if (strcasecmp(a[0].str(), "PSRAM") == 0)
      *caps = MALLOC_CAP_SPIRAM;
    else {
      basic->setError("Unknown memory type \"%s\" (INTERNAL or PSRAM)", a[0].str());
      return false;
    }
    return true;
  }

  // FREEMEM([type]): free bytes
  NATIVE(FREEMEM)
  {
    uint32_t caps;
    if (!memoryCaps(basic, argc, a, &caps))
      return false;
    r = (int) heap_caps_get_free_size(caps);
    return true;
  }

  // MAXALLOC([type]): largest block that can be allocated
  NATIVE(MAXALLOC)
  {
    uint32_t caps;
    if (!memoryCaps(basic, argc, a, &caps))
      return false;
    r = (int) heap_caps_get_largest_free_block(caps);
    return true;
  }

  // MINFREEMEM([type]): lowest free memory since the start
  NATIVE(MINFREEMEM)
  {
    uint32_t caps;
    if (!memoryCaps(basic, argc, a, &caps))
      return false;
    r = (int) heap_caps_get_minimum_free_size(caps);
    return true;
  }

  // TOTALMEM([type]): size of the heap
  NATIVE(TOTALMEM)
  {
    uint32_t caps;
    if (!memoryCaps(basic, argc, a, &caps))
      return false;
    r = (int) heap_caps_get_total_size(caps);
    return true;
  }

  NATIVE(CHIPMODEL)
  {
    #if CONFIG_IDF_TARGET_ESP32S3
    r = BasicValue("ESP32-S3");
    #else
    r = BasicValue("ESP32");
    #endif
    return true;
  }

  // CHIPREVISION: "major.minor"
  NATIVE(CHIPREVISION)
  {
    esp_chip_info_t info;
    esp_chip_info(&info);
    char buf[16];
    snprintf(buf, sizeof(buf), "%d.%d", info.revision / 100, info.revision % 100);
    r = BasicValue(buf);
    return true;
  }

  NATIVE(CPUCORES)
  {
    esp_chip_info_t info;
    esp_chip_info(&info);
    r = (int) info.cores;
    return true;
  }

  NATIVE(CPUFREQ)     { r = (int) getCPUFrequencyMHz(); return true; }
  NATIVE(UPTIME)      { r = BasicValue((float) (esp_timer_get_time() / 1000) / 1000.0f); return true; }
  NATIVE(IDFVERSION)  { r = BasicValue(esp_get_idf_version()); return true; }

  NATIVE(MACADDRESS)
  {
    uint8_t mac[6];
    esp_efuse_mac_get_default(mac);   // base MAC = WiFi station MAC
    char buf[20];
    snprintf(buf, sizeof(buf), "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    r = BasicValue(buf);
    return true;
  }

  // RESETREASON: why the board started
  NATIVE(RESETREASON)
  {
    char const * reason;
    switch (esp_reset_reason()) {
      case ESP_RST_POWERON:   reason = "Power on"; break;
      case ESP_RST_EXT:       reason = "External reset"; break;
      case ESP_RST_SW:        reason = "Software restart"; break;
      case ESP_RST_PANIC:     reason = "Panic"; break;
      case ESP_RST_INT_WDT:
      case ESP_RST_TASK_WDT:
      case ESP_RST_WDT:       reason = "Watchdog"; break;
      case ESP_RST_DEEPSLEEP: reason = "Deep sleep"; break;
      case ESP_RST_BROWNOUT:  reason = "Brownout"; break;
      default:                reason = "Unknown"; break;
    }
    r = BasicValue(reason);
    return true;
  }

  // DISKFREE([path]) / DISKSIZE([path]): KB free / total on the drive of path (current folder when missing), -1 on error
  static bool diskInfo(FabBasic * basic, BasicRuntime * rt, int argc, BasicValue * a, BasicValue & r, bool freeSpace)
  {
    char path[160];
    if (argc > 0) {
      if (!a[0].isString()) {
        basic->setError("Path expected");
        return false;
      }
      fullPath(rt, a[0], path, sizeof(path));
    } else
      rt->resolvePath(".", path, sizeof(path));
    int64_t total, used;
    if (FileBrowser::getFSInfo(FileBrowser::getDriveType(path), 0, &total, &used))
      r = (int) ((freeSpace ? total - used : total) / 1024);
    else
      r = -1;
    return true;
  }

  NATIVE(DISKFREE)    { return diskInfo(basic, RT, argc, a, r, true); }
  NATIVE(DISKSIZE)    { return diskInfo(basic, RT, argc, a, r, false); }

  // RESTART: restarts the board (the program in the editor is lost if not saved)
  NATIVE(RESTART)
  {
    esp_restart();
    return true;
  }

  // GPIO, ADC, PWM, I2C, SPI

  static BasicHardware * hardware(BasicRuntime * rt)
  {
    if (!rt->m_hw)
      rt->m_hw = new BasicHardware;
    return rt->m_hw;
  }

  // checks a pin number (output = must be able to drive it)
  static bool checkPin(FabBasic * basic, BasicValue const & v, bool output, gpio_num_t * pin)
  {
    if (!v.isNumber()) {
      basic->setError("Pin must be a number");
      return false;
    }
    int n = v.toInt();
    if (!GPIO_IS_VALID_GPIO(n) || (output && !GPIO_IS_VALID_OUTPUT_GPIO(n))) {
      basic->setError(output ? "GPIO %d can't be an output" : "Invalid GPIO %d", n);
      return false;
    }
    *pin = (gpio_num_t) n;
    return true;
  }

  // bytes from an argument: array of numbers, string (its characters) or one number; returns the count, -1 on error
  static int argBytes(FabBasic * basic, BasicValue const & v, uint8_t * buffer, int maxSize)
  {
    if (v.isArray()) {
      int n = v.count();
      if (n > maxSize) {
        basic->setError("Too many bytes (%d, max %d)", n, maxSize);
        return -1;
      }
      for (int i = 0; i < n; ++i) {
        BasicValue item = v.item(i);
        if (!item.isNumber() && !(item.isString() && item.strLength() <= 1)) {
          basic->setError("Byte arrays must contain numbers or characters");
          return -1;
        }
        buffer[i] = (uint8_t) (item.isString() ? item.str()[0] : item.toInt());
      }
      return n;
    } else if (v.isString()) {
      int n = v.strLength();
      if (n > maxSize) {
        basic->setError("Too many bytes (%d, max %d)", n, maxSize);
        return -1;
      }
      memcpy(buffer, v.str(), n);
      return n;
    } else {
      buffer[0] = (uint8_t) v.toInt();
      return 1;
    }
  }

  static BasicValue bytesArray(uint8_t const * buffer, int count)
  {
    BasicValue r = BasicValue::newArray(1, &count);
    for (int i = 0; i < count; ++i)
      r.setItem(i, (int) buffer[i]);
    return r;
  }

  // PINMODE pin, mode: "INPUT", "INPUT_PULLUP", "INPUT_PULLDOWN", "OUTPUT", "OUTPUT_OPENDRAIN"
  NATIVE(PINMODE)
  {
    NEED_STRING(1);
    char const * m = a[1].str();
    gpio_mode_t mode;
    gpio_pullup_t pullUp = GPIO_PULLUP_DISABLE;
    gpio_pulldown_t pullDown = GPIO_PULLDOWN_DISABLE;
    if (strcasecmp(m, "INPUT") == 0)
      mode = GPIO_MODE_INPUT;
    else if (strcasecmp(m, "INPUT_PULLUP") == 0) {
      mode = GPIO_MODE_INPUT;
      pullUp = GPIO_PULLUP_ENABLE;
    } else if (strcasecmp(m, "INPUT_PULLDOWN") == 0) {
      mode = GPIO_MODE_INPUT;
      pullDown = GPIO_PULLDOWN_ENABLE;
    } else if (strcasecmp(m, "OUTPUT") == 0)
      mode = GPIO_MODE_INPUT_OUTPUT;           // the input stays enabled: PINREAD reads the output level
    else if (strcasecmp(m, "OUTPUT_OPENDRAIN") == 0)
      mode = GPIO_MODE_INPUT_OUTPUT_OD;
    else {
      basic->setError("Unknown pin mode \"%s\"", m);
      return false;
    }
    gpio_num_t pin;
    if (!checkPin(basic, a[0], mode != GPIO_MODE_INPUT, &pin))
      return false;
    gpio_config_t cfg = { };
    cfg.pin_bit_mask = 1ULL << pin;
    cfg.mode         = mode;
    cfg.pull_up_en   = pullUp;
    cfg.pull_down_en = pullDown;
    cfg.intr_type    = GPIO_INTR_DISABLE;
    if (gpio_config(&cfg) != ESP_OK) {
      basic->setError("Can't configure GPIO %d", (int) pin);
      return false;
    }
    hardware(RT)->pinsUsed |= 1ULL << pin;
    return true;
  }

  // PINWRITE pin, value: 0 = low, else high
  NATIVE(PINWRITE)
  {
    NEED_NUMBER(1);
    gpio_num_t pin;
    if (!checkPin(basic, a[0], true, &pin))
      return false;
    gpio_set_level(pin, a[1].toInt() != 0);
    return true;
  }

  // PINREAD(pin): 0 or 1
  NATIVE(PINREAD)
  {
    gpio_num_t pin;
    if (!checkPin(basic, a[0], false, &pin))
      return false;
    r = gpio_get_level(pin);
    return true;
  }

  // ADC1 channel of a pin, configured at the first use (12 bit, full range attenuation)
  static bool adcPin(FabBasic * basic, BasicValue const & v, gpio_num_t * pin)
  {
    if (!checkPin(basic, v, false, pin))
      return false;
    static uint64_t configured = 0;
    if (!(configured & (1ULL << *pin))) {
      if (!ADC1_configure(*pin, 12, 3)) {
        basic->setError("GPIO %d has no ADC1 channel", (int) *pin);
        return false;
      }
      configured |= 1ULL << *pin;
    }
    return true;
  }

  // ADCREAD(pin): raw value 0..4095
  NATIVE(ADCREAD)
  {
    gpio_num_t pin;
    if (!adcPin(basic, a[0], &pin))
      return false;
    r = ADC1_read(pin);
    return true;
  }

  // ADCVOLTAGE(pin): millivolts (calibrated with the eFuse data when the chip has it)
  NATIVE(ADCVOLTAGE)
  {
    gpio_num_t pin;
    if (!adcPin(basic, a[0], &pin))
      return false;
    int raw = ADC1_read(pin);
    int mV = raw * 3100 / 4095;    // uncalibrated
    #ifndef FABGL_EMULATED
    static adc_cali_handle_t cali[64] = { };
    static uint64_t tried = 0;
    if (!(tried & (1ULL << pin))) {
      tried |= 1ULL << pin;
      #if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
      adc_unit_t unit;
      adc_channel_t channel;
      adc_oneshot_io_to_channel(pin, &unit, &channel);
      adc_cali_curve_fitting_config_t cfg = { };
      cfg.unit_id  = ADC_UNIT_1;
      cfg.chan     = channel;
      cfg.atten    = ADC_ATTEN_DB_12;
      cfg.bitwidth = ADC_BITWIDTH_12;
      adc_cali_create_scheme_curve_fitting(&cfg, &cali[pin]);
      #elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
      adc_cali_line_fitting_config_t cfg = { };
      cfg.unit_id  = ADC_UNIT_1;
      cfg.atten    = ADC_ATTEN_DB_12;
      cfg.bitwidth = ADC_BITWIDTH_12;
      adc_cali_create_scheme_line_fitting(&cfg, &cali[pin]);
      #endif
    }
    if (cali[pin])
      adc_cali_raw_to_voltage(cali[pin], raw, &mV);
    #endif
    r = mV;
    return true;
  }

  // PWM pin, frequency [, duty %]: starts (or changes) a PWM output, duty 0..100 (default 50)
  NATIVE(PWM)
  {
    NEED_NUMBER(1);
    if (argc > 2)
      NEED_NUMBER(2);
    gpio_num_t pin;
    if (!checkPin(basic, a[0], true, &pin))
      return false;
    int freq = a[1].toInt();
    if (freq < 1 || freq > 40000000) {
      basic->setError("Invalid PWM frequency %d", freq);
      return false;
    }
    float duty = argc > 2 ? tclamp(a[2].toFloat(), 0.0f, 100.0f) : 50.0f;
    auto hw = hardware(RT);

    // duty resolution: the most bits that the 80 MHz clock allows (14 at most)
    int bits = 14;
    while (bits > 1 && (uint64_t) freq << bits > 80000000)
      --bits;

    // channel of the pin, or a free one
    int ch = -1;
    for (int i = 0; i < BasicPWMChannels && ch < 0; ++i)
      if (hw->pwmPin[i] == pin)
        ch = i;
    for (int i = 0; i < BasicPWMChannels && ch < 0; ++i)
      if (hw->pwmPin[i] < 0)
        ch = i;
    if (ch < 0) {
      basic->setError("Too many PWM pins (%d at most)", BasicPWMChannels);
      return false;
    }

    // timer with the same frequency, or a free one (a timer used only by this channel is reconfigured)
    int timer = -1;
    for (int t = 0; t < BasicPWMTimers && timer < 0; ++t)
      if (hw->timerFreq[t] == (uint32_t) freq)
        timer = t;
    for (int t = 0; t < BasicPWMTimers && timer < 0; ++t) {
      bool used = false;
      for (int i = 0; i < BasicPWMChannels; ++i)
        if (i != ch && hw->pwmPin[i] >= 0 && hw->pwmTimer[i] == t)
          used = true;
      if (!used)
        timer = t;
    }
    if (timer < 0) {
      basic->setError("Too many PWM frequencies (%d at most)", BasicPWMTimers);
      return false;
    }
    if (hw->timerFreq[timer] != (uint32_t) freq) {
      ledc_timer_config_t tcfg = { };
      tcfg.speed_mode      = LEDC_LOW_SPEED_MODE;
      tcfg.duty_resolution = (ledc_timer_bit_t) bits;
      tcfg.timer_num       = (ledc_timer_t) timer;
      tcfg.freq_hz         = freq;
      tcfg.clk_cfg         = LEDC_AUTO_CLK;
      if (ledc_timer_config(&tcfg) != ESP_OK) {
        basic->setError("PWM frequency %d not possible", freq);
        return false;
      }
      hw->timerFreq[timer] = freq;
      hw->timerBits[timer] = bits;
    }
    uint32_t dutyValue = (uint32_t) ((float) (1 << hw->timerBits[timer]) * duty / 100.0f + 0.5f);
    if (hw->pwmPin[ch] == pin && hw->pwmTimer[ch] == timer) {
      ledc_set_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t) ch, dutyValue);
      ledc_update_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t) ch);
    } else {
      ledc_channel_config_t ccfg = { };
      ccfg.gpio_num   = pin;
      ccfg.speed_mode = LEDC_LOW_SPEED_MODE;
      ccfg.channel    = (ledc_channel_t) ch;
      ccfg.timer_sel  = (ledc_timer_t) timer;
      ccfg.duty       = dutyValue;
      if (ledc_channel_config(&ccfg) != ESP_OK) {
        basic->setError("Can't start PWM on GPIO %d", (int) pin);
        return false;
      }
      hw->pwmPin[ch]   = pin;
      hw->pwmTimer[ch] = timer;
    }
    // a timer no longer used by any channel is free again
    for (int t = 0; t < BasicPWMTimers; ++t) {
      bool used = false;
      for (int i = 0; i < BasicPWMChannels; ++i)
        if (hw->pwmPin[i] >= 0 && hw->pwmTimer[i] == t)
          used = true;
      if (!used && hw->timerFreq[t] && t != timer)
        hw->timerFreq[t] = 0;
    }
    hw->pinsUsed |= 1ULL << pin;
    return true;
  }

  // PWMSTOP pin: stops the PWM output (pin low)
  NATIVE(PWMSTOP)
  {
    gpio_num_t pin;
    if (!checkPin(basic, a[0], true, &pin))
      return false;
    auto hw = hardware(RT);
    for (int i = 0; i < BasicPWMChannels; ++i)
      if (hw->pwmPin[i] == pin) {
        ledc_stop(LEDC_LOW_SPEED_MODE, (ledc_channel_t) i, 0);
        hw->pwmPin[i] = -1;
        int t = hw->pwmTimer[i];
        bool used = false;
        for (int j = 0; j < BasicPWMChannels; ++j)
          if (hw->pwmPin[j] >= 0 && hw->pwmTimer[j] == t)
            used = true;
        if (!used)
          hw->timerFreq[t] = 0;
      }
    return true;
  }

  static I2C * i2cBus(FabBasic * basic, BasicRuntime * rt)
  {
    if (!rt->m_hw || !rt->m_hw->i2c) {
      basic->setError("I2C not started (use I2CBEGIN)");
      return nullptr;
    }
    return rt->m_hw->i2c;
  }

  static int i2cAddress(FabBasic * basic, BasicValue const & v)
  {
    int addr = v.isNumber() ? v.toInt() : -1;
    if (addr < 0 || addr > 127) {
      basic->setError("Invalid I2C address");
      return -1;
    }
    return addr;
  }

  // I2CBEGIN sda, scl [, frequency [, bus]]: bus 0 is shared with the devices of the board (codec, touch screen)
  NATIVE(I2CBEGIN)
  {
    for (int i = 2; i < argc; ++i)
      NEED_NUMBER(i);
    gpio_num_t sda, scl;
    if (!checkPin(basic, a[0], true, &sda) || !checkPin(basic, a[1], true, &scl))
      return false;
    int freq = argc > 2 ? a[2].toInt() : 100000;
    int bus  = argc > 3 ? a[3].toInt() : 1;
    if (freq < 1000 || freq > 1000000 || bus < 0 || bus > 1) {
      basic->setError(bus < 0 || bus > 1 ? "Invalid I2C bus %d (0 or 1)" : "Invalid I2C frequency %d", bus < 0 || bus > 1 ? bus : freq);
      return false;
    }
    auto hw = hardware(RT);
    hw->endI2C();
    if (bus == 0) {
      hw->i2c = I2C::shared(0, sda, scl);
      hw->i2cOwned = false;
    } else {
      hw->i2c = new I2C(1);
      hw->i2cOwned = true;
      if (!hw->i2c->begin(sda, scl))
        hw->endI2C();
    }
    if (!hw->i2c) {
      basic->setError("Can't start I2C on GPIO %d, %d", (int) sda, (int) scl);
      return false;
    }
    hw->i2cFreq = freq;
    return true;
  }

  NATIVE(I2CEND)
  {
    if (RT->m_hw)
      RT->m_hw->endI2C();
    return true;
  }

  // I2CWRITE address, data: data = array of bytes, string or one byte
  NATIVE(I2CWRITE)
  {
    auto i2c = i2cBus(basic, RT);
    int addr = i2cAddress(basic, a[0]);
    if (!i2c || addr < 0)
      return false;
    uint8_t buf[128];
    int n = argBytes(basic, a[1], buf, i2c->getMaxBufferLength());
    if (n < 0)
      return false;
    if (!i2c->write(addr, buf, n, RT->m_hw->i2cFreq)) {
      basic->setError("I2C device &H%02X doesn't answer", addr);
      return false;
    }
    return true;
  }

  // I2CREAD(address, count): array of count bytes
  NATIVE(I2CREAD)
  {
    NEED_NUMBER(1);
    auto i2c = i2cBus(basic, RT);
    int addr = i2cAddress(basic, a[0]);
    if (!i2c || addr < 0)
      return false;
    int n = a[1].toInt();
    if (n < 1 || n > i2c->getMaxBufferLength()) {
      basic->setError("Invalid byte count %d (1..%d)", n, i2c->getMaxBufferLength());
      return false;
    }
    uint8_t buf[128];
    if (i2c->read(addr, buf, n, RT->m_hw->i2cFreq) != n) {
      basic->setError("I2C device &H%02X doesn't answer", addr);
      return false;
    }
    r = bytesArray(buf, n);
    return true;
  }

  // I2CWRITEREAD(address, data, count): writes data (e.g. a register number), then reads count bytes
  NATIVE(I2CWRITEREAD)
  {
    NEED_NUMBER(2);
    auto i2c = i2cBus(basic, RT);
    int addr = i2cAddress(basic, a[0]);
    if (!i2c || addr < 0)
      return false;
    uint8_t wbuf[128], rbuf[128];
    int wn = argBytes(basic, a[1], wbuf, i2c->getMaxBufferLength());
    if (wn < 0)
      return false;
    int n = a[2].toInt();
    if (n < 1 || n > i2c->getMaxBufferLength()) {
      basic->setError("Invalid byte count %d (1..%d)", n, i2c->getMaxBufferLength());
      return false;
    }
    if (!i2c->writeRead(addr, wbuf, wn, rbuf, n, RT->m_hw->i2cFreq)) {
      basic->setError("I2C device &H%02X doesn't answer", addr);
      return false;
    }
    r = bytesArray(rbuf, n);
    return true;
  }

  // I2CPROBE(address): TRUE when a device answers
  NATIVE(I2CPROBE)
  {
    auto i2c = i2cBus(basic, RT);
    int addr = i2cAddress(basic, a[0]);
    if (!i2c || addr < 0)
      return false;
    r = i2c->probe(addr) ? -1 : 0;
    return true;
  }

  // I2CSCAN: array of the addresses that answer (8..119)
  NATIVE(I2CSCAN)
  {
    auto i2c = i2cBus(basic, RT);
    if (!i2c)
      return false;
    uint8_t found[128];
    int n = 0;
    for (int addr = 0x08; addr <= 0x77; ++addr)
      if (i2c->probe(addr))
        found[n++] = addr;
    r = bytesArray(found, n);
    return true;
  }

  // SPIBEGIN clk, mosi, miso, cs [, frequency [, mode]]: -1 = pin not used
  NATIVE(SPIBEGIN)
  {
    NEED_NUMBERS(argc);
    int pins[4];
    for (int i = 0; i < 4; ++i) {
      pins[i] = a[i].toInt();
      gpio_num_t p;
      if ((i == 0 || pins[i] >= 0) && !checkPin(basic, a[i], i != 2, &p))
        return false;
    }
    int freq = argc > 4 ? a[4].toInt() : 1000000;
    int mode = argc > 5 ? a[5].toInt() : 0;
    if (freq < 1000 || freq > 80000000 || mode < 0 || mode > 3) {
      basic->setError(mode < 0 || mode > 3 ? "Invalid SPI mode %d (0..3)" : "Invalid SPI frequency %d", mode < 0 || mode > 3 ? mode : freq);
      return false;
    }
    auto hw = hardware(RT);
    hw->endSPI();
    spi_bus_config_t bus = { };
    bus.sclk_io_num     = pins[0];
    bus.mosi_io_num     = pins[1];
    bus.miso_io_num     = pins[2];
    bus.quadwp_io_num   = -1;
    bus.quadhd_io_num   = -1;
    bus.max_transfer_sz = BasicSPIMaxSize;
    hw->spiHost = SPI3_HOST;
    if (spi_bus_initialize(hw->spiHost, &bus, SPI_DMA_CH_AUTO) != ESP_OK) {
      basic->setError("Can't start the SPI bus (already in use?)");
      return false;
    }
    spi_device_interface_config_t dev = { };
    dev.clock_speed_hz = freq;
    dev.mode           = mode;
    dev.spics_io_num   = pins[3];
    dev.queue_size     = 1;
    if (spi_bus_add_device(hw->spiHost, &dev, &hw->spi) != ESP_OK) {
      spi_bus_free(hw->spiHost);
      hw->spi = nullptr;
      basic->setError("Can't add the SPI device");
      return false;
    }
    hw->spiBuffer = (uint8_t *) heap_caps_malloc(BasicSPIMaxSize * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!hw->spiBuffer) {
      hw->endSPI();
      basic->setError("Out of memory");
      return false;
    }
    return true;
  }

  NATIVE(SPIEND)
  {
    if (RT->m_hw)
      RT->m_hw->endSPI();
    return true;
  }

  // SPITRANSFER(data): sends data (array of bytes, string or one byte), returns the bytes received at the same time
  NATIVE(SPITRANSFER)
  {
    if (!RT->m_hw || !RT->m_hw->spi) {
      basic->setError("SPI not started (use SPIBEGIN)");
      return false;
    }
    auto hw = RT->m_hw;
    int n = argBytes(basic, a[0], hw->spiBuffer, BasicSPIMaxSize);
    if (n < 0)
      return false;
    if (n > 0) {
      spi_transaction_t t = { };
      t.length    = n * 8;
      t.tx_buffer = hw->spiBuffer;
      t.rx_buffer = hw->spiBuffer + BasicSPIMaxSize;
      if (spi_device_transmit(hw->spi, &t) != ESP_OK) {
        basic->setError("SPI transfer failed");
        return false;
      }
    }
    r = bytesArray(hw->spiBuffer + BasicSPIMaxSize, n);
    return true;
  }

  // UART: ports 1..UART_NUM_MAX-1 (0 is the console)

  static int uartPort(FabBasic * basic, BasicRuntime * rt, BasicValue const & v, bool mustBeOpen)
  {
    int port = v.isNumber() ? v.toInt() : -1;
    if (port < 1 || port >= BasicUARTs) {
      basic->setError("Invalid UART port (1..%d)", BasicUARTs - 1);
      return -1;
    }
    if (mustBeOpen && !(rt->m_hw && (rt->m_hw->uartUsed & (1 << port)))) {
      basic->setError("UART %d not started (use UARTBEGIN)", port);
      return -1;
    }
    return port;
  }

  // timeout argument in ms: -1 = forever (default def)
  static int timeoutArg(BasicValue * a, int argc, int index, int def)
  {
    return argc > index ? imax(-1, a[index].toInt()) : def;
  }

  // waits until the port has data, in slices (CTRL+C stops the program); false on timeout or stop
  static bool uartWait(FabBasic * basic, BasicRuntime * rt, int port, int timeOut, bool * stopped)
  {
    *stopped = false;
    int64_t end = esp_timer_get_time() + (int64_t) timeOut * 1000;
    while (true) {
      size_t n = 0;
      uart_get_buffered_data_len((uart_port_t) port, &n);
      if (n > 0)
        return true;
      int left = timeOut < 0 ? 20 : (int) ((end - esp_timer_get_time()) / 1000);
      if (left <= 0)
        return false;
      vTaskDelay(imax(1, (int) pdMS_TO_TICKS(imin(left, 10))));
      if (!rt->poll()) {
        basic->stop();
        *stopped = true;
        return false;
      }
    }
  }

  // UARTBEGIN port, baud, tx, rx [, format]: format "8N1" (data bits 5..8, parity N/E/O, stop bits 1/2)
  NATIVE(UARTBEGIN)
  {
    NEED_NUMBERS(4);
    int port = uartPort(basic, RT, a[0], false);
    if (port < 0)
      return false;
    int baud = a[1].toInt();
    if (baud < 300 || baud > 5000000) {
      basic->setError("Invalid baud rate %d", baud);
      return false;
    }
    int pins[2] = { a[2].toInt(), a[3].toInt() };
    if (pins[0] < 0 && pins[1] < 0) {
      basic->setError("UART needs a TX or an RX pin");
      return false;
    }
    gpio_num_t p;
    if ((pins[0] >= 0 && !checkPin(basic, a[2], true, &p)) || (pins[1] >= 0 && !checkPin(basic, a[3], false, &p)))
      return false;
    uart_config_t cfg = { };
    cfg.baud_rate  = baud;
    cfg.data_bits  = UART_DATA_8_BITS;
    cfg.parity     = UART_PARITY_DISABLE;
    cfg.stop_bits  = UART_STOP_BITS_1;
    cfg.flow_ctrl  = UART_HW_FLOWCTRL_DISABLE;
    cfg.source_clk = UART_SCLK_DEFAULT;
    if (argc > 4) {
      NEED_STRING(4);
      char const * f = a[4].str();
      if (strlen(f) != 3 || f[0] < '5' || f[0] > '8' || !strchr("NEOneo", f[1]) || (f[2] != '1' && f[2] != '2')) {
        basic->setError("Invalid UART format \"%s\" (e.g. \"8N1\")", f);
        return false;
      }
      cfg.data_bits = (uart_word_length_t) (UART_DATA_5_BITS + (f[0] - '5'));
      cfg.parity    = toupper(f[1]) == 'E' ? UART_PARITY_EVEN : (toupper(f[1]) == 'O' ? UART_PARITY_ODD : UART_PARITY_DISABLE);
      cfg.stop_bits = f[2] == '2' ? UART_STOP_BITS_2 : UART_STOP_BITS_1;
    }
    auto hw = hardware(RT);
    hw->endUART(port);
    if (uart_is_driver_installed((uart_port_t) port)) {
      basic->setError("UART %d is used by the system", port);
      return false;
    }
    if (uart_driver_install((uart_port_t) port, 1024, 0, 0, nullptr, 0) != ESP_OK) {
      basic->setError("Can't start UART %d", port);
      return false;
    }
    if (uart_param_config((uart_port_t) port, &cfg) != ESP_OK ||
        uart_set_pin((uart_port_t) port, pins[0], pins[1], UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) {
      uart_driver_delete((uart_port_t) port);
      basic->setError("Can't configure UART %d", port);
      return false;
    }
    hw->uartUsed |= 1 << port;
    return true;
  }

  // UARTEND port
  NATIVE(UARTEND)
  {
    int port = uartPort(basic, RT, a[0], false);
    if (port < 0)
      return false;
    if (RT->m_hw)
      RT->m_hw->endUART(port);
    return true;
  }

  // UARTWRITE port, data: array of bytes, string or one byte
  NATIVE(UARTWRITE)
  {
    int port = uartPort(basic, RT, a[0], true);
    if (port < 0)
      return false;
    if (a[1].isString()) {
      uart_write_bytes((uart_port_t) port, a[1].str(), a[1].strLength());
      return true;
    }
    uint8_t buf[256];
    int n = argBytes(basic, a[1], buf, sizeof(buf));
    if (n < 0)
      return false;
    uart_write_bytes((uart_port_t) port, buf, n);
    return true;
  }

  // UARTPRINT port, value: value as text followed by CR LF
  NATIVE(UARTPRINT)
  {
    int port = uartPort(basic, RT, a[0], true);
    if (port < 0)
      return false;
    if (argc > 1) {
      if (a[1].isString())
        uart_write_bytes((uart_port_t) port, a[1].str(), a[1].strLength());
      else {
        char buf[32];
        a[1].format(buf, sizeof(buf));
        uart_write_bytes((uart_port_t) port, buf, strlen(buf));
      }
    }
    uart_write_bytes((uart_port_t) port, "\r\n", 2);
    return true;
  }

  // UARTAVAILABLE(port): bytes received and not read yet
  NATIVE(UARTAVAILABLE)
  {
    int port = uartPort(basic, RT, a[0], true);
    if (port < 0)
      return false;
    size_t n = 0;
    uart_get_buffered_data_len((uart_port_t) port, &n);
    r = (int) n + RT->m_hw->uartLineLen[port];
    return true;
  }

  // takes up to max bytes: first the partial line kept by UARTREADLINE, then the driver buffer
  static int uartTake(BasicRuntime * rt, int port, uint8_t * buf, int max)
  {
    auto hw = rt->m_hw;
    int n = imin(max, hw->uartLineLen[port]);
    if (n > 0) {
      memcpy(buf, hw->uartLine[port], n);
      memmove(hw->uartLine[port], hw->uartLine[port] + n, hw->uartLineLen[port] - n);
      hw->uartLineLen[port] -= n;
    }
    if (n < max) {
      int got = uart_read_bytes((uart_port_t) port, buf + n, max - n, 0);
      if (got > 0)
        n += got;
    }
    return n;
  }

  // UARTREAD(port [, max [, timeout]]): string with the bytes received (at most max, default 256), waits up to
  // timeout ms (default 0, -1 = forever) for the first one
  NATIVE(UARTREAD)
  {
    int port = uartPort(basic, RT, a[0], true);
    if (port < 0)
      return false;
    int max = argc > 1 ? a[1].toInt() : 256;
    if (max < 1 || max > 4096) {
      basic->setError("Invalid byte count %d (1..4096)", max);
      return false;
    }
    bool stopped;
    if (RT->m_hw->uartLineLen[port] == 0 && !uartWait(basic, RT, port, timeoutArg(a, argc, 2, 0), &stopped)) {
      if (stopped)
        return false;
      r = BasicValue("");
      return true;
    }
    auto buf = (uint8_t *) malloc(max);
    if (!buf) {
      basic->setError("Out of memory");
      return false;
    }
    int n = uartTake(RT, port, buf, max);
    r = BasicValue((char const *) buf, n);
    free(buf);
    return true;
  }

  // UARTREADBYTES(port, n [, timeout]): array with the next n bytes; waits up to timeout ms (default -1 = forever)
  // for all of them, on timeout returns the bytes received so far
  NATIVE(UARTREADBYTES)
  {
    NEED_NUMBER(1);
    int port = uartPort(basic, RT, a[0], true);
    if (port < 0)
      return false;
    int count = a[1].toInt();
    if (count < 1 || count > 4096) {
      basic->setError("Invalid byte count %d (1..4096)", count);
      return false;
    }
    int timeOut = timeoutArg(a, argc, 2, -1);
    auto buf = (uint8_t *) malloc(count);
    if (!buf) {
      basic->setError("Out of memory");
      return false;
    }
    int64_t end = esp_timer_get_time() + (int64_t) timeOut * 1000;
    int n = 0;
    bool stopped = false;
    while (n < count) {
      n += uartTake(RT, port, buf + n, count - n);
      if (n >= count)
        break;
      int left = timeOut < 0 ? -1 : (int) ((end - esp_timer_get_time()) / 1000);
      if (timeOut >= 0 && left <= 0)
        break;
      if (!uartWait(basic, RT, port, left, &stopped))
        break;
    }
    if (!stopped)
      r = bytesArray(buf, n);
    free(buf);
    return !stopped;
  }

  // UARTREADLINE(port [, timeout]): next line without CR/LF; waits up to timeout ms (default -1 = forever),
  // on timeout returns "" and keeps the partial line for the next call
  NATIVE(UARTREADLINE)
  {
    int port = uartPort(basic, RT, a[0], true);
    if (port < 0)
      return false;
    auto hw = RT->m_hw;
    if (!hw->uartLine[port]) {
      hw->uartLine[port] = (char *) malloc(BasicUARTLine);
      if (!hw->uartLine[port]) {
        basic->setError("Out of memory");
        return false;
      }
    }
    char * line = hw->uartLine[port];
    int timeOut = timeoutArg(a, argc, 1, -1);
    int64_t end = esp_timer_get_time() + (int64_t) timeOut * 1000;
    while (true) {
      // complete line in the buffer?
      for (int i = 0; i < hw->uartLineLen[port]; ++i)
        if (line[i] == '\n' || hw->uartLineLen[port] == BasicUARTLine) {
          int len = line[i] == '\n' ? i : hw->uartLineLen[port];
          int textLen = (len > 0 && line[len - 1] == '\r') ? len - 1 : len;
          r = BasicValue(line, textLen);
          int used = imin(len + 1, hw->uartLineLen[port]);
          memmove(line, line + used, hw->uartLineLen[port] - used);
          hw->uartLineLen[port] -= used;
          return true;
        }
      // read more
      int got = uart_read_bytes((uart_port_t) port, line + hw->uartLineLen[port], BasicUARTLine - hw->uartLineLen[port], 0);
      if (got > 0) {
        hw->uartLineLen[port] += got;
        continue;
      }
      int left = timeOut < 0 ? -1 : (int) ((end - esp_timer_get_time()) / 1000);
      bool stopped;
      if ((timeOut >= 0 && left <= 0) || !uartWait(basic, RT, port, left, &stopped)) {
        if (timeOut >= 0 && left <= 0)
          stopped = false;
        if (stopped)
          return false;
        r = BasicValue("");
        return true;
      }
    }
  }

  // MQTT client

  static MQTTClient * mqttClient(FabBasic * basic, BasicRuntime * rt)
  {
    if (!rt->m_mqtt || !rt->m_mqtt->connected()) {
      basic->setError(rt->m_mqtt && rt->m_mqtt->lastError()[0] ? "MQTT: %s" : "MQTT not connected (use MQTTCONNECT)", rt->m_mqtt ? rt->m_mqtt->lastError() : "");
      return nullptr;
    }
    return rt->m_mqtt;
  }

  // text of a message argument: strings as they are, numbers formatted
  static char const * messageText(BasicValue const & v, char * buf, int size, int * length)
  {
    if (v.isString()) {
      *length = v.strLength();
      return v.str();
    }
    v.format(buf, size);
    *length = (int) strlen(buf);
    return buf;
  }

  // MQTTCONNECT host [, port [, client ID [, user [, password]]]]
  NATIVE(MQTTCONNECT)
  {
    NEED_STRING(0);
    int port = 1883;
    if (argc > 1) {
      NEED_NUMBER(1);
      port = I(a[1]);
    }
    for (int i = 2; i < argc; ++i)
      NEED_STRING(i);
    if (port < 1 || port > 65535) {
      basic->setError("Invalid port %d", port);
      return false;
    }
    if (!needNetwork(basic, RT))
      return false;
    if (!RT->m_mqtt)
      RT->m_mqtt = new MQTTClient;
    if (!RT->m_mqtt->connect(a[0].str(), port, argc > 2 ? a[2].str() : nullptr, argc > 3 ? a[3].str() : nullptr, argc > 4 ? a[4].str() : nullptr)) {
      basic->setError("MQTT: %s", RT->m_mqtt->lastError());
      return false;
    }
    return true;
  }

  NATIVE(MQTTDISCONNECT)
  {
    if (RT->m_mqtt)
      RT->m_mqtt->disconnect();
    return true;
  }

  NATIVE(MQTTCONNECTED)
  {
    if (RT->m_mqtt)
      RT->m_mqtt->service();
    r = RT->m_mqtt && RT->m_mqtt->connected() ? -1 : 0;
    return true;
  }

  // MQTTWILL topic, message [, qos [, retain]]: message the broker publishes if the connection drops (before MQTTCONNECT)
  NATIVE(MQTTWILL)
  {
    NEED_STRING(0);
    for (int i = 2; i < argc; ++i)
      NEED_NUMBER(i);
    if (!RT->m_mqtt)
      RT->m_mqtt = new MQTTClient;
    char buf[24];
    int length;
    char const * text = messageText(a[1], buf, sizeof(buf), &length);
    RT->m_mqtt->setWill(a[0].str(), text, argc > 2 ? I(a[2]) : 0, argc > 3 && I(a[3]) != 0);
    return true;
  }

  // MQTTPUBLISH topic, message [, qos [, retain]]
  NATIVE(MQTTPUBLISH)
  {
    NEED_STRING(0);
    for (int i = 2; i < argc; ++i)
      NEED_NUMBER(i);
    auto mqtt = mqttClient(basic, RT);
    if (!mqtt)
      return false;
    int qos = argc > 2 ? I(a[2]) : 0;
    if (qos < 0 || qos > 1) {
      basic->setError("Invalid QoS %d (0 or 1)", qos);
      return false;
    }
    char buf[24];
    int length;
    char const * text = messageText(a[1], buf, sizeof(buf), &length);
    if (!mqtt->publish(a[0].str(), text, length, qos, argc > 3 && I(a[3]) != 0)) {
      basic->setError("MQTT: %s", mqtt->lastError());
      return false;
    }
    return true;
  }

  // MQTTSUBSCRIBE topic [, qos]: topic may contain the wildcards + and #
  NATIVE(MQTTSUBSCRIBE)
  {
    NEED_STRING(0);
    if (argc > 1)
      NEED_NUMBER(1);
    auto mqtt = mqttClient(basic, RT);
    if (!mqtt)
      return false;
    if (!mqtt->subscribe(a[0].str(), argc > 1 ? I(a[1]) : 0)) {
      basic->setError("MQTT: %s", mqtt->lastError());
      return false;
    }
    return true;
  }

  NATIVE(MQTTUNSUBSCRIBE)
  {
    NEED_STRING(0);
    auto mqtt = mqttClient(basic, RT);
    if (!mqtt)
      return false;
    if (!mqtt->unsubscribe(a[0].str())) {
      basic->setError("MQTT: %s", mqtt->lastError());
      return false;
    }
    return true;
  }

  // MQTTRECEIVE([timeout ms]): TRUE when a message arrived (then MQTTTOPIC, MQTTMESSAGE)
  NATIVE(MQTTRECEIVE)
  {
    int timeOut = 0;
    if (argc > 0) {
      NEED_NUMBER(0);
      timeOut = imax(0, I(a[0]));
    }
    if (!RT->m_mqtt || (!RT->m_mqtt->connected() && RT->m_mqtt->queuedMessages() == 0)) {
      mqttClient(basic, RT);   // sets the error
      return false;
    }
    // waits in slices: CTRL+C stops the program
    int64_t end = esp_timer_get_time() + (int64_t) timeOut * 1000;
    while (true) {
      int left = (int) ((end - esp_timer_get_time()) / 1000);
      if (RT->m_mqtt->receive(imax(0, imin(left, 50)))) {
        r = -1;
        break;
      }
      if (!RT->poll()) {
        basic->stop();
        return false;
      }
      if (left <= 50 || !RT->m_mqtt->connected()) {
        r = 0;
        break;
      }
    }
    return true;
  }

  NATIVE(MQTTTOPIC)     { r = BasicValue(RT->m_mqtt ? RT->m_mqtt->topic() : ""); return true; }
  NATIVE(MQTTRETAINED)  { r = RT->m_mqtt && RT->m_mqtt->retained() ? -1 : 0; return true; }

  NATIVE(MQTTMESSAGE)
  {
    r = RT->m_mqtt ? BasicValue(RT->m_mqtt->payload(), RT->m_mqtt->payloadLength()) : BasicValue("");
    return true;
  }

  // LLM client (OpenAI compatible servers: Ollama, llama.cpp, OpenAI...). Errors of the server and of the connection
  // don't stop the program: see LLMERROR

  static LLMClient * llm(BasicRuntime * rt)
  {
    if (!rt->m_llm)
      rt->m_llm = new LLMClient;
    return rt->m_llm;
  }

  // text of the program (code page of the console font) as UTF-8, to be released with free()
  static char * toUTF8(FabBasic * basic, BasicRuntime * rt, BasicValue const & v)
  {
    char buf[24];
    int length;
    char const * text = messageText(v, buf, sizeof(buf), &length);
    auto r = (char *) malloc(length * 3 + 1);
    if (r)
      r[codePageToUTF8(text, length, r, rt->m_codePage)] = 0;
    else
      basic->setError("Out of memory");
    return r;
  }

  // text of the LLM (UTF-8) as a string of the program
  static bool fromUTF8(FabBasic * basic, BasicRuntime * rt, char const * text, BasicValue & r)
  {
    int length = (int) strlen(text);
    auto buf = (char *) malloc(length + 1);
    if (!buf) {
      basic->setError("Out of memory");
      return false;
    }
    length = utf8ToCodePage(text, length, buf, rt->m_codePage);
    int n = 0;
    for (int i = 0; i < length; ++i)
      if (buf[i] != '\r')
        buf[n++] = buf[i] == '\t' ? ' ' : buf[i];
    r = BasicValue(buf, n);
    free(buf);
    return true;
  }

  // sends the question; false = stop the program
  static bool llmSend(FabBasic * basic, BasicRuntime * rt, BasicValue const & question)
  {
    if (!rt->m_llm || !rt->m_llm->server()[0]) {
      basic->setError("LLM server not set (use LLMSERVER)");
      return false;
    }
    if (!needNetwork(basic, rt))
      return false;
    char * text = toUTF8(basic, rt, question);
    if (!text)
      return false;
    rt->m_llm->ask(text);     // on error LLMERROR tells the reason
    free(text);
    return true;
  }

  // waits up to timeOut ms (-1 = no limit) for a piece of the answer, in slices: CTRL+C stops the program
  static bool llmWait(FabBasic * basic, BasicRuntime * rt, int timeOut, bool * received)
  {
    int64_t end = esp_timer_get_time() + (int64_t) timeOut * 1000;
    while (true) {
      int left = timeOut < 0 ? 50 : imax(0, (int) ((end - esp_timer_get_time()) / 1000));
      *received = rt->m_llm->receive(imin(left, 50));
      if (!rt->poll()) {
        basic->stop();
        return false;
      }
      if (*received || !rt->m_llm->busy() || (timeOut >= 0 && left <= 50))
        return true;
    }
  }

  // LLMSERVER address [, model [, key]]
  NATIVE(LLMSERVER)
  {
    for (int i = 0; i < argc; ++i)
      NEED_STRING(i);
    auto client = llm(RT);
    client->setServer(a[0].str());
    client->setModel(argc > 1 ? a[1].str() : nullptr);
    client->setKey(argc > 2 ? a[2].str() : nullptr);
    return true;
  }

  // LLMSYSTEM text: instructions for the model ("" = none)
  NATIVE(LLMSYSTEM)
  {
    char * text = toUTF8(basic, RT, a[0]);
    if (!text)
      return false;
    llm(RT)->setSystemPrompt(text);
    free(text);
    return true;
  }

  // LLMSET name, value: "model", "stream", "show_thinking", "history", "timeout", or a parameter of the API ("temperature"...)
  NATIVE(LLMSET)
  {
    NEED_STRING(0);
    auto client = llm(RT);
    char const * name = a[0].str();
    if (strcasecmp(name, "model") == 0) {
      NEED_STRING(1);
      client->setModel(a[1].str());
      return true;
    }
    bool stream   = strcasecmp(name, "stream") == 0;
    bool thinking = strcasecmp(name, "show_thinking") == 0;
    bool history  = strcasecmp(name, "history") == 0;
    bool timeOut  = strcasecmp(name, "timeout") == 0;
    if (stream || thinking || history || timeOut) {
      NEED_NUMBER(1);
      int value = I(a[1]);
      if (stream)
        client->setStreaming(value != 0);
      else if (thinking)
        client->setShowThinking(value != 0);
      else if (history)
        client->setHistorySize(imax(0, value));
      else
        client->setTimeout(imax(1000, value));
      return true;
    }
    if (a[1].isNumber()) {
      char buf[32];
      a[1].format(buf, sizeof(buf));
      client->setOption(name, buf);
      return true;
    }
    NEED_STRING(1);
    char const * value = a[1].str();
    if (!value[0])
      client->setOption(name, nullptr);
    else if (strcmp(value, "true") == 0 || strcmp(value, "false") == 0 || strcmp(value, "null") == 0 || value[0] == '{' || value[0] == '[') {
      client->setOption(name, value);     // JSON
    } else {
      // JSON string
      auto json = (char *) malloc(a[1].strLength() * 2 + 3);
      if (!json) {
        basic->setError("Out of memory");
        return false;
      }
      char * p = json;
      *p++ = '"';
      for (; *value; ++value) {
        if (*value == '"' || *value == '\\')
          *p++ = '\\';
        if (*value == '\n') {
          *p++ = '\\';
          *p++ = 'n';
        } else if ((uint8_t) *value >= 0x20)
          *p++ = *value;
      }
      *p++ = '"';
      *p = 0;
      client->setOption(name, json);
      free(json);
    }
    return true;
  }

  // LLMADD role, text: adds a message to the conversation without asking
  NATIVE(LLMADD)
  {
    NEED_STRING(0);
    char const * role = nullptr;
    for (auto r : { "user", "assistant", "system" })
      if (strcasecmp(a[0].str(), r) == 0)
        role = r;
    if (!role) {
      basic->setError("Invalid role \"%s\" (user, assistant, system)", a[0].str());
      return false;
    }
    char * text = toUTF8(basic, RT, a[1]);
    if (!text)
      return false;
    bool ok = llm(RT)->addMessage(role, text);
    free(text);
    if (!ok)
      basic->setError("Out of memory");
    return ok;
  }

  // LLMASK(question): sends the question, waits for the whole answer and returns it ("" on errors)
  NATIVE(LLMASK)
  {
    if (!llmSend(basic, RT, a[0]))
      return false;
    bool received;
    while (RT->m_llm->busy())
      if (!llmWait(basic, RT, -1, &received))
        return false;
    return fromUTF8(basic, RT, RT->m_llm->lastError()[0] ? "" : RT->m_llm->answer(), r);
  }

  // LLMSEND question: sends the question, then LLMRECEIVE gives the answer a piece at a time
  NATIVE(LLMSEND)
  {
    return llmSend(basic, RT, a[0]);
  }

  // LLMRECEIVE([timeout ms]): TRUE when a new piece of the answer (or of the reasoning) has arrived (LLMTEXT). Without timeout waits until
  // there is one or the answer ends
  NATIVE(LLMRECEIVE)
  {
    int timeOut = -1;
    if (argc > 0) {
      NEED_NUMBER(0);
      timeOut = imax(0, I(a[0]));
    }
    bool received = false;
    if (RT->m_llm && !llmWait(basic, RT, timeOut, &received))
      return false;
    r = received ? -1 : 0;
    return true;
  }

  NATIVE(LLMTEXT)      { return fromUTF8(basic, RT, RT->m_llm ? RT->m_llm->text() : "", r); }
  NATIVE(LLMANSWER)    { return fromUTF8(basic, RT, RT->m_llm ? RT->m_llm->answer() : "", r); }
  NATIVE(LLMERROR)     { return fromUTF8(basic, RT, RT->m_llm ? RT->m_llm->lastError() : "", r); }
  NATIVE(LLMBUSY)      { r = RT->m_llm && RT->m_llm->busy() ? -1 : 0; return true; }
  NATIVE(LLMTHINKING)  { r = RT->m_llm && RT->m_llm->thinking() ? -1 : 0; return true; }

  NATIVE(LLMSTOP)
  {
    if (RT->m_llm)
      RT->m_llm->stop();
    return true;
  }

  NATIVE(LLMCLEAR)
  {
    if (RT->m_llm)
      RT->m_llm->clearConversation();
    return true;
  }

  // LLMMODELS: array with the names of the models of the server (one empty string on errors)
  NATIVE(LLMMODELS)
  {
    if (!RT->m_llm || !RT->m_llm->server()[0]) {
      basic->setError("LLM server not set (use LLMSERVER)");
      return false;
    }
    if (!needNetwork(basic, RT))
      return false;
    char * list = RT->m_llm->models();
    int count = 1;
    for (char const * p = list; p && *p; ++p)
      if (*p == '\n')
        ++count;
    r = BasicValue::newArray(1, &count, true);
    if (!r.isArray()) {
      free(list);
      basic->setError("Out of memory");
      return false;
    }
    char const * p = list;
    for (int i = 0; i < count && p; ++i) {
      char const * end = strchr(p, '\n');
      r.setItem(i, BasicValue(p, end ? (int) (end - p) : (int) strlen(p)));
      p = end ? end + 1 : nullptr;
    }
    free(list);
    return true;
  }

  NATIVE(HTTPSTATUS)
  {
    r = RT->m_httpStatus;
    return true;
  }

  // DOWNLOAD url, path: downloads a file; as a function it returns TRUE on success
  NATIVE(DOWNLOAD)
  {
    NEED_STRING(0);
    NEED_STRING(1);
    if (!needNetwork(basic, RT))
      return false;
    char path[160];
    fullPath(RT, a[1], path, sizeof(path));
    Downloader dl;
    dl.setResume(false);
    auto res = dl.download(a[0].str(), path);
    r = (res == DownloadResult::OK) ? -1 : 0;
    return true;
  }

};


void BasicRuntime::registerNatives()
{
  using N = BasicRuntimeNatives;
  struct Entry {
    char const *    name;
    BasicNativeFunc func;
    int8_t          minArgs;
    int8_t          maxArgs;
    uint8_t         flags;
  };
  static const Entry entries[] = {
    // console
    { "CLS",           N::CLS,           0, 0, BasicStatement | BasicUsesScreen },
    { "LOCATE",        N::LOCATE,        2, 2, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "COLOR",         N::COLOR,         1, 2, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "CSRLIN",        N::CSRLIN,        0, 0, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    { "POS",           N::POS,           0, 0, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    { "ROWS",          N::ROWS,          0, 0, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    { "COLUMNS",       N::COLUMNS,       0, 0, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    { "INKEY",         N::INKEY_,        0, 0, BasicFunction | BasicUsesScreen },
    { "GETKEY",        N::GETKEY_,       0, 0, BasicBoth | BasicUsesScreen },
    { "KEYDOWN",       N::KEYDOWN,       1, 1, BasicFunction | BasicUsesScreen },
    // colors
    { "BLACK",         N::BLACK,         0, 0, BasicFunction },
    { "RED",           N::RED,           0, 0, BasicFunction },
    { "GREEN",         N::GREEN,         0, 0, BasicFunction },
    { "YELLOW",        N::YELLOW,        0, 0, BasicFunction },
    { "BLUE",          N::BLUE,          0, 0, BasicFunction },
    { "MAGENTA",       N::MAGENTA,       0, 0, BasicFunction },
    { "CYAN",          N::CYAN,          0, 0, BasicFunction },
    { "WHITE",         N::WHITE,         0, 0, BasicFunction },
    { "GRAY",          N::GRAY,          0, 0, BasicFunction },
    { "BRIGHTRED",     N::BRIGHTRED,     0, 0, BasicFunction },
    { "BRIGHTGREEN",   N::BRIGHTGREEN,   0, 0, BasicFunction },
    { "BRIGHTYELLOW",  N::BRIGHTYELLOW,  0, 0, BasicFunction },
    { "BRIGHTBLUE",    N::BRIGHTBLUE,    0, 0, BasicFunction },
    { "BRIGHTMAGENTA", N::BRIGHTMAGENTA, 0, 0, BasicFunction },
    { "BRIGHTCYAN",    N::BRIGHTCYAN,    0, 0, BasicFunction },
    { "BRIGHTWHITE",   N::BRIGHTWHITE,   0, 0, BasicFunction },
    { "RGB",           N::RGB,           3, 3, BasicFunction },
    { "PALETTE",       N::PALETTE,       4, 4, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    // screen modes
    { "SCREEN",        N::SCREEN,        0, 3, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "SCREENCOLORS",  N::SCREENCOLORS,  0, 0, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    { "SCREENMODES",   N::SCREENMODES,   0, 0, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    // graphics
    { "PEN",           N::PEN,           1, 1, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "BRUSH",         N::BRUSH,         1, 1, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "PENWIDTH",      N::PENWIDTH,      1, 1, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "WIDTH",         N::WIDTH,         0, 0, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    { "HEIGHT",        N::HEIGHT,        0, 0, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    { "PSET",          N::PSET,          2, 3, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "POINT",         N::POINT,         2, 2, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    { "LINE",          N::LINE,          4, 5, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "MOVETO",        N::MOVETO,        2, 2, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "LINETO",        N::LINETO,        2, 3, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "RECT",          N::RECT,          4, 5, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "FILLRECT",      N::FILLRECT,      4, 5, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "CIRCLE",        N::CIRCLE,        3, 4, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "FILLCIRCLE",    N::FILLCIRCLE,    3, 4, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "ELLIPSE",       N::ELLIPSE,       4, 5, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "FILLELLIPSE",   N::FILLELLIPSE,   4, 5, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "POLYGON",       N::POLYGON,       2, 3, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "FILLPOLYGON",   N::FILLPOLYGON,   2, 3, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "FONT",          N::FONT,          1, 2, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "CONSOLEFONT",   N::CONSOLEFONT,   1, 2, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "FONTNAMES",     N::FONTNAMES,     0, 0, BasicFunction },
    { "FONTSIZES",     N::FONTSIZES,     1, 1, BasicFunction },
    { "TEXT",          N::TEXT,          3, 4, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "CTEXT",         N::CTEXT,         2, 3, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "TEXTWIDTH",     N::TEXTWIDTH,     1, 1, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    { "TEXTHEIGHT",    N::TEXTHEIGHT,    0, 0, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    { "SCROLL",        N::SCROLL,        2, 2, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "WAITVSYNC",     N::WAITVSYNC,     0, 0, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    // sprites
    { "BITMAP",        N::BITMAP,        4, 4, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "DRAWBITMAP",    N::DRAWBITMAP,    3, 3, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "SPRITE",        N::SPRITE,        2, -1, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "SPRITEPOS",     N::SPRITEPOS,     3, 3, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "SPRITESHOW",    N::SPRITESHOW,    2, 2, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "SPRITEFRAME",   N::SPRITEFRAME,   2, 2, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "SPRITEX",       N::SPRITEX,       1, 1, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    { "SPRITEY",       N::SPRITEY,       1, 1, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    { "SPRITEHIT",     N::SPRITEHIT,     2, 2, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    // sound
    { "SOUND",         N::SOUND,         2, 4, BasicStatement },
    { "PLAY",          N::PLAY,          1, 1, BasicStatement },
    { "BEEP",          N::BEEP,          0, 0, BasicStatement },
    { "SILENCE",       N::SILENCE,       0, 0, BasicStatement },
    // mouse
    { "MOUSE",         N::MOUSE,         1, 1, BasicStatement | BasicUsesScreen | BasicUsesGraphics },
    { "MOUSEX",        N::MOUSEX,        0, 0, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    { "MOUSEY",        N::MOUSEY,        0, 0, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    { "MOUSEB",        N::MOUSEB,        0, 0, BasicFunction | BasicUsesScreen | BasicUsesGraphics },
    // time
    { "DELAY",         N::DELAY,         1, 1, BasicStatement },
    // files
    { "FILES",         N::FILES,         0, 1, BasicStatement },
    { "DIRLIST",       N::DIRLIST,       0, 1, BasicFunction },
    { "MKDIR",         N::MKDIR,         1, 1, BasicStatement },
    { "RMDIR",         N::RMDIR,         1, 1, BasicStatement },
    { "CHDIR",         N::CHDIR,         1, 1, BasicStatement },
    { "CURDIR",        N::CURDIR_,       0, 0, BasicFunction },
    // network
    { "WIFI",          N::WIFI,          0, 2, BasicStatement },
    { "NETCONNECTED",  N::NETCONNECTED,  0, 0, BasicFunction },
    { "IPADDRESS",     N::IP_,           0, 0, BasicFunction },
    { "HTTPGET",       N::HTTPGET_,      1, 2, BasicFunction },
    { "HTTPSTATUS",    N::HTTPSTATUS,    0, 0, BasicFunction },
    { "DOWNLOAD",      N::DOWNLOAD,      2, 2, BasicBoth },
    // web server
    { "WEBSTART",      N::WEBSTART,      0, 1, BasicStatement },
    { "WEBSTOP",       N::WEBSTOP,       0, 0, BasicStatement },
    { "WEBREQUEST",    N::WEBREQUEST,    0, 1, BasicFunction },
    { "WEBMETHOD",     N::WEBMETHOD,     0, 0, BasicFunction },
    { "WEBPATH",       N::WEBPATH,       0, 0, BasicFunction },
    { "WEBQUERY",      N::WEBQUERY,      0, 0, BasicFunction },
    { "WEBCLIENT",     N::WEBCLIENT,     0, 0, BasicFunction },
    { "WEBBODY",       N::WEBBODY,       0, 0, BasicFunction },
    { "WEBPARAM",      N::WEBPARAM,      1, 1, BasicFunction },
    { "WEBPARAMS",     N::WEBPARAMS,     0, 0, BasicFunction },
    { "WEBHEADER",     N::WEBHEADER,     1, 1, BasicFunction },
    { "WEBRESPOND",    N::WEBRESPOND,    1, 3, BasicStatement },
    { "WEBRESPONDFILE", N::WEBRESPONDFILE, 1, 2, BasicStatement },
    { "WEBREDIRECT",   N::WEBREDIRECT,   1, 1, BasicStatement },
    { "MQTTCONNECT",   N::MQTTCONNECT,   1, 5, BasicStatement },
    { "MQTTDISCONNECT",N::MQTTDISCONNECT,0, 0, BasicStatement },
    { "MQTTCONNECTED", N::MQTTCONNECTED, 0, 0, BasicFunction },
    { "MQTTWILL",      N::MQTTWILL,      2, 4, BasicStatement },
    { "MQTTPUBLISH",   N::MQTTPUBLISH,   2, 4, BasicStatement },
    { "MQTTSUBSCRIBE", N::MQTTSUBSCRIBE, 1, 2, BasicStatement },
    { "MQTTUNSUBSCRIBE",N::MQTTUNSUBSCRIBE,1, 1, BasicStatement },
    { "MQTTRECEIVE",   N::MQTTRECEIVE,   0, 1, BasicFunction },
    { "MQTTTOPIC",     N::MQTTTOPIC,     0, 0, BasicFunction },
    { "MQTTMESSAGE",   N::MQTTMESSAGE,   0, 0, BasicFunction },
    { "MQTTRETAINED",  N::MQTTRETAINED,  0, 0, BasicFunction },
    { "LLMSERVER",     N::LLMSERVER,     1, 3, BasicStatement },
    { "LLMSYSTEM",     N::LLMSYSTEM,     1, 1, BasicStatement },
    { "LLMSET",        N::LLMSET,        2, 2, BasicStatement },
    { "LLMADD",        N::LLMADD,        2, 2, BasicStatement },
    { "LLMASK",        N::LLMASK,        1, 1, BasicFunction },
    { "LLMSEND",       N::LLMSEND,       1, 1, BasicStatement },
    { "LLMRECEIVE",    N::LLMRECEIVE,    0, 1, BasicFunction },
    { "LLMTEXT",       N::LLMTEXT,       0, 0, BasicFunction },
    { "LLMANSWER",     N::LLMANSWER,     0, 0, BasicFunction },
    { "LLMBUSY",       N::LLMBUSY,       0, 0, BasicFunction },
    { "LLMTHINKING",   N::LLMTHINKING,   0, 0, BasicFunction },
    { "LLMERROR",      N::LLMERROR,      0, 0, BasicFunction },
    { "LLMSTOP",       N::LLMSTOP,       0, 0, BasicStatement },
    { "LLMCLEAR",      N::LLMCLEAR,      0, 0, BasicStatement },
    { "LLMMODELS",     N::LLMMODELS,     0, 0, BasicFunction },
    { "FREEMEM",       N::FREEMEM,       0, 1, BasicFunction },
    { "MAXALLOC",      N::MAXALLOC,      0, 1, BasicFunction },
    { "MINFREEMEM",    N::MINFREEMEM,    0, 1, BasicFunction },
    { "TOTALMEM",      N::TOTALMEM,      0, 1, BasicFunction },
    { "CHIPMODEL",     N::CHIPMODEL,     0, 0, BasicFunction },
    { "CHIPREVISION",  N::CHIPREVISION,  0, 0, BasicFunction },
    { "CPUCORES",      N::CPUCORES,      0, 0, BasicFunction },
    { "CPUFREQ",       N::CPUFREQ,       0, 0, BasicFunction },
    { "UPTIME",        N::UPTIME,        0, 0, BasicFunction },
    { "IDFVERSION",    N::IDFVERSION,    0, 0, BasicFunction },
    { "MACADDRESS",    N::MACADDRESS,    0, 0, BasicFunction },
    { "RESETREASON",   N::RESETREASON,   0, 0, BasicFunction },
    { "DISKFREE",      N::DISKFREE,      0, 1, BasicFunction },
    { "DISKSIZE",      N::DISKSIZE,      0, 1, BasicFunction },
    { "RESTART",       N::RESTART,       0, 0, BasicStatement },
    { "PINMODE",       N::PINMODE,       2, 2, BasicStatement },
    { "PINWRITE",      N::PINWRITE,      2, 2, BasicStatement },
    { "PINREAD",       N::PINREAD,       1, 1, BasicFunction },
    { "ADCREAD",       N::ADCREAD,       1, 1, BasicFunction },
    { "ADCVOLTAGE",    N::ADCVOLTAGE,    1, 1, BasicFunction },
    { "PWM",           N::PWM,           2, 3, BasicStatement },
    { "PWMSTOP",       N::PWMSTOP,       1, 1, BasicStatement },
    { "I2CBEGIN",      N::I2CBEGIN,      2, 4, BasicStatement },
    { "I2CEND",        N::I2CEND,        0, 0, BasicStatement },
    { "I2CWRITE",      N::I2CWRITE,      2, 2, BasicStatement },
    { "I2CREAD",       N::I2CREAD,       2, 2, BasicFunction },
    { "I2CWRITEREAD",  N::I2CWRITEREAD,  3, 3, BasicFunction },
    { "I2CPROBE",      N::I2CPROBE,      1, 1, BasicFunction },
    { "I2CSCAN",       N::I2CSCAN,       0, 0, BasicFunction },
    { "SPIBEGIN",      N::SPIBEGIN,      4, 6, BasicStatement },
    { "SPIEND",        N::SPIEND,        0, 0, BasicStatement },
    { "SPITRANSFER",   N::SPITRANSFER,   1, 1, BasicBoth },
    { "UARTBEGIN",     N::UARTBEGIN,     4, 5, BasicStatement },
    { "UARTEND",       N::UARTEND,       1, 1, BasicStatement },
    { "UARTWRITE",     N::UARTWRITE,     2, 2, BasicStatement },
    { "UARTPRINT",     N::UARTPRINT,     1, 2, BasicStatement },
    { "UARTAVAILABLE", N::UARTAVAILABLE, 1, 1, BasicFunction },
    { "UARTREAD",      N::UARTREAD,      1, 3, BasicFunction },
    { "UARTREADBYTES", N::UARTREADBYTES, 2, 3, BasicFunction },
    { "UARTREADLINE",  N::UARTREADLINE,  1, 2, BasicFunction },
  };
  for (auto const & e : entries)
    m_basic.addNative(e.name, e.func, e.minArgs, e.maxArgs, e.flags, this);
}


} // end of namespace
