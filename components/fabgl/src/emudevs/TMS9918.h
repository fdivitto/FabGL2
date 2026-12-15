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
 * @brief This file contains the fabgl::TMS9918 definition.
 */


#include <stdint.h>



namespace fabgl {


/**
 * @brief Texas Instruments TMS9918A / TMS9928A / TMS9929A Video Display Processor
 *
 * The video chip of the MSX1, ColecoVision, Sega SG-1000, TI-99/4A, Memotech MTX...: 16 KB of video RAM, 256x192
 * pixels, 15 colors + transparent, the modes Graphics I (32x24 characters, one color pair per 8 characters),
 * Graphics II (256x192 with a color pair per 8x1 pixels), Multicolor (64x48 blocks) and Text (40x24 characters of 6x8
 * pixels), 32 sprites (8x8 or 16x16, magnified 2x), at most four on a line, with the fifth sprite and collision flags.
 *
 * The host machine writes and reads the two ports (writeData(), readData(), writeControl(), readStatus()), calls
 * endOfActiveDisplay() once per frame when the beam reaches line 192 (it sets the interrupt flag, evaluates the sprite
 * flags) and checks interrupt() for the INT line. The picture is drawn line by line with renderLine() directly from the
 * video RAM: fabgl::GraphicsAdapter (Emulation::TMS9918) calls it from the video interrupt, so no frame buffer is
 * needed. Changes of the registers in the middle of a frame (split screens) are shown with the state of the registers
 * at the time the line is drawn.
 *
 * Pure software: it runs on every target.
 *
 * @ingroup emulation
 *
 * Example:
 *
 *     fabgl::TMS9918 vdp;
 *     vdp.begin();
 *     // Z80 OUT (0x98) -> vdp.writeData(value), OUT (0x99) -> vdp.writeControl(value)
 *     // Z80 IN (0x98)  -> vdp.readData(),       IN (0x99)  -> vdp.readStatus()
 *     // every frame, at line 192:
 *     vdp.endOfActiveDisplay();
 *     if (vdp.interrupt())
 *       cpu.IRQ(0xff);
 */
class TMS9918 {

public:

  /** @brief Width of the active area */
  static constexpr int Width    = 256;

  /** @brief Height of the active area */
  static constexpr int Height   = 192;

  /** @brief Size of the video RAM */
  static constexpr int VRAMSize = 16384;

  /** @brief The 16 colors (index 0 = transparent, shown as black): R, G, B */
  static const uint8_t Palette[16][3];

  /** @brief Display modes */
  enum class Mode {
    Graphics1,       /**< 32x24 characters, colors per group of 8 characters (MSX SCREEN 1) */
    Graphics2,       /**< 256x192, colors per 8x1 pixels (MSX SCREEN 2) */
    Multicolor,      /**< 64x48 blocks of 4x4 pixels (MSX SCREEN 3) */
    Text,            /**< 40x24 characters of 6x8 pixels, no sprites (MSX SCREEN 0) */
  };

  TMS9918();
  ~TMS9918();

  // unwanted methods
  TMS9918(TMS9918 const&)        = delete;
  void operator=(TMS9918 const&) = delete;

  /**
   * @brief Allocates the video RAM and resets the chip
   *
   * The video RAM is read by renderLine(), which runs in the video interrupt: it must be in internal RAM.
   *
   * @param VRAM 16 KB of memory to use, or nullptr to allocate it in internal RAM
   *
   * @return False if the memory can't be allocated
   */
  bool begin(uint8_t * VRAM = nullptr);

  /**
   * @brief Frees the video RAM allocated by begin()
   */
  void end();

  /**
   * @brief Power on state: registers zero (display off), video RAM cleared
   */
  void reset();

  /**
   * @brief Writes the data port (MSX port 0x98): a byte of video RAM, then the address is incremented
   *
   * @param value Value to write
   */
  void writeData(uint8_t value);

  /**
   * @brief Reads the data port (MSX port 0x98): the read-ahead buffer, then the next byte is read
   *
   * @return The byte of video RAM
   */
  uint8_t readData();

  /**
   * @brief Writes the control port (MSX port 0x99)
   *
   * Two bytes: an address (bit 6 of the second byte set for writing) or a register value (first byte) and the register
   * number with bit 7 set (second byte).
   *
   * @param value Value to write
   */
  void writeControl(uint8_t value);

  /**
   * @brief Reads the status register (MSX port 0x99)
   *
   * Bit 7 = interrupt flag (frame), bit 6 = fifth sprite, bit 5 = sprite collision, bits 0-4 = number of the fifth
   * sprite. Reading clears bits 5-7 (and the interrupt request).
   *
   * @return The status register
   */
  uint8_t readStatus();

  /**
   * @brief The status register, without the side effects of readStatus()
   */
  uint8_t status()                         { return m_status; }

  /**
   * @brief Writes a register directly
   *
   * @param reg Register number (0..7)
   * @param value Value
   */
  void writeRegister(int reg, uint8_t value);

  /**
   * @brief Reads a register
   *
   * @param reg Register number (0..7)
   *
   * @return Register value
   */
  uint8_t readRegister(int reg)            { return m_reg[reg & 7]; }

  /**
   * @brief To be called at the end of the active area of each frame (line 192)
   *
   * Sets the interrupt flag of the status register and evaluates the sprites of the frame (fifth sprite and collision
   * flags).
   */
  void endOfActiveDisplay();

  /**
   * @brief State of the INT line: interrupt flag set and interrupts enabled (register 1, bit 5)
   */
  bool interrupt()                         { return (m_status & 0x80) && (m_reg[1] & 0x20); }

  /** @brief The video RAM */
  uint8_t * VRAM()                         { return m_VRAM; }

  /** @brief The current display mode */
  Mode mode();

  /** @brief True when the display is enabled (register 1, bit 6) */
  bool displayEnabled()                    { return m_reg[1] & 0x40; }

  /** @brief The backdrop (border) color index: register 7, bits 0-3 */
  int backdropColor()                      { return m_reg[7] & 15; }

  /**
   * @brief Draws a line of the active area
   *
   * Pixels of color 0 (transparent) are replaced by the backdrop color, so every value is in 0..15 and index 0 means
   * black. Safe to call from an interrupt: it reads only the video RAM and the registers.
   *
   * @param y Line (0..191)
   * @param dest Where to write the 256 color indices
   */
  void renderLine(int y, uint8_t * dest);

private:

  void evaluateSprites();


  uint8_t * m_VRAM;
  bool      m_VRAMAllocated;

  uint8_t   m_reg[8];
  uint8_t   m_status;

  uint16_t  m_address;
  uint8_t   m_readAhead;
  uint8_t   m_latch;
  bool      m_secondByte;
};



} // namespace fabgl
