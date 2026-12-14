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


#include "fabgl.h"

#if FABGL_DISPLAY16_IS_TFT

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "machine.h"


namespace zx {


enum class ViewMode {
  Large,       // 256x192 scaled 2x (512x384) when the view is at least 512x384 (FNK0115), else 1.5x (384x288, the
               // even pixels doubled), border around
  OneToOne,    // 256x192 1:1, wide border
};


// TFT display (ESP32-S3): converts the changed character cells and border lines of the Spectrum screen into the 16
// color frame buffer of the TFT controller (480x320 on the FNK0104, 640x480 on the FNK0115). Runs in its own task,
// notified after every frame
class ZXView {

public:

  ZXView();

  void begin(fabgl::TFT16Controller * display, ViewMode mode);

  void setMode(ViewMode mode);
  ViewMode mode()                  { return m_mode; }

  // the Spectrum palette and a full repaint
  void enable();
  // stops the conversion (returns when it has finished), before using the display for something else
  void disable();

  void present(uint8_t const * screen, uint8_t const * border, bool flash);

private:

  static void taskFunc(void * arg);
  void update();
  void paintBorderRow(int y, int color);
  void paintCell(int cx, int cy, uint8_t const * screen, int attr, bool flash);


  fabgl::TFT16Controller * m_display;
  ViewMode                 m_mode;
  TaskHandle_t             m_task;
  SemaphoreHandle_t        m_mutex;
  volatile bool            m_enabled;
  volatile bool            m_reset;

  uint8_t const * volatile m_screen;
  uint8_t const * volatile m_border;
  volatile bool            m_flash;

  // what is shown
  uint8_t                  m_shown[SCREEN_SIZE];
  static constexpr int     MAX_VIEW_W = 800;
  static constexpr int     MAX_VIEW_H = 480;

  int                      m_viewW;
  int                      m_viewH;
  uint8_t                  m_shownRow[MAX_VIEW_H];   // border color of each display row
  bool                     m_shownFlash;

  int                      m_scale;              // 2 = 1:1, 3 = 1.5x, 4 = 2x (output pixels per 2 Spectrum pixels)
  int                      m_offX;
  int                      m_offY;

  uint8_t                  m_lut3[256][6];       // 8 pixels -> 12 output pixels (nibble 0xf = ink)
  uint8_t                  m_lut2[256][4];       // 8 pixels -> 8 output pixels
  uint8_t                  m_lut4[256][8];       // 8 pixels -> 16 output pixels
};


}   // namespace zx


#endif  // FABGL_DISPLAY16_IS_TFT
