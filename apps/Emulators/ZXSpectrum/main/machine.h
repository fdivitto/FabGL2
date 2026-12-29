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


#include <stdint.h>

#include "emudevs/Z80.h"
#include "emudevs/AY38910.h"
#include "emudevs/TapeImage.h"


namespace zx {


enum class Model {
  Spectrum48K,
  Spectrum128K,    // also 128K +2 (same hardware)
};


// lines shown (border + screen + border), see fabgl::GraphicsAdapter::ZXSpectrumLines
static constexpr int DISPLAY_LINES    = 240;
static constexpr int BORDER_TOP       = (DISPLAY_LINES - 192) / 2;

static constexpr int SCREEN_SIZE      = 6912;

static constexpr int SAMPLE_RATE      = 31250;
static constexpr int MAX_FRAME_SAMPLES = 640;

// keyboard matrix: key = row * 5 + bit (row 0 = address line A8: CAPS SHIFT, Z, X, C, V ... row 7 = A15: SPACE, SYMBOL
// SHIFT, M, N, B)
enum Key : uint8_t {
  KEY_CAPS, KEY_Z, KEY_X, KEY_C, KEY_V,
  KEY_A, KEY_S, KEY_D, KEY_F, KEY_G,
  KEY_Q, KEY_W, KEY_E, KEY_R, KEY_T,
  KEY_1, KEY_2, KEY_3, KEY_4, KEY_5,
  KEY_0, KEY_9, KEY_8, KEY_7, KEY_6,
  KEY_P, KEY_O, KEY_I, KEY_U, KEY_Y,
  KEY_ENTER, KEY_L, KEY_K, KEY_J, KEY_H,
  KEY_SPACE, KEY_SYMBOL, KEY_M, KEY_N, KEY_B,
  KEY_COUNT,
  KEY_NONE = 0xff,
};


// Kempston joystick bits
enum {
  KEMPSTON_RIGHT = 0x01,
  KEMPSTON_LEFT  = 0x02,
  KEMPSTON_DOWN  = 0x04,
  KEMPSTON_UP    = 0x08,
  KEMPSTON_FIRE  = 0x10,
};


// called at the end of each frame with the samples of the frame (SAMPLE_RATE, mono, signed 16 bit)
typedef void (*SoundCallback)(void * context, int16_t const * samples, int count);

// allocates 16 KB for a RAM bank (screen = true for banks 5 and 7, read by the video)
typedef uint8_t * (*BankAllocator)(bool screen);


class Machine {

public:

  Machine();
  ~Machine();

  // allocates the memory of the model; false if there isn't enough
  bool begin(Model model, BankAllocator allocator);

  Model model()                         { return m_model; }
  bool is128K()                         { return m_model == Model::Spectrum128K; }

  void reset();

  // runs one frame (69888 T-states on the 48K, 70908 on the 128K): the interrupt, then the CPU
  void runFrame();

  int clockHz()                         { return m_clock; }
  int frameTStates()                    { return m_frameT; }
  int64_t frameMicros()                 { return 1000000LL * m_frameT / m_clock; }

  // video
  uint8_t const * screen()              { return m_screen; }       // 6912 bytes (bank 5, or 7 on the 128K)
  uint8_t const * borderColors()        { return m_borderLine; }   // DISPLAY_LINES colors
  bool flashPhase()                     { return (m_frameCount & 16) != 0; }
  uint32_t frameCount()                 { return m_frameCount; }

  // input
  void setKey(int key, bool down);
  void releaseAllKeys();
  void setKempston(uint8_t value)       { m_kempston = value; }
  void enableKempston(bool value)       { m_kempstonEnabled = value; }

  // sound
  void setSoundCallback(void * context, SoundCallback callback) { m_soundContext = context; m_soundCallback = callback; }

