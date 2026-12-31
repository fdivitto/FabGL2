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
 * @brief This file contains the fabgl::GraphicsAdapter definition.
 */



#include <stdlib.h>
#include <stdint.h>

#include "fabgl.h"
#if !FABGL_HAS_VGA
  #include "dispdrivers/scanlineview.h"
#endif
#include "emudevs/TMS9918.h"
#include "emudevs/AmstradCPCVideo.h"
#include "emudevs/AtariSTFrame.h"



namespace fabgl {



class GraphicsAdapter {

public:

  enum class Emulation {
    None,
    
    // CGA Color Text Mode (PC BIOS 00h/01h)
    // Requires 2 * 40 * 25 = 2000 bytes
    PC_Text_40x25_16Colors,
    
    // CGA Color Text Mode (PC BIOS 02h/03h)
    // This is not visually like CGA because use 640x400 screen with 8x16 fonts, while should be 640x200 with 8x8 fonts
    // Requires 2 * 80 * 25 = 4000 bytes
    PC_Text_80x25_16Colors,
    
    // CGA 320x200, 4 Colors Graphics Mode (PC BIOS 04h/05h)
    // Requires 320 / 4 * 200 = 16000 bytes
    PC_Graphics_320x200_4Colors,
    
    // CGA 640x200, 2 Colors Graphics Mode (PC BIOS 06h)
    // Requires 640 / 8 * 200 = 16000 bytes
    PC_Graphics_640x200_2Colors,
    
    // Hercules 720x348 Graphics Black/White
    // Requires 720 / 8 * 348 = 31320 bytes
    PC_Graphics_HGC_720x348,

    // IBM VGA: registers, 256 KB of planar video memory and the display of every standard VGA mode (text, CGA, EGA,
    // 640x480x16, 320x200x256 and the unchained 256 color modes). Call VGAInit() before selecting it.
    // The output is always 640x480@60Hz: 400 and 350 line modes are centered, 320 pixel modes are doubled,
    // 9 dot text is shown with 8 dot characters. Video memory: see VGAInit()
    PC_VGA,

    // Apple Macintosh 128K/512K/Plus, 512x342 monochrome (1 bit per pixel, bit 7 = left pixel, 1 = black).
    // 64 bytes per line, 21888 bytes. Shown centered in 512x384 (the rest is black)
    Mac_512x342,

    // Sinclair ZX Spectrum, 256x192 with 8x8 color attributes and border (15 colors). Video buffer = the 6912 bytes
    // of the Spectrum screen (6144 bytes of bitmap in the Spectrum line order, 768 attributes). Shown with doubled
    // pixels at 640x480: 240 Spectrum lines (24 lines of border, the screen, 24 lines of border), 32 pixels of border
    // on the left and on the right. Border colors per line: setZXSpectrumBorder(), flash phase: setZXSpectrumFlash()
    ZX_Spectrum,

    // CHIP-8 / SUPER-CHIP / XO-CHIP (fabgl::CHIP8), 128x64 with 4 colors. Video buffer = CHIP8::screen(): 128x64
    // bytes, bits 0-1 = color index (low resolution programs are 2x2 blocks). VGA: 640x480, each pixel 5x5, 80 lines of
    // border at the top and at the bottom. TFT: the largest integer scale that fits the display, the rest is border.
    // Colors: setCHIP8Colors(), border color (CHIP-8 interpreters show the buzzer with it): setCHIP8Border()
    CHIP8,

    // Texas Instruments TMS9918A video chip (fabgl::TMS9918: MSX1, ColecoVision, SG-1000...), 256x192 with 15 colors
    // and sprites, inside the backdrop color. The picture is drawn from the video RAM of the chip (setTMS9918(), no
    // video buffer): 240 lines (24 of border, 192, 24 of border) of 320 pixels (32 of border, 256, 32 of border), each
    // pixel doubled horizontally and vertically (640x480)
    TMS9918,

