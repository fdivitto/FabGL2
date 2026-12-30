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
 * @brief This file contains the fabgl::AmstradCPCVideo definition.
 */


#include <stdint.h>



namespace fabgl {


/**
 * @brief Video hardware of the Amstrad CPC 464, 664 and 6128: CRTC 6845 and Gate Array
 *
 * The two chips work together: the CRTC generates the addresses and the sync signals, the Gate Array the pixels, the
 * 27 colors and the interrupts of the CPU (one every 52 lines, 300 per second). They are emulated with the resolution of
 * one microsecond (a CRTC character, 16 pixels of the 640x200 mode), so the usual tricks work: colors and modes changed
 * in the middle of the screen or of a line, hardware scroll, overscan, split screens (several CRTC frames in one
 * picture), interrupts moved with register 2.
 *
 * run() moves the time forward: the host calls it before every access to the registers and when an interrupt may be
 * due (see timeToInterrupt()). The picture seen by the monitor is captured in a fabgl::AmstradCPCVideo::Frame, border
 * included: the bytes read from the video memory with the mode and the colors of each line, not the pixels (about 40 KB
 * per frame). Two frames are used: one is shown while the other one is being captured.
 * fabgl::GraphicsAdapter shows them (Emulation::AmstradCPC).
 *
 * @ingroup emulation
 */
class AmstradCPCVideo {

public:

  /** @brief Characters (16 pixels of the mode 2, one microsecond) of a captured line: 40 plus 5 of border on each side */
  static constexpr int Columns     = 50;

  /** @brief Lines of a captured frame: 200 plus 40 of border above and below */
  static constexpr int Lines       = 280;

  /** @brief Microseconds of a standard frame (312 lines) */
  static constexpr int FrameMicros = 312 * 64;

  /** @brief Color number used where the monitor receives no picture (0..31 are the colors of the Gate Array) */
  static constexpr int Black       = 32;

  /** @brief Index of the border in Line::ink */
  static constexpr int BorderPen   = 16;

  /** @brief Changes of color in the middle of the lines, for each frame. The following ones are seen from the next line */
  static constexpr int MaxEvents   = 1024;

  /** @brief State of a captured line at its left edge */
  struct Line {
    uint32_t shown[2];       /**< One bit for each character: 1 = video memory, 0 = border */
    uint16_t firstEvent;     /**< Index of the first change of color of the line */
    uint8_t  eventCount;     /**< Number of changes of color */
    uint8_t  mode;           /**< Screen mode (0..3) */
    uint8_t  ink[17];        /**< Colors of the 16 pens and of the border (0..31, or Black) */
  };

  /** @brief A change of color inside a line */
  struct Event {
    uint8_t column;          /**< First character with the new color */
    uint8_t pen;             /**< Pen (0..15) or BorderPen */
    uint8_t color;           /**< New color */
  };

  /** @brief A captured picture */
  struct Frame {
    Line     line[Lines];
    Event    event[MaxEvents];
    uint16_t data[Lines][Columns];   /**< Two bytes of video memory for each character (the left one is the low byte) */
    int      eventCount;
  };

  AmstradCPCVideo();
  ~AmstradCPCVideo();

  /**
   * @brief Selects the memory of the frames
   *
   * Call it before begin(). The default is the internal RAM: with a VGA output the frames are read by the video interrupt.
   * On TFT displays they are read by a task and PSRAM is fast enough. When there isn't enough memory of this kind the
   * internal RAM is used.
   *
   * @param caps Capabilities of the memory (heap_caps_malloc()), for example MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM
   */
  void setFrameCaps(uint32_t caps)             { m_frameCaps = caps; }

  /**
   * @brief Allocates the frames (80 KB, see setFrameCaps())
   *
   * With little memory only one frame is allocated: the picture may show the previous and the next frame together.
   *
   * @return False when there isn't enough memory
   */
  bool begin();

  /** @brief Frees the frames */
  void end();

  /**
   * @brief Sets the 64 KB of video memory
   *
   * @param banks Four blocks of 16 KB (0x0000, 0x4000, 0x8000, 0xC000), always RAM also when the CPU sees a ROM there
   */
  void setMemory(uint8_t * const * banks);

  /**
   * @brief Selects the model of CRTC
   *
   * @param value 0 = Hitachi HD6845S or UMC UM6845 (most of the CPC 464), 1 = UMC UM6845R
   */
  void setCRTCType(int value)                  { m_type = value; }

  /** @brief Model of CRTC */
  int CRTCType() const                         { return m_type; }

  /** @brief Power on state */
  void reset();

  /**
   * @brief Moves the time forward
   *
   * @param us Microseconds
   */
  void run(int us);