  // tape
  fabgl::TapeImage * tape()             { return &m_tape; }
  void enableTapeTraps(bool value)      { m_tapeTraps = value; }
  // SAVE command: blocks are appended to this TAP file (nullptr = SAVE runs normally, no file)
  void setSaveFile(char const * path)   { m_saveFile = path; }
  // the tape is played (real time) for a loader that isn't the ROM one
  bool tapeLoading()                    { return m_tape.isPlaying(); }

  // snapshots: .SNA (48K and 128K) and .Z80 (versions 1, 2, 3). The model is changed when needed
  bool loadSnapshot(char const * path, BankAllocator allocator);
  bool saveSNA(char const * path);

  fabgl::Z80 * CPU()                    { return &m_Z80; }

  // memory access (CPU address space)
  uint8_t peek(int addr)                { return m_readPage[(addr >> 14) & 3][addr & 0x3fff]; }
  void poke(int addr, uint8_t value)    { if (addr & 0xc000) m_readPage[(addr >> 14) & 3][addr & 0x3fff] = value; }

  uint8_t port7FFD()                    { return m_port7FFD; }
  void write7FFD(uint8_t value);
  uint8_t border()                      { return m_border; }

private:

  static int readByte(void * context, int addr);
  static void writeByte(void * context, int addr, int value);
  static int readWord(void * context, int addr);
  static void writeWord(void * context, int addr, int value);
  static int readIO(void * context, int addr);
  static void writeIO(void * context, int addr, int value);

  void freeMemory();
  void updatePaging();
  void setBorder(int color);
  void fillBorder(int line);
  void soundUpdate(int t);
  void flushSound();

  bool trapLoad();
  bool trapSave();
  void popPC();

  bool loadSNA(FILE * f, long size, BankAllocator allocator);
  bool loadZ80(FILE * f, long size, BankAllocator allocator);


  fabgl::Z80        m_Z80;
  fabgl::AY38910    m_AY;
  fabgl::TapeImage  m_tape;

  Model             m_model;
  int               m_clock;
  int               m_frameT;           // T-states per frame
  int               m_lineT;            // T-states per line
  int               m_firstLine;        // frame line of the first screen line
  int               m_intLength;        // T-states the interrupt is held

  int               m_t;                // T-state in the current frame
  uint32_t          m_frameCount;
  int               m_lastStatus;       // Z80 status after the last instruction (Z80_STATUS_EI...)

  // memory
  uint8_t *         m_RAM[8];           // 16 KB banks (3 on the 48K: 5, 2, 0)
  uint8_t const *   m_ROM[2];
  uint8_t *         m_readPage[4];
  uint8_t           m_port7FFD;
  uint8_t *         m_screen;

  // ULA
  uint8_t           m_border;
  uint8_t           m_borderLine[DISPLAY_LINES];
  int               m_borderFill;       // first display line still to be filled with m_border
  uint8_t           m_lastFE;
  uint8_t           m_keyRow[8];        // active low
  uint8_t           m_kempston;
  bool              m_kempstonEnabled;

  // sound: beeper integrated over each sample period, AY rendered up to each register write
  void *            m_soundContext;
  SoundCallback     m_soundCallback;
  int16_t           m_samples[MAX_FRAME_SAMPLES];
  int               m_sampleCount;
  int               m_AYRendered;
  uint32_t          m_samplePeriod;     // T-states per sample, 24.8 fixed point
  uint32_t          m_sampleEnd;        // end of the current sample (24.8)
  uint32_t          m_soundT;           // integrated up to (24.8)
  int32_t           m_beeperAcc;
  int               m_beeperLevel;
  int32_t           m_dcIn;             // DC blocker state
  int32_t           m_dcOut;

  // tape
  bool              m_tapeTraps;
  char const *      m_saveFile;
  int               m_tapeT;            // T-state of the frame the tape has reached
  int               m_earReads;         // EAR reads in this frame (loader detection)
  int               m_idleFrames;       // frames without EAR reads while the tape plays
};


}   // namespace zx