    // Apple II, all the video modes: 192 lines of 640 dots at 14.318 MHz, the signal sent to the monitor (setAppleIIVideo()).
    // The colors are not in the picture: they are decoded from the position of the dots, like a NTSC monitor does.
    // Monitor: setAppleIIMonitor(). VGA: 640x480, lines doubled. TFT: 576x384 (dots 32..607)
    AppleII,

    // Amstrad CPC (fabgl::AmstradCPCVideo): the picture captured from the CRTC and the Gate Array, with any mixture of
    // screen modes (160, 320 or 640 pixels), 27 colors and the border (setAmstradCPCVideo()). Lines doubled.
    // VGA: 800x600 with the whole border or 640x480 (setAmstradCPCBorder()). TFT: the size depends on the display
    AmstradCPC,

    // Atari ST (fabgl::AtariSTFrame, setAtariSTFrame()): 320x200 with 16 colors, 640x200 with 4 colors, 640x400
    // monochrome. Every line has its palette and resolution. Shown as 640x400, without border. The 512 colors are made
    // with pairs of the 64 available (the pixels of the low resolution are 2x2)
    AtariST,
  };


  /** \ingroup Enumerations
   * @brief Monitor connected to the Apple II emulation
   */
  enum class AppleIIMonitor : uint8_t {
    Color,    /**< NTSC composite color monitor: white details have colored edges */
    RGB,      /**< Sharp color monitor: white text and lines have no colored edges */
    White,    /**< Monochrome, white */
    Green,    /**< Monochrome, green phosphors */
    Amber,    /**< Monochrome, amber phosphors */
  };


  /** \ingroup Enumerations
   * @brief Look of the screen of the Apple II emulation
   */
  enum class AppleIIScreen : uint8_t {
    Clean,      /**< Only the picture */
    ScanLines,  /**< The second line of each pair is darker, like the lines of a cathode ray tube */
    Vintage,    /**< Scan lines and the curved frame of an old monitor around the picture */
  };


  /** \ingroup Enumerations
   * @brief Monitor connected to the Amstrad CPC emulation
   */
  enum class AmstradCPCMonitor : uint8_t {
    Color,    /**< CTM644, color */
    Green,    /**< GT65, green phosphors: the colors are 27 levels of brightness */
  };


  GraphicsAdapter();
  ~GraphicsAdapter();

#if !FABGL_HAS_VGA
  /**
   * @brief Selects the TFT display (targets without VGA: ESP32-S3)
   *
   * The picture is shown by a fabgl::ScanlineView: it fits the viewport of the display (repeated pixels when the
   * display size of the mode fits, otherwise reduced with a box filter). The display can be shared with a user
   * interface: enableVideo(false) stops the view, then TFTBaseController::setExternalFrame(nullptr) shows the frame
   * buffer of the controller; enableVideo(true) shows the view again.
   *
   * @param display The display, started and with its resolution set (usually the whole panel)
   */
  void setDisplay(TFTBaseController * display)             { m_VGADCtrl.setDisplay(display); }

  /** @brief The view that shows the picture on the TFT display (targets without VGA) */
  ScanlineView * scanlineView()                            { return &m_VGADCtrl; }
#endif

  void setEmulation(Emulation emulation);
  Emulation emulation()                                    { return m_emulation; }

  bool enableVideo(bool value);

  void setVideoBuffer(void const * videoBuffer);

  // text modes methods
  void setCursorShape(int start, int end);
  void setCursorPos(int row, int column);
  void setCursorVisible(bool value)                        { m_cursorVisible = value; }
  void setBit7Blink(bool value)                            { m_bit7blink = value; }
  int getTextColumns()                                     { return m_columns; }
  int getTextRows()                                        { return m_rows; }

  // PC graphics modes methods
  void setPCGraphicsBackgroundColorIndex(int colorIndex);
  void setPCGraphicsForegroundColorIndex(int colorIndex);
  void setPCGraphicsPaletteInUse(int paletteIndex);
  int getGraphWidth()                                      { return m_VGADCtrl.getViewPortWidth(); }
  int getGraphHeight()                                     { return m_VGADCtrl.getViewPortHeight(); }