  /**
   * @brief Microseconds to the next instant when interruptRequest() may change (1..64)
   */
  int timeToInterrupt() const;

  /**
   * @brief Microseconds in which VSync() can't change, if the registers of the CRTC aren't written
   *
   * It is a safe estimate, not the exact time of the next change: 0 when it is near.
   */
  int stableVSyncTime() const;

  /**
   * @brief Captures only one picture out of value + 1 (0 = every picture)
   *
   * To save time when the emulation runs faster than the real machine. The timing doesn't change.
   */
  void setFrameSkip(int value)                 { m_frameSkip = value; }

  /** @brief True while the Gate Array requests an interrupt */
  bool interruptRequest() const                { return m_irq; }

  /** @brief The CPU has accepted the interrupt */
  void interruptAcknowledge()                  { m_irq = false; m_R52 &= 0x1f; }

  /** @brief State of the VSYNC signal (bit 0 of the port B of the PPI) */
  bool VSync() const                           { return m_vsync; }

  /**
   * @brief Writes to the Gate Array (port 7Fxx): pen selection, color, mode and ROM configuration
   */
  void writeGateArray(uint8_t value);

  /** @brief Last value written to the mode and ROM register: bit 2 = lower ROM disabled, bit 3 = upper ROM disabled */
  uint8_t ROMConfig() const                    { return m_RMR; }

  /**
   * @brief Writes to the CRTC
   *
   * @param port Bits 8 and 9 of the address: 0 = register selection (BCxx), 1 = register (BDxx)
   * @param value Value
   */
  void writeCRTC(int port, uint8_t value);

  /**
   * @brief Reads from the CRTC
   *
   * @param port Bits 8 and 9 of the address: 2 = status (BExx), 3 = register (BFxx)
   */
  uint8_t readCRTC(int port) const;

  // registers, for the snapshots
  int selectedPen() const                      { return m_pen; }
  uint8_t ink(int pen) const                   { return m_ink[pen]; }
  int selectedCRTCRegister() const             { return m_regIndex; }
  uint8_t CRTCRegister(int index) const        { return m_reg[index]; }

  /**
   * @brief The last complete frame. Called by the display at the start of each picture
   */
  Frame const * frame() const                  { return m_front; }

  /** @brief Number of frames captured */
  uint32_t frameCount() const                  { return m_frameCount; }

  /**
   * @brief Red, green and blue levels (0 = off, 1 = half, 2 = full) of a color of the Gate Array
   *
   * @param color Color (0..31, or Black)
   * @param rgb Receives the three levels
   */
  static void colorLevels(int color, uint8_t * rgb);

  /** @brief Number of a color in BASIC (0..26), in order of brightness on a monochrome monitor */
  static int BASICColor(int color);

private:

  void charStart();
  void lineEnd();
  void rowChecks();
  void hsyncEnd();
  void monitorNewLine();
  void monitorNewFrame();
  void clearLines(int from);
  void capture(int count);
  void setInk(int pen, int color);
  void startVSync();


  uint8_t const *  m_bank[4];

  // CRTC
  uint8_t          m_type;
  uint8_t          m_regIndex;
  uint8_t          m_reg[18];
  int              m_hcc;           // horizontal character counter
  int              m_vcc;           // row counter
  int              m_ra;            // line of the row
  bool             m_adjusting;     // vertical total adjust
  int              m_adjustCount;
  uint16_t         m_rowMA;         // address of the first character of the row
  uint16_t         m_nextRowMA;
  uint16_t         m_lineMA;
  bool             m_hdisp;
  bool             m_vdisp;
  bool             m_hsync;
  int              m_hsyncCount;
  bool             m_vsync;
  int              m_vsyncCount;
  bool             m_vsyncDone;     // VSYNC already started in this row

  // Gate Array
  uint8_t          m_pen;
  uint8_t          m_ink[17];
  uint8_t          m_RMR;
  uint8_t          m_mode;          // latched by HSYNC
  int              m_R52;           // interrupt counter (lines)
  int              m_vsyncDelay;    // HSYNCs to the synchronization of the interrupt counter
  bool             m_irq;

  // monitor
  int              m_hpos;          // microseconds since the last horizontal sync
  int              m_vpos;          // lines since the last vertical sync
  Line *           m_line;          // line being captured, nullptr outside the picture
  uint16_t *       m_data;
  Frame *          m_frames[2];
  uint32_t         m_frameCaps;     // memory of the frames
  Frame *          m_back;
  Frame * volatile m_front;
  volatile uint32_t m_frameCount;
  int              m_frameSkip;     // pictures not captured after each captured one
  int              m_skipLeft;      // pictures still to skip, the current one included
};



} // namespace fabgl
