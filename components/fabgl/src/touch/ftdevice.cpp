/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2027 Fabrizio Di Vittorio.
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


// FabTouch: displays, input devices and task of the application. The other files don't depend on the hardware

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "fabglconf.h"
#include "fabutils.h"
#include "boards.h"
#include "comdrivers/ps2controller.h"
#include "devdrivers/mouse.h"
#include "devdrivers/keyboard.h"
#include "codepages.h"
#if FABGL_HAS_VGA
  #include "dispdrivers/vga16controller.h"
#elif FABGL_HAS_TFT
  #include "dispdrivers/tftcontroller.h"
  #include "devdrivers/ft6336.h"
  #include "devdrivers/gt911.h"
#endif

#include "ftapp.h"


#pragma GCC optimize ("O2")


namespace fabgl {
namespace touch {


static const char * TAG = "FabTouch";


static constexpr int FRAME_MS      = 16;      // minimum time between two frames of an animation
static constexpr int MOUSE_POLL_MS = 10;
static constexpr int STACK_SIZE    = 8192;
static constexpr int PRIORITY      = 4;
static constexpr int QUEUE_SIZE    = 32;


struct Message {
  enum class Kind : uint8_t { Touch, Function, Wake } kind;
  uint8_t      finger;
  TouchAction  action;
  int16_t      x;
  int16_t      y;
  int64_t      time;
  std::function<void()> * function;
};



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// VGA: 640x480, 16 colors. The strips are converted and written in the frame buffer. Two frames in PSRAM: what is being drawn is
// never on the screen. Without PSRAM there is one frame only, of 480x320 (77 KB, in the middle of 512x384): like the smallest touch display


#if FABGL_HAS_VGA


class VGAOutput : public Output {

public:

  bool begin()
  {
    m_display.begin();
    // in PSRAM when there is one: the internal RAM (150 KB) is left to the application
    int  psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    bool small = psram < 640 * 480 / 2 + FABGLIB_MINFREELARGESTBLOCK;
    m_double = psram > 2 * 640 * 480 / 2 + 2 * FABGLIB_MINFREELARGESTBLOCK;
    if (!small)      // it also needs more line buffers, in internal RAM
      m_display.setFrameBufferCaps(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (small)
      m_display.setResolution(VGA_512x384_60Hz, 480, 320);
    else
      m_display.setResolution(VGA_640x480_60Hz, -1, -1, m_double);
    int lines = small ? 320 : 480;
    // after the frame buffer, that needs the largest blocks
    m_strip = (RGB565 *) heap_caps_malloc(STRIP_PIXELS * sizeof(RGB565), MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    if (!m_strip)
      return false;
    m_width  = m_display.getViewPortWidth();
    m_height = m_display.getViewPortHeight();
    if (m_height < lines)
      ESP_LOGW(TAG, "not enough memory: %d lines of %d", m_height, lines);
    for (int y = 0; y < m_height; ++y)
      m_phase[y] = y & 3;
    if (m_double)
      m_frames.begin((uint8_t * *) m_display.frameRows(false), (uint8_t * *) m_display.frameRows(true), 4);
    return m_height > 0;
  }

  void wait() override
  {
    // the frame to draw is free when the last one is on the screen. 50 ms: the video may be stopped
    for (int i = 0; i < 50 && m_display.framePending(); ++i)
      vTaskDelay(pdMS_TO_TICKS(1));
  }

  // whole rows
  bool canScroll(Area const & area) override   { return area.x == 0 && area.w == m_width; }

  void beginFrame(Area const * areas, int count, Motion const & motion) override
  {
    if (m_double) {
      wait();
      m_frames.beginFrame(areas, count, motion);
    } else if (motion.dy)
      scrollFrame(motion);
    // the dithering pattern moves with the content
    if (motion.dy)
      movePattern(m_phase, motion.region.y, motion.region.h, motion.dy);
  }

  void endFrame() override
  {
    if (m_double) {
      m_frames.endFrame();
      m_display.showFrame();
      if (m_colorsCount) {
        // the new colors together with the picture drawn with them
        wait();
        applyColors();
      }
    }
  }

  // one frame: the rows are moved while it is on the screen
  void scrollFrame(Motion const & motion)
  {
    // just after the video interrupt has read the area: no broken picture, and the time of the vertical blank to draw
    // what appears at the top
    auto const & r = motion.region;
    for (int i = 0; i < 20; ++i) {
      int line = VGA16Controller::currentScanLine();
      if (line >= r.bottom() - 64 || line < r.y)
        break;
      vTaskDelay(1);
    }
    m_display.rotateRows(r.y, r.h, motion.dy);
  }

  int width() override           { return m_width; }
  int height() override          { return m_height; }
  float scale() override         { return m_width >= 640 ? 1.3f : 1; }
  bool isVGA() override          { return true; }
  int64_t micros() override      { return esp_timer_get_time(); }
  void * currentTask() override  { return xTaskGetCurrentTaskHandle(); }

  RGB565 * buffer(int * pixels) override
  {
    *pixels = STRIP_PIXELS;
    return m_strip;
  }

  void push(Area const & area, RGB565 * pixels) override
  {
    uint32_t row[640 / 8];       // the PSRAM is written with one copy for each row
    for (int i = 0; i < area.h; ++i) {
      m_quantizer.convert(pixels + i * area.w, (uint8_t *) row, area.x, m_phase[area.y + i], area.w);
      memcpy(m_display.getScanline(area.y + i) + area.x / 2, row, area.w / 2);
    }
  }

  void setPalette(uint8_t const * colors, int count) override
  {
    m_quantizer.setPalette(colors, count);
    m_colorsCount = imin(count, 16);
    memcpy(m_colors, colors, m_colorsCount);
    if (!m_double)
      applyColors();
  }

private:

  void applyColors()
  {
    for (int i = 0; i < m_colorsCount; ++i)
      m_display.setPaletteItem(i, RGB888((m_colors[i] & 3) * 85, ((m_colors[i] >> 2) & 3) * 85, (m_colors[i] >> 4) * 85));
    m_colorsCount = 0;
  }

  static constexpr int STRIP_PIXELS = 640 * 8;

  VGA16Controller m_display;
  VGAQuantizer    m_quantizer;
  DoubleFrame     m_frames;
  bool            m_double = false;
  uint8_t         m_colors[16];          // to be applied with the next frame
  int             m_colorsCount = 0;
  RGB565 *        m_strip  = nullptr;
  int             m_width  = 0;
  int             m_height = 0;
  uint8_t         m_phase[480];          // row of the dithering pattern for each row of the screen
};


#elif FABGL_HAS_TFT



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// TFT. SPI panels: no frame buffer, only the blocks of pixels that change are sent. RGB panels: two frames in PSRAM


class TFTOutput : public Output {

public:

  bool begin()
  {
    m_display.begin();
    m_display.beginDirect();
    m_display.getPanelSize(&m_width, &m_height);
    m_rgb   = m_display.isRGBPanel();
    m_strip = (RGB565 *) heap_caps_malloc(m_width * STRIP_LINES * sizeof(RGB565), MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    if (!m_strip)
      return false;
    if (m_rgb) {
      RGB565 * frames[2];
      for (auto & f : frames) {
        f = (RGB565 *) heap_caps_calloc(m_width * m_height, sizeof(RGB565), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!f)
          return false;
      }
      auto rows = (RGB565 * *) heap_caps_malloc(m_height * 2 * sizeof(RGB565 *), MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      if (!rows)
        return false;
      m_frames.begin(frames, rows, m_width, m_height, m_display.directBusy());
    } else {
      auto codes = (uint32_t *) heap_caps_calloc(BlockFilter::codesCount(m_width, m_height), sizeof(uint32_t), MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      if (!codes)
        return false;
      m_filter.begin(codes, m_width);
    }
    return true;
  }

  TFTController & display()      { return m_display; }

  int width() override           { return m_width; }
  int height() override          { return m_height; }
  float scale() override         { return m_width >= 800 ? 1.42f : m_width >= 640 ? 1.3f : 1; }
  int64_t micros() override      { return esp_timer_get_time(); }
  void * currentTask() override  { return xTaskGetCurrentTaskHandle(); }

  Size grid() override           { return m_rgb ? Size { 2, 1 } : Size { BlockFilter::BlockWidth, BlockFilter::BlockHeight }; }

  bool canScroll(Area const & area) override  { return m_rgb && area.x == 0 && area.w == m_width; }

  void wait() override
  {
    // the frame to draw is free when the last one is on the screen
    if (m_rgb)
      m_display.directWaitShown();
  }

  void beginFrame(Area const * areas, int count, Motion const & motion) override
  {
    wait();
    if (m_rgb)
      m_frames.beginFrame(areas, count, motion);
  }

  RGB565 * buffer(int * pixels) override
  {
    *pixels = m_width * STRIP_LINES;
    return m_strip;
  }

  void push(Area const & area, RGB565 * pixels) override
  {
    if (m_rgb) {
      m_frames.push(area, pixels);
      return;
    }
    m_filter.filter(area, pixels, [this] (Area const & a, RGB565 const * src, int stride) {
      int count = a.w * a.h;
      if (count > m_free) {
        m_dma = m_display.directBuffer(&m_free);
      }
      // the panel is big endian. The width is even
      auto d = (uint32_t *) m_dma;
      for (int y = 0; y < a.h; ++y, src += stride) {
        auto p = (uint32_t const *) src;
        for (int n = a.w / 2; n > 0; --n, ++p)
          *d++ = ((*p >> 8) & 0x00ff00ff) | ((*p & 0x00ff00ff) << 8);
      }
      m_display.directSend(a.x, a.y, a.w, a.h, m_dma);
      m_dma  += count;
      m_free -= count;
    });
  }

  void endFrame() override
  {
    if (m_rgb)
      m_display.directShow(m_frames.endFrame());
    m_free = 0;
    if (!m_lit) {
      // the first frame is ready: no flash at the start
      m_lit = true;
      m_display.setBacklight(255);
    }
  }

private:

  static constexpr int STRIP_LINES = 12;

  TFTController m_display;
  int           m_width  = 0;
  int           m_height = 0;
  bool          m_rgb    = false;
  bool          m_lit    = false;
  RGB565 *      m_strip  = nullptr;
  DoubleFrame   m_frames;              // RGB panels
  BlockFilter   m_filter;              // SPI panels
  RGB565 *      m_dma    = nullptr;    // free part of the DMA buffer
  int           m_free   = 0;
};


#endif



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// App


#if FABGL_HAS_VGA || FABGL_HAS_TFT


bool App::begin()
{
  m_queue = xQueueCreate(QUEUE_SIZE, sizeof(Message));
  if (!m_queue)
    return false;

  m_wake = [] (App * app) {
    Message m = { };
    m.kind = Message::Kind::Wake;
    m.time = esp_timer_get_time();
    // queue full: the task is not sleeping, it will look at the values
    xQueueSend((QueueHandle_t) app->m_queue, &m, 0);
  };

  #if FABGL_HAS_PS2_PORTS || defined(CONFIG_FABGL_BLUETOOTH_INPUT)
  // before the display: Bluetooth needs large blocks of internal RAM
  if (!PS2Controller::initialized())
    PS2Controller::begin(PS2Preset::KeyboardPort0_MousePort1);
  #endif

  #if FABGL_HAS_VGA

  auto output = new VGAOutput;
  if (!output->begin())
    return false;
  setOutput(output);
  // with a mouse only: a click on a field shows the keyboard on the screen
  auto real = PS2Controller::keyboard();
  setPhysicalKeyboard(real && real->isKeyboardAvailable());

  #else

  auto output = new TFTOutput;
  if (!output->begin())
    return false;
  setOutput(output);

  TouchScreen * touch;
  if (Board::model() == BoardModel::FreenoveFNK0115)
    touch = new GT911;
  else
    touch = new FT6336;
  if (touch->begin(TouchScreenConfig::board())) {
    touch->setTransform(&output->display());
    // called by the task of the touch screen
    touch->onTouch = [this] (TouchEvent & e) {
      e.claim = true;
      Message m = { };
      m.kind   = Message::Kind::Touch;
      m.finger = e.finger;
      m.action = e.type == TouchEventType::Down ? TouchAction::Down : e.type == TouchEventType::Up ? TouchAction::Up : TouchAction::Move;
      m.x      = e.X;
      m.y      = e.Y;
      m.time   = esp_timer_get_time();
      // a lost movement does no harm, the other events must arrive
      xQueueSend((QueueHandle_t) m_queue, &m, e.type == TouchEventType::Move ? 0 : pdMS_TO_TICKS(200));
    };
  } else {
    ESP_LOGW(TAG, "touch screen not found");
    delete touch;
  }

  #endif

  // accented letters
  if (auto keyboard = PS2Controller::keyboard())
    keyboard->setCodePage(CodePages::get(1252));

  return true;
}


bool App::post(std::function<void()> function)
{
  if (!m_queue)
    return false;
  Message m = { };
  m.kind     = Message::Kind::Function;
  m.function = new std::function<void()>(std::move(function));
  m.time     = esp_timer_get_time();
  if (xQueueSend((QueueHandle_t) m_queue, &m, 0) == pdTRUE)
    return true;
  delete m.function;
  return false;
}


void App::run()
{
  // VGA: core of the video interrupt (accesses to a frame buffer in PSRAM from the other core slow it down).
  // RGB panel: the other one, the interrupt that feeds the panel takes time. SPI panel: the one without the radio
  int core = FABGLIB_VIDEO_CPUINTENSIVE_TASKS_CORE;
  #if !FABGL_HAS_VGA
  if (Board::model() == BoardModel::FreenoveFNK0115)
    core ^= 1;
  #endif
  if (xTaskCreatePinnedToCore(mainTask, "FabTouch", STACK_SIZE, this, PRIORITY, nullptr, core) != pdPASS)
    ESP_LOGE(TAG, "not enough memory for the task");
  while (true)
    vTaskDelay(portMAX_DELAY);
}


void App::mainTask(void * arg)
{
  ((App *) arg)->loop();
}


void App::pollMouse()
{
  auto mouse = PS2Controller::mouse();
  MouseStatus s;
  while (mouse->availableStatus() > 0) {
    s = mouse->getNextStatus(0);
    uint32_t ms = esp_timer_get_time() / 1000;
    if (s.X != m_pointerX || s.Y != m_pointerY || !m_pointerVisible) {
      movePointer(s.X, s.Y);
      if (m_mouseDown)
        touch(0, TouchAction::Move, s.X, s.Y, ms);
    }
    if (s.buttons.left != m_mouseDown) {
      m_mouseDown = s.buttons.left;
      touch(0, m_mouseDown ? TouchAction::Down : TouchAction::Up, s.X, s.Y, ms);
    }
    if (s.buttons.right != m_mouseRight) {
      m_mouseRight = s.buttons.right;
      if (m_mouseRight && !m_mouseDown)
        contextClick(s.X, s.Y);
    }
    if (s.wheelDelta)
      wheel(s.X, s.Y, -s.wheelDelta);
  }
}


// the key as App::onKey() receives it. False for the keys that have no name there (SHIFT, CTRL...)
static bool toKeyPress(VirtualKeyItem const & item, KeyPress & press)
{
  press.shift = item.SHIFT;
  press.ctrl  = item.CTRL && !item.RALT;
  press.alt   = item.LALT;
  // scan codes of the digits, the same on every keyboard
  static uint8_t const Digits[10] = { 0x45, 0x16, 0x1e, 0x26, 0x25, 0x2e, 0x36, 0x3d, 0x3e, 0x46 };
  for (int i = 0; i < 10; ++i)
    if (item.scancode[0] == Digits[i] || (item.scancode[0] == 0xf0 && item.scancode[1] == Digits[i]))
      press.digit = i;
  switch (item.vk) {
    case VK_TAB:         press.key = item.SHIFT ? Key::BackTab : Key::Tab; return true;
    case VK_LEFT:
    case VK_KP_LEFT:     press.key = Key::Left;      return true;
    case VK_RIGHT:
    case VK_KP_RIGHT:    press.key = Key::Right;     return true;
    case VK_UP:
    case VK_KP_UP:       press.key = Key::Up;        return true;
    case VK_DOWN:
    case VK_KP_DOWN:     press.key = Key::Down;      return true;
    case VK_RETURN:
    case VK_KP_ENTER:    press.key = Key::Enter;     return true;
    case VK_SPACE:       press.key = Key::Space;     return true;
    case VK_BACKSPACE:   press.key = Key::Backspace; return true;
    case VK_DELETE:
    case VK_KP_DELETE:   press.key = Key::Delete;    return true;
    case VK_ESCAPE:      press.key = Key::Escape;    return true;
    case VK_PAGEUP:
    case VK_KP_PAGEUP:   press.key = Key::PageUp;    return true;
    case VK_PAGEDOWN:
    case VK_KP_PAGEDOWN: press.key = Key::PageDown;  return true;
    case VK_HOME:
    case VK_KP_HOME:     press.key = Key::Home;      return true;
    case VK_END:
    case VK_KP_END:      press.key = Key::End;       return true;
    default:
      break;
  }
  if (item.vk >= VK_F1 && item.vk <= VK_F12) {
    press.key = (Key) ((int) Key::F1 + item.vk - VK_F1);
    return true;
  }
  // with CTRL the ASCII code is a control character, or there is none
  char c = item.ASCII;
  if (item.vk >= VK_a && item.vk <= VK_z)
    c = 'a' + (item.vk - VK_a);
  else if (item.vk >= VK_A && item.vk <= VK_Z)
    c = 'A' + (item.vk - VK_A);
  else if (item.vk >= VK_0 && item.vk <= VK_9)
    c = '0' + (item.vk - VK_0);
  if ((uint8_t) c < 0x20 || c == 0x7f)
    return false;
  press.key = Key::Character;
  press.text[codePageToUTF8(&c, 1, press.text, 1252)] = 0;
  return true;
}


void App::pollKeyboard()
{
  auto keyboard = PS2Controller::keyboard();
  VirtualKeyItem item;
  while (keyboard && keyboard->virtualKeyAvailable() > 0 && keyboard->getNextVirtualKey(&item, 0)) {
    KeyPress press { };
    if (!item.down) {
      m_lastKey = -1;
      if (toKeyPress(item, press))
        keyUp(press);
    } else if (toKeyPress(item, press)) {
      press.repeated = m_lastKey == item.vk;
      m_lastKey      = item.vk;
      if (shortcut(press))
        continue;
    }
    Key k;
    switch (item.vk) {
      case VK_TAB:        k = item.SHIFT ? Key::BackTab : Key::Tab; break;
      case VK_LEFT:
      case VK_KP_LEFT:    k = Key::Left;     break;
      case VK_RIGHT:
      case VK_KP_RIGHT:   k = Key::Right;    break;
      case VK_UP:
      case VK_KP_UP:      k = Key::Up;       break;
      case VK_DOWN:
      case VK_KP_DOWN:    k = Key::Down;     break;
      case VK_RETURN:
      case VK_KP_ENTER:
        k = Key::Enter;
        break;
      case VK_SPACE:
        if (!editor()) {
          k = Key::Enter;
          break;
        }
        if (item.down)
          type(" ");
        continue;
      case VK_BACKSPACE:  k = Key::Backspace; break;
      case VK_DELETE:
      case VK_KP_DELETE:  k = Key::Delete;   break;
      case VK_ESCAPE:     k = Key::Escape;   break;
      case VK_PAGEUP:
      case VK_KP_PAGEUP:  k = Key::PageUp;   break;
      case VK_PAGEDOWN:
      case VK_KP_PAGEDOWN: k = Key::PageDown; break;
      case VK_HOME:
      case VK_KP_HOME:    k = Key::Home;     break;
      case VK_END:
      case VK_KP_END:     k = Key::End;      break;
      default:
        if (!item.down)
          continue;
        if (item.CTRL && !item.RALT) {
          switch (item.vk) {
            case VK_a: case VK_A: key(Key::SelectAll, true); break;
            case VK_c: case VK_C: key(Key::Copy, true);      break;
            case VK_x: case VK_X: key(Key::Cut, true);       break;
            case VK_v: case VK_V: key(Key::Paste, true);     break;
            default: break;
          }
        } else if (item.ASCII >= 0x20 && item.ASCII != 0x7f && !item.LALT) {
          char c = item.ASCII, text[4] = { };
          text[codePageToUTF8(&c, 1, text, 1252)] = 0;
          type(text);
        }
        continue;
    }
    key(k, item.down, item.SHIFT);
  }
}


void App::loop()
{
  m_task = xTaskGetCurrentTaskHandle();
  auto queue = (QueueHandle_t) m_queue;
  bool mouseReady = false;
  bool moving = frame(esp_timer_get_time() / 1000);
  int64_t lastFrame = esp_timer_get_time();

  while (true) {

    // the mouse may be connected later (Bluetooth)
    auto mouse = PS2Controller::mouse();
    if (mouse && !mouseReady) {
      mouse->setupAbsolutePositioner(m_width, m_height, true);
      mouseReady = true;
    }

    // wait: next frame of the animations, or next look at the mouse, or an event
    TickType_t wait = portMAX_DELAY;
    if (moving) {
      int ms = FRAME_MS - (int) ((esp_timer_get_time() - lastFrame) / 1000);
      wait = pdMS_TO_TICKS(imax(ms, 1));
    } else {
      int ms = nextTimer();
      if (ms >= 0)
        ms = imax(ms - (int) ((esp_timer_get_time() - lastFrame) / 1000), 1);
      if ((mouseReady || PS2Controller::keyboard()) && (ms < 0 || ms > MOUSE_POLL_MS))
        ms = MOUSE_POLL_MS;
      if (ms >= 0)
        wait = pdMS_TO_TICKS(ms);
    }

    int64_t input = 0;
    Message m;
    bool received = xQueuePeek(queue, &m, wait) == pdTRUE;
    if (moving || received)
      m_output->wait();
    // all the events received in the meantime, then one frame
    for (int i = 0; i < QUEUE_SIZE && xQueueReceive(queue, &m, 0) == pdTRUE; ++i) {
      if (!input)
        input = m.time;
      if (m.kind == Message::Kind::Touch) {
        hidePointer();
        touch(m.finger, m.action, m.x, m.y, m.time / 1000);
      } else if (m.kind == Message::Kind::Function) {
        (*m.function)();
        delete m.function;
      }
    }
    if (mouseReady)
      pollMouse();
    pollKeyboard();

    auto frames = m_stats.frames;
    lastFrame = esp_timer_get_time();
    moving    = frame(lastFrame / 1000);

    if (input && m_stats.frames != frames) {
      uint32_t t = esp_timer_get_time() - input;
      m_stats.inputs    += 1;
      m_stats.latencyUS += t;
      if (t > m_stats.maxLatencyUS)
        m_stats.maxLatencyUS = t;
    }
  }
}


#endif  // FABGL_HAS_VGA || FABGL_HAS_TFT


} } // end of namespaces