  bool VSync()                                             { return m_VGADCtrl.VSync(); }


  // ZX Spectrum (Emulation::ZX_Spectrum)

  /**
   * @brief Sets the border colors of the ZX Spectrum emulation
   *
   * @param colors ZXSpectrumLines border colors (0..7), one for each displayed line (from the top border line).
   *               Read by the video interrupt: it must be in internal RAM and stay valid
   */
  void setZXSpectrumBorder(uint8_t const * colors)         { m_ZXBorder = colors; }

  /**
   * @brief Sets the flash phase of the ZX Spectrum emulation
   *
   * @param value True when the flashing attributes show ink and paper swapped (the Spectrum toggles it every 16 frames)
   */
  void setZXSpectrumFlash(bool value)                      { m_ZXFlash = value; }

  /** @brief Number of lines (border and screen) shown by the ZX Spectrum emulation */
  static constexpr int ZXSpectrumLines = 240;


  // CHIP-8 (Emulation::CHIP8)

  /**
   * @brief Sets the colors of the CHIP-8 emulation
   *
   * @param colors Four colors: background, plane 1, plane 2, both planes
   */
  void setCHIP8Colors(RGB888 const * colors);

  /**
   * @brief Sets the border color of the CHIP-8 emulation
   *
   * @param color The color
   */
  void setCHIP8Border(RGB888 color);


  // TMS9918 (Emulation::TMS9918)

  /**
   * @brief Sets the video chip shown by the TMS9918 emulation
   *
   * @param vdp The chip: its video RAM and registers are read by the video interrupt
   */
  void setTMS9918(TMS9918 * vdp)                           { m_TMS = vdp; }

  /** @brief Number of lines (border and active area) shown by the TMS9918 emulation */
  static constexpr int TMS9918Lines = 240;


  // Apple II (Emulation::AppleII)

  /**
   * @brief Sets the video signal shown by the Apple II emulation
   *
   * @param lines 192 lines of 20 words (640 dots, the first one is the least significant bit). The color of a dot depends
   *              on its position modulo 4 (0 = start of a violet pixel of the hi-res mode)
   * @param flags For each line: bit 0 = no color burst (text mode), bit 1 = line of text
   */
  void setAppleIIVideo(uint32_t const * lines, uint8_t const * flags)  { m_A2Lines = lines; m_A2Flags = flags; }

  /** @brief Sets the monitor of the Apple II emulation */
  void setAppleIIMonitor(AppleIIMonitor monitor);

  /** @brief Gets the monitor of the Apple II emulation */
  AppleIIMonitor AppleIIMonitorType() const                { return m_A2Monitor; }

  /**
   * @brief Sets the look of the screen of the Apple II emulation
   *
   * On TFT displays smaller than the picture (reduced picture) the scan lines are not drawn, and the picture is a bit
   * smaller with AppleIIScreen::Vintage, to make room for the frame.
   *
   * @param screen Look of the screen (default AppleIIScreen::Clean)
   */
  void setAppleIIScreen(AppleIIScreen screen);

  /** @brief Gets the look of the screen of the Apple II emulation */
  AppleIIScreen AppleIIScreenType() const                  { return m_A2Screen; }


  // Amstrad CPC (Emulation::AmstradCPC)

  /**
   * @brief Sets the video hardware shown by the Amstrad CPC emulation
   *
   * @param video The CRTC and the Gate Array: the video interrupt reads the captured frames
   */
  void setAmstradCPCVideo(AmstradCPCVideo const * video);

  /** @brief Sets the monitor of the Amstrad CPC emulation */
  void setAmstradCPCMonitor(AmstradCPCMonitor monitor);

  /** @brief Gets the monitor of the Amstrad CPC emulation */
  AmstradCPCMonitor AmstradCPCMonitorType() const          { return m_CPCMonitor; }

