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
#include <stdio.h>

#include "emudevs/Z80.h"
#include "emudevs/AY38910.h"
#include "emudevs/AmstradCPCVideo.h"
#include "emudevs/TapeImage.h"


namespace cpc {


// ROM file: 16 KB of operating system and 16 KB of Locomotive BASIC
static constexpr int ROM_SIZE         = 32768;

// the machine runs in slices of 312 lines (a standard frame, 50.08 per second)
static constexpr int SLICE_MICROS     = fabgl::AmstradCPCVideo::FrameMicros;

// one sample every 32 us
static constexpr int SAMPLE_RATE      = 31250;
static constexpr int SAMPLE_MICROS    = 32;
static constexpr int SLICE_SAMPLES    = SLICE_MICROS / SAMPLE_MICROS;


// keyboard matrix: row * 8 + bit. The joystick 1 (row 9) and the joystick 2 (row 6) are lines of the keyboard
enum Key : uint8_t {
  KEY_UP, KEY_RIGHT, KEY_DOWN, KEY_F9, KEY_F6, KEY_F3, KEY_ENTER, KEY_FDOT,
  KEY_LEFT, KEY_COPY, KEY_F7, KEY_F8, KEY_F5, KEY_F1, KEY_F2, KEY_F0,
  KEY_CLR, KEY_LBRACKET, KEY_RETURN, KEY_RBRACKET, KEY_F4, KEY_SHIFT, KEY_BACKSLASH, KEY_CTRL,
  KEY_CARET, KEY_MINUS, KEY_AT, KEY_P, KEY_SEMICOLON, KEY_COLON, KEY_SLASH, KEY_DOT,
  KEY_0, KEY_9, KEY_O, KEY_I, KEY_L, KEY_K, KEY_M, KEY_COMMA,
  KEY_8, KEY_7, KEY_U, KEY_Y, KEY_H, KEY_J, KEY_N, KEY_SPACE,
  KEY_6, KEY_5, KEY_R, KEY_T, KEY_G, KEY_F, KEY_B, KEY_V,
  KEY_4, KEY_3, KEY_E, KEY_W, KEY_S, KEY_D, KEY_C, KEY_X,
  KEY_1, KEY_2, KEY_ESC, KEY_Q, KEY_TAB, KEY_A, KEY_CAPSLOCK, KEY_Z,
  JOY_UP, JOY_DOWN, JOY_LEFT, JOY_RIGHT, JOY_FIRE2, JOY_FIRE1, JOY_FIRE3, KEY_DEL,
  KEY_COUNT,
  KEY_NONE = 0xff,
};


// company name shown at power on: three jumpers of the board
enum class Brand : uint8_t { Isp, Triumph, Saisho, Solavox, Awa, Schneider, Orion, Amstrad };


enum class SnapshotResult {
  OK,
  CantOpen,
  NotValid,
  Only64KB,        // made with a CPC 6128: only the first 64 KB have been loaded
};


// called at the end of each slice with SLICE_SAMPLES samples (SAMPLE_RATE, mono, signed 16 bit)
typedef void (*SoundCallback)(void * context, int16_t const * samples, int count);

// a character sent to the printer (7 bits: the CPC has only seven data lines)
typedef void (*PrinterCallback)(void * context, uint8_t c);


/*
  Amstrad CPC 464: Z80A at 4 MHz, 64 KB of RAM, 32 KB of ROM, Gate Array 40007 + CRTC 6845 (fabgl::AmstradCPCVideo),
  AY-3-8912, PPI 8255, cassette recorder, printer port.

  The Gate Array gives the memory to the CPU once every microsecond: the instructions take a whole number of
  microseconds, not the T-states of the Z80. The time is counted in microseconds.
*/
class Machine {

public:

  Machine();
  ~Machine();

  // allocates the RAM and the frames of the picture; false if there isn't enough memory.
  // ROM: ROM_SIZE bytes, not copied
  // internalReserve: internal RAM to leave free, the 16 KB banks that don't fit go to PSRAM (0 = only internal RAM)
  bool begin(uint8_t const * ROM, int internalReserve = 0);

  // true when a file of ROM_SIZE bytes looks like the ROM of a CPC 464
  static bool validROM(uint8_t const * ROM);

  void reset();

  // runs SLICE_MICROS microseconds
  void runSlice();

  fabgl::AmstradCPCVideo * video()      { return &m_video; }
  fabgl::Z80 * CPU()                    { return &m_Z80; }

  void setBrand(Brand value)            { m_brand = value; }

  // input
  void setKey(int key, bool down);
  void releaseAllKeys();

  // sound
  void setSoundCallback(void * context, SoundCallback callback) { m_soundContext = context; m_soundCallback = callback; }

  // printer. Without a callback there is no printer (busy)
  void setPrinterCallback(void * context, PrinterCallback callback) { m_printerContext = context; m_printerCallback = callback; }

