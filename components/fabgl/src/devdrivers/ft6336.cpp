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

#if FABGL_HAS_TFT   // boards with a TFT display (not in the FabGL Emulator)

#include <string.h>

#include "driver/gpio.h"
#include "esp_log.h"

#include "ft6336.h"
#include "fabui.h"
#if FABGL_HAS_TFT
  #include "dispdrivers/tftbasecontroller.h"
#endif


#define FT6336_I2C_FREQ   400000
#define FT6336_POLL_MS    16


namespace fabgl {


FT6336::FT6336()
  : m_i2c(nullptr),
    m_task(nullptr),
    m_mouse(nullptr),
    m_app(nullptr),
    m_appMutex(xSemaphoreCreateMutex()),
    m_chipID(-1),
    m_width(320),
    m_height(480),
    m_swapXY(false),
    m_mirrorX(false),
    m_mirrorY(false),
    m_lock(portMUX_INITIALIZER_UNLOCKED),
    m_count(0),
    m_mouseDown(false),
    m_mouseFinger(-1)
{
  memset(m_fingers, 0, sizeof(m_fingers));
}


FT6336::~FT6336()
{
  end();
  vSemaphoreDelete(m_appMutex);
}


void FT6336::attachApp(uiApp * app)
{
  xSemaphoreTake(m_appMutex, portMAX_DELAY);
  m_app = app;
  xSemaphoreGive(m_appMutex);
}


void FT6336::postToApp(TouchEventType type, int finger, int x, int y)
{
  xSemaphoreTake(m_appMutex, portMAX_DELAY);
  if (m_app) {
    uiEvent evt(nullptr, type == TouchEventType::Down ? UIEVT_TOUCHDOWN : (type == TouchEventType::Move ? UIEVT_TOUCHMOVE : UIEVT_TOUCHUP));
    evt.params.touch.X      = x;
    evt.params.touch.Y      = y;
    evt.params.touch.finger = finger;
    // a lost move is harmless, a lost down/up is not (stuck note, pressed pad): retry while the queue is full
    for (int i = 0; !m_app->postEvent(&evt) && type != TouchEventType::Move && i < 50; ++i)
      vTaskDelay(pdMS_TO_TICKS(2));
  }
  xSemaphoreGive(m_appMutex);
}


int FT6336::readReg(int reg)
{
  uint8_t r = reg, v;
  if (!m_i2c->writeRead(m_config.address, &r, 1, &v, 1, FT6336_I2C_FREQ))
    return -1;
  return v;
}


bool FT6336::begin(FT6336Config const & config)
{
  end();
  m_config = config;
  m_width  = config.rawWidth;
  m_height = config.rawHeight;

  if (config.RST >= 0) {
    gpio_reset_pin((gpio_num_t) config.RST);
    gpio_set_direction((gpio_num_t) config.RST, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t) config.RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level((gpio_num_t) config.RST, 1);
    vTaskDelay(pdMS_TO_TICKS(300));
  }
  if (config.INT >= 0) {
    gpio_reset_pin((gpio_num_t) config.INT);
    gpio_set_direction((gpio_num_t) config.INT, GPIO_MODE_INPUT);
    gpio_set_pull_mode((gpio_num_t) config.INT, GPIO_PULLUP_ONLY);
  }

  m_i2c = I2C::shared(config.I2CBus, (gpio_num_t) config.SDA, (gpio_num_t) config.SCL);
  if (!m_i2c)
    return false;

  m_chipID = readReg(0xa3);
  if (m_chipID < 0) {
    ESP_LOGE("FabGL", "FT6336 not found at 0x%02x", config.address);
    m_i2c = nullptr;
    return false;
  }
  uint8_t mode[2] = { 0xa4, 0x00 };   // G_MODE: interrupt (INT low) while touched
  m_i2c->write(config.address, mode, 2, FT6336_I2C_FREQ);

  xTaskCreate(pollTask, "touch", 3072, this, 5, &m_task);
  return true;
}


void FT6336::end()
{
  if (m_task) {
    vTaskDelete(m_task);
    m_task = nullptr;
  }
  m_i2c = nullptr;
}


void FT6336::setTransform(int width, int height, bool swapXY, bool mirrorX, bool mirrorY)
{
  m_width   = width;
  m_height  = height;
  m_swapXY  = swapXY;
  m_mirrorX = mirrorX;
  m_mirrorY = mirrorY;
}


#if FABGL_HAS_TFT
void FT6336::setTransform(TFTBaseController * display)
{
  // measured on the FNK0104: raw X runs opposite to the panel native columns (raw X = 319 - native X), raw Y = native
  // Y. The display orientations follow the MADCTL table of TFTPanel_ST7796
  int w = display->getViewPortWidth();
  int h = display->getViewPortHeight();
  switch (display->orientation()) {
    case TFTOrientation::Portrait:          setTransform(w, h, false, false, false); break;
    case TFTOrientation::Landscape:         setTransform(w, h, true,  false, true);  break;
    case TFTOrientation::PortraitInverted:  setTransform(w, h, false, true,  true);  break;
    case TFTOrientation::LandscapeInverted: setTransform(w, h, true,  true,  false); break;
  }
}
#endif


void FT6336::transform(int rx, int ry, int16_t * x, int16_t * y)
{
  int a = rx, b = ry;
  int A = m_config.rawWidth, B = m_config.rawHeight;
  if (m_swapXY) {
    a = ry; b = rx;
    A = m_config.rawHeight; B = m_config.rawWidth;
  }
  a = tclamp(a, 0, A - 1);
  b = tclamp(b, 0, B - 1);
  if (m_mirrorX)
    a = A - 1 - a;
  if (m_mirrorY)
    b = B - 1 - b;
  *x = a * m_width  / A;
  *y = b * m_height / B;
}


bool FT6336::readRaw(int * rawX, int * rawY)
{
  if (!m_i2c)
    return false;
  uint8_t r = 0x02, buf[5];
  if (!m_i2c->writeRead(m_config.address, &r, 1, buf, 5, FT6336_I2C_FREQ))
    return false;
  int n = buf[0] & 0x0f;
  if (n == 0 || n > 2)
    return false;
  *rawX = ((buf[1] & 0x0f) << 8) | buf[2];
  *rawY = ((buf[3] & 0x0f) << 8) | buf[4];
  return true;
}


// reads TD_STATUS and the two points (registers 0x02..0x0e)
bool FT6336::readPoints()
{
  uint8_t r = 0x02, buf[13];
  if (!m_i2c->writeRead(m_config.address, &r, 1, buf, sizeof(buf), FT6336_I2C_FREQ))
    return false;
  int n = buf[0] & 0x0f;
  if (n > 2)
    n = 0;
  TouchPoint pts[2];
  int count = 0;
  for (int i = 0; i < n; ++i) {
    uint8_t const * p = buf + 1 + 6 * i;
    int event = p[0] >> 6;    // 0 = press down, 1 = lift up, 2 = contact, 3 = no event
    int id    = p[2] >> 4;
    if (event == 1 || id > 1)
      continue;
    int rx = ((p[0] & 0x0f) << 8) | p[1];
    int ry = ((p[2] & 0x0f) << 8) | p[3];
    pts[count].id = id;
    transform(rx, ry, &pts[count].X, &pts[count].Y);
    ++count;
  }
  n = count;
  portENTER_CRITICAL(&m_lock);
  memcpy(m_points, pts, sizeof(TouchPoint) * n);
  m_count = n;
  portEXIT_CRITICAL(&m_lock);
  return true;
}


int FT6336::touches(TouchPoint * points)
{
  portENTER_CRITICAL(&m_lock);
  int n = m_count;
  memcpy(points, m_points, sizeof(TouchPoint) * n);
  portEXIT_CRITICAL(&m_lock);
  return n;
}


bool FT6336::touched(int * x, int * y)
{
  TouchPoint p[2];
  if (touches(p) == 0)
    return false;
  if (x)
    *x = p[0].X;
  if (y)
    *y = p[0].Y;
  return true;
}


void FT6336::pollTask(void * arg)
{
  auto ts = (FT6336 *) arg;
  while (true) {
    vTaskDelay(pdMS_TO_TICKS(FT6336_POLL_MS));
    // INT stays high while not touched: no I2C traffic
    if (ts->m_config.INT >= 0 && ts->m_count == 0 && gpio_get_level((gpio_num_t) ts->m_config.INT))
      continue;
    if (!ts->readPoints())
      continue;
    ts->updateFingers();
  }
}


// matches the points just read with the fingers (by controller ID), generates the touch events and drives the mouse
void FT6336::updateFingers()
{
  TouchPoint pts[2];
  int n = touches(pts);
  auto mouse = m_mouse;

  // fingers that left the screen or moved
  for (int f = 0; f < 2; ++f) {
    auto & finger = m_fingers[f];
    if (!finger.active)
      continue;
    int i = 0;
    while (i < n && pts[i].id != finger.id)
      ++i;
    TouchEvent e = { TouchEventType::Up, (uint8_t) f, finger.X, finger.Y, finger.claimed };
    if (i == n) {
      finger.active = false;
      if (finger.toApp)
        postToApp(TouchEventType::Up, f, finger.X, finger.Y);
      if (f == m_mouseFinger) {
        m_mouseFinger = -1;
        m_mouseDown   = false;
        if (mouse)
          mouse->setAbsoluteStatus(finger.X, finger.Y, MouseButtons());
      }
      onTouch(e);
    } else if (pts[i].X != finger.X || pts[i].Y != finger.Y) {
      finger.X = e.X = pts[i].X;
      finger.Y = e.Y = pts[i].Y;
      e.type   = TouchEventType::Move;
      if (finger.toApp)
        postToApp(TouchEventType::Move, f, finger.X, finger.Y);
      if (f == m_mouseFinger && mouse) {
        MouseButtons buttons;
        buttons.left = 1;
        mouse->setAbsoluteStatus(finger.X, finger.Y, buttons);
      }
      onTouch(e);
    }
  }

  // new fingers
  for (int i = 0; i < n; ++i) {
    if ((m_fingers[0].active && m_fingers[0].id == pts[i].id) || (m_fingers[1].active && m_fingers[1].id == pts[i].id))
      continue;
    int f = m_fingers[0].active ? 1 : 0;
    if (m_fingers[f].active)
      continue;
    auto & finger  = m_fingers[f];
    finger.active  = true;
    finger.id      = pts[i].id;
    finger.X       = pts[i].X;
    finger.Y       = pts[i].Y;
    TouchEvent e   = { TouchEventType::Down, (uint8_t) f, finger.X, finger.Y, false };
    onTouch(e);
    finger.claimed = e.claim;
    finger.toApp   = !finger.claimed && m_app;
    if (finger.toApp)
      postToApp(TouchEventType::Down, f, finger.X, finger.Y);
    else if (!finger.claimed && m_mouseFinger < 0 && mouse) {
      m_mouseFinger = f;
      m_mouseDown   = true;
      // move the pointer before pressing the button
      MouseButtons buttons;
      mouse->setAbsoluteStatus(finger.X, finger.Y, buttons);
      buttons.left = 1;
      mouse->setAbsoluteStatus(finger.X, finger.Y, buttons);
    }
  }
}


} // namespace fabgl

#endif  // FABGL_HAS_TFT