  /**
   * @brief Enables or disables the scan lines of the Amstrad CPC emulation
   *
   * The second line of each pair is darker, like the lines of a cathode ray tube. They are not drawn on TFT displays
   * smaller than the picture (reduced picture).
   */
  void setAmstradCPCScanLines(bool value)                  { m_CPCScanLines = value; }

  /** @brief True when the scan lines of the Amstrad CPC emulation are enabled */
  bool AmstradCPCScanLines() const                         { return m_CPCScanLines; }

  /**
   * @brief Selects how much border is shown by the Amstrad CPC emulation
   *
   * @param full True (default): the whole border, 800x600. False: a bigger picture, 640x480, without border on the sides
   *             (programs with an overscan screen are cut)
   */
  void setAmstradCPCBorder(bool full);

  /** @brief True when the whole border is shown by the Amstrad CPC emulation */
  bool AmstradCPCBorder() const                            { return m_CPCFullBorder; }


  // Atari ST (Emulation::AtariST)

  /**
   * @brief Sets the picture shown by the Atari ST emulation
   *
   * @param frame The picture, read by the video interrupt: it must be in internal RAM and stay valid
   */
  void setAtariSTFrame(AtariSTFrame const * frame)         { m_STFrame = frame; }


  // VGA (Emulation::PC_VGA)

  /**
   * @brief Allocates the VGA video memory (4 planes of 64 KB)
   *
   * The video memory is divided into 16 pages of 4096 addresses (16 KB, the four planes interleaved). Pages are
   * allocated in internal RAM, starting from page 0 (the visible part of the 640x480 and text modes), as long as
   * reserveInternalRAM bytes remain free. The other pages use externalMemory.
   *
   * @param externalMemory 256 KB, usually PSRAM. Each page has its place here, used when it isn't in internal RAM or
   *                       while the video is disabled (enableVideo(false) moves the internal pages here)
   * @param reserveInternalRAM Internal RAM to leave free
   */
  void VGAInit(void * externalMemory, int reserveInternalRAM = 40000);

  // power on state of the registers (the BIOS sets a video mode later)
  void VGAReset();

  // I/O ports 0x3B0..0x3DF
  void VGAWritePort(int port, uint8_t value);
  uint8_t VGAReadPort(int port);

  // CPU access to the memory window (address in 0xA0000..0xBFFFF), through the VGA read/write logic
  void VGAWriteMemory(uint32_t address, uint8_t value);
  uint8_t VGAReadMemory(uint32_t address);

  // direct access to the video memory, bypassing the registers (used by the BIOS).
  // offset: 0..0xFFFF, the value contains the four planes (plane N in bits 8N..8N+7).
  // CPU addresses are mapped to offsets as: planar = address, odd/even = address / 2, chain 4 = address / 4.
  uint32_t VGAReadPlanes(uint32_t offset)                  { return *VGAWordPtr(offset); }
  void VGAWritePlanes(uint32_t offset, uint32_t value, uint32_t mask = 0xffffffff);

  // number of pages in internal RAM
  int VGAInternalPages();



private:

  void cleanupFont();

  void freeLUT();
  void setupLUT();

  void setFont(FontInfo const * font);

  void createCursorGlyph(int width, int height, int start, int end);

  void setupEmulation(Emulation emulation);

  static void drawScanline_PC_Text_80x25_16Colors(void * arg, uint8_t * dest, int scanLine);
  static void drawScanline_PC_Text_40x25_16Colors(void * arg, uint8_t * dest, int scanLine);
  static void drawScanline_PC_Graphics_320x200_4Colors(void * arg, uint8_t * dest, int scanLine);
  static void drawScanline_PC_Graphics_640x200_2Colors(void * arg, uint8_t * dest, int scanLine);
  static void drawScanline_PC_Graphics_HGC_720x348(void * arg, uint8_t * dest, int scanLine);
  static void drawScanline_PC_VGA(void * arg, uint8_t * dest, int scanLine);
  static void drawScanline_Mac_512x342(void * arg, uint8_t * dest, int scanLine);
  static void drawScanline_ZX_Spectrum(void * arg, uint8_t * dest, int scanLine);
  static void drawScanline_CHIP8(void * arg, uint8_t * dest, int scanLine);
  static void drawScanline_TMS9918(void * arg, uint8_t * dest, int scanLine);
  static void drawScanline_AppleII(void * arg, uint8_t * dest, int scanLine);
  static void drawScanline_AmstradCPC(void * arg, uint8_t * dest, int scanLine);
  static void drawScanline_AtariST(void * arg, uint8_t * dest, int scanLine);

