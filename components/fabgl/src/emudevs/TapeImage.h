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
 * @brief This file contains the fabgl::TapeImage definition.
 */


#include <stdint.h>
#include <stdio.h>
#include <vector>


namespace fabgl {


/**
 * @brief Tape image of the home computers with a Z80 (ZX Spectrum, Amstrad CPC...)
 *
 * TAP files (standard speed blocks only) and TZX / CDT files (the same format), with every pulse based block: standard,
 * turbo, pure tone, pulse sequence, pure data, direct recording, and the control blocks (pause or stop, loops, jumps, stop
 * if 48K, level). Unsupported blocks (CSW, generalized data, call sequences, select) are skipped.
 *
 * Two ways to read it:
 *   - instant: the emulator traps the tape routine of the ROM and takes the next block at once (beginTrapBlock(),
 *     trapByte(), endTrapBlock())
 *   - real time: advance() moves along the signal, earLevel() is the input of the computer. Custom loaders, turbo blocks
 *     and loading screens need it. The times are in units of 1/3500000 of a second (T-states of the ZX Spectrum), also
 *     for the other computers
 *
 * @ingroup emulation
 */
class TapeImage {

public:

  TapeImage();
  ~TapeImage();

  bool open(char const * path);
  bool open(void const * data, size_t size);   // tape image in memory (flash), not copied
  void close();
  bool isOpen()                    { return m_file != nullptr; }
  bool isTZX()                     { return m_TZX; }

  int blockCount()                 { return (int) m_blocks.size(); }
  int currentBlock()               { return m_block; }

  // back to the first block (stopped)
  void rewind();

  void play();
  void stop()                      { m_playing = false; }
  bool isPlaying()                 { return m_playing; }
  bool atEnd()                     { return m_block >= blockCount(); }

  // "stop the tape if in 48K mode" blocks
  void set48K(bool value)          { m_is48K = value; }

  // true between the blocks or during a pause (the tape can be stopped there without losing data)
  bool betweenBlocks();

  // instant loading. beginTrapBlock() returns false if the next data block (control blocks skipped) is not a
  // standard speed block (anySpeed = true: also the turbo blocks, ID 0x11) or the tape is in the middle of a block;
  // otherwise gives its length (every byte: on the ZX Spectrum flag + data + checksum)
  bool beginTrapBlock(int * length, bool anySpeed = false);
  int trapByte();
  void endTrapBlock();

  // true if the next data block (control blocks skipped) is a standard speed block (or the tape is at the end)
  bool nextIsStandard();

  // real time
  void advance(int tstates);
  int earLevel()                   { return m_level; }

  // T-states to the next event of the signal: the level can't change before
  int timeToEvent()                { return m_remaining; }

  // appends a standard block (flag + data + checksum) to a TAP file (the SAVE command)
  static bool appendTAPBlock(char const * path, uint8_t const * data, int length);

  // appends a block of any speed to a TZX / CDT file, created when missing. halfZero = duration of each of the two pulses of
  // a 0 (T-states): a 1 and the pilot tone last twice, the sync pulses the same. pause = ms after the block
  static bool appendTZXBlock(char const * path, uint8_t const * data, int length, int halfZero, int pilotPulses, int pause);

private:

  enum class State {
    BlockStart,     // the block m_block starts at the next event
    Pilot,
    Sync1,
    Sync2,
    Data,
    Tone,
    Pulses,
    Direct,
    PauseStart,
    PauseLow,
    BlockEnd,
  };

  bool openFile();
  bool indexTAP(long size);
  bool indexTZX(long size);

  void startBlock();
  void processControlBlocks(bool forTrap);
  void nextEvent();
  void pulse(int duration)         { m_level ^= 1; m_remaining = duration; }

  // buffered file reading
  void seek(uint32_t pos);
  int rd8();
  int rd16()                       { int v = rd8(); return v | (rd8() << 8); }
  int rd24()                       { int v = rd16(); return v | (rd8() << 16); }
  uint32_t rd32()                  { uint32_t v = rd16(); return v | ((uint32_t) rd16() << 16); }
  int rd8At(uint32_t pos)          { seek(pos); return rd8(); }
  int rd16At(uint32_t pos)         { seek(pos); return rd16(); }
  int rd24At(uint32_t pos)         { seek(pos); return rd24(); }
  uint32_t rd32At(uint32_t pos)    { seek(pos); return rd32(); }

  static constexpr int BUFSIZE = 512;

  FILE *                 m_file;
  bool                   m_TZX;
  std::vector<uint32_t>  m_blocks;     // file offset of each block (TZX: the ID byte, TAP: the length)

  uint8_t                m_buf[BUFSIZE];
  uint32_t               m_bufStart;   // file offset of m_buf[0]
  int                    m_bufLen;
  uint32_t               m_pos;        // current read offset

  bool                   m_playing;
  bool                   m_is48K;
  int                    m_block;
  State                  m_state;
  int                    m_level;
  int                    m_remaining;  // T-states to the next event

  // current block
  int                    m_pilotLen;
  int                    m_pilotCount;
  int                    m_sync1;
  int                    m_sync2;
  int                    m_zeroLen;
  int                    m_oneLen;
  int                    m_lastBits;   // bits used in the last byte
  int                    m_pause;      // ms after the block
  uint32_t               m_dataPos;
  int                    m_dataLeft;   // bytes
  int                    m_byte;
  int                    m_bitsLeft;
  int                    m_halfBit;
  int                    m_pulsesLeft;
  int                    m_samplePeriod;

  // loops (TZX 0x24/0x25)
  int                    m_loopStart;
  int                    m_loopCount;

  // instant loading
  uint32_t               m_trapPos;
};


}   // namespace fabgl
