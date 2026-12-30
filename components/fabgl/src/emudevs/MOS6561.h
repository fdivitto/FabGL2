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
 * @brief This file contains the fabgl::MOS6561 definition (VIC, the video and sound chip of the Commodore VIC-20).
 */


#include "fabglconf.h"

#if FABGL_HAS_VGA || FABGL_HAS_TFT

#include <stdlib.h>
#include <stdint.h>

#include "fabgl.h"


#define DEBUG6561 0


namespace fabgl {


/** @brief Returns a pointer to the VIC-20 memory at a CPU address (video matrix, color RAM) */
typedef uint8_t const * (*MOS6561ReadPtr)(void * context, int addr);

/** @brief Reads a byte of the character definitions at a CPU address */
typedef uint8_t (*MOS6561ReadByte)(void * context, int addr);


/**
 * @brief MOS 6561 (VIC, Video Interface Chip, PAL) emulator: the video and sound chip of the Commodore VIC-20
 *
 * On ESP32 draws the picture into a fabgl::VGAController frame buffer (VGA_256x384_60Hz, the PAL screen centered). On the
 * targets without VGA (ESP32-S3) draws it into its own frames, shown on the TFT display by a fabgl::ScanlineView: the
 * display is shared with the user interface, see show().
 *
 * Plays the three square voices and the noise voice through its own fabgl::SoundGenerator.
 * The memory of the machine is read through the callbacks given to setMemoryCallbacks().
 *
 * See the VIC20 app.
 *
 * @ingroup emulation
 */
class MOS6561 {

public:

  static const int CharWidth          = 8;

  // assume VGA_256x384_60Hz
  static const int VGAWidth           = 256;
  static const int VGAHeight          = 384;

  // PAL specific params
  static const int PHI2               = 4433618;  // VIC frequency (CPU frequency is PHI2/4)
  static const int FrameWidth         = 284;   // includes horizontal blanking (must be a multiple of 4)
  static const int FrameHeight        = 312;   // includes vertical blanking
  static const int HorizontalBlanking = 63;
  static const int VerticalBlanking   = 28;
  static const int ScreenWidth        = FrameWidth - HorizontalBlanking;  // ScreenWidth  = 233
  static const int ScreenHeight       = FrameHeight - VerticalBlanking;   // ScreenHeight = 284
  static const int ScreenOffsetX      = (((VGAWidth - ScreenWidth) / 2) & 0xffc) + 4; // must be 32 bit aligned
  static const int ScreenOffsetY      = (VGAHeight - ScreenHeight) / 2;
  static const int CyclesPerFrame     = FrameWidth * FrameHeight / 4;
  static const int MaxTextColumns     = 32;

  // pixels actually drawn in a line (4 per CPU cycle)
  static const int FirstPixel         = (HorizontalBlanking + 3) & ~3;
  static const int PictureWidth       = FrameWidth - FirstPixel;          // PictureWidth = 220

  #if FABGL_HAS_VGA
  /** @brief Type of the display controller: fabgl::VGAController, or fabgl::TFTBaseController without VGA */
  typedef VGAController     Display;
  #else
  typedef TFTBaseController Display;
  #endif


  /**
   * @brief Creates the chip
   *
   * @param displayController Where the picture is drawn (VGA_256x384_60Hz, or a TFT display already started)
   */
  MOS6561(Display * displayController);

  ~MOS6561();

  /**
   * @brief Shows the picture on the TFT display, or gives the display back to the user interface
   *
   * On ESP32 (VGA) does nothing: the picture is drawn into the frame buffer of the display controller.
   *
   * @param value True = picture of the VIC, false = frame buffer of the display controller
   */
  void show(bool value);

  /**
   * @brief Sets how the chip reads the memory of the machine
   *
   * @param context Passed to the callbacks
   * @param readVideo Pointer to a row of the video matrix
   * @param readColor Pointer to a row of the color RAM (0x9400...)
   * @param readCharDefs A byte of the character definitions
   */
  void setMemoryCallbacks(void * context, MOS6561ReadPtr readVideo, MOS6561ReadPtr readColor, MOS6561ReadByte readCharDefs)
  {
    m_context      = context;
    m_readVideo    = readVideo;
    m_readColor    = readColor;
    m_readCharDefs = readCharDefs;
  }

  void reset();

  void writeReg(int reg, int value);
  int readReg(int reg);

  /**
   * @brief Advances the chip by the CPU cycles
   *
   * Called after every CPU instruction: each cycle is 4 pixels
   */
  void tick(int cycles)
  {
    int prevX = m_scanX;
    m_scanX += cycles * 4;
    // nothing to do in the horizontal blanking and in the lines not visible
    if (m_scanX >= FrameWidth || (m_drawLine && m_scanX >= HorizontalBlanking))
      advance(prevX);
  }

  void enableAudio(bool value) { m_soundGen.play(value); }


private:

  void advance(int prevX);
  void beginLine();
  void drawPixels(int x, int count);

  void *                  m_context;
  MOS6561ReadPtr          m_readVideo;
  MOS6561ReadPtr          m_readColor;
  MOS6561ReadByte         m_readCharDefs;
  Display *               m_displayController;
  int                     m_charHeight;
  int                     m_colCount;
  int                     m_rowCount;
  int                     m_scanX;
  int                     m_scanY;
  int                     m_topPos;
  int                     m_leftPos;   // where text starts
  int                     m_rightPos;  // where right border starts
  int                     m_charRow;
  int                     m_inCharRow; // row inside character tab
  int                     m_Y;
  int                     m_charAreaHeight;
  int                     m_charColumn;
  bool                    m_loadChar;
  bool                    m_isVBorder;
  bool                    m_drawLine;  // false = line not visible (vertical blanking)
  uint8_t                 m_auxColor;
  uint8_t                 m_charInvertMask;  // 0x00 = no invert, 0xff = invert
  uint32_t                m_borderColor4;    // 4 times border color
  uint32_t                m_loNibble;
  uint32_t                m_hiNibble;
  uint32_t *              m_destScanline;
  uint8_t const *         m_videoLine;
  uint8_t const *         m_colorLine;
  uint16_t                m_videoMatrixAddr; // in the CPU address space
  uint16_t                m_charTableAddr;   // in the CPU address space
  uint8_t                 m_regs[16];
  uint8_t                 m_mcolors[4];
  uint32_t                m_backColor4;      // 4 times background color

  #if !FABGL_HAS_VGA
  static void drawScanline(void * arg, uint8_t * dest, int scanLine);
  void nextFrame();

  // three frames: the one being drawn, the last completed, the one being shown
  static const int        FramesCount = 3;
  uint8_t *               m_frames[FramesCount];
  int                     m_drawFrame;
  int                     m_lastFrame;
  int                     m_viewFrame;
  int                     m_viewRepeat;      // lines of the view for each line of the picture
  portMUX_TYPE            m_framesMux;
  ScanlineView            m_view;
  #endif

  SquareWaveformGenerator m_sqGen1;
  SquareWaveformGenerator m_sqGen2;
  SquareWaveformGenerator m_sqGen3;
  VICNoiseGenerator       m_noGen;
  SoundGenerator          m_soundGen;
};


} // end of namespace

#endif  // FABGL_HAS_VGA || FABGL_HAS_TFT