  // VGA
  uint32_t * VGAWordPtr(uint32_t offset)                   { return m_VGAPage[(offset >> 12) & 15] + (offset & 0xfff); }
  void VGASwapPages(bool toInternal);
  void VGAUpdateAccess();
  void VGAUpdateDisplay();
  void VGAUpdateDACEntry(int index);
  void VGAUpdatePalette();
  void VGAUpdateTextColors();
  void VGARenderLine(uint8_t * dest, int y);
  uint8_t VGARawColor(int dacIndex);

  // Apple II
  void setupAppleIIFrame();


#if FABGL_HAS_VGA
  VGADirectController m_VGADCtrl;
#else
  ScanlineView        m_VGADCtrl;     // same drawing contract as VGADirectController, shown on a TFT display
#endif
  Emulation           m_emulation;
  uint8_t const * volatile m_videoBuffer;

  uint8_t *           m_rawLUT;

  uint32_t            m_frameCounter;

  // text mode parameters
  FontInfo            m_font;
  int16_t             m_columns;
  int16_t             m_rows;
  int16_t             m_cursorRow;
  int16_t             m_cursorCol;
  uint8_t             m_cursorStart;  // cursor shape scanline start
  uint8_t             m_cursorEnd;    // cursor shape scanline end
  bool                m_cursorVisible;
  uint8_t *           m_cursorGlyph;
  bool                m_bit7blink;

  // PC graphics parameters
  int8_t              m_PCGraphicsBackgroundColorIndex; // used as background color index on 320x200
  int8_t              m_PCGraphicsForegroundColorIndex; // used as foreground color index on 640x200
  int8_t              m_PCGraphicsPaletteInUse;         // 0 = palette 0 low intensity, 1 = palette 0 high intensity, 2 = palette 1 low intensity, 3 = palette 2 high intensity

  bool                m_videoEnabled;

  // VGA registers and state
  struct VGAState {
    uint8_t  misc;
    uint8_t  seqIndex;
    uint8_t  seq[8];
    uint8_t  crtcIndex;
    uint8_t  crtc[32];
    uint8_t  gcIndex;
    uint8_t  gc[16];
    uint8_t  attrIndex;       // bit 5 = palette address source (0 = screen off)
    bool     attrFlipFlop;    // false = next 3C0 write is the index
    uint8_t  attr[32];
    uint8_t  featureCtrl;
    uint8_t  dacMask;
    uint8_t  dacReadIndex;
    uint8_t  dacWriteIndex;
    uint8_t  dacComponent;
    uint8_t  dacState;        // 0 = last write to 3C8 (write mode), 3 = last write to 3C7 (read mode)
    uint8_t  dacTemp[3];
    uint8_t  dac[256][3];
    uint32_t latch;
  };

  // derived from the registers: CPU access to the memory window
  struct VGAAccess {
    uint32_t base;            // window start (0xA0000, 0xB0000 or 0xB8000)
    uint32_t size;            // window size
    uint8_t  mode;            // 0 = planar, 1 = odd/even, 2 = chain 4
    uint8_t  writeMode;
    uint8_t  readMode;
    uint8_t  readMap;
    uint8_t  rotate;
    uint8_t  logicOp;
    uint8_t  mapMask;
    uint32_t mapMask32;       // 0xff for each enabled plane
    uint32_t setReset32;
    uint32_t enableSR32;
    uint32_t colorCompare32;
    uint32_t colorDontCare32;
    uint32_t bitMask32;
  };

