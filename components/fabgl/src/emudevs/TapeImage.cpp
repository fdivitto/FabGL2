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


#include <string.h>
#include <limits.h>

#include "TapeImage.h"


namespace fabgl {


// standard speed timings (T-states at 3.5 MHz)
static constexpr int STD_PILOT       = 2168;
static constexpr int STD_SYNC1       = 667;
static constexpr int STD_SYNC2       = 735;
static constexpr int STD_ZERO        = 855;
static constexpr int STD_ONE         = 1710;
static constexpr int STD_HEADERPULSES = 8063;
static constexpr int STD_DATAPULSES  = 3223;
static constexpr int TSTATES_PER_MS  = 3500;


TapeImage::TapeImage()
  : m_file(nullptr),
    m_TZX(false),
    m_bufStart(0),
    m_bufLen(0),
    m_pos(0),
    m_playing(false),
    m_is48K(true),
    m_block(0),
    m_state(State::BlockStart),
    m_level(0),
    m_remaining(INT_MAX),
    m_loopStart(0),
    m_loopCount(0),
    m_trapPos(0)
{
}


TapeImage::~TapeImage()
{
  close();
}


bool TapeImage::open(char const * path)
{
  close();
  m_file = fopen(path, "rb");
  return openFile();
}


bool TapeImage::open(void const * data, size_t size)
{
  close();
  m_file = fmemopen(const_cast<void *>(data), size, "rb");
  return openFile();
}


bool TapeImage::openFile()
{
  if (!m_file)
    return false;
  fseek(m_file, 0, SEEK_END);
  long size = ftell(m_file);
  m_bufLen = 0;
  char sig[8] = { };
  seek(0);
  for (int i = 0; i < 8; ++i)
    sig[i] = rd8();
  m_TZX = memcmp(sig, "ZXTape!\x1a", 8) == 0;
  bool ok = m_TZX ? indexTZX(size) : indexTAP(size);
  if (!ok || m_blocks.empty()) {
    close();
    return false;
  }
  rewind();
  return true;
}


void TapeImage::close()
{
  if (m_file)
    fclose(m_file);
  m_file = nullptr;
  m_blocks.clear();
  m_playing = false;
  m_block   = 0;
  m_state   = State::BlockStart;
}


bool TapeImage::indexTAP(long size)
{
  uint32_t pos = 0;
  while (pos + 2 <= (uint32_t) size) {
    int len = rd16At(pos);
    if (pos + 2 + len > (uint32_t) size)
      break;
    if (len > 0)
      m_blocks.push_back(pos);
    pos += 2 + len;
  }
  return true;
}


bool TapeImage::indexTZX(long size)
{
  uint32_t pos = 10;   // signature + version
  while (pos < (uint32_t) size) {
    uint32_t off = pos;
    int id = rd8At(pos);
    uint32_t body;
    switch (id) {
      case 0x10: body = 4 + rd16At(off + 3); break;
      case 0x11: body = 0x12 + rd24At(off + 0x10); break;
      case 0x12: body = 4; break;
      case 0x13: body = 1 + rd8At(off + 1) * 2; break;
      case 0x14: body = 0x0a + rd24At(off + 8); break;
      case 0x15: body = 8 + rd24At(off + 6); break;
      case 0x20: body = 2; break;
      case 0x21: body = 1 + rd8At(off + 1); break;
      case 0x22: body = 0; break;
      case 0x23: body = 2; break;
      case 0x24: body = 2; break;
      case 0x25: body = 0; break;
      case 0x26: body = 2 + rd16At(off + 1) * 2; break;
      case 0x27: body = 0; break;
      case 0x28: body = 2 + rd16At(off + 1); break;
      case 0x30: body = 1 + rd8At(off + 1); break;
      case 0x31: body = 2 + rd8At(off + 2); break;
      case 0x32: body = 2 + rd16At(off + 1); break;
      case 0x33: body = 1 + rd8At(off + 1) * 3; break;
      case 0x35: body = 0x14 + rd32At(off + 0x11); break;
      case 0x5a: body = 9; break;
      default:
        // 0x18, 0x19, 0x2a, 0x2b and the blocks of newer versions: a 32 bit length follows the ID
        body = 4 + rd32At(off + 1);
        break;
    }
    pos = off + 1 + body;
    if (pos > (uint32_t) size || pos <= off)
      break;
    m_blocks.push_back(off);
  }
  return true;
}


void TapeImage::seek(uint32_t pos)
{
  m_pos = pos;
}


int TapeImage::rd8()
{
  if (m_pos < m_bufStart || m_pos >= m_bufStart + m_bufLen) {
    m_bufStart = m_pos;
    fseek(m_file, m_pos, SEEK_SET);
    m_bufLen = fread(m_buf, 1, BUFSIZE, m_file);
    if (m_bufLen <= 0) {
      m_bufLen = 0;
      ++m_pos;
      return 0;
    }
  }
  return m_buf[m_pos++ - m_bufStart];
}


void TapeImage::rewind()
{
  m_playing   = false;
  m_block     = 0;
  m_state     = State::BlockStart;
  m_level     = 0;
  m_remaining = INT_MAX;
  m_loopCount = 0;
}


void TapeImage::play()
{
  if (!m_file || atEnd())
    return;
  if (!m_playing) {
    m_playing = true;
    if (m_state == State::BlockStart && m_remaining == INT_MAX)
      m_remaining = TSTATES_PER_MS;    // the first pulse 1 ms after the start
  }
}


bool TapeImage::betweenBlocks()
{
  return m_state == State::BlockStart || m_state == State::PauseStart || m_state == State::PauseLow || m_state == State::BlockEnd;
}


// control blocks (TZX) at the current position are processed (loops, jumps, stops...) until a block with a signal.
// forTrap: instant loading, pauses and stops are skipped too
void TapeImage::processControlBlocks(bool forTrap)
{
  while (m_file && m_block < blockCount()) {
    if (!m_TZX)
      return;
    uint32_t off = m_blocks[m_block];
    int id = rd8At(off);
    switch (id) {
      case 0x10:
      case 0x11:
      case 0x12:
      case 0x13:
      case 0x14:
      case 0x15:
        return;
      case 0x20:
        if (!forTrap)
          return;
        ++m_block;
        break;
      case 0x23:
      {
        int16_t rel = (int16_t) rd16At(off + 1);
        m_block += rel ? rel : 1;
        if (m_block < 0)
          m_block = 0;
        break;
      }
      case 0x24:
        m_loopCount = rd16At(off + 1);
        m_loopStart = ++m_block;
        break;
      case 0x25:
        if (m_loopCount > 1) {
          --m_loopCount;
          m_block = m_loopStart;
        } else {
          m_loopCount = 0;
          ++m_block;
        }
        break;
      case 0x2a:
        // stop the tape if in 48K mode
        ++m_block;
        if (m_is48K && !forTrap) {
          m_playing = false;
          return;
        }
        break;
      case 0x2b:
        m_level = rd8At(off + 5) ? 1 : 0;
        ++m_block;
        break;
      default:
        // descriptions, groups, unsupported blocks
        ++m_block;
        break;
    }
  }
}


// the block m_block begins (control blocks already processed)
void TapeImage::startBlock()
{
  uint32_t off = m_blocks[m_block];
  m_bitsLeft = 0;
  m_halfBit  = 0;
  if (!m_TZX) {
    int len      = rd16At(off);
    m_dataPos    = off + 2;
    m_dataLeft   = len;
    m_pilotLen   = STD_PILOT;
    m_pilotCount = rd8At(m_dataPos) < 128 ? STD_HEADERPULSES : STD_DATAPULSES;
    m_sync1      = STD_SYNC1;
    m_sync2      = STD_SYNC2;
    m_zeroLen    = STD_ZERO;
    m_oneLen     = STD_ONE;
    m_lastBits   = 8;
    m_pause      = 1000;
    m_state      = State::Pilot;
    return;
  }
  int id = rd8At(off);
  switch (id) {
    case 0x10:
      m_pause      = rd16At(off + 1);
      m_dataLeft   = rd16At(off + 3);
      m_dataPos    = off + 5;
      m_pilotLen   = STD_PILOT;
      m_pilotCount = rd8At(m_dataPos) < 128 ? STD_HEADERPULSES : STD_DATAPULSES;
      m_sync1      = STD_SYNC1;
      m_sync2      = STD_SYNC2;
      m_zeroLen    = STD_ZERO;
      m_oneLen     = STD_ONE;
      m_lastBits   = 8;
      m_state      = State::Pilot;
      break;
    case 0x11:
      seek(off + 1);
      m_pilotLen   = rd16();
      m_sync1      = rd16();
      m_sync2      = rd16();
      m_zeroLen    = rd16();
      m_oneLen     = rd16();
      m_pilotCount = rd16();
      m_lastBits   = rd8();
      m_pause      = rd16();
      m_dataLeft   = rd24();
      m_dataPos    = off + 0x13;
      m_state      = State::Pilot;
      break;
    case 0x12:
      m_pilotLen   = rd16At(off + 1);
      m_pilotCount = rd16At(off + 3);
      m_state      = State::Tone;
      break;
    case 0x13:
      m_pulsesLeft = rd8At(off + 1);
      m_dataPos    = off + 2;
      m_state      = State::Pulses;
      break;
    case 0x14:
      seek(off + 1);
      m_zeroLen    = rd16();
      m_oneLen     = rd16();
      m_lastBits   = rd8();
      m_pause      = rd16();
      m_dataLeft   = rd24();
      m_dataPos    = off + 0x0b;
      m_state      = State::Data;
      break;
    case 0x15:
      seek(off + 1);
      m_samplePeriod = rd16();
      m_pause      = rd16();
      m_lastBits   = rd8();
      m_dataLeft   = rd24();
      m_dataPos    = off + 9;
      m_state      = State::Direct;
      break;
    default:
      m_state = State::BlockEnd;
      break;
  }
  if (m_lastBits < 1 || m_lastBits > 8)
    m_lastBits = 8;
}


// the current event (pulse, pause) is over: schedules the next one
void TapeImage::nextEvent()
{
  while (true) {
    switch (m_state) {

      case State::BlockStart:
        processControlBlocks(false);
        if (!m_playing || atEnd()) {
          m_playing   = false;
          m_remaining = INT_MAX;
          return;
        }
        if (m_TZX && rd8At(m_blocks[m_block]) == 0x20) {
          // pause, or stop the tape (0 ms)
          int ms = rd16At(m_blocks[m_block] + 1);
          ++m_block;
          if (ms == 0) {
            m_playing   = false;
            m_remaining = INT_MAX;
            return;
          }
          m_level     = 0;
          m_remaining = ms * TSTATES_PER_MS;
          return;
        }
        startBlock();
        break;

      case State::Pilot:
        if (m_pilotCount > 0) {
          --m_pilotCount;
          pulse(m_pilotLen);
          return;
        }
        m_state = State::Sync1;
        break;

      case State::Sync1:
        m_state = State::Sync2;
        if (m_sync1) {
          pulse(m_sync1);
          return;
        }
        break;

      case State::Sync2:
        m_state = State::Data;
        if (m_sync2) {
          pulse(m_sync2);
          return;
        }
        break;

      case State::Data:
        if (m_bitsLeft == 0) {
          if (m_dataLeft == 0) {
            m_state = State::PauseStart;
            break;
          }
          m_byte     = rd8At(m_dataPos++);
          m_bitsLeft = --m_dataLeft == 0 ? m_lastBits : 8;
          m_halfBit  = 0;
        }
        pulse((m_byte & 0x80) ? m_oneLen : m_zeroLen);
        if (++m_halfBit == 2) {
          m_halfBit = 0;
          m_byte  <<= 1;
          --m_bitsLeft;
        }
        return;

      case State::Tone:
        if (m_pilotCount > 0) {
          --m_pilotCount;
          pulse(m_pilotLen);
          return;
        }
        m_state = State::BlockEnd;
        break;

      case State::Pulses:
        if (m_pulsesLeft > 0) {
          --m_pulsesLeft;
          int len = rd16At(m_dataPos);
          m_dataPos += 2;
          pulse(len);
          return;
        }
        m_state = State::BlockEnd;
        break;

      case State::Direct:
        // one bit per sample: the level itself
        if (m_bitsLeft == 0) {
          if (m_dataLeft == 0) {
            m_state = State::PauseStart;
            break;
          }
          m_byte     = rd8At(m_dataPos++);
          m_bitsLeft = --m_dataLeft == 0 ? m_lastBits : 8;
        }
        m_level     = (m_byte & 0x80) ? 1 : 0;
        m_byte    <<= 1;
        --m_bitsLeft;
        m_remaining = m_samplePeriod;
        return;

      case State::PauseStart:
        if (m_pause == 0) {
          m_state = State::BlockEnd;
          break;
        }
        // the edge that ends the last pulse stays for 1 ms, then the level goes low for the rest of the pause
        m_level    ^= 1;
        m_state     = State::PauseLow;
        m_remaining = TSTATES_PER_MS;
        return;

      case State::PauseLow:
        m_level     = 0;
        m_state     = State::BlockEnd;
        m_remaining = m_pause > 1 ? (m_pause - 1) * TSTATES_PER_MS : 1;
        return;

      case State::BlockEnd:
        ++m_block;
        m_state = State::BlockStart;
        break;
    }
  }
}


void TapeImage::advance(int tstates)
{
  if (!m_playing)
    return;
  while (tstates >= m_remaining) {
    tstates -= m_remaining;
    nextEvent();
    if (!m_playing)
      return;
  }
  m_remaining -= tstates;
}


bool TapeImage::beginTrapBlock(int * length, bool anySpeed)
{
  if (!m_file)
    return false;
  if (m_state != State::BlockStart) {
    // a pause after a block can be skipped; a block in progress can't
    if (m_state != State::PauseStart && m_state != State::PauseLow && m_state != State::BlockEnd)
      return false;
    ++m_block;
    m_state = State::BlockStart;
  }
  m_remaining = INT_MAX;
  processControlBlocks(true);
  if (atEnd())
    return false;
  uint32_t off = m_blocks[m_block];
  if (!m_TZX) {
    *length   = rd16At(off);
    m_trapPos = off + 2;
    return true;
  }
  int id = rd8At(off);
  if (id == 0x11 && anySpeed) {
    *length   = rd24At(off + 0x10);
    m_trapPos = off + 0x13;
    return true;
  }
  if (id != 0x10)
    return false;
  *length   = rd16At(off + 3);
  m_trapPos = off + 5;
  return true;
}


int TapeImage::trapByte()
{
  return rd8At(m_trapPos++);
}


void TapeImage::endTrapBlock()
{
  ++m_block;
  m_state = State::BlockStart;
  m_playing = false;
}


bool TapeImage::nextIsStandard()
{
  if (!m_file)
    return true;
  if (m_state != State::BlockStart)
    return false;
  int saveBlock = m_block, saveLoopStart = m_loopStart, saveLoopCount = m_loopCount;
  bool saveLevel = m_level;
  processControlBlocks(true);
  bool result = atEnd() || !m_TZX || rd8At(m_blocks[m_block]) == 0x10;
  m_block     = saveBlock;
  m_loopStart = saveLoopStart;
  m_loopCount = saveLoopCount;
  m_level     = saveLevel;
  return result;
}


bool TapeImage::appendTAPBlock(char const * path, uint8_t const * data, int length)
{
  auto f = fopen(path, "ab");
  if (!f)
    return false;
  uint8_t len[2] = { (uint8_t) length, (uint8_t) (length >> 8) };
  bool ok = fwrite(len, 1, 2, f) == 2 && fwrite(data, 1, length, f) == (size_t) length;
  fclose(f);
  return ok;
}


bool TapeImage::appendTZXBlock(char const * path, uint8_t const * data, int length, int halfZero, int pilotPulses, int pause)
{
  auto f = fopen(path, "ab");
  if (!f)
    return false;
  bool ok = true;
  fseek(f, 0, SEEK_END);
  if (ftell(f) == 0)
    ok = fwrite("ZXTape!\x1a\x01\x14", 1, 10, f) == 10;
  int const words[6] = { halfZero * 2, halfZero, halfZero, halfZero, halfZero * 2, pilotPulses };
  uint8_t head[19] = { 0x11 };
  for (int i = 0; i < 6; ++i) {
    head[1 + i * 2] = words[i];
    head[2 + i * 2] = words[i] >> 8;
  }
  head[13] = 8;
  head[14] = pause;
  head[15] = pause >> 8;
  head[16] = length;
  head[17] = length >> 8;
  head[18] = length >> 16;
  ok = ok && fwrite(head, 1, sizeof(head), f) == sizeof(head) && fwrite(data, 1, length, f) == (size_t) length;
  return fclose(f) == 0 && ok;
}


}   // namespace fabgl
