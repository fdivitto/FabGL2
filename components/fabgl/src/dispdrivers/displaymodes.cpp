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


#include <stdio.h>

#include "esp_heap_caps.h"
#include "esp_log.h"

#include "fabgl.h"
#include "dispdrivers/displaymodes.h"


#if FABGL_HAS_VGA || FABGL_HAS_TFT


namespace fabgl {


// Starting palettes. The components are 0 or 255: exact also after the conversion to RGB222 of the controllers, so
// drawing with one of these colors always selects its entry
static const RGB888 Palette2[2] = { RGB888(0, 0, 0), RGB888(255, 255, 255) };
static const RGB888 Palette4[4] = { RGB888(0, 0, 0), RGB888(255, 0, 0), RGB888(0, 255, 0), RGB888(255, 255, 255) };
static const RGB888 Palette8[8] = { RGB888(0, 0, 0),   RGB888(255, 0, 0),   RGB888(0, 255, 0),   RGB888(255, 255, 0),
                                    RGB888(0, 0, 255), RGB888(255, 0, 255), RGB888(0, 255, 255), RGB888(255, 255, 255) };


static RGB888 baseColor(int colors, int index)
{
  switch (colors) {
    case 2:
      return Palette2[index & 1];
    case 4:
      return Palette4[index & 3];
    case 8:
      return Palette8[index & 7];
    default:
      return RGB888((Color) (index & 15));
  }
}


#if FABGL_HAS_VGA

// maxColors is limited by the video interrupt with the frame buffer in PSRAM. Measured (PSRAM 80 MHz, load of the
// video core): 640x480x16 56%, 800x600x16 86% (hangs), 800x600x4 46%, 1024x768x4 72%, 1024x768x2 47%
static const struct {
  int16_t      width;
  int16_t      height;
  int16_t      maxColors;
  char const * modeline;
} VGAModes[] = {
  {  320, 240, 16, QVGA_320x240_60Hz  },
  {  400, 300, 16, VGA_400x300_60Hz   },
  {  512, 384, 16, VGA_512x384_60Hz   },
  {  640, 480, 16, VGA_640x480_60Hz   },
  {  800, 600,  4, SVGA_800x600_60Hz  },
  { 1024, 768,  4, SVGA_1024x768_60Hz },
  { 1280, 720,  2, SVGA_1280x720_60Hz },
  { 1280, 768,  2, SVGA_1280x768_50Hz },
};

// without PSRAM: larger frame buffers can't fit in internal RAM
static constexpr int INTERNAL_MAX_FRAME = 128 * 1024;

#else

static const struct {
  int16_t      width;
  int16_t      height;
} TFTModes[] = {
  { 320, 240 }, { 400, 300 }, { 480, 320 }, { 512, 384 }, { 640, 480 }, { 800, 480 },
};

#endif


static constexpr int MAX_MODES = 40;

// internal RAM left free (WiFi, stacks) by a frame buffer in internal RAM, when it can go to PSRAM instead
static constexpr int INTERNAL_RESERVE = 60 * 1024;


DisplayModes::DisplayModes(Display16Controller * display)
  : m_main(display),
    m_changed(false),
    m_width(0),
    m_height(0),
    m_colors(16),
    m_internalReserve(INTERNAL_RESERVE),
    m_startWidth(0),
    m_startHeight(0)
{
  #if FABGL_HAS_VGA
  m_small     = nullptr;
  m_startCaps = 0;
  #endif
  for (int i = 0; i < 16; ++i)
    m_palette[i] = baseColor(16, i);
}


DisplayModes::~DisplayModes()
{
  restore();
}


BitmappedDisplayController * DisplayModes::display()
{
  #if FABGL_HAS_VGA
  if (m_small)
    return m_small;
  #endif
  return m_main;
}


// the starting mode, read before the first change
void DisplayModes::saveStart()
{
  if (m_changed)
    return;
  m_startWidth  = m_main->getViewPortWidth();
  m_startHeight = m_main->getViewPortHeight();
  #if FABGL_HAS_VGA
  m_startTimings = *m_main->getResolutionTimings();
  m_startCaps    = m_main->frameBufferCaps();
  #endif
}


// modes from the smallest, each with its numbers of colors from the most. Returns the count
int DisplayModes::collect(DisplayMode * modes, int size)
{
  saveStart();
  int count = 0;
  bool startFound = false;

  auto add = [&](int width, int height, int maxColors) {
    for (int c = maxColors; c >= 2; c /= 2) {
      bool const start = width == m_startWidth && height == m_startHeight && c == 16;
      #if FABGL_HAS_VGA
      int const bits = c == 2 ? 1 : (c == 4 ? 2 : (c == 8 ? 3 : 4));
      if (!start && width * height * bits / 8 > INTERNAL_MAX_FRAME && heap_caps_get_total_size(MALLOC_CAP_SPIRAM) == 0)
        continue;
      #endif
      startFound |= start;
      if (count < size)
        modes[count++] = { (int16_t) width, (int16_t) height, (int16_t) c };
    }
  };

  #if FABGL_HAS_VGA
  for (auto const & m : VGAModes)
    add(m.width, m.height, m.maxColors);
  if (!startFound && count < size)
    modes[count++] = { m_startWidth, m_startHeight, 16 };   // only with 16 colors
  #else
  for (auto const & m : TFTModes)
    if (m.width <= m_main->getScreenWidth() && m.height <= m_main->getScreenHeight())
      add(m.width, m.height, 16);
  if (!startFound)
    add(m_startWidth, m_startHeight, 16);
  #endif
  return count;
}


int DisplayModes::count()
{
  DisplayMode modes[MAX_MODES];
  return collect(modes, MAX_MODES);
}


DisplayMode DisplayModes::get(int index)
{
  DisplayMode modes[MAX_MODES];
  int count = collect(modes, MAX_MODES);
  return index >= 0 && index < count ? modes[index] : DisplayMode { 0, 0, 0 };
}


DisplayMode DisplayModes::current()
{
  if (m_changed)
    return { m_width, m_height, (int16_t) m_colors };
  saveStart();
  return { m_startWidth, m_startHeight, 16 };
}


// stops the display of the current mode and frees its frame buffer
void DisplayModes::stopCurrent()
{
  display()->primitivesExecutionWait();   // nothing must remain in the queue
  #if FABGL_HAS_VGA
  if (m_small) {
    m_small->end();
    delete m_small;
    m_small = nullptr;
  } else
    m_main->end();
  #endif
}


#if FABGL_HAS_VGA

// false when there isn't enough memory for all the lines
bool DisplayModes::begin(VGAPalettedController * ctrl, char const * modeline, int height, uint32_t caps)
{
  ctrl->setFrameBufferCaps(caps);
  ctrl->setResolution(modeline);
  int const lines = caps & MALLOC_CAP_SPIRAM ? height & ~(VGAPalettedController::PSRAMLinesCount - 1) : height;
  return ctrl->getViewPortHeight() >= lines;
}

#endif


bool DisplayModes::set(int width, int height, int colors)
{
  DisplayMode modes[MAX_MODES];
  int const count = collect(modes, MAX_MODES);
  int found = 0;
  for (int i = 0; i < count; ++i)
    if (modes[i].width == width && modes[i].height == height) {
      int const c = modes[i].colors;
      if (colors <= 0)
        found = imax(found, c);
      else if (c >= colors && (found == 0 || c < found))
        found = c;
    }
  if (found == 0)
    return false;

  if (current() == DisplayMode { (int16_t) width, (int16_t) height, (int16_t) found }) {
    resetPalette();     // already in use: the monitor doesn't have to synchronize again
    return true;
  }

  if (found == 16 && width == m_startWidth && height == m_startHeight) {
    restore();
    return true;
  }

  #if FABGL_HAS_VGA

  char const * modeline = nullptr;
  for (auto const & m : VGAModes)
    if (m.width == width && m.height == height)
      modeline = m.modeline;

  stopCurrent();
  m_changed = true;
  VGAPalettedController * ctrl = m_main;
  if (found != 16) {
    if (found == 2)
      m_small = new VGA2Controller;
    else if (found == 4)
      m_small = new VGA4Controller;
    else
      m_small = new VGA8Controller;
    m_small->begin(*m_main);
    ctrl = m_small;
  }

  // internal RAM (fast) if enough remains free, otherwise PSRAM
  constexpr uint32_t INTERNAL = MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL;
  constexpr uint32_t EXTERNAL = MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM;
  int const bits  = found == 2 ? 1 : (found == 4 ? 2 : (found == 8 ? 3 : 4));
  int const frame = width * height * bits / 8;
  int const other = width * 8 + height * 32;    // line buffers, DMA descriptors
  bool const external = (int) heap_caps_get_free_size(MALLOC_CAP_SPIRAM) > frame + 32 * 1024;
  bool ok = false;
  if (!external || (int) heap_caps_get_free_size(INTERNAL) > frame + other + m_internalReserve)
    ok = begin(ctrl, modeline, height, INTERNAL);
  if (!ok && external)
    ok = begin(ctrl, modeline, height, EXTERNAL);
  if (!ok) {
    ESP_LOGW("DisplayModes", "%dx%dx%d: not enough memory", width, height, found);
    restore();
    return false;
  }

  #else

  char size[24];
  snprintf(size, sizeof(size), "%dx%d", m_main->getScreenWidth(), m_main->getScreenHeight());
  m_changed = true;
  m_main->setResolution(size, width, height);
  if (touchScreen())
    touchScreen()->setTransform(m_main);

  #endif

  m_width  = width;
  m_height = height;
  m_colors = found;
  resetPalette();
  return true;
}


void DisplayModes::restore()
{
  if (!m_changed)
    return;
  stopCurrent();
  #if FABGL_HAS_VGA
  m_main->setFrameBufferCaps(m_startCaps);
  m_main->setResolution(m_startTimings, m_startWidth, m_startHeight);
  #else
  char size[24];
  snprintf(size, sizeof(size), "%dx%d", m_main->getScreenWidth(), m_main->getScreenHeight());
  m_main->setResolution(size, m_startWidth, m_startHeight);
  if (touchScreen())
    touchScreen()->setTransform(m_main);
  #endif
  m_changed = false;
  m_colors  = 16;
  resetPalette();
}


void DisplayModes::resetPalette()
{
  for (int i = 0; i < m_colors; ++i)
    setPaletteItem(i, baseColor(m_colors, i));
  #if FABGL_HAS_VGA
  if (m_small)
    m_small->updateColorMapping();
  #endif
}


void DisplayModes::setPaletteItem(int index, RGB888 const & color)
{
  if (index < 0 || index >= m_colors)
    return;
  m_palette[index] = color;
  #if FABGL_HAS_VGA
  if (m_small) {
    if (m_colors == 2)
      ((VGA2Controller *) m_small)->setPaletteItem(index, color);
    else if (m_colors == 4)
      ((VGA4Controller *) m_small)->setPaletteItem(index, color);
    else
      ((VGA8Controller *) m_small)->setPaletteItem(index, color);
    return;
  }
  #endif
  m_main->setPaletteItem(index, color);
}


RGB888 DisplayModes::drawingColor(int index)
{
  #if FABGL_HAS_VGA
  if (m_small)
    return baseColor(m_colors, index);
  #endif
  return RGB888((Color) (index & 15));    // the 16 color controllers select the entries with the standard colors
}


int DisplayModes::nearestIndex(int color)
{
  color &= 15;
  static const uint8_t to4[16] = { 0, 1, 2, 3, 2, 1, 2, 3, 3, 1, 2, 3, 2, 1, 2, 3 };
  switch (m_colors) {
    case 2:
      return color ? 1 : 0;
    case 4:
      return to4[color];
    case 8:
      return color == 8 ? 7 : color & 7;
    default:
      return color;
  }
}


int DisplayModes::nearestIndex(RGB888 const & color)
{
  int best = 0, bestDistance = 0;
  for (int i = 0; i < m_colors; ++i) {
    RGB888 const c = baseColor(m_colors, i);
    int const r = c.R - color.R, g = c.G - color.G, b = c.B - color.B;
    int const distance = r * r * 3 + g * g * 6 + b * b;    // about the weights of the brightness
    if (i == 0 || distance < bestDistance) {
      best = i;
      bestDistance = distance;
    }
  }
  return best;
}


int DisplayModes::indexOf(RGB888 const & color)
{
  for (int i = 0; i < m_colors; ++i) {
    auto const & c = m_palette[i];
    // the VGA controllers keep the two high bits of each component
    if (c == color || RGB888((c.R >> 6) * 85, (c.G >> 6) * 85, (c.B >> 6) * 85) == color)
      return i;
  }
  return -1;
}


} // end of namespace


#endif