  // derived from the registers: what the display shows (read by the video interrupt)
  struct VGADisplay {
    uint8_t  kind;            // see VGAKind
    uint8_t  charHeight;      // scanlines per row (max scan line + 1)
    bool     doubleScan;
    bool     halfDot;         // pixels doubled horizontally (320 pixel modes, 40 column text)
    bool     blink;           // text: bit 7 of the attribute is blink
    int16_t  top;             // first output line
    int16_t  lines;           // displayed lines
    int16_t  left;            // first output pixel (multiple of 4)
    int16_t  units;           // memory units (characters) per line
    uint16_t start;           // start address
    uint16_t stride;          // memory units between rows
    uint16_t lineCompare;
    uint16_t cmsMask;         // address bit replaced by row scan bit 0 (0 = none)
    uint16_t hrsMask;         // address bit replaced by row scan bit 1 (0 = none)
    uint16_t cursorPos;
    uint8_t  cursorStart;
    uint8_t  cursorEnd;
    bool     cursorEnabled;
    uint16_t fontA;           // plane 2 offsets of the text fonts (attribute bit 3 = 1 / 0)
    uint16_t fontB;
    uint32_t planeMask32;     // color plane enable (one nibble for each pixel)
  };

  VGAState            m_VGA;
  VGAAccess           m_VGAAcc;
  VGADisplay          m_VGADisp;
  uint32_t *          m_VGAPage[16];
  bool                m_VGAPageInternal[16];
  uint32_t *          m_VGAExtMem;
  int                 m_VGAReserveRAM;
  int64_t             m_VGAStartTime;
  // lookup tables (internal RAM, used by the video interrupt)
  uint8_t *           m_VGARaw256;     // DAC entry -> raw pixel
  uint8_t *           m_VGARaw16;      // 4 bit pixel (through the attribute palette) -> raw pixel
  uint16_t *          m_VGAPair;       // two 4 bit pixels -> two raw pixels
  uint16_t *          m_VGADouble;     // DAC entry -> two equal raw pixels
  uint32_t *          m_VGATextColors; // text attribute -> background (4 raw pixels), foreground XOR background

  // ZX Spectrum
  uint8_t const * volatile m_ZXBorder;
  volatile bool       m_ZXFlash;

  // CHIP-8
  RGB888              m_C8Colors[5];   // background, plane 1, plane 2, both planes, border
  int16_t             m_C8Width;       // pixels of the lines drawn by the callback
  int16_t             m_C8Scale;       // pixels per CHIP-8 pixel (both directions)
  int16_t             m_C8OffX;        // position of the CHIP-8 screen in the drawn lines
  int16_t             m_C8OffY;

  // TMS9918
  TMS9918 * volatile  m_TMS;

  // Apple II
  uint32_t const * volatile m_A2Lines;
  uint8_t const * volatile  m_A2Flags;
  AppleIIMonitor      m_A2Monitor;
  volatile AppleIIScreen m_A2Screen;
  bool                m_A2ScanLines;  // false when the lines are not shown 1:1 (reduced on a small TFT)
  uint16_t * volatile m_A2Frame;      // frame of the monitor: for each of the first 240 rows, half width of the hole of the frame and of the glass
  uint32_t            m_A2FrameRaw[4][2]; // raw pixels of the frame (top, bottom, sides, inner edge), for even and odd rows

  // Amstrad CPC
  AmstradCPCVideo const * volatile m_CPCVideo;
  AmstradCPCVideo::Frame const *   m_CPCFrame;   // being shown
  AmstradCPCMonitor   m_CPCMonitor;
  volatile bool       m_CPCScanLines;
  bool                m_CPCSharpLines;  // false when the lines are not shown 1:1 (reduced on a small TFT)
  bool                m_CPCFullBorder;
  int16_t             m_CPCColumn;      // part of the captured frame: first character
  int16_t             m_CPCColumns;
  int16_t             m_CPCTop;         // output line of the first line of the captured frame (may be negative)

  // Atari ST
  AtariSTFrame const * volatile m_STFrame;

};



};  // fabgl namespace