  // cassette recorder. The tape moves when PLAY is pressed and the motor (controlled by the computer) is on
  fabgl::TapeImage * tape()             { return &m_tape; }
  void pressPlay(bool value)            { m_playPressed = value; }
  bool playPressed()                    { return m_playPressed; }
  bool motorOn()                        { return (m_portC & 0x10) != 0; }
  // instant loading: the blocks read by the ROM are copied to the memory without playing them
  void enableTapeTraps(bool value)      { m_tapeTraps = value; }
  // SAVE: the blocks are appended to this CDT file (nullptr = no tape in the recorder)
  void setSaveFile(char const * path)   { m_saveFile = path; }
  // the tape is being read (real time) by the computer
  bool tapeLoading()                    { return m_tape.isPlaying(); }
  // the cassette routines of the ROM are waiting for the motor (about two seconds for each block) with instant loading
  bool tapeWaiting();

  // no real time (a tape is loading): no sound, few pictures, and the loops waiting for the signal of the tape are skipped.
  // The programs can't notice it: the CPU, the memory and the times are the same
  void setFast(bool value);

  // snapshots (.SNA, versions 1, 2 and 3)
  SnapshotResult loadSnapshot(char const * path);
  bool saveSnapshot(char const * path);

  // memory as seen by the CPU
  uint8_t peek(int addr)                { return m_read[(addr >> 14) & 3][addr & 0x3fff]; }
  uint8_t * RAM(int bank)               { return m_RAM[bank]; }

private:

  static int readByte(void * context, int addr);
  static void writeByte(void * context, int addr, int value);
  static int readWord(void * context, int addr);
  static void writeWord(void * context, int addr, int value);
  static int readIO(void * context, int addr);
  static void writeIO(void * context, int addr, int value);

  void updatePaging();
  void writePort(int addr, int value);
  int readPort(int addr);
  void syncVideo(int t);
  void syncTape(int t);
  void renderSound(int t);
  void flushSound();
  void traceLoop(int op, int op2);
  template <bool FAST> void execute();
  void skipLoop(int pc);
  void skipDelay(int pc, int op);
  void skipMotorDelay(int pc);
  bool isROMLoop(int pc);

  void writePPIControl(uint8_t value);
  void writePortC(uint8_t value);
  void updatePSG(bool dataWritten);
  uint8_t readPSG();
  int instructionTime(int op, int op2, int op4, int tstates);

  void findTapeRoutines();
  bool trapRead();
  bool trapWrite();
  void returnFromTrap(bool ok);


  fabgl::Z80             m_Z80;
  fabgl::AmstradCPCVideo m_video;
  fabgl::AY38910         m_AY;
  fabgl::TapeImage       m_tape;

  // memory
  uint8_t const *   m_ROM;
  uint8_t *         m_RAM[4];
  uint8_t const *   m_read[4];

  // time: microseconds from the start of the slice
  int               m_t;
  int               m_IOTime;           // time of the I/O cycle of the current instruction
  int               m_videoT;           // the video has reached this time
  int               m_videoNext;        // next time the interrupt request may change
  int               m_lastStatus;       // Z80 status after the last instruction (Z80_STATUS_EI...)
  bool              m_halted;

  // PPI
  uint8_t           m_portA;
  uint8_t           m_portB;
  uint8_t           m_portC;
  uint8_t           m_PPIControl;
  uint8_t           m_keyRow[16];       // active low
  Brand             m_brand;

  // printer
  void *            m_printerContext;
  PrinterCallback   m_printerCallback;
  uint8_t           m_printerPort;

  // sound
  void *            m_soundContext;
  SoundCallback     m_soundCallback;
  int16_t           m_samples[SLICE_SAMPLES];
  int               m_rendered;         // samples already rendered
  int32_t           m_dcIn;             // DC blocker state
  int32_t           m_dcOut;

  // tape
  bool              m_playPressed;
  bool              m_tapeTraps;
  char const *      m_saveFile;
  int               m_tapeT;            // the tape has reached this time
  int               m_tapePolls;        // reads of the cassette input in this slice
  uint8_t           m_tapeSound[SLICE_SAMPLES / 8];    // level of the signal, one bit for each sample
  int               m_idleSlices;       // slices without reads while the tape plays

  // loops waiting for the tape (see skipLoop())
  struct LoopState {
    int t;
    int R;
    int carry;
    uint8_t reg[8];                     // B C D E H L - A
  };
  bool              m_fast;
  bool              m_tapeRead;         // the current instruction has read the tape
  bool              m_loopValid;        // only known instructions since the last read
  int               m_loopPC;           // address of the last read, -1 = none
  uint8_t           m_loopUsed;         // registers read by the loop (bit n = register n), counters excluded
  LoopState         m_loop;             // state after the last read
  int               m_ROMRead;          // address of the ROM routines (CAS READ, CAS WRITE), -1 = not found
  int               m_ROMWrite;
};


}   // namespace cpc
