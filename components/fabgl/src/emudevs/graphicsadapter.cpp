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
#if FABGL_HAS_VGA || FABGL_HAS_TFT   // VGA (classic ESP32) or TFT display through ScanlineView (ESP32-S3)

#include "graphicsadapter.h"

#include "esp_timer.h"




#pragma GCC optimize ("O2")


namespace fabgl {



static const RGB222 CGAPalette[16] = {
  RGB222(0, 0, 0),    // black
  RGB222(0, 0, 2),    // blue
  RGB222(0, 2, 0),    // green
  RGB222(0, 2, 2),    // cyan
  RGB222(2, 0, 0),    // red
  RGB222(2, 0, 2),    // magenta
  RGB222(2, 1, 0),    // brown
  RGB222(2, 2, 2),    // light gray
  RGB222(1, 1, 1),    // dark gray
  RGB222(1, 1, 3),    // light blue
  RGB222(1, 3, 1),    // light green
  RGB222(1, 3, 3),    // light cyan
  RGB222(3, 1, 1),    // light red
  RGB222(3, 1, 3),    // light magenta
  RGB222(3, 3, 1),    // yellow
  RGB222(3, 3, 3),    // white
};



static const RGB222 CGAGraphics4ColorsPalette[4][4] = {
  // low intensity PC graphics 4 colors palette
  {
    RGB222(0, 0, 0),    // background (not used)
    RGB222(0, 2, 0),    // green
    RGB222(2, 0, 0),    // red
    RGB222(2, 1, 0),    // brown
  },
  // high intensity PC graphics 4 colors palette
  {
    RGB222(0, 0, 0),    // background (not used)
    RGB222(1, 3, 1),    // light green
    RGB222(3, 1, 1),    // light red
    RGB222(3, 3, 1),    // yellow
  },
  // low intensity PC graphics 4 colors alternate palette
  {
    RGB222(0, 0, 0),    // background (not used)
    RGB222(0, 2, 2),    // cyan
    RGB222(2, 0, 2),    // magenta
    RGB222(2, 2, 2),    // light gray
  },
  // low intensity PC graphics 4 colors alternate palette
  {
    RGB222(0, 0, 0),    // background (not used)
    RGB222(1, 3, 3),    // light cyan
    RGB222(3, 1, 3),    // light magenta
    RGB222(3, 3, 3),    // white
  },
};


void GraphicsAdapter::setupEmulation(Emulation emulation)
{
  static const struct {
    bool                 text;
    FontInfo const *     font;                 // valid when text = true
    uint8_t              cursorStart;          // valid when text = true
    uint8_t              cursorEnd;            // valid when text = true
    uint8_t              scanlinesPerCallback;
    DrawScanlineCallback scanlineCallback;
    char const *         modeline;             // VGA
    int16_t              viewportWidth;        // VGA (-1 = modeline size), size of the lines drawn on TFT
    int16_t              viewportHeight;
    int16_t              displayWidth;         // TFT: size of the picture on a monitor
    int16_t              displayHeight;
  } emulationInfo[] = {

    // Emulation::PC_Text_40x25_16Colors (CGA, Text Mode, 40x25x16)
    {  true,  &FONT_8x8,  5,  7, 4,      drawScanline_PC_Text_40x25_16Colors, QVGA_320x240_60Hz, 320, 200, 640, 400 },

    // Emulation::PC_Text_80x25_16Colors (CGA, Text Mode, 80x25x16)
    {  true, &FONT_8x16, 13, 15, 8,      drawScanline_PC_Text_80x25_16Colors,  VGA_640x480_60Hz, 640, 400, 640, 400 },

    // Emulation::PC_Graphics_320x200_4Colors (CGA, Graphics Mode, 320x200x4)
    { false,    nullptr,  0,  0, 1, drawScanline_PC_Graphics_320x200_4Colors, QVGA_320x240_60Hz, 320, 200, 640, 400 },

    // Emulation::PC_Graphics_640x200_2Colors (CGA, Graphics Mode, 640x200x2)
    { false,    nullptr,  0,  0, 1, drawScanline_PC_Graphics_640x200_2Colors, VGA_640x240_60Hz,  640, 200, 640, 400 },

    // Emulation::PC_Graphics_HGC_720x348 (Hercules, Graphics Mode, 720x348x2)
    { false,    nullptr,  0,  0, 2,     drawScanline_PC_Graphics_HGC_720x348, VGA_720x348_50HzD,  -1,  -1, 720, 540 },

    // Emulation::PC_VGA (VGA, all modes are shown inside 640x480)
    { false,    nullptr,  0,  0, 2,                      drawScanline_PC_VGA,  VGA_640x480_60Hz, 640, 480, 640, 480 },

    // Emulation::Mac_512x342 (Macintosh, 512x342x2 centered in 512x384)
    { false,    nullptr,  0,  0, 2,         drawScanline_Mac_512x342,  VGA_512x384_60Hz, 512, 384, 512, 384 },

    // Emulation::ZX_Spectrum (ZX Spectrum, 320x240 doubled to 640x480)
    { false,    nullptr,  0,  0, 2,         drawScanline_ZX_Spectrum,  VGA_640x480_60Hz, 640, 480, 640, 480 },

    // Emulation::CHIP8 (128x64, 5x5 in 640x480; TFT: sizes set below)
    { false,    nullptr,  0,  0, 2,               drawScanline_CHIP8,  VGA_640x480_60Hz, 640, 480, 640, 480 },

    // Emulation::TMS9918 (256x192 + border, 320x240 doubled to 640x480)
    { false,    nullptr,  0,  0, 2,             drawScanline_TMS9918,  VGA_640x480_60Hz, 640, 480, 640, 480 },

    // Emulation::AppleII (640x192, lines doubled. VGA: 640x480 with a border, TFT: without the sides)
#if FABGL_HAS_VGA
    { false,    nullptr,  0,  0, 2,             drawScanline_AppleII,  VGA_640x480_60Hz, 640, 480, 640, 480 },
#else
    { false,    nullptr,  0,  0, 2,             drawScanline_AppleII,  VGA_640x480_60Hz, 576, 384, 576, 384 },
#endif

    // Emulation::AmstradCPC (sizes set below)
    { false,    nullptr,  0,  0, 2,          drawScanline_AmstradCPC, SVGA_800x600_60Hz, 800, 600, 800, 600 },

    // Emulation::AtariST (640x400, the lines of the color modes doubled)
    { false,    nullptr,  0,  0, 2,             drawScanline_AtariST,  VGA_640x480_60Hz, 640, 400, 640, 400 },

    // this may work on some monitors, but not on all of them, as alternative to VGA_720x348_50HzD
    // Emulation::PC_Graphics_HGC_720x348 (Hercules, Graphics Mode, 720x348x2)
    //{ false,    nullptr,  0,  0, 2,     drawScanline_PC_Graphics_HGC_720x348, VGA_720x350_70Hz,  -1,  -1, 720, 540 },

  };

  if (emulation != Emulation::None) {
    auto info = emulationInfo + (int)emulation - 1;

    m_VGADCtrl.setDrawScanlineCallback(info->scanlineCallback, this);
    m_VGADCtrl.setScanlinesPerCallBack(info->scanlinesPerCallback);
    if (emulation == Emulation::AmstradCPC) {
      // part of the captured picture (50 characters x 280 lines, each line doubled)
      constexpr int LINES = AmstradCPCVideo::Lines * 2;
      #if FABGL_HAS_VGA
      int width  = m_CPCFullBorder ? 800 : 640;
      int height = m_CPCFullBorder ? 600 : 480;
      m_CPCSharpLines = true;
      m_VGADCtrl.setResolution(m_CPCFullBorder ? SVGA_800x600_60Hz : VGA_640x480_60Hz, width, height);
      #else
      auto display = m_VGADCtrl.display();
      int dispW  = display ? display->getViewPortWidth()  : 480;
      int dispH  = display ? display->getViewPortHeight() : 320;
      int width  = m_CPCFullBorder ? 800 : 640;
      int height = 480;
      m_CPCSharpLines = dispW >= width && dispH >= height;
      if (!m_CPCSharpLines && dispW * height > dispH * width) {
        // reduced picture that fills the display: 480x320
        width  = m_CPCFullBorder ? 768 : 640;
        height = (width * dispH / dispW) & ~3;
      }
      m_VGADCtrl.setResolution(width, height);
      #endif
      m_CPCColumns = width / 16;
      m_CPCColumn  = (AmstradCPCVideo::Columns - m_CPCColumns) / 2;
      m_CPCTop     = (height - LINES) / 2;
      return;
    }
    #if FABGL_HAS_VGA
    m_VGADCtrl.setResolution(info->modeline, info->viewportWidth, info->viewportHeight);
    if (emulation == Emulation::CHIP8) {
      m_C8Width = 640;
      m_C8Scale = 5;
      m_C8OffX  = 0;
      m_C8OffY  = (480 - 64 * 5) / 2;
    }
    #else
    if (emulation == Emulation::CHIP8) {
      // the largest integer scale that fits the display: the source lines are the display size divided by it (the
      // view repeats the pixels), with the CHIP-8 screen centered
      auto display = m_VGADCtrl.display();
      int dispW = display ? display->getViewPortWidth()  : 480;
      int dispH = display ? display->getViewPortHeight() : 320;
      int scale = imax(1, imin(dispW / 128, dispH / 64));
      m_C8Width = imax(128, (dispW / scale) & ~3);
      int srcH  = imax(64, (dispH / scale) & ~1);
      m_C8Scale = 1;
      m_C8OffX  = (m_C8Width - 128) / 2;
      m_C8OffY  = (srcH - 64) / 2;
      m_VGADCtrl.setResolution(m_C8Width, srcH, m_C8Width * scale, srcH * scale);
      return;
    }
    #endif
    #if !FABGL_HAS_VGA
    // TFT: the lines drawn (HGC: 720x348, the modeline size) and the size of the picture on a monitor
    int width  = info->viewportWidth  > 0 ? info->viewportWidth  : 720;
    int height = info->viewportHeight > 0 ? info->viewportHeight : 348;
    if (emulation == Emulation::AppleII) {
      // the frame of the monitor needs the border around the picture
      if (m_A2Screen == AppleIIScreen::Vintage) {
        width  = 640;
        height = 480;
      }
      auto display  = m_VGADCtrl.display();
      m_A2ScanLines = display && display->getViewPortWidth() >= width && display->getViewPortHeight() >= height;
      m_VGADCtrl.setResolution(width, height);
      return;
    }
    m_VGADCtrl.setResolution(width, height, info->displayWidth, info->displayHeight);
    if (emulation == Emulation::PC_VGA)
      VGAUpdateDisplay();   // active area of the current mode
    #endif

    if (info->text) {
      setFont(info->font);
      setCursorShape(info->cursorStart, info->cursorEnd);
      m_columns = m_VGADCtrl.getViewPortWidth() / m_font.width;
      m_rows    = m_VGADCtrl.getViewPortHeight() / m_font.height;
    }
  }
}


GraphicsAdapter::GraphicsAdapter()
  :
    #if FABGL_HAS_VGA
    m_VGADCtrl(false),
    #endif
    m_emulation(Emulation::None),
    m_videoBuffer(nullptr),
    m_rawLUT(nullptr),
    m_cursorRow(0),
    m_cursorCol(0),
    m_cursorStart(0),
    m_cursorEnd(0),
    m_cursorVisible(false),
    m_cursorGlyph(nullptr),
    m_bit7blink(true),
    m_PCGraphicsBackgroundColorIndex(0),
    m_PCGraphicsForegroundColorIndex(15),
    m_PCGraphicsPaletteInUse(0),
    m_videoEnabled(true),
    m_VGAPage(),
    m_VGAPageInternal(),
    m_VGAExtMem(nullptr),
    m_VGAReserveRAM(0),
    m_VGAStartTime(0),
    m_VGARaw256(nullptr),
    m_VGARaw16(nullptr),
    m_VGAPair(nullptr),
    m_VGADouble(nullptr),
    m_VGATextColors(nullptr),
    m_ZXBorder(nullptr),
    m_ZXFlash(false),
    m_C8Colors { RGB888(0, 0, 0), RGB888(255, 255, 255), RGB888(255, 170, 0), RGB888(85, 85, 85), RGB888(0, 0, 0) },
    m_C8Width(640),
    m_C8Scale(5),
    m_C8OffX(0),
    m_C8OffY(80),
    m_TMS(nullptr),
    m_A2Lines(nullptr),
    m_A2Flags(nullptr),
    m_A2Monitor(AppleIIMonitor::Color),
    m_A2Screen(AppleIIScreen::Clean),
    m_A2ScanLines(true),
    m_A2Frame(nullptr),
    m_A2FrameRaw(),
    m_CPCVideo(nullptr),
    m_CPCFrame(nullptr),
    m_CPCMonitor(AmstradCPCMonitor::Color),
    m_CPCScanLines(false),
    m_CPCSharpLines(true),
    m_CPCFullBorder(true),
    m_CPCColumn(0),
    m_CPCColumns(AmstradCPCVideo::Columns),
    m_CPCTop(0),
    m_STFrame(nullptr)
{
  m_font.data = nullptr;
  #if FABGL_HAS_VGA
  m_VGADCtrl.begin();
  #endif
}


GraphicsAdapter::~GraphicsAdapter()
{
  enableVideo(false);
  cleanupFont();
  freeLUT();
  if (m_cursorGlyph)
    heap_caps_free(m_cursorGlyph);
  heap_caps_free(m_VGARaw256);
  heap_caps_free(m_VGARaw16);
  heap_caps_free(m_VGAPair);
  heap_caps_free(m_VGADouble);
  heap_caps_free(m_VGATextColors);
}


bool GraphicsAdapter::enableVideo(bool value)
{
  if (value == m_videoEnabled)
    return m_videoEnabled;

  m_videoEnabled = value;

  if (m_videoEnabled) {
    setupEmulation(m_emulation);
    if (m_emulation == Emulation::PC_VGA) {
      // the raw pixels depend on the sync polarities of the video mode
      VGAUpdatePalette();
      VGASwapPages(true);
    }
    m_VGADCtrl.run();
  } else {
    m_VGADCtrl.end();
    if (m_emulation == Emulation::PC_VGA)
      VGASwapPages(false);   // free internal RAM (ie for the user interface)
  }

  return !m_videoEnabled;
}


void GraphicsAdapter::setEmulation(Emulation emulation)
{
  if (m_emulation != emulation) {

    bool videoWasEnabled = enableVideo(false);
    freeLUT();

    m_emulation = emulation;
    if (m_emulation != Emulation::None) {
      setupEmulation(emulation);
      setupLUT();
      enableVideo(videoWasEnabled);
    }
  }
}


void GraphicsAdapter::freeLUT()
{
  if (m_rawLUT)
    heap_caps_free(m_rawLUT);
  m_rawLUT = nullptr;
  heap_caps_free(m_A2Frame);
  m_A2Frame = nullptr;
}


void GraphicsAdapter::setupLUT()
{
  switch (m_emulation) {

    case Emulation::None:
    case Emulation::PC_VGA:
      break;

    case Emulation::PC_Text_80x25_16Colors:
    case Emulation::PC_Text_40x25_16Colors:
      // each LUT item contains half pixel (an index to 16 colors palette)
      if (!m_rawLUT)
        m_rawLUT = (uint8_t*) heap_caps_malloc(16, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      for (int i = 0; i < 16; ++i)
        m_rawLUT[i]  = m_VGADCtrl.createRawPixel(CGAPalette[i]);
      break;

    case Emulation::PC_Graphics_320x200_4Colors:
      // each LUT item contains four pixels (decodes as four raw bytes)
      if (!m_rawLUT)
        m_rawLUT = (uint8_t*) heap_caps_malloc(256 * 4, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      for (int i = 0; i < 256; ++i) {
        for (int j = 0; j < 4; ++j) {
          int pixel = (i >> (6 - j * 2)) & 0b11;
          uint8_t rawPixel = m_VGADCtrl.createRawPixel(pixel == 0 ? CGAPalette[m_PCGraphicsBackgroundColorIndex] : CGAGraphics4ColorsPalette[m_PCGraphicsPaletteInUse][pixel]);
          m_rawLUT[(i * 4) + (j ^ 2)] = rawPixel;
        }
      }
      break;

    case Emulation::PC_Graphics_640x200_2Colors:
      // each LUT item contains eight pixels (decodes as eight raw bytes)
      if (!m_rawLUT)
        m_rawLUT = (uint8_t*) heap_caps_malloc(256 * 8, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      for (int i = 0; i < 256; ++i) {
        for (int j = 0; j < 8; ++j) {
          bool pixel = (i >> (7 - j)) & 1;
          uint8_t rawPixel = m_VGADCtrl.createRawPixel(pixel ? CGAPalette[m_PCGraphicsForegroundColorIndex] : RGB222(0, 0, 0));
          m_rawLUT[(i * 8) + (j ^ 2)] = rawPixel;
        }
      }
      break;

    case Emulation::PC_Graphics_HGC_720x348:
      // each LUT item contains eight pixels (decodes as eight raw bytes)
      if (!m_rawLUT)
        m_rawLUT = (uint8_t*) heap_caps_malloc(256 * 8, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      for (int i = 0; i < 256; ++i) {
        for (int j = 0; j < 8; ++j) {
          bool pixel = (i >> (7 - j)) & 1;
          uint8_t rawPixel = m_VGADCtrl.createRawPixel(RGB222(pixel * 3, pixel * 3, pixel * 3));
          m_rawLUT[(i * 8) + (j ^ 2)] = rawPixel;
        }
      }
      break;

    case Emulation::Mac_512x342:
      // each LUT item contains eight pixels (decodes as eight raw bytes). Pixel bit 1 = black
      if (!m_rawLUT)
        m_rawLUT = (uint8_t*) heap_caps_malloc(256 * 8, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      for (int i = 0; i < 256; ++i) {
        for (int j = 0; j < 8; ++j) {
          int white = ((i >> (7 - j)) & 1) ? 0 : 3;
          m_rawLUT[(i * 8) + (j ^ 2)] = m_VGADCtrl.createRawPixel(RGB222(white, white, white));
        }
      }
      break;

    case Emulation::ZX_Spectrum:
    {
      // 16 x uint64_t: the 16 Spectrum colors (index = bright * 8 + GRB), each a raw pixel repeated 8 times.
      // 16 x uint64_t: four Spectrum pixels (bit 3 = left) -> mask of the eight output pixels (0xff = ink), each
      // Spectrum pixel doubled, bytes in the order of the DMA (j ^ 2)
      if (!m_rawLUT)
        m_rawLUT = (uint8_t*) heap_caps_malloc(32 * 8, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      auto colors = (uint64_t *) m_rawLUT;
      for (int i = 0; i < 16; ++i) {
        int level = (i & 8) ? 3 : 2;
        uint8_t raw = m_VGADCtrl.createRawPixel(RGB222((i & 2) ? level : 0, (i & 4) ? level : 0, (i & 1) ? level : 0));
        colors[i] = raw * 0x0101010101010101ULL;
      }
      auto masks = (uint8_t *) (colors + 16);
      for (int n = 0; n < 16; ++n)
        for (int j = 0; j < 8; ++j)
          masks[n * 8 + (j ^ 2)] = (n & (8 >> (j / 2))) ? 0xff : 0x00;
      break;
    }

    case Emulation::TMS9918:
    {
      // 16 x uint16_t: the 16 colors, each a raw pixel repeated twice (a doubled pixel). The 64 colors of the VGA
      // output are chosen by hand: the plain conversion of TMS9918::Palette merges some colors (the two blues)
      static const uint8_t TMSColors64[16][3] = {
        { 0, 0, 0 }, { 0, 0, 0 }, { 0, 3, 1 }, { 1, 3, 2 }, { 1, 1, 2 }, { 1, 2, 3 }, { 2, 1, 1 }, { 1, 3, 3 },
        { 3, 1, 1 }, { 3, 2, 2 }, { 2, 2, 1 }, { 3, 3, 2 }, { 0, 2, 0 }, { 2, 1, 2 }, { 2, 2, 2 }, { 3, 3, 3 },
      };
      if (!m_rawLUT)
        m_rawLUT = (uint8_t*) heap_caps_malloc(16 * 2, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      auto colors = (uint16_t *) m_rawLUT;
      for (int i = 0; i < 16; ++i) {
        uint8_t raw = m_VGADCtrl.createRawPixel(RGB222(TMSColors64[i][0], TMSColors64[i][1], TMSColors64[i][2]));
        colors[i] = raw | (raw << 8);
      }
      break;
    }

    case Emulation::AppleII:
    {
      // 2048 x 4 pixels: four dots (bits 4..7 of the index) with the previous four and the next three.
      // 16 x 4 pixels: four dots without colors. The dots are at positions 0..3 modulo 4
      static const uint8_t Colors64[16][3] = {
        { 0, 0, 0 }, { 2, 0, 1 }, { 0, 0, 2 }, { 2, 0, 3 }, { 0, 1, 0 }, { 1, 1, 1 }, { 0, 1, 3 }, { 1, 2, 3 },
        { 1, 1, 0 }, { 3, 1, 0 }, { 2, 2, 2 }, { 3, 2, 2 }, { 0, 2, 0 }, { 3, 3, 0 }, { 1, 3, 2 }, { 3, 3, 3 },
      };
      if (!m_rawLUT)
        m_rawLUT = (uint8_t*) heap_caps_malloc(2048 * 4 + 16 * 4, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      auto monitor = m_A2Monitor;
      // with the scan lines the green is lighter: the dark lines are pure green
      auto green   = m_A2Screen == AppleIIScreen::Clean ? RGB222(0, 3, 0) : RGB222(1, 3, 1);
      auto light   = monitor == AppleIIMonitor::Green ? green : monitor == AppleIIMonitor::Amber ? RGB222(3, 2, 0) : RGB222(3, 3, 3);
      uint8_t rawOn  = m_VGADCtrl.createRawPixel(light);
      uint8_t rawOff = m_VGADCtrl.createRawPixel(RGB222(0, 0, 0));
      uint8_t raw[16];
      for (int i = 0; i < 16; ++i)
        raw[i] = m_VGADCtrl.createRawPixel(RGB222(Colors64[i][0], Colors64[i][1], Colors64[i][2]));
      for (int i = 0; i < 2048; ++i)
        for (int j = 0; j < 4; ++j) {
          int  p   = j + 4;
          bool dot = (i >> p) & 1;
          uint8_t value = dot ? rawOn : rawOff;
          if (monitor == AppleIIMonitor::Color || monitor == AppleIIMonitor::RGB) {
            // the color comes from the last four dots: here two on the right and one on the left, to keep it centered
            int c = 0;
            for (int k = p - 1; k < p + 3; ++k)
              if (i & (1 << k))
                c |= 1 << (k & 3);
            value = raw[c];
            if (monitor == AppleIIMonitor::RGB) {
              // four equal dots or more: white or black, whatever is around
              int run = 1;
              for (int k = p - 1; k >= 0 && ((i >> k) & 1) == dot; --k)
                ++run;
              for (int k = p + 1; k < 11 && ((i >> k) & 1) == dot; ++k)
                ++run;
              if (run >= 4)
                value = dot ? rawOn : rawOff;
            }
          }
          m_rawLUT[i * 4 + (j ^ 2)] = value;
        }
      for (int i = 0; i < 16; ++i)
        for (int j = 0; j < 4; ++j)
          m_rawLUT[2048 * 4 + i * 4 + (j ^ 2)] = (i >> j) & 1 ? rawOn : rawOff;
      if (m_A2Screen == AppleIIScreen::Vintage)
        setupAppleIIFrame();
      break;
    }

    case Emulation::AmstradCPC:
    {
      // 33 x 2 words: raw pixels of each color of the Gate Array, for the first and for the second line of each pair (four
      // pixels with the same color: they differ only on the green monitor, where the 27 levels are dithered).
      // 4 x 256 bytes: for each mode, a byte of video memory -> pens of its eight dots, four dots in each nibble (index of
      // the table built by drawScanline_AmstradCPC())
      if (!m_rawLUT)
        m_rawLUT = (uint8_t*) heap_caps_malloc(33 * 8 + 4 * 256, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      static const uint8_t Greens[6][3] = { { 0, 0, 0 }, { 0, 1, 0 }, { 0, 2, 0 }, { 0, 3, 0 }, { 1, 3, 1 }, { 1, 3, 1 } };
      static const uint8_t Dither[2][2] = { { 0, 2 }, { 3, 1 } };
      for (int i = 0; i < 33; ++i)
        for (int y = 0; y < 2; ++y)
          for (int x = 0; x < 4; ++x) {
            RGB222 c;
            if (m_CPCMonitor == AmstradCPCMonitor::Green) {
              int level = (AmstradCPCVideo::BASICColor(i) * 16 + 13) / 26;
              auto g    = Greens[(level >> 2) + ((level & 3) > Dither[y][x & 1] ? 1 : 0)];
              c = RGB222(g[0], g[1], g[2]);
            } else {
              uint8_t rgb[3];
              AmstradCPCVideo::colorLevels(i, rgb);
              // the half level is a bit brighter than half
              c = RGB222(rgb[0] ? rgb[0] + 1 : 0, rgb[1] ? rgb[1] + 1 : 0, rgb[2] ? rgb[2] + 1 : 0);
            }
            m_rawLUT[i * 8 + y * 4 + (x ^ 2)] = m_VGADCtrl.createRawPixel(c);
          }
      auto dots = m_rawLUT + 33 * 8;
      for (int b = 0; b < 256; ++b) {
        auto bit = [b](int n) { return (b >> n) & 1; };
        // mode 0: two pixels, 16 colors
        dots[b] = ((bit(7) | (bit(3) << 1) | (bit(5) << 2) | (bit(1) << 3)) << 4) |
                   (bit(6) | (bit(2) << 1) | (bit(4) << 2) | (bit(0) << 3));
        // mode 1: four pixels, 4 colors (left pixel in the high bits)
        dots[256 + b] = (bit(7) << 6) | (bit(3) << 7) | (bit(6) << 4) | (bit(2) << 5) |
                        (bit(5) << 2) | (bit(1) << 3) | (bit(4) << 0) | (bit(0) << 1);
        // mode 2: eight pixels, 2 colors
        dots[512 + b] = b;
        // mode 3: two pixels, 4 colors
        dots[768 + b] = ((bit(7) | (bit(3) << 1)) << 4) | (bit(6) | (bit(2) << 1));
      }
      break;
    }

    case Emulation::AtariST:
    {
      // 512 x uint16_t: the colors, each one a pair of raw pixels (the mean of the two is the color).
      // 256 x uint32_t: the eight bits of a byte, one every four bits, starting from bit 7
      // 256 x uint64_t: eight pixels of the high resolution (bit 1 = black)
      if (!m_rawLUT)
        m_rawLUT = (uint8_t*) heap_caps_malloc(512 * 2 + 256 * 4 + 256 * 8, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      auto colors = (uint16_t *) m_rawLUT;
      for (int i = 0; i < 512; ++i) {
        // 0..7 -> 0..6: sum of the levels of the two pixels
        int R = ((i >> 6) & 7) * 6 / 7, G = ((i >> 3) & 7) * 6 / 7, B = (i & 7) * 6 / 7;
        // green is the brightest component: its half step goes to the other pixel
        uint8_t a = m_VGADCtrl.createRawPixel(RGB222((R + 1) / 2, G / 2, (B + 1) / 2));
        uint8_t b = m_VGADCtrl.createRawPixel(RGB222(R / 2, (G + 1) / 2, B / 2));
        colors[i] = a | (b << 8);
      }
      auto spread = (uint32_t *) (colors + 512);
      auto mono   = (uint8_t *) (spread + 256);
      uint8_t white = m_VGADCtrl.createRawPixel(RGB222(3, 3, 3));
      uint8_t black = m_VGADCtrl.createRawPixel(RGB222(0, 0, 0));
      for (int i = 0; i < 256; ++i) {
        uint32_t v = 0;
        for (int j = 0; j < 8; ++j) {
          int bit = (i >> (7 - j)) & 1;
          v |= bit << (j * 4);
          mono[i * 8 + (j ^ 2)] = bit ? black : white;
        }
        spread[i] = v;
      }
      break;
    }

    case Emulation::CHIP8:
      // the four colors and the border color as raw pixels
      if (!m_rawLUT)
        m_rawLUT = (uint8_t*) heap_caps_malloc(8, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      for (int i = 0; i < 5; ++i)
        m_rawLUT[i] = m_VGADCtrl.createRawPixel(RGB222(m_C8Colors[i]));
      break;

  }
}


void GraphicsAdapter::setPCGraphicsBackgroundColorIndex(int colorIndex)
{
  m_PCGraphicsBackgroundColorIndex = colorIndex;
  setupLUT();
}


void GraphicsAdapter::setPCGraphicsForegroundColorIndex(int colorIndex)
{
  m_PCGraphicsForegroundColorIndex = colorIndex;
  setupLUT();
}


void GraphicsAdapter::setPCGraphicsPaletteInUse(int paletteIndex)
{
  m_PCGraphicsPaletteInUse = paletteIndex;
  setupLUT();
}


void GraphicsAdapter::setCHIP8Colors(RGB888 const * colors)
{
  for (int i = 0; i < 4; ++i)
    m_C8Colors[i] = colors[i];
  if (m_emulation == Emulation::CHIP8 && m_rawLUT)
    for (int i = 0; i < 4; ++i)
      m_rawLUT[i] = m_VGADCtrl.createRawPixel(RGB222(m_C8Colors[i]));
}


void GraphicsAdapter::setCHIP8Border(RGB888 color)
{
  m_C8Colors[4] = color;
  if (m_emulation == Emulation::CHIP8 && m_rawLUT)
    m_rawLUT[4] = m_VGADCtrl.createRawPixel(RGB222(color));
}


void GraphicsAdapter::setAppleIIMonitor(AppleIIMonitor monitor)
{
  m_A2Monitor = monitor;
  if (m_emulation == Emulation::AppleII && m_rawLUT)
    setupLUT();
}


void GraphicsAdapter::setAppleIIScreen(AppleIIScreen screen)
{
  if (screen == m_A2Screen)
    return;
  bool active = m_emulation == Emulation::AppleII && m_rawLUT;
  #if !FABGL_HAS_VGA
  // the size of the lines changes
  bool videoWasEnabled = active && enableVideo(false);
  #endif
  m_A2Screen = screen;
  if (active)
    setupLUT();
  #if !FABGL_HAS_VGA
  if (videoWasEnabled)
    enableVideo(true);
  #endif
}


void GraphicsAdapter::setAmstradCPCVideo(AmstradCPCVideo const * video)
{
  m_CPCVideo = video;
}


void GraphicsAdapter::setAmstradCPCMonitor(AmstradCPCMonitor monitor)
{
  m_CPCMonitor = monitor;
  if (m_emulation == Emulation::AmstradCPC && m_rawLUT)
    setupLUT();
}


void GraphicsAdapter::setAmstradCPCBorder(bool full)
{
  if (full == m_CPCFullBorder)
    return;
  // the size of the picture changes
  bool active = m_emulation == Emulation::AmstradCPC && m_rawLUT;
  bool videoWasEnabled = active && m_videoEnabled;
  if (videoWasEnabled)
    enableVideo(false);
  m_CPCFullBorder = full;
  if (videoWasEnabled)
    enableVideo(true);
}


// Frame of the monitor, in a picture of 640x480: the edges are curved outwards, the corners are round. The picture of
// the Apple II (560x384) is always inside the glass.
void GraphicsAdapter::setupAppleIIFrame()
{
  // four colors for each part (two for the even rows, two for the odd ones), to get the shades between the 64 available
  static const uint8_t Colors64[4][2][2][3] = {
    { { { 2, 2, 1 }, { 2, 2, 2 } }, { { 2, 2, 2 }, { 2, 2, 1 } } },    // top
    { { { 3, 3, 2 }, { 2, 2, 2 } }, { { 2, 2, 2 }, { 3, 3, 2 } } },    // bottom
    { { { 2, 2, 1 }, { 2, 2, 2 } }, { { 2, 2, 2 }, { 2, 2, 2 } } },    // sides
    { { { 1, 1, 0 }, { 1, 1, 1 } }, { { 1, 1, 1 }, { 1, 1, 1 } } },    // inner edge
  };
  for (int i = 0; i < 4; ++i)
    for (int odd = 0; odd < 2; ++odd) {
      auto     c = Colors64[i][odd];
      uint32_t a = m_VGADCtrl.createRawPixel(RGB222(c[0][0], c[0][1], c[0][2]));
      uint32_t b = m_VGADCtrl.createRawPixel(RGB222(c[1][0], c[1][1], c[1][2]));
      m_A2FrameRaw[i][odd] = (a | (b << 8)) * 0x00010001;
    }

  if (m_A2Frame)
    return;
  auto frame = (uint16_t *) heap_caps_malloc(240 * 2 * sizeof(uint16_t), MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  if (!frame)
    return;   // only the scan lines
  constexpr float CURVE = 12;
  for (int part = 0; part < 2; ++part) {
    // half sizes in the middle of the sides, and radius of the corners
    float halfW  = part == 0 ? 308 : 303;
    float halfH  = part == 0 ? 228 : 223;
    float radius = part == 0 ? 44 : 40;
    for (int row = 0; row < 240; ++row) {
      float y  = 239.5f - row;
      float px = CURVE * (y / 240) * (y / 240);
      int   w  = 320;
      for (; w > 0; --w) {
        float x  = w - 0.5f;
        float dx = x + px - (halfW - radius);
        float dy = y + CURVE * (x / 320) * (x / 320) - (halfH - radius);
        if (dx < 0)
          dx = 0;
        if (dy < 0)
          dy = 0;
        if (dx * dx + dy * dy <= radius * radius)
          break;
      }
      frame[row * 2 + part] = w;
    }
  }
  m_A2Frame = frame;
}


void GraphicsAdapter::setVideoBuffer(void const * videoBuffer)
{
  m_videoBuffer = (uint8_t*) videoBuffer;
}


void GraphicsAdapter::cleanupFont()
{
  if (m_font.data) {
    heap_caps_free((void*)m_font.data);
    m_font.data = nullptr;
  }
}


void GraphicsAdapter::setFont(FontInfo const * font)
{
  cleanupFont();
  if (font) {
    m_font = *font;
    // copy font data into internal RAM
    auto size = 256 * ((m_font.width + 7) / 8) * m_font.height;
    m_font.data = (uint8_t const *) heap_caps_malloc(size, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    memcpy((void*)m_font.data, font->data, size);
  }
}


void GraphicsAdapter::setCursorShape(int start, int end)
{
  if (start != m_cursorStart || end != m_cursorEnd) {
    m_cursorStart = start;
    m_cursorEnd   = end;

    // readapt start->end to the actual font height to make sure the cursor is always visible
    if (start <= end && end >= m_font.height) {
      int h = end - start;
      end   = m_font.height - 1;
      start = end - h;
    }

    int charWidthInBytes = (m_font.width + 7) / 8;
    if (!m_cursorGlyph)
      m_cursorGlyph = (uint8_t*) heap_caps_malloc(charWidthInBytes * m_font.height, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    memset(m_cursorGlyph, 0, charWidthInBytes * m_font.height);
    if (end >= start && start >= 0 && start < m_font.height && end < m_font.height)
      memset(m_cursorGlyph + (start * charWidthInBytes), 0xff, (end - start + 1) * charWidthInBytes);
  }
}


void GraphicsAdapter::setCursorPos(int row, int column)
{
  m_cursorRow = row;
  m_cursorCol = column;
}


void IRAM_ATTR GraphicsAdapter::drawScanline_PC_Text_40x25_16Colors(void * arg, uint8_t * dest, int scanLine)
{
  auto ga = (GraphicsAdapter*) arg;

  constexpr int CHARWIDTH        = 8;
  constexpr int CHARHEIGHT       = 8;
  constexpr int CHARWIDTHINBYTES = (CHARWIDTH + 7) / 8;
  constexpr int CHARSIZEINBYTES  = CHARWIDTHINBYTES * CHARHEIGHT;
  constexpr int COLUMNS          = 40;
  constexpr int SCREENWIDTH      = 320;
  constexpr int LINES            = 8;

  if (scanLine == 0)
    ++ga->m_frameCounter;

  int charScanline = scanLine & (CHARHEIGHT - 1);
  int textRow      = scanLine / CHARHEIGHT;

  uint8_t const * fontData = ga->m_font.data + (charScanline * CHARWIDTHINBYTES);

  uint8_t * rawLUT = ga->m_rawLUT;

  uint8_t const * curItem = ga->m_videoBuffer + (textRow * COLUMNS * 2);

  bool showCursor = ga->m_cursorVisible && ga->m_cursorRow == textRow && ((ga->m_frameCounter & 0x1f) < 0xf);
  int cursorCol = ga->m_cursorCol;

  bool bit7blink = ga->m_bit7blink;
  bool blinktime = bit7blink && !((ga->m_frameCounter & 0x3f) < 0x1f);

  for (int textCol = 0; textCol < COLUMNS; ++textCol) {

    int charIdx  = *curItem++;
    int charAttr = *curItem++;

    bool blink = false;
    if (bit7blink) {
      blink = blinktime && (charAttr & 0x80);
      charAttr &= 0x7f;
    }

    uint8_t bg = rawLUT[charAttr >> 4];
    uint8_t fg = blink ? bg : rawLUT[charAttr & 0xf];

    const uint8_t colors[2] = { bg, fg };

    uint8_t const * charBitmapPtr = fontData + charIdx * CHARSIZEINBYTES;

    auto destptr = dest;

    if (showCursor && textCol == cursorCol) {

      uint8_t const * cursorBitmapPtr = ga->m_cursorGlyph + (charScanline * CHARWIDTHINBYTES);

      for (int charRow = 0; charRow < LINES / 2; ++charRow) {

        uint32_t charBitmap = *charBitmapPtr | *cursorBitmapPtr;

        *(destptr + 0) = colors[(bool)(charBitmap & 0x20)];
        *(destptr + 1) = colors[(bool)(charBitmap & 0x10)];
        *(destptr + 2) = colors[(bool)(charBitmap & 0x80)];
        *(destptr + 3) = colors[(bool)(charBitmap & 0x40)];
        *(destptr + 4) = colors[(bool)(charBitmap & 0x02)];
        *(destptr + 5) = colors[(bool)(charBitmap & 0x01)];
        *(destptr + 6) = colors[(bool)(charBitmap & 0x08)];
        *(destptr + 7) = colors[(bool)(charBitmap & 0x04)];

        destptr += SCREENWIDTH;
        charBitmapPtr += CHARWIDTHINBYTES;
        cursorBitmapPtr += CHARWIDTHINBYTES;
      }

    } else {

      for (int charRow = 0; charRow < LINES / 2; ++charRow) {

        uint32_t charBitmap = *charBitmapPtr;

        *(destptr + 0) = colors[(bool)(charBitmap & 0x20)];
        *(destptr + 1) = colors[(bool)(charBitmap & 0x10)];
        *(destptr + 2) = colors[(bool)(charBitmap & 0x80)];
        *(destptr + 3) = colors[(bool)(charBitmap & 0x40)];
        *(destptr + 4) = colors[(bool)(charBitmap & 0x02)];
        *(destptr + 5) = colors[(bool)(charBitmap & 0x01)];
        *(destptr + 6) = colors[(bool)(charBitmap & 0x08)];
        *(destptr + 7) = colors[(bool)(charBitmap & 0x04)];

        destptr += SCREENWIDTH;
        charBitmapPtr += CHARWIDTHINBYTES;
      }

    }

    dest += 8;

  }
}


void IRAM_ATTR GraphicsAdapter::drawScanline_PC_Text_80x25_16Colors(void * arg, uint8_t * dest, int scanLine)
{
  auto ga = (GraphicsAdapter*) arg;

  constexpr int CHARWIDTH        = 8;
  constexpr int CHARHEIGHT       = 16;
  constexpr int CHARWIDTHINBYTES = (CHARWIDTH + 7) / 8;
  constexpr int CHARSIZEINBYTES  = CHARWIDTHINBYTES * CHARHEIGHT;
  constexpr int COLUMNS          = 80;
  constexpr int SCREENWIDTH      = 640;
  constexpr int LINES            = 16;

  if (scanLine == 0)
    ++ga->m_frameCounter;

  int charScanline = scanLine & (CHARHEIGHT - 1);
  int textRow      = scanLine / CHARHEIGHT;

  uint8_t const * fontData = ga->m_font.data + (charScanline * CHARWIDTHINBYTES);

  uint8_t * rawLUT = ga->m_rawLUT;

  uint8_t const * curItem = ga->m_videoBuffer + (textRow * COLUMNS * 2);

  bool showCursor = ga->m_cursorVisible && ga->m_cursorRow == textRow && ((ga->m_frameCounter & 0x1f) < 0xf);
  int cursorCol = ga->m_cursorCol;

  bool bit7blink = ga->m_bit7blink;
  bool blinktime = bit7blink && !((ga->m_frameCounter & 0x3f) < 0x1f);

  for (int textCol = 0; textCol < COLUMNS; ++textCol) {

    int charIdx  = *curItem++;
    int charAttr = *curItem++;

    bool blink = false;
    if (bit7blink) {
      blink = blinktime && (charAttr & 0x80);
      charAttr &= 0x7f;
    }

    uint8_t bg = rawLUT[charAttr >> 4];
    uint8_t fg = blink ? bg : rawLUT[charAttr & 0xf];

    const uint8_t colors[2] = { bg, fg };

    uint8_t const * charBitmapPtr = fontData + charIdx * CHARSIZEINBYTES;

    auto destptr = dest;

    if (showCursor && textCol == cursorCol) {

      uint8_t const * cursorBitmapPtr = ga->m_cursorGlyph + (charScanline * CHARWIDTHINBYTES);

      for (int charRow = 0; charRow < LINES / 2; ++charRow) {

        uint32_t charBitmap = *charBitmapPtr | *cursorBitmapPtr;

        *(destptr + 0) = colors[(bool)(charBitmap & 0x20)];
        *(destptr + 1) = colors[(bool)(charBitmap & 0x10)];
        *(destptr + 2) = colors[(bool)(charBitmap & 0x80)];
        *(destptr + 3) = colors[(bool)(charBitmap & 0x40)];
        *(destptr + 4) = colors[(bool)(charBitmap & 0x02)];
        *(destptr + 5) = colors[(bool)(charBitmap & 0x01)];
        *(destptr + 6) = colors[(bool)(charBitmap & 0x08)];
        *(destptr + 7) = colors[(bool)(charBitmap & 0x04)];

        destptr += SCREENWIDTH;
        charBitmapPtr += CHARWIDTHINBYTES;
        cursorBitmapPtr += CHARWIDTHINBYTES;
      }

    } else {

      for (int charRow = 0; charRow < LINES / 2; ++charRow) {

        uint32_t charBitmap = *charBitmapPtr;

        *(destptr + 0) = colors[(bool)(charBitmap & 0x20)];
        *(destptr + 1) = colors[(bool)(charBitmap & 0x10)];
        *(destptr + 2) = colors[(bool)(charBitmap & 0x80)];
        *(destptr + 3) = colors[(bool)(charBitmap & 0x40)];
        *(destptr + 4) = colors[(bool)(charBitmap & 0x02)];
        *(destptr + 5) = colors[(bool)(charBitmap & 0x01)];
        *(destptr + 6) = colors[(bool)(charBitmap & 0x08)];
        *(destptr + 7) = colors[(bool)(charBitmap & 0x04)];

        destptr += SCREENWIDTH;
        charBitmapPtr += CHARWIDTHINBYTES;
      }

    }

    dest += 8;

  }
}


// offset 0x0000 for even scan lines (bit 0 = 0), lines 0, 2, 4...
// offset 0x2000 for odd scan lines  (bit 0 = 1), lines 1, 3, 5...
void IRAM_ATTR GraphicsAdapter::drawScanline_PC_Graphics_320x200_4Colors(void * arg, uint8_t * dest, int scanLine)
{
  constexpr int WIDTH         = 320;
  constexpr int PIXELSPERBYTE = 4;
  constexpr int WIDTHINBYTES  = WIDTH / PIXELSPERBYTE;

  auto ga = (GraphicsAdapter*) arg;

  auto src = ga->m_videoBuffer + ((scanLine & 1) << 13) + WIDTHINBYTES * (scanLine >> 1);

  auto dest32 = (uint32_t*) dest;

  auto LUT32 = (uint32_t*) ga->m_rawLUT;

  for (int col = 0; col < WIDTH; col += PIXELSPERBYTE) {
    *dest32++ = LUT32[*src++];
  }
}


// offset 0x0000 for even scan lines (bit 0 = 0), lines 0, 2, 4...
// offset 0x2000 for odd scan lines  (bit 0 = 1), lines 1, 3, 5...
void IRAM_ATTR GraphicsAdapter::drawScanline_PC_Graphics_640x200_2Colors(void * arg, uint8_t * dest, int scanLine)
{
  constexpr int WIDTH         = 640;
  constexpr int PIXELSPERBYTE = 8;
  constexpr int WIDTHINBYTES  = WIDTH / PIXELSPERBYTE;

  auto ga = (GraphicsAdapter*) arg;

  auto src = ga->m_videoBuffer + ((scanLine & 1) << 13) + WIDTHINBYTES * (scanLine >> 1);

  auto dest64 = (uint64_t*) dest;

  auto LUT64 = (uint64_t*) ga->m_rawLUT;

  for (int col = 0; col < WIDTH; col += PIXELSPERBYTE) {
    *dest64++ = LUT64[*src++];
  }
}


// offset 0x0000 for lines 0, 4, 8, 12...
// offset 0x2000 for lines 1, 5, 9, 13...
// offset 0x4000 for lines 2, 6, 10, 14...
// offset 0x6000 for lines 3, 7, 11, 15...
void IRAM_ATTR GraphicsAdapter::drawScanline_PC_Graphics_HGC_720x348(void * arg, uint8_t * dest, int scanLine)
{
  constexpr int WIDTH         = 720;
  constexpr int PIXELSPERBYTE = 8;
  constexpr int WIDTHINBYTES  = WIDTH / PIXELSPERBYTE;

  auto ga = (GraphicsAdapter*) arg;

  auto src = ga->m_videoBuffer + ((scanLine & 0b11) << 13) + WIDTHINBYTES * (scanLine >> 2);

  auto dest64 = (uint64_t*) dest;

  auto LUT64 = (uint64_t*) ga->m_rawLUT;

  for (int col = 0; col < WIDTH; col += PIXELSPERBYTE)
    *dest64++ = LUT64[*src++];

  ++scanLine;
  src = ga->m_videoBuffer + ((scanLine & 0b11) << 13) + WIDTHINBYTES * (scanLine >> 2);

  for (int col = 0; col < WIDTH; col += PIXELSPERBYTE)
    *dest64++ = LUT64[*src++];
}





// Macintosh: 512x342 frame buffer, 64 bytes per line, shown from line 21 to 362 of 384 (two lines per call)
void IRAM_ATTR GraphicsAdapter::drawScanline_Mac_512x342(void * arg, uint8_t * dest, int scanLine)
{
  constexpr int WIDTHINBYTES = 512 / 8;
  constexpr int TOP          = (384 - 342) / 2;

  auto ga     = (GraphicsAdapter*) arg;
  auto LUT64  = (uint64_t*) ga->m_rawLUT;
  auto dest64 = (uint64_t*) dest;
  auto buffer = ga->m_videoBuffer;

  for (int i = 0; i < 2; ++i, ++scanLine) {
    int y = scanLine - TOP;
    if (y < 0 || y >= 342 || !buffer) {
      uint64_t black = LUT64[0xff];
      for (int col = 0; col < WIDTHINBYTES; ++col)
        *dest64++ = black;
    } else {
      auto src = buffer + y * WIDTHINBYTES;
      for (int col = 0; col < WIDTHINBYTES; ++col)
        *dest64++ = LUT64[*src++];
    }
  }
}


// ZX Spectrum: 240 lines (24 border, 192 screen, 24 border) x 320 pixels (32 border, 256 screen, 32 border), each
// Spectrum pixel doubled horizontally and vertically (two output lines per call, the second one a copy).
// Not IRAM_ATTR: the other emulators link it too and their IRAM is full. The ZX Spectrum app maps it to IRAM with a
// linker fragment (apps/Emulators/ZXSpectrum/main/linker.lf)
void GraphicsAdapter::drawScanline_ZX_Spectrum(void * arg, uint8_t * dest, int scanLine)
{
  constexpr int BORDER_LINES = (GraphicsAdapter::ZXSpectrumLines - 192) / 2;
  constexpr int LINE_WORDS   = 640 / 8;

  auto ga     = (GraphicsAdapter*) arg;
  auto colors = (uint64_t const *) ga->m_rawLUT;
  auto masks  = colors + 16;
  auto dest64 = (uint64_t*) dest;
  auto screen = ga->m_videoBuffer;
  auto border = ga->m_ZXBorder;

  int line = scanLine / 2;
  uint64_t borderColor = colors[border ? (border[line] & 7) : 0];

  int y = line - BORDER_LINES;
  if (y < 0 || y >= 192 || !screen) {
    for (int i = 0; i < LINE_WORDS; ++i)
      dest64[i] = borderColor;
  } else {
    // 32 border pixels = 64 output pixels = 8 words
    for (int i = 0; i < 8; ++i)
      dest64[i] = borderColor;
    auto d = dest64 + 8;
    auto bitmap = screen + (((y & 0xc0) << 5) | ((y & 0x07) << 8) | ((y & 0x38) << 2));
    auto attrs  = screen + 6144 + (y >> 3) * 32;
    bool flash  = ga->m_ZXFlash;
    for (int col = 0; col < 32; ++col) {
      int attr = attrs[col];
      int bright = (attr & 0x40) >> 3;
      uint64_t ink   = colors[(attr & 7) | bright];
      uint64_t paper = colors[((attr >> 3) & 7) | bright];
      if ((attr & 0x80) && flash) {
        uint64_t t = ink;
        ink = paper;
        paper = t;
      }
      int b = bitmap[col];
      uint64_t m = masks[b >> 4];
      *d++ = (ink & m) | (paper & ~m);
      m = masks[b & 15];
      *d++ = (ink & m) | (paper & ~m);
    }
    for (int i = 0; i < 8; ++i)
      d[i] = borderColor;
  }
  // second output line: the same
  for (int i = 0; i < LINE_WORDS; ++i)
    dest64[LINE_WORDS + i] = dest64[i];
}


// CHIP-8: the 128x64 screen (one byte per pixel, color index in bits 0-1) at m_C8Scale pixels per CHIP-8 pixel, inside a
// border. Two lines per call. Not IRAM_ATTR (see drawScanline_ZX_Spectrum): the CHIP-8 app maps it to IRAM with a
// linker fragment (apps/Emulators/CHIP8/main/linker.lf)
void GraphicsAdapter::drawScanline_CHIP8(void * arg, uint8_t * dest, int scanLine)
{
  auto ga     = (GraphicsAdapter*) arg;
  auto lut    = ga->m_rawLUT;
  auto screen = ga->m_videoBuffer;
  const int width  = ga->m_C8Width;
  const int scale  = ga->m_C8Scale;
  const int offX   = ga->m_C8OffX;
  const int offY   = ga->m_C8OffY;
  const uint8_t border = lut[4];

  int prevRow = -1;
  for (int l = 0; l < 2; ++l, ++scanLine, dest += width) {
    int y = scanLine - offY;
    int row = y >= 0 ? y / scale : -1;
    if (row < 0 || row >= 64 || !screen) {
      memset(dest, border, width);
      prevRow = -1;
      continue;
    }
    if (row == prevRow) {
      // the same CHIP-8 line
      memcpy(dest, dest - width, width);
      continue;
    }
    prevRow = row;
    int x = 0;
    for (; x < offX; ++x)
      dest[x ^ 2] = border;
    auto src = screen + row * 128;
    if (scale == 5) {
      for (int px = 0; px < 128; ++px) {
        uint8_t c = lut[src[px] & 3];
        dest[(x    ) ^ 2] = c;
        dest[(x + 1) ^ 2] = c;
        dest[(x + 2) ^ 2] = c;
        dest[(x + 3) ^ 2] = c;
        dest[(x + 4) ^ 2] = c;
        x += 5;
      }
    } else {
      for (int px = 0; px < 128; ++px) {
        uint8_t c = lut[src[px] & 3];
        for (int k = 0; k < scale; ++k, ++x)
          dest[x ^ 2] = c;
      }
    }
    for (; x < width; ++x)
      dest[x ^ 2] = border;
  }
}


// TMS9918: 240 lines (24 border, 192 active, 24 border) x 320 pixels (32 border, 256 active, 32 border), each pixel
// doubled horizontally and vertically (two output lines per call, the second one a copy). The chip draws the line
// (TMS9918::renderLine()) as color indices, converted here to pairs of raw pixels.
// Not IRAM_ATTR (see drawScanline_ZX_Spectrum): the MSX app maps it and TMS9918::renderLine() to IRAM with a linker
// fragment (apps/Emulators/MSX/main/linker.lf)
void GraphicsAdapter::drawScanline_TMS9918(void * arg, uint8_t * dest, int scanLine)
{
  constexpr int BORDER_LINES = (GraphicsAdapter::TMS9918Lines - TMS9918::Height) / 2;
  constexpr int LINE_WORDS   = 640 / 4;      // 32 bit words of an output line
  constexpr int BORDER_WORDS = 32 * 2 / 4;   // 32 doubled pixels

  auto ga     = (GraphicsAdapter*) arg;
  auto colors = (uint16_t const *) ga->m_rawLUT;
  auto dest32 = (uint32_t*) dest;
  auto vdp    = ga->m_TMS;

  int line = scanLine / 2;
  int y    = line - BORDER_LINES;

  uint32_t border = colors[vdp ? vdp->backdropColor() : 0];
  border |= border << 16;

  if (y < 0 || y >= TMS9918::Height || !vdp) {
    for (int i = 0; i < LINE_WORDS; ++i)
      dest32[i] = border;
  } else {
    uint8_t pixels[TMS9918::Width];
    vdp->renderLine(y, pixels);
    for (int i = 0; i < BORDER_WORDS; ++i)
      dest32[i] = border;
    // two doubled pixels per word: pixel x at byte x ^ 2, so the left one goes in the high half
    auto d = dest32 + BORDER_WORDS;
    for (int x = 0; x < TMS9918::Width; x += 2)
      *d++ = colors[pixels[x + 1]] | (colors[pixels[x]] << 16);
    for (int i = 0; i < BORDER_WORDS; ++i)
      d[i] = border;
  }
  // second output line: the same
  memcpy(dest32 + LINE_WORDS, dest32, LINE_WORDS * 4);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Amstrad CPC: the lines captured by AmstradCPCVideo, each one shown twice. A byte of video memory is eight dots: two
// words of raw pixels, taken from a table of 16 words (four dots) that depends on the mode and on the colors of the line.
// Not IRAM_ATTR (see drawScanline_ZX_Spectrum): the app maps it to IRAM with a linker fragment
void GraphicsAdapter::drawScanline_AmstradCPC(void * arg, uint8_t * dest, int scanLine)
{
  auto ga         = (GraphicsAdapter*) arg;
  auto raw        = (uint32_t const *) ga->m_rawLUT;
  auto dest32     = (uint32_t*) dest;
  const int WORDS = ga->m_CPCColumns * 4;     // 32 bit words of an output line

  if (scanLine == 0) {
    auto video     = ga->m_CPCVideo;
    ga->m_CPCFrame = video ? video->frame() : nullptr;
  }

  auto frame = ga->m_CPCFrame;
  int  row   = (scanLine - ga->m_CPCTop) >> 1;
  if (row < 0 || row >= AmstradCPCVideo::Lines || !frame) {
    uint32_t black = raw[AmstradCPCVideo::Black * 2];
    for (int i = 0; i < WORDS * 2; ++i)
      dest32[i] = black;
    return;
  }

  auto & line = frame->line[row];
  const int mode     = line.mode & 3;
  const int pens     = mode == 0 ? 16 : mode == 2 ? 2 : 4;
  const bool dark    = ga->m_CPCScanLines && ga->m_CPCSharpLines;
  const bool dither  = !dark && ga->m_CPCMonitor == AmstradCPCMonitor::Green;   // the two lines are different

  uint32_t ink[16][2];
  uint32_t border[2];
  uint32_t lut[16][2];
  for (int i = 0; i < pens; ++i) {
    auto r = raw + line.ink[i] * 2;
    ink[i][0] = r[0];
    ink[i][1] = r[1];
  }
  border[0] = raw[line.ink[AmstradCPCVideo::BorderPen] * 2];
  border[1] = raw[line.ink[AmstradCPCVideo::BorderPen] * 2 + 1];

  // pixel x is at byte x ^ 2: the left half of a word is the high one
  auto setupLines = [&]() __attribute__((always_inline)) {
    if (mode == 1) {
      for (int i = 0; i < 16; ++i) {
        auto l = ink[i >> 2], r = ink[i & 3];
        lut[i][0] = (l[0] & 0xffff0000) | (r[0] & 0x0000ffff);
        lut[i][1] = (l[1] & 0xffff0000) | (r[1] & 0x0000ffff);
      }
    } else if (mode == 2) {
      for (int i = 0; i < 16; ++i) {
        uint32_t mask = ((i & 8) ? 0x00ff0000 : 0) | ((i & 4) ? 0xff000000 : 0) | ((i & 2) ? 0x000000ff : 0) | ((i & 1) ? 0x0000ff00 : 0);
        lut[i][0] = (ink[1][0] & mask) | (ink[0][0] & ~mask);
        lut[i][1] = (ink[1][1] & mask) | (ink[0][1] & ~mask);
      }
    } else {
      for (int i = 0; i < pens; ++i) {
        lut[i][0] = ink[i][0];
        lut[i][1] = ink[i][1];
      }
    }
  };
  setupLines();

  auto dots   = ga->m_rawLUT + 33 * 8 + mode * 256;
  auto data   = frame->data[row];
  auto event  = frame->event + line.firstEvent;
  auto events = event + line.eventCount;
  auto last   = frame->event + AmstradCPCVideo::MaxEvents;
  if (events > last)
    events = last;

  int column = 0;
  const int first = ga->m_CPCColumn;
  const int end   = first + ga->m_CPCColumns;
  auto d1 = dest32;
  auto d2 = dest32 + WORDS;

  while (column < end) {
    // the colors that change here, and the characters up to the next change
    bool changed = false;
    while (event < events && event->column <= column) {
      auto r = raw + event->color * 2;
      if (event->pen == AmstradCPCVideo::BorderPen) {
        border[0] = r[0];
        border[1] = r[1];
      } else if (event->pen < pens) {
        ink[event->pen][0] = r[0];
        ink[event->pen][1] = r[1];
        changed = true;
      }
      ++event;
    }
    if (changed)
      setupLines();
    int stop = event < events && event->column < end ? event->column : end;
    if (column < first)
      column = first < stop ? first : stop;

    while (column < stop) {
      // a run of characters of the same kind (video memory or border)
      uint32_t bits = line.shown[column >> 5] >> (column & 31);
      int  limit    = (column | 31) + 1;
      if (limit > stop)
        limit = stop;
      if (bits & 1) {
        do {
          uint32_t v = data[column];
          int a = dots[v & 0xff];
          int b = dots[v >> 8];
          d1[0] = lut[a >> 4][0];
          d1[1] = lut[a & 15][0];
          d1[2] = lut[b >> 4][0];
          d1[3] = lut[b & 15][0];
          d1 += 4;
          if (dither) {
            d2[0] = lut[a >> 4][1];
            d2[1] = lut[a & 15][1];
            d2[2] = lut[b >> 4][1];
            d2[3] = lut[b & 15][1];
            d2 += 4;
          }
          bits >>= 1;
          ++column;
        } while (column < limit && (bits & 1));
      } else {
        do {
          d1[0] = d1[1] = d1[2] = d1[3] = border[0];
          d1 += 4;
          if (dither) {
            d2[0] = d2[1] = d2[2] = d2[3] = border[1];
            d2 += 4;
          }
          bits >>= 1;
          ++column;
        } while (column < limit && !(bits & 1));
      }
    }
  }

  // second output line: darker (each color component not zero is decreased by one level) or the same
  if (dark) {
    auto second = dest32 + WORDS;
    for (int i = 0; i < WORDS; ++i) {
      uint32_t p = dest32[i];
      second[i] = p - ((p | (p >> 1)) & 0x15151515);
    }
  } else if (!dither)
    memcpy(dest32 + WORDS, dest32, WORDS * 4);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Atari ST: 640x400 (two lines per call). The planes are interleaved: a group of 16 pixels is a word for each plane.
// Not IRAM_ATTR (see drawScanline_ZX_Spectrum): the app maps it to IRAM with a linker fragment
void GraphicsAdapter::drawScanline_AtariST(void * arg, uint8_t * dest, int scanLine)
{
  constexpr int LINE_WORDS = 640 / 4;     // 32 bit words of an output line

  auto ga     = (GraphicsAdapter*) arg;
  auto frame  = ga->m_STFrame;
  auto d1     = (uint32_t*) dest;

  if (!frame) {
    memset(dest, ga->m_VGADCtrl.createBlankRawPixel(), LINE_WORDS * 4 * 2);
    return;
  }

  int  row     = scanLine / 2;
  auto palette = frame->palette[row];
  auto src     = frame->data + row * 160;

  if (frame->resolution[row] == 2) {
    // two different lines, one bit per pixel. Bit 0 of the first color register: 1 = black on white
    auto mono    = (uint64_t const *) (ga->m_rawLUT + 512 * 2 + 256 * 4);
    auto dest64  = (uint64_t *) dest;
    uint8_t flip = (palette[0] & 1) ? 0 : 0xff;
    for (int i = 0; i < 160; ++i)
      *dest64++ = mono[*src++ ^ flip];
    return;
  }

  auto colorLUT = (uint16_t const *) ga->m_rawLUT;
  auto spread   = (uint32_t const *) (colorLUT + 512);
  auto d2       = d1 + LINE_WORDS;

  uint32_t color[16];
  for (int i = 0; i < 16; ++i) {
    int c = palette[i];
    color[i] = colorLUT[((c >> 2) & 0x1c0) | ((c >> 1) & 0x38) | (c & 7)];
  }

  if (frame->resolution[row] == 0) {
    // a pixel is 2x2, the pair of the second line is swapped. The left pixel goes in the high half (byte x ^ 2)
    for (int group = 0; group < 20; ++group, src += 8) {
      for (int half = 0; half < 2; ++half) {
        uint32_t v = spread[src[half]] | (spread[src[half + 2]] << 1) | (spread[src[half + 4]] << 2) | (spread[src[half + 6]] << 3);
        for (int i = 0; i < 4; ++i) {
          uint32_t w = (color[v & 15] << 16) | color[(v >> 4) & 15];
          v >>= 8;
          *d1++ = w;
          *d2++ = ((w & 0x00ff00ff) << 8) | ((w >> 8) & 0x00ff00ff);
        }
      }
    }
  } else {
    // medium resolution: a pixel is 1x2
    for (int group = 0; group < 40; ++group, src += 4) {
      for (int half = 0; half < 2; ++half) {
        uint32_t v = spread[src[half]] | (spread[src[half + 2]] << 1);
        for (int i = 0; i < 2; ++i) {
          uint32_t p01 = color[v & 3] | (color[(v >> 4) & 3] << 16);
          uint32_t p23 = color[(v >> 8) & 3] | (color[(v >> 12) & 3] << 16);
          v >>= 16;
          // first line: low bytes of the pairs, second line: high bytes. Order of the pixels: 2 3 0 1
          uint32_t a01 = (p01 & 0xff) | ((p01 >> 8) & 0xff00);
          uint32_t a23 = (p23 & 0xff) | ((p23 >> 8) & 0xff00);
          uint32_t b01 = ((p01 >> 8) & 0xff) | ((p01 >> 16) & 0xff00);
          uint32_t b23 = ((p23 >> 8) & 0xff) | ((p23 >> 16) & 0xff00);
          *d1++ = a23 | (a01 << 16);
          *d2++ = b23 | (b01 << 16);
        }
      }
    }
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Apple II: 192 lines of 640 dots, each line shown twice. Four dots at a time are converted to raw pixels: a word of
// the signal gives eight output words.
// Not IRAM_ATTR (see drawScanline_ZX_Spectrum): the app maps it to IRAM with a linker fragment
void GraphicsAdapter::drawScanline_AppleII(void * arg, uint8_t * dest, int scanLine)
{
  auto ga     = (GraphicsAdapter*) arg;
  auto screen = ga->m_A2Screen;
#if FABGL_HAS_VGA
  constexpr int FIRST_WORD = 0;
  constexpr int WORDS      = 20;
  constexpr int TOP        = 48;
#else
  const bool full       = screen == AppleIIScreen::Vintage;
  const int  FIRST_WORD = full ? 0 : 1;
  const int  WORDS      = full ? 20 : 18;
  const int  TOP        = full ? 48 : 0;
#endif
  const int LINE_WORDS = WORDS * 32 / 4;   // 32 bit words of an output line

  auto colors = (uint32_t const *) ga->m_rawLUT;
  auto mono   = colors + 2048;
  auto dest32 = (uint32_t*) dest;
  auto src    = ga->m_A2Lines;
  int  line   = (scanLine - TOP) >> 1;
  auto frame  = screen == AppleIIScreen::Vintage ? ga->m_A2Frame : nullptr;

  // frame of the monitor: fills the pixels x0..x1-1 of a line (pixel x at byte x ^ 2)
  auto fill = [](uint32_t * row, int x0, int x1, uint32_t value) __attribute__((always_inline)) {
    auto bytes = (uint8_t *) row;
    for (; x0 < x1 && (x0 & 3); ++x0)
      bytes[x0 ^ 2] = value >> ((x0 & 1) * 8);
    auto words = row + (x0 >> 2);
    for (int n = (x1 - x0) >> 2; n > 0; --n) {
      *words++ = value;
      x0 += 4;
    }
    for (; x0 < x1; ++x0)
      bytes[x0 ^ 2] = value >> ((x0 & 1) * 8);
  };

  if (frame && (line < 0 || line >= 192)) {
    // above and below the picture
    for (int i = 0; i < 2; ++i) {
      int  y    = scanLine + i;
      auto row  = dest32 + i * LINE_WORDS;
      int  edge = y < 240 ? y : 479 - y;     // the sides meet the top and the bottom along the diagonals
      auto w    = frame + edge * 2;
      auto raw  = ga->m_A2FrameRaw;
      int  odd  = y & 1;
      int  hole  = 320 - w[0];
      int  glass = 320 - w[1];
      int  side  = edge < hole ? edge : hole;
      auto face  = raw[y < 240 ? 0 : 1][odd];
      // every pixel is written once: this is the longest call of the interrupt
      fill(row, 0, side, raw[2][odd]);
      fill(row, side, hole, face);
      fill(row, hole, glass, raw[3][odd]);
      fill(row, glass, 640 - glass, mono[0]);
      fill(row, 640 - glass, 640 - hole, raw[3][odd]);
      fill(row, 640 - hole, 640 - side, face);
      fill(row, 640 - side, 640, raw[2][odd]);
    }
    return;
  }

  if (line < 0 || line >= 192 || !src) {
    uint32_t black = mono[0];
    for (int i = 0; i < LINE_WORDS * 2; ++i)
      dest32[i] = black;
    return;
  }

  int flags = ga->m_A2Flags[line];
  if (ga->m_A2Monitor == AppleIIMonitor::Color)
    flags &= 1;
  src += line * 20 + FIRST_WORD;
  auto d = dest32;

  if (flags || ga->m_A2Monitor >= AppleIIMonitor::White) {
    for (int i = 0; i < WORDS; ++i) {
      uint32_t w = *src++;
      d[0] = mono[w & 15];
      d[1] = mono[(w >> 4) & 15];
      d[2] = mono[(w >> 8) & 15];
      d[3] = mono[(w >> 12) & 15];
      d[4] = mono[(w >> 16) & 15];
      d[5] = mono[(w >> 20) & 15];
      d[6] = mono[(w >> 24) & 15];
      d[7] = mono[w >> 28];
      d += 8;
    }
  } else {
    uint32_t w = *src++, prev = 0;     // nothing is drawn in the first and in the last 32 dots
    for (int i = 0; i < WORDS; ++i) {
      uint32_t next = i < WORDS - 1 ? *src++ : 0;
      d[0] = colors[((w << 4) | prev) & 0x7ff];
      d[1] = colors[w & 0x7ff];
      d[2] = colors[(w >> 4) & 0x7ff];
      d[3] = colors[(w >> 8) & 0x7ff];
      d[4] = colors[(w >> 12) & 0x7ff];
      d[5] = colors[(w >> 16) & 0x7ff];
      d[6] = colors[(w >> 20) & 0x7ff];
      d[7] = colors[((w >> 24) | (next << 8)) & 0x7ff];
      prev = w >> 28;
      w    = next;
      d += 8;
    }
  }

  // second output line: the same, or darker (each color component not zero is decreased by one level)
  if (screen != AppleIIScreen::Clean && ga->m_A2ScanLines) {
    auto second = dest32 + LINE_WORDS;
    for (int i = 0; i < LINE_WORDS; ++i) {
      uint32_t p = dest32[i];
      second[i] = p - ((p | (p >> 1)) & 0x15151515);
    }
  } else
    memcpy(dest32 + LINE_WORDS, dest32, LINE_WORDS * 4);

  if (frame) {
    // the sides of the frame
    for (int i = 0; i < 2; ++i) {
      int  y   = scanLine + i;
      auto row = dest32 + i * LINE_WORDS;
      auto w   = frame + (y < 240 ? y : 479 - y) * 2;
      auto raw = ga->m_A2FrameRaw;
      int  odd = y & 1;
      fill(row, 0, 320 - w[0], raw[2][odd]);
      fill(row, 320 - w[0], 320 - w[1], raw[3][odd]);
      fill(row, 320 + w[1], 320 + w[0], raw[3][odd]);
      fill(row, 320 + w[0], 640, raw[2][odd]);
    }
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// VGA
//
// Video memory: 64K addresses, each one holds a byte of the four planes (a 32 bit word, plane N in bits 8N..8N+7).
// The CPU address (inside the memory window) is mapped to an address as the CRTC scans it, so the display reads
// "address = CRTC counter" in every mode:
//   - planar (EGA/VGA 16 colors, 640x200x2)   : address = CPU address
//   - odd/even (text, 320x200x4)               : address = CPU address / 2, plane = bit 0 of the CPU address
//   - chain 4 (320x200x256)                    : address = CPU address / 4, plane = bits 0-1 of the CPU address
// The unchained 256 color modes ("mode X") use the planar mapping: pixel x of a row is plane x & 3, address x / 4,
// the same place where chain 4 puts it.


enum VGAKind {
  VGAKind_Off,
  VGAKind_Text,
  VGAKind_Planar,     // 16 colors (or less, see color plane enable)
  VGAKind_CGA4,       // 2 bits per pixel, plane 0 and 1 interleaved (320x200x4)
  VGAKind_256,        // 8 bits per pixel
};


// plane byte -> the 8 pixels as nibbles (bit 0 of each nibble), in output order: pixel j goes to nibble j ^ 2
static uint32_t s_VGASpread[256];

// glyph row -> 8 pixels mask (0xff = foreground), in output order (two words)
static uint32_t s_VGAGlyphMask[256][2];

// glyph row -> 16 bits, each bit doubled (40 columns text)
static uint16_t s_VGAGlyphDouble[256];


static uint32_t VGAExpandPlanes(int mask)
{
  return (mask & 1 ? 0x000000ff : 0) | (mask & 2 ? 0x0000ff00 : 0) | (mask & 4 ? 0x00ff0000 : 0) | (mask & 8 ? 0xff000000 : 0);
}


void GraphicsAdapter::VGAInit(void * externalMemory, int reserveInternalRAM)
{
  m_VGAExtMem     = (uint32_t *) externalMemory;
  m_VGAReserveRAM = reserveInternalRAM;
  for (int i = 0; i < 16; ++i) {
    m_VGAPage[i]         = m_VGAExtMem + i * 4096;
    m_VGAPageInternal[i] = false;
  }

  if (!m_VGARaw256) {
    m_VGARaw256 = (uint8_t *)  heap_caps_malloc(256, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    m_VGARaw16  = (uint8_t *)  heap_caps_malloc(16, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    m_VGAPair   = (uint16_t *) heap_caps_malloc(256 * sizeof(uint16_t), MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    m_VGADouble = (uint16_t *) heap_caps_malloc(256 * sizeof(uint16_t), MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    m_VGATextColors = (uint32_t *) heap_caps_malloc(512 * sizeof(uint32_t), MALLOC_CAP_32BIT | MALLOC_CAP_INTERNAL);
  }

  for (int b = 0; b < 256; ++b) {
    uint32_t spread = 0;
    uint32_t mask[2] = { 0, 0 };
    uint16_t dbl = 0;
    for (int j = 0; j < 8; ++j) {
      if (b & (0x80 >> j)) {
        int pos = j ^ 2;
        spread |= 1 << (4 * pos);
        mask[pos >> 2] |= 0xff << (8 * (pos & 3));
        dbl |= 0xc000 >> (2 * j);
      }
    }
    s_VGASpread[b]       = spread;
    s_VGAGlyphMask[b][0] = mask[0];
    s_VGAGlyphMask[b][1] = mask[1];
    s_VGAGlyphDouble[b]  = dbl;
  }

  memset(m_VGAExtMem, 0, 4 * 65536);
  m_VGAStartTime = esp_timer_get_time();

  VGAReset();
}


int GraphicsAdapter::VGAInternalPages()
{
  int count = 0;
  for (int i = 0; i < 16; ++i)
    count += m_VGAPageInternal[i];
  return count;
}


// toInternal = true : moves pages (starting from page 0) to internal RAM, as long as there is enough RAM
// toInternal = false: moves all pages to the external memory, freeing internal RAM
// Must be called with the display stopped
void GraphicsAdapter::VGASwapPages(bool toInternal)
{
  if (!m_VGAExtMem)
    return;
  constexpr int PAGESIZE = 4096 * sizeof(uint32_t);
  #if FABGL_HAS_VGA
  int reserve = m_VGAReserveRAM;
  #else
  int reserve = m_VGAReserveRAM + ScanlineView::INTERNAL_RAM_NEEDED;   // buffers of the view, allocated later
  #endif
  for (int i = 0; i < 16; ++i) {
    uint32_t * extPage = m_VGAExtMem + i * 4096;
    if (toInternal && !m_VGAPageInternal[i]) {
      if ((int)heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) < reserve + PAGESIZE ||
          heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) < PAGESIZE)
        break;
      auto page = (uint32_t *) heap_caps_malloc(PAGESIZE, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      if (!page)
        break;
      memcpy(page, extPage, PAGESIZE);
      m_VGAPage[i]         = page;
      m_VGAPageInternal[i] = true;
    } else if (!toInternal && m_VGAPageInternal[i]) {
      memcpy(extPage, m_VGAPage[i], PAGESIZE);
      heap_caps_free(m_VGAPage[i]);
      m_VGAPage[i]         = extPage;
      m_VGAPageInternal[i] = false;
    }
  }
}


void GraphicsAdapter::VGAReset()
{
  memset(&m_VGA, 0, sizeof(m_VGA));
  m_VGA.misc    = 0x67;       // color, 28 MHz (720 dots)
  m_VGA.dacMask = 0xff;
  m_VGA.attrIndex = 0x20;
  VGAUpdateAccess();
  VGAUpdateDisplay();
  VGAUpdatePalette();
}


void GraphicsAdapter::VGAWritePlanes(uint32_t offset, uint32_t value, uint32_t mask)
{
  uint32_t * p = VGAWordPtr(offset);
  *p = (*p & ~mask) | (value & mask);
  ASM_MEMW
}


void GraphicsAdapter::VGAUpdateAccess()
{
  auto & a = m_VGAAcc;
  auto & r = m_VGA;
  switch ((r.gc[6] >> 2) & 3) {
    case 0:  a.base = 0xa0000; a.size = 0x20000; break;
    case 1:  a.base = 0xa0000; a.size = 0x10000; break;
    case 2:  a.base = 0xb0000; a.size = 0x08000; break;
    default: a.base = 0xb8000; a.size = 0x08000; break;
  }
  if (r.seq[4] & 0x08)
    a.mode = 2;                         // chain 4
  else if ((r.seq[4] & 0x04) == 0)
    a.mode = 1;                         // odd/even
  else
    a.mode = 0;                         // planar
  a.writeMode       = r.gc[5] & 3;
  a.readMode        = (r.gc[5] >> 3) & 1;
  a.readMap         = r.gc[4] & 3;
  a.rotate          = r.gc[3] & 7;
  a.logicOp         = (r.gc[3] >> 3) & 3;
  a.mapMask         = r.seq[2] & 0x0f;
  a.mapMask32       = VGAExpandPlanes(a.mapMask);
  a.setReset32      = VGAExpandPlanes(r.gc[0]);
  a.enableSR32      = VGAExpandPlanes(r.gc[1]);
  a.colorCompare32  = VGAExpandPlanes(r.gc[2]);
  a.colorDontCare32 = VGAExpandPlanes(r.gc[7]);
  a.bitMask32       = r.gc[8] * 0x01010101;
}


void GraphicsAdapter::VGAUpdateDisplay()
{
  auto & r = m_VGA;
  VGADisplay d = m_VGADisp;

  if ((r.attr[0x10] & 0x01) == 0)
    d.kind = VGAKind_Text;
  else if (r.gc[5] & 0x40)
    d.kind = VGAKind_256;
  else if (r.gc[5] & 0x20)
    d.kind = VGAKind_CGA4;
  else
    d.kind = VGAKind_Planar;
  // screen off (sequencer) or palette being programmed (attribute controller, palette address source = 0)
  if ((r.seq[1] & 0x20) || (r.attrIndex & 0x20) == 0)
    d.kind = VGAKind_Off;

  d.halfDot    = r.seq[1] & 0x08;
  d.blink      = r.attr[0x10] & 0x08;
  d.charHeight = (r.crtc[9] & 0x1f) + 1;
  d.doubleScan = r.crtc[9] & 0x80;

  int pxPerUnit = d.halfDot ? 16 : 8;
  int units = r.crtc[1] + 1;
  if (units * pxPerUnit > 640)
    units = 640 / pxPerUnit;
  d.units = units;
  d.left  = ((640 - units * pxPerUnit) / 2) & ~3;

  int lines = (r.crtc[0x12] | ((r.crtc[7] & 0x02) << 7) | ((r.crtc[7] & 0x40) << 3)) + 1;
  if (lines > 480)
    lines = 480;
  d.lines = lines;
  d.top   = (480 - lines) / 2;

  d.lineCompare = r.crtc[0x18] | ((r.crtc[7] & 0x10) << 4) | ((r.crtc[9] & 0x40) << 3);
  d.start       = (r.crtc[0x0c] << 8) | r.crtc[0x0d];
  d.stride      = r.crtc[0x13] * 2;

  // the memory address is the counter shifted by 0 (byte mode), 1 (word mode) or 2 (double word mode), and the
  // memory mapping above already divides by the same amount: CMS and HRS replace the counter bits 13 and 14 - shift
  int shift = (r.crtc[0x14] & 0x40) ? 2 : ((r.crtc[0x17] & 0x40) ? 0 : 1);
  d.cmsMask = (r.crtc[0x17] & 0x01) ? 0 : (1 << (13 - shift));
  d.hrsMask = (r.crtc[0x17] & 0x02) ? 0 : (1 << (14 - shift));

  d.cursorPos     = (r.crtc[0x0e] << 8) | r.crtc[0x0f];
  d.cursorStart   = r.crtc[0x0a] & 0x1f;
  d.cursorEnd     = r.crtc[0x0b] & 0x1f;
  d.cursorEnabled = (r.crtc[0x0a] & 0x20) == 0;

  int mapA = ((r.seq[3] >> 2) & 3) | ((r.seq[3] >> 3) & 4);
  int mapB = (r.seq[3] & 3) | ((r.seq[3] >> 2) & 4);
  d.fontA = ((mapA & 3) << 14) | ((mapA & 4) << 11);
  d.fontB = ((mapB & 3) << 14) | ((mapB & 4) << 11);

  d.planeMask32 = (r.attr[0x12] & 0x0f) * 0x11111111;

  m_VGADisp = d;

  #if !FABGL_HAS_VGA
  // TFT: only the part of the 640x480 output that contains the picture is scaled to the display
  if (d.kind != VGAKind_Off && m_emulation == Emulation::PC_VGA)
    m_VGADCtrl.setActiveArea(d.left, d.top, d.units * pxPerUnit, d.lines);
  #endif
}


uint8_t GraphicsAdapter::VGARawColor(int dacIndex)
{
  auto c = m_VGA.dac[dacIndex & m_VGA.dacMask];
  // 6 bits to 2 bits, rounded
  return m_VGADCtrl.createRawPixel(RGB222((c[0] * 3 + 31) / 63, (c[1] * 3 + 31) / 63, (c[2] * 3 + 31) / 63));
}


// attribute palette and DAC -> lookup tables
void GraphicsAdapter::VGAUpdatePalette()
{
  if (!m_VGARaw256)
    return;
  auto & r = m_VGA;
  for (int i = 0; i < 256; ++i) {
    m_VGARaw256[i] = VGARawColor(i);
    m_VGADouble[i] = m_VGARaw256[i] * 0x0101;
  }
  for (int i = 0; i < 16; ++i) {
    int idx = r.attr[i] & 0x3f;
    if (r.attr[0x10] & 0x80)
      idx = (idx & 0x0f) | ((r.attr[0x14] & 0x03) << 4);
    idx |= (r.attr[0x14] & 0x0c) << 4;
    m_VGARaw16[i] = m_VGARaw256[idx];
  }
  for (int i = 0; i < 256; ++i)
    m_VGAPair[i] = m_VGARaw16[i & 0x0f] | (m_VGARaw16[i >> 4] << 8);
  VGAUpdateTextColors();
}


// text attribute -> colors (background, foreground XOR background, four raw pixels each), depends on the palette and
// on the blink bit (attribute bit 7 = blink or background intensity)
void GraphicsAdapter::VGAUpdateTextColors()
{
  if (!m_VGATextColors)
    return;
  const bool blink = m_VGA.attr[0x10] & 0x08;
  for (int at = 0; at < 256; ++at) {
    int bgi = blink ? ((at >> 4) & 7) : (at >> 4);
    uint32_t bg = m_VGARaw16[bgi] * 0x01010101;
    uint32_t fg = m_VGARaw16[at & 0x0f] * 0x01010101;
    m_VGATextColors[at * 2]     = bg;
    m_VGATextColors[at * 2 + 1] = fg ^ bg;
  }
}


// a DAC entry changed: update only what depends on it
void GraphicsAdapter::VGAUpdateDACEntry(int index)
{
  if (!m_VGARaw256)
    return;
  if (m_VGA.dacMask != 0xff) {
    VGAUpdatePalette();
    return;
  }
  m_VGARaw256[index] = VGARawColor(index);
  m_VGADouble[index] = m_VGARaw256[index] * 0x0101;
  auto & r = m_VGA;
  bool changed = false;
  for (int i = 0; i < 16; ++i) {
    int idx = r.attr[i] & 0x3f;
    if (r.attr[0x10] & 0x80)
      idx = (idx & 0x0f) | ((r.attr[0x14] & 0x03) << 4);
    idx |= (r.attr[0x14] & 0x0c) << 4;
    if (idx == index) {
      m_VGARaw16[i] = m_VGARaw256[idx];
      changed = true;
    }
  }
  if (changed) {
    for (int i = 0; i < 256; ++i)
      m_VGAPair[i] = m_VGARaw16[i & 0x0f] | (m_VGARaw16[i >> 4] << 8);
    VGAUpdateTextColors();
  }
}


void GraphicsAdapter::VGAWritePort(int port, uint8_t value)
{
  auto & r = m_VGA;

  // CRTC and status are at 3Bx (monochrome) or 3Dx (color), selected by the misc output register
  if ((port & 0xfff0) == 0x3b0 && (r.misc & 1))
    return;
  if ((port & 0xfff0) == 0x3d0 && !(r.misc & 1))
    return;

  switch (port) {

    // attribute controller, index or data
    case 0x3c0:
      if (!r.attrFlipFlop) {
        r.attrIndex = value & 0x3f;
        VGAUpdateDisplay();   // bit 5: palette address source (screen on/off)
      } else {
        int idx = r.attrIndex & 0x1f;
        if (idx < 0x15) {
          r.attr[idx] = value;
          if (idx < 0x10 || idx == 0x10 || idx == 0x14)
            VGAUpdatePalette();
          if (idx >= 0x10)
            VGAUpdateDisplay();
        }
      }
      r.attrFlipFlop = !r.attrFlipFlop;
      break;

    // misc output
    case 0x3c2:
      r.misc = value;
      break;

    // sequencer
    case 0x3c4:
      r.seqIndex = value;
      break;
    case 0x3c5:
      if (r.seqIndex < 5) {
        r.seq[r.seqIndex] = value;
        VGAUpdateAccess();
        VGAUpdateDisplay();
      }
      break;

    // DAC
    case 0x3c6:
      r.dacMask = value;
      VGAUpdatePalette();
      break;
    case 0x3c7:
      r.dacReadIndex = value;
      r.dacComponent = 0;
      r.dacState     = 3;
      break;
    case 0x3c8:
      r.dacWriteIndex = value;
      r.dacComponent  = 0;
      r.dacState      = 0;
      break;
    case 0x3c9:
      r.dacTemp[r.dacComponent++] = value & 0x3f;
      if (r.dacComponent == 3) {
        r.dacComponent = 0;
        memcpy(r.dac[r.dacWriteIndex], r.dacTemp, 3);
        VGAUpdateDACEntry(r.dacWriteIndex);
        ++r.dacWriteIndex;
      }
      break;

    // graphics controller
    case 0x3ce:
      r.gcIndex = value;
      break;
    case 0x3cf:
      if (r.gcIndex < 9) {
        r.gc[r.gcIndex] = value;
        VGAUpdateAccess();
        if (r.gcIndex == 5 || r.gcIndex == 6)
          VGAUpdateDisplay();
      }
      break;

    // CRTC
    case 0x3b4:
    case 0x3d4:
      r.crtcIndex = value;
      break;
    case 0x3b5:
    case 0x3d5:
    {
      int idx = r.crtcIndex & 0x1f;
      if (idx > 0x18)
        break;
      // registers 0..7 are protected by bit 7 of register 0x11 (except the line compare bit of register 7)
      if (idx <= 7 && (r.crtc[0x11] & 0x80)) {
        if (idx == 7)
          r.crtc[7] = (r.crtc[7] & ~0x10) | (value & 0x10);
      } else
        r.crtc[idx] = value;
      VGAUpdateDisplay();
      break;
    }

    // feature control
    case 0x3ba:
    case 0x3da:
      r.featureCtrl = value;
      break;

    default:
      break;
  }
}


uint8_t GraphicsAdapter::VGAReadPort(int port)
{
  auto & r = m_VGA;

  if ((port & 0xfff0) == 0x3b0 && (r.misc & 1))
    return 0xff;
  if ((port & 0xfff0) == 0x3d0 && !(r.misc & 1))
    return 0xff;

  switch (port) {

    case 0x3c0:
      return r.attrIndex;

    case 0x3c1:
      return r.attr[r.attrIndex & 0x1f];

    // input status 0
    case 0x3c2:
      return 0x00;

    // VGA enable
    case 0x3c3:
      return 0x01;

    case 0x3c4:
      return r.seqIndex;
    case 0x3c5:
      return r.seqIndex < 5 ? r.seq[r.seqIndex] : 0xff;

    case 0x3c6:
      return r.dacMask;
    case 0x3c7:
      return r.dacState;
    case 0x3c8:
      return r.dacWriteIndex;
    case 0x3c9:
    {
      uint8_t v = r.dac[r.dacReadIndex][r.dacComponent++];
      if (r.dacComponent == 3) {
        r.dacComponent = 0;
        ++r.dacReadIndex;
      }
      return v;
    }

    case 0x3ca:
      return r.featureCtrl;

    case 0x3cc:
      return r.misc;

    case 0x3ce:
      return r.gcIndex;
    case 0x3cf:
      return r.gcIndex < 9 ? r.gc[r.gcIndex] : 0xff;

    case 0x3b4:
    case 0x3d4:
      return r.crtcIndex;
    case 0x3b5:
    case 0x3d5:
      return (r.crtcIndex & 0x1f) <= 0x18 ? r.crtc[r.crtcIndex & 0x1f] : 0xff;

    // input status 1: bit 3 = vertical retrace, bit 0 = display disabled (horizontal or vertical blanking).
    // Simulated from the time, with the line timing of a real VGA (31.78 us per line, 525 lines at 60 Hz for the
    // 480 line modes, 449 lines at 70 Hz for the others)
    case 0x3ba:
    case 0x3da:
    {
      r.attrFlipFlop = false;
      int totalLines = m_VGADisp.lines > 400 ? 525 : 449;
      int64_t t = (esp_timer_get_time() - m_VGAStartTime) * 100;   // 1/100 us
      int line  = (int)((t / 3178) % totalLines);
      int inLine = (int)(t % 3178);
      bool vblank = line >= m_VGADisp.lines;
      bool hblank = inLine >= 2543;     // 640 of 800 dots
      return (vblank ? 0x08 : 0x00) | (vblank || hblank ? 0x01 : 0x00);
    }

    default:
      return 0xff;
  }
}


void GraphicsAdapter::VGAWriteMemory(uint32_t address, uint8_t value)
{
  auto & a = m_VGAAcc;
  uint32_t addr = address - a.base;
  if (addr >= a.size)
    return;

  switch (a.mode) {

    // chain 4
    case 2:
    {
      int plane = addr & 3;
      if (a.mapMask & (1 << plane)) {
        auto p = (uint8_t *) VGAWordPtr(addr >> 2);
        p[plane] = value;
        ASM_MEMW
      }
      return;
    }

    // odd/even
    case 1:
    {
      uint32_t mask = a.mapMask32 & ((addr & 1) ? 0xff00ff00 : 0x00ff00ff);
      if (mask) {
        uint32_t * p = VGAWordPtr(addr >> 1);
        *p = (*p & ~mask) | ((value * 0x01010101) & mask);
        ASM_MEMW
      }
      return;
    }

    // planar
    default:
    {
      uint32_t * p = VGAWordPtr(addr);
      uint32_t latch = m_VGA.latch;
      uint32_t v;
      uint32_t bitMask = a.bitMask32;
      switch (a.writeMode) {
        case 0:
        {
          uint8_t rv = a.rotate ? (uint8_t)((value >> a.rotate) | (value << (8 - a.rotate))) : value;
          v = rv * 0x01010101;
          v = (v & ~a.enableSR32) | (a.setReset32 & a.enableSR32);
          break;
        }
        case 1:
          *p = (*p & ~a.mapMask32) | (latch & a.mapMask32);
          ASM_MEMW
          return;
        case 2:
          v = VGAExpandPlanes(value);
          break;
        default:  // 3
        {
          uint8_t rv = a.rotate ? (uint8_t)((value >> a.rotate) | (value << (8 - a.rotate))) : value;
          bitMask &= rv * 0x01010101;
          v = a.setReset32;
          break;
        }
      }
      switch (a.logicOp) {
        case 1: v &= latch; break;
        case 2: v |= latch; break;
        case 3: v ^= latch; break;
      }
      v = (v & bitMask) | (latch & ~bitMask);
      *p = (*p & ~a.mapMask32) | (v & a.mapMask32);
      ASM_MEMW
      return;
    }

  }
}


uint8_t GraphicsAdapter::VGAReadMemory(uint32_t address)
{
  auto & a = m_VGAAcc;
  uint32_t addr = address - a.base;
  if (addr >= a.size)
    return 0xff;

  switch (a.mode) {

    // chain 4
    case 2:
      m_VGA.latch = *VGAWordPtr(addr >> 2);
      return m_VGA.latch >> ((addr & 3) * 8);

    // odd/even
    case 1:
      m_VGA.latch = *VGAWordPtr(addr >> 1);
      return m_VGA.latch >> (((addr & 1) | (a.readMap & 2)) * 8);

    // planar
    default:
    {
      uint32_t latch = *VGAWordPtr(addr);
      m_VGA.latch = latch;
      if (a.readMode == 0)
        return latch >> (a.readMap * 8);
      // color compare
      uint32_t x = (latch ^ a.colorCompare32) & a.colorDontCare32;
      x |= x >> 16;
      x |= x >> 8;
      return ~x;
    }

  }
}


// renders output line y (0..479), 640 raw pixels
void IRAM_ATTR GraphicsAdapter::VGARenderLine(uint8_t * dest, int y)
{
  VGADisplay const & d = m_VGADisp;
  auto dest32 = (uint32_t *) dest;

  // black, with the sync bits of the video mode
  uint32_t blank = m_VGADCtrl.createBlankRawPixel() * 0x01010101;

  int ly = y - d.top;
  if (d.kind == VGAKind_Off || ly < 0 || ly >= d.lines) {
    for (int i = 0; i < 160; ++i)
      dest32[i] = blank;
    return;
  }

  // borders
  int leftWords = d.left >> 2;
  for (int i = 0; i < leftWords; ++i) {
    dest32[i] = blank;
    dest32[159 - i] = blank;
  }
  dest32 += leftWords;

  uint32_t addr = d.start;
  if (ly > d.lineCompare) {
    ly  -= d.lineCompare + 1;
    addr = 0;
  }
  if (d.doubleScan)
    ly >>= 1;
  int row = ly / d.charHeight;
  int rs  = ly - row * d.charHeight;
  addr += row * d.stride;
  if (d.cmsMask)
    addr = (rs & 1) ? (addr | d.cmsMask) : (addr & ~d.cmsMask);
  if (d.hrsMask)
    addr = (rs & 2) ? (addr | d.hrsMask) : (addr & ~d.hrsMask);

  const int units = d.units;

  switch (d.kind) {

    case VGAKind_Planar:
    {
      auto pair = m_VGAPair;
      const uint32_t planeMask = d.planeMask32;
      const bool halfDot = d.halfDot;
      auto raw16 = m_VGARaw16;
      // the units of a line are contiguous: walk them one page at a time
      for (int n = units; n > 0; ) {
        const int off = addr & 0xfff;
        int cnt = 4096 - off;
        if (cnt > n)
          cnt = n;
        uint32_t const * src = m_VGAPage[(addr >> 12) & 15] + off;
        addr += cnt;
        n    -= cnt;
        if (!halfDot) {
          for (uint32_t const * srcEnd = src + cnt; src != srcEnd; ++src, dest32 += 2) {
            const uint32_t w = *src;
            const uint32_t idx = (s_VGASpread[w & 0xff] | (s_VGASpread[(w >> 8) & 0xff] << 1) | (s_VGASpread[(w >> 16) & 0xff] << 2) | (s_VGASpread[w >> 24] << 3)) & planeMask;
            dest32[0] = pair[idx & 0xff] | (pair[(idx >> 8) & 0xff] << 16);
            dest32[1] = pair[(idx >> 16) & 0xff] | (pair[idx >> 24] << 16);
          }
        } else {
          for (uint32_t const * srcEnd = src + cnt; src != srcEnd; ++src, dest32 += 4) {
            const uint32_t w = *src;
            const uint32_t idx = (s_VGASpread[w & 0xff] | (s_VGASpread[(w >> 8) & 0xff] << 1) | (s_VGASpread[(w >> 16) & 0xff] << 2) | (s_VGASpread[w >> 24] << 3)) & planeMask;
            // nibble at position (j ^ 2) = pixel j: output pixels 2j, 2j + 1 go to bytes (2j) ^ 2, (2j + 1) ^ 2
            auto d8 = (uint8_t *) dest32;
            for (int j = 0; j < 8; ++j) {
              const uint8_t px = raw16[(idx >> (4 * (j ^ 2))) & 0x0f];
              d8[(2 * j) ^ 2]     = px;
              d8[(2 * j + 1) ^ 2] = px;
            }
          }
        }
      }
      break;
    }

    case VGAKind_256:
    {
      auto dbl = m_VGADouble;
      for (int u = 0; u < units; ++u, ++addr) {
        uint32_t w = *VGAWordPtr(addr & 0xffff);
        dest32[0] = dbl[(w >> 8) & 0xff] | (dbl[w & 0xff] << 16);
        dest32[1] = dbl[w >> 24] | (dbl[(w >> 16) & 0xff] << 16);
        dest32 += 2;
      }
      break;
    }

    case VGAKind_CGA4:
    {
      auto raw16 = m_VGARaw16;
      auto d8 = (uint8_t *) dest32;
      const int rep = d.halfDot ? 2 : 1;
      int x = 0;
      for (int u = 0; u < units; ++u, ++addr) {
        uint32_t w = *VGAWordPtr(addr & 0xffff);
        for (int k = 0; k < 8; ++k) {
          int b = (k < 4 ? w : (w >> 8)) & 0xff;
          uint8_t px = raw16[(b >> (6 - 2 * (k & 3))) & 3];
          for (int i = 0; i < rep; ++i, ++x)
            d8[x ^ 2] = px;
        }
      }
      break;
    }

    case VGAKind_Text:
    {
      auto colors = m_VGATextColors;
      const uint32_t frame = m_frameCounter;
      // bit 7 of the attribute: blinking characters are drawn with the background color when the blink is on
      const int blinkMask = (d.blink && (frame & 0x20)) ? 0x80 : 0x00;
      // font row: plane 2 of word fontX + ch * 32 + rs (a font block is 8192 words, aligned: two pages)
      uint32_t const * fontA[2] = { m_VGAPage[(d.fontA >> 12) & 15] + rs, m_VGAPage[((d.fontA >> 12) + 1) & 15] + rs };
      uint32_t const * fontB[2] = { m_VGAPage[(d.fontB >> 12) & 15] + rs, m_VGAPage[((d.fontB >> 12) + 1) & 15] + rs };
      const bool twoFonts = d.fontA != d.fontB;
      const bool halfDot  = d.halfDot;
      // cursor on this line? (index of its character)
      int cursorIdx = -1;
      if (d.cursorEnabled && (frame & 0x10) && rs >= d.cursorStart && rs <= d.cursorEnd) {
        int i = (d.cursorPos - addr) & 0xffff;
        if (i < units)
          cursorIdx = i;
      }
      auto lineStart = dest32;
      for (int n = units; n > 0; ) {
        const int off = addr & 0xfff;
        int cnt = 4096 - off;
        if (cnt > n)
          cnt = n;
        uint32_t const * src = m_VGAPage[(addr >> 12) & 15] + off;
        addr += cnt;
        n    -= cnt;
        for (uint32_t const * srcEnd = src + cnt; src != srcEnd; ++src) {
          const uint32_t w  = *src;
          const uint32_t ch = w & 0xff;
          const uint32_t at = (w >> 8) & 0xff;
          uint32_t const * const * font = (twoFonts && !(at & 0x08)) ? fontB : fontA;
          const uint32_t glyph = (font[ch >> 7][(ch & 0x7f) * 32] >> 16) & 0xff;
          const uint32_t bg = colors[at * 2];
          const uint32_t fb = (at & blinkMask) ? 0 : colors[at * 2 + 1];
          if (!halfDot) {
            dest32[0] = bg ^ (fb & s_VGAGlyphMask[glyph][0]);
            dest32[1] = bg ^ (fb & s_VGAGlyphMask[glyph][1]);
            dest32 += 2;
          } else {
            const uint32_t g2 = s_VGAGlyphDouble[glyph];
            dest32[0] = bg ^ (fb & s_VGAGlyphMask[g2 >> 8][0]);
            dest32[1] = bg ^ (fb & s_VGAGlyphMask[g2 >> 8][1]);
            dest32[2] = bg ^ (fb & s_VGAGlyphMask[g2 & 0xff][0]);
            dest32[3] = bg ^ (fb & s_VGAGlyphMask[g2 & 0xff][1]);
            dest32 += 4;
          }
        }
      }
      // cursor: the whole character cell row in the foreground color
      if (cursorIdx >= 0) {
        const uint32_t at = (*VGAWordPtr((d.cursorPos) & 0xffff) >> 8) & 0xff;
        const uint32_t fg = colors[at * 2] ^ colors[at * 2 + 1];
        const int w = halfDot ? 4 : 2;
        for (int i = 0; i < w; ++i)
          lineStart[cursorIdx * w + i] = fg;
      }
      break;
    }

  }
}


void IRAM_ATTR GraphicsAdapter::drawScanline_PC_VGA(void * arg, uint8_t * dest, int scanLine)
{
  auto ga = (GraphicsAdapter*) arg;

  if (scanLine == 0)
    ++ga->m_frameCounter;

  // two lines for each call: double scanned modes show the same line twice
  ga->VGARenderLine(dest, scanLine);
  if (ga->m_VGADisp.doubleScan && ((scanLine - ga->m_VGADisp.top) & 1) == 0 && scanLine >= ga->m_VGADisp.top)
    memcpy(dest + 640, dest, 640);
  else
    ga->VGARenderLine(dest + 640, scanLine + 1);
}



};  // fabgl namespace


#endif  // FABGL_HAS_VGA || FABGL_HAS_TFT
