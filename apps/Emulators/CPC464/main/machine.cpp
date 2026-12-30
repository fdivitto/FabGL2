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
#include <stdlib.h>

#include "esp_heap_caps.h"

#include "machine.h"


#pragma GCC optimize ("O2")


using fabgl::Z80;


namespace cpc {


// microseconds of the instructions without prefix (conditional ones: not taken)
static const uint8_t MainTime[256] = {
  1, 3, 2, 2, 1, 1, 2, 1, 1, 3, 2, 2, 1, 1, 2, 1,
  3, 3, 2, 2, 1, 1, 2, 1, 3, 3, 2, 2, 1, 1, 2, 1,
  2, 3, 5, 2, 1, 1, 2, 1, 2, 3, 5, 2, 1, 1, 2, 1,
  2, 3, 4, 2, 3, 3, 3, 1, 2, 3, 4, 2, 1, 1, 2, 1,
  1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 2, 1,
  1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 2, 1,
  1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 2, 1,
  2, 2, 2, 2, 2, 2, 1, 2, 1, 1, 1, 1, 1, 1, 2, 1,
  1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 2, 1,
  1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 2, 1,
  1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 2, 1,
  1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 2, 1,
  2, 3, 3, 3, 3, 4, 2, 4, 2, 3, 3, 1, 3, 5, 2, 4,
  2, 3, 3, 3, 3, 4, 2, 4, 2, 1, 3, 3, 3, 1, 2, 4,
  2, 3, 3, 6, 3, 4, 2, 4, 2, 1, 3, 1, 3, 1, 2, 4,
  2, 3, 3, 1, 3, 4, 2, 4, 2, 2, 3, 1, 3, 1, 2, 4,
};

// prefix ED (block instructions: not repeated)
static const uint8_t EDTime[256] = {
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  4, 4, 4, 6, 2, 4, 2, 3, 4, 4, 4, 6, 2, 4, 2, 3,
  4, 4, 4, 6, 2, 4, 2, 3, 4, 4, 4, 6, 2, 4, 2, 3,
  4, 4, 4, 6, 2, 4, 2, 5, 4, 4, 4, 6, 2, 4, 2, 5,
  4, 4, 4, 6, 2, 4, 2, 2, 4, 4, 4, 6, 2, 4, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  5, 4, 5, 5, 2, 2, 2, 2, 5, 4, 5, 5, 2, 2, 2, 2,
  5, 4, 5, 5, 2, 2, 2, 2, 5, 4, 5, 5, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
};

// prefixes DD and FD (DD CB and FD CB: see instructionTime())
static const uint8_t IndexTime[256] = {
  2, 4, 3, 3, 2, 2, 3, 2, 2, 4, 3, 3, 2, 2, 3, 2,
  4, 4, 3, 3, 2, 2, 3, 2, 4, 4, 3, 3, 2, 2, 3, 2,
  3, 4, 6, 3, 2, 2, 3, 2, 3, 4, 6, 3, 2, 2, 3, 2,
  3, 4, 5, 3, 6, 6, 6, 2, 3, 4, 5, 3, 2, 2, 3, 2,
  2, 2, 2, 2, 2, 2, 5, 2, 2, 2, 2, 2, 2, 2, 5, 2,
  2, 2, 2, 2, 2, 2, 5, 2, 2, 2, 2, 2, 2, 2, 5, 2,
  2, 2, 2, 2, 2, 2, 5, 2, 2, 2, 2, 2, 2, 2, 5, 2,
  5, 5, 5, 5, 5, 5, 2, 5, 2, 2, 2, 2, 2, 2, 5, 2,
  2, 2, 2, 2, 2, 2, 5, 2, 2, 2, 2, 2, 2, 2, 5, 2,
  2, 2, 2, 2, 2, 2, 5, 2, 2, 2, 2, 2, 2, 2, 5, 2,
  2, 2, 2, 2, 2, 2, 5, 2, 2, 2, 2, 2, 2, 2, 5, 2,
  2, 2, 2, 2, 2, 2, 5, 2, 2, 2, 2, 2, 2, 2, 5, 2,
  3, 4, 4, 4, 4, 5, 3, 5, 3, 4, 4, 2, 4, 6, 3, 5,
  3, 4, 4, 4, 4, 5, 3, 5, 3, 2, 4, 4, 4, 1, 3, 5,
  3, 4, 4, 7, 4, 5, 3, 5, 3, 2, 4, 2, 4, 1, 3, 5,
  3, 4, 4, 2, 4, 5, 3, 5, 3, 3, 4, 2, 4, 1, 3, 5,
};


// reads of the cassette input in a slice that start the tape (a loader waiting for the signal)
static constexpr int LOADER_POLLS      = 200;
// slices without reads that stop the tape (between two blocks)
static constexpr int TAPE_IDLE_SLICES  = 100;

// fast loading: pictures not shown after each shown one
static constexpr int FAST_FRAME_SKIP   = 7;

// level of the tape signal in the speaker
static constexpr int TAPE_LEVEL        = 600;

// blocks of the tape: identification byte (sync), segments of 256 bytes with a CRC, trailer
static constexpr int SEGMENT           = 256;

// blocks written by SAVE: half of a 0 (T-states at 3.5 MHz) at 1000 baud, the speed of SPEED WRITE 0
static constexpr int SAVE_HALF_ZERO    = 1167;
static constexpr int SAVE_PILOT        = 4096;


Machine::Machine()
  : m_ROM(nullptr),
    m_RAM(),
    m_read(),
    m_brand(Brand::Amstrad),
    m_printerContext(nullptr),
    m_printerCallback(nullptr),
    m_soundContext(nullptr),
    m_soundCallback(nullptr),
    m_playPressed(true),
    m_tapeTraps(true),
    m_saveFile(nullptr),
    m_fast(false),
    m_tapeRead(false),
    m_loopValid(false),
    m_loopPC(-1),
    m_loopUsed(0),
    m_ROMRead(-1),
    m_ROMWrite(-1)
{
  m_Z80.setCallbacks(this, readByte, writeByte, readWord, writeWord, readIO, writeIO);
}


Machine::~Machine()
{
  for (auto p : m_RAM)
    heap_caps_free(p);
}


bool Machine::begin(uint8_t const * ROM, int internalReserve)
{
  m_ROM = ROM;
  for (auto & p : m_RAM)
    if (!p) {
      constexpr uint32_t INTERNAL = MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL;
      if (internalReserve && (int) heap_caps_get_free_size(INTERNAL) < internalReserve + 16384)
        p = (uint8_t *) heap_caps_malloc(16384, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
      if (!p)
        p = (uint8_t *) heap_caps_malloc(16384, INTERNAL);
      if (!p)
        return false;
    }
  if (!m_video.begin())
    return false;
  m_video.setMemory(m_RAM);
  m_AY.setClock(1000000, SAMPLE_RATE);
  findTapeRoutines();
  reset();
  return true;
}


bool Machine::validROM(uint8_t const * ROM)
{
  // operating system: LD BC,7F89h / OUT (C),C (Gate Array: mode 1, upper ROM disabled). BASIC: foreground ROM (80h)
  static const uint8_t start[5] = { 0x01, 0x89, 0x7f, 0xed, 0x49 };
  return memcmp(ROM, start, sizeof(start)) == 0 && ROM[0x4000] == 0x80;
}


void Machine::reset()
{
  for (auto p : m_RAM)
    memset(p, 0, 16384);
  m_Z80.reset();
  m_video.reset();
  m_AY.reset();
  updatePaging();

  m_t           = 0;
  m_IOTime      = 0;
  m_videoT      = 0;
  m_videoNext   = 0;
  m_lastStatus  = 0;
  m_halted      = false;

  m_portA       = 0;
  m_portB       = 0;
  m_portC       = 0;
  m_PPIControl  = 0x9b;    // every port is an input
  m_printerPort = 0;
  releaseAllKeys();

  m_rendered    = 0;
  m_dcIn        = 0;
  m_dcOut       = 0;

  m_tape.stop();
  m_tapeT       = 0;
  m_tapePolls   = 0;
  m_loopPC      = -1;
  m_idleSlices  = 0;
  memset(m_tapeSound, 0, sizeof(m_tapeSound));
}


void Machine::updatePaging()
{
  int config = m_video.ROMConfig();
  m_read[0]  = (config & 0x04) ? m_RAM[0] : m_ROM;
  m_read[1]  = m_RAM[1];
  m_read[2]  = m_RAM[2];
  m_read[3]  = (config & 0x08) ? m_RAM[3] : m_ROM + 0x4000;   // no expansion ROMs: BASIC answers to every number
}


void Machine::setKey(int key, bool down)
{
  if (key < 0 || key >= KEY_COUNT)
    return;
  if (down)
    m_keyRow[key >> 3] &= ~(1 << (key & 7));
  else
    m_keyRow[key >> 3] |= 1 << (key & 7);
}


void Machine::releaseAllKeys()
{
  memset(m_keyRow, 0xff, sizeof(m_keyRow));
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// CPU callbacks


int Machine::readByte(void * context, int addr)
{
  auto m = (Machine *) context;
  return m->m_read[addr >> 14][addr & 0x3fff];
}


// the writes always go to the RAM, also below a ROM
void Machine::writeByte(void * context, int addr, int value)
{
  auto m = (Machine *) context;
  m->m_RAM[addr >> 14][addr & 0x3fff] = value;
}


int Machine::readWord(void * context, int addr)
{
  return readByte(context, addr & 0xffff) | (readByte(context, (addr + 1) & 0xffff) << 8);
}


void Machine::writeWord(void * context, int addr, int value)
{
  writeByte(context, addr & 0xffff, value & 0xff);
  writeByte(context, (addr + 1) & 0xffff, (value >> 8) & 0xff);
}


int Machine::readIO(void * context, int addr)
{
  return ((Machine *) context)->readPort(addr);
}


void Machine::writeIO(void * context, int addr, int value)
{
  ((Machine *) context)->writePort(addr, value);
}


// the chips decode only one address line each: an address can select more than one of them
void Machine::writePort(int addr, int value)
{
  int t = m_IOTime;

  if ((addr & 0xc000) == 0x4000) {
    // Gate Array
    syncVideo(t);
    m_video.writeGateArray(value);
    if ((value & 0xc0) == 0x80)
      updatePaging();
  }

  if ((addr & 0x4000) == 0) {
    // CRTC
    syncVideo(t);
    m_video.writeCRTC((addr >> 8) & 3, value);
    m_videoNext = m_videoT + m_video.timeToInterrupt();
  }

  if ((addr & 0x1000) == 0) {
    // printer: the character is taken when the strobe (bit 7) goes on
    if ((value & 0x80) && !(m_printerPort & 0x80) && m_printerCallback)
      m_printerCallback(m_printerContext, value & 0x7f);
    m_printerPort = value;
  }

  if ((addr & 0x0800) == 0) {
    // PPI
    switch ((addr >> 8) & 3) {
      case 0:
        m_portA = value;
        updatePSG(true);
        break;
      case 1:
        m_portB = value;
        break;
      case 2:
        writePortC(value);
        break;
      case 3:
        writePPIControl(value);
        break;
    }
  }
}


int Machine::readPort(int addr)
{
  int t = m_IOTime;
  int r = 0xff;

  if ((addr & 0x4000) == 0 && (addr & 0x0200)) {
    syncVideo(t);
    r &= m_video.readCRTC((addr >> 8) & 3);
  }

  if ((addr & 0x0800) == 0) {
    switch ((addr >> 8) & 3) {
      case 0:
        r &= (m_PPIControl & 0x10) ? readPSG() : m_portA;
        break;
      case 1:
        if (m_PPIControl & 0x02) {
          syncVideo(t);
          ++m_tapePolls;
          if (m_tape.isPlaying()) {
            syncTape(t);
            m_tapeRead = m_fast;
          }
          r &= (m_video.VSync() ? 0x01 : 0) |
               ((int) m_brand << 1) |
               0x10 |                                      // 50 Hz
               0x20 |                                      // no expansion device
               (m_printerCallback ? 0 : 0x40) |            // printer busy
               (m_tape.isPlaying() && m_tape.earLevel() ? 0x80 : 0);
        } else
          r &= m_portB;
        break;
      case 2:
        // the halves used as inputs read 1
        r &= m_portC | ((m_PPIControl & 0x08) ? 0xf0 : 0) | ((m_PPIControl & 0x01) ? 0x0f : 0);
        break;
      default:
        break;
    }
  }

  return r;
}


void Machine::writePPIControl(uint8_t value)
{
  if (value & 0x80) {
    // configuration: the outputs are cleared
    m_PPIControl = value;
    m_portA      = 0;
    m_portB      = 0;
    writePortC(0);
  } else {
    // changes a bit of the port C
    int bit = 1 << ((value >> 1) & 7);
    writePortC((value & 1) ? m_portC | bit : m_portC & ~bit);
  }
}


// bits 0-3: row of the keyboard, 4: motor of the recorder, 5: signal to the recorder, 6-7: function of the PSG
void Machine::writePortC(uint8_t value)
{
  uint8_t changed = m_portC ^ value;
  m_portC = value;
  if (changed & 0xc0)
    updatePSG(false);
}


// the data bus of the PSG is the port A of the PPI
void Machine::updatePSG(bool dataWritten)
{
  if (m_PPIControl & 0x10)
    return;      // port A used as input
  switch (m_portC >> 6) {
    case 2:
      renderSound(m_IOTime);
      m_AY.writeData(m_portA);
      break;
    case 3:
      m_AY.selectRegister(m_portA);
      break;
    default:
      break;
  }
}


uint8_t Machine::readPSG()
{
  if ((m_portC >> 6) != 1)
    return 0xff;
  if (m_AY.selectedRegister() == 14 && !(m_AY.read(7) & 0x40))
    return m_keyRow[m_portC & 0x0f];     // the I/O port of the PSG reads the keyboard
  return m_AY.readData();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// time


void Machine::syncVideo(int t)
{
  if (t > m_videoT) {
    m_video.run(t - m_videoT);
    m_videoT = t;
  }
  m_videoNext = m_videoT + m_video.timeToInterrupt();
}


// moves the tape, one sample of sound at a time
void Machine::syncTape(int t)
{
  if (m_fast && m_tapeT < t) {
    // not heard
    m_tape.advance((t * 7) / 2 - (m_tapeT * 7) / 2);
    m_tapeT = t;
    return;
  }
  while (m_tapeT < t) {
    int end = (m_tapeT / SAMPLE_MICROS + 1) * SAMPLE_MICROS;
    if (end > t)
      end = t;
    // 3.5 units per microsecond
    m_tape.advance((end * 7) / 2 - (m_tapeT * 7) / 2);
    if (m_tape.earLevel() && m_tapeT < SLICE_MICROS) {
      int sample = m_tapeT / SAMPLE_MICROS;
      m_tapeSound[sample >> 3] |= 1 << (sample & 7);
    }
    m_tapeT = end;
  }
}


void Machine::renderSound(int t)
{
  if (m_fast)
    return;
  int n = t / SAMPLE_MICROS;
  if (n > SLICE_SAMPLES)
    n = SLICE_SAMPLES;
  if (n > m_rendered) {
    m_AY.render(m_samples + m_rendered, n - m_rendered, false);
    m_rendered = n;
  }
}


void Machine::flushSound()
{
  if (m_fast) {
    m_rendered = 0;
    return;
  }
  renderSound(SLICE_MICROS);
  m_rendered = 0;
  // the tape is heard, not very loud
  if (m_tape.isPlaying()) {
    for (int i = 0; i < SLICE_SAMPLES; ++i)
      if (m_tapeSound[i >> 3] & (1 << (i & 7)))
        m_samples[i] += TAPE_LEVEL;
    memset(m_tapeSound, 0, sizeof(m_tapeSound));
  }
  // DC blocker (the channels of the AY are unipolar)
  for (auto & s : m_samples) {
    int32_t x = s;
    m_dcOut = x - m_dcIn + ((m_dcOut * 32604) >> 15);
    m_dcIn  = x;
    int32_t y = m_dcOut;
    s = y > 32767 ? 32767 : (y < -32767 ? -32767 : y);
  }
  if (m_soundCallback)
    m_soundCallback(m_soundContext, m_samples, SLICE_SAMPLES);
}


// microseconds of the instruction just executed (tstates: the ones of a Z80 without wait states, they tell if a
// conditional instruction was taken)
inline int Machine::instructionTime(int op, int op2, int op4, int tstates)
{
  switch (op) {
    case 0xcb:
      if ((op2 & 7) == 6)
        return (op2 >> 6) == 1 ? 3 : 4;
      return 2;
    case 0xdd:
    case 0xfd:
      if (op2 == 0xcb)
        return (op4 >> 6) == 1 ? 6 : 7;
      return IndexTime[op2];
    case 0xed:
      if ((op2 & 0xf4) == 0xb0 && tstates > 16)
        return 6;    // LDIR, CPIR, INIR, OTIR... repeated
      return EDTime[op2];
    case 0x10:
      return tstates > 8 ? 4 : 3;
    case 0x20:
    case 0x28:
    case 0x30:
    case 0x38:
      return tstates > 7 ? 3 : 2;
    default:
      if (op >= 0xc0) {
        if ((op & 7) == 0)
          return tstates > 5 ? 4 : 2;
        if ((op & 7) == 4)
          return tstates > 10 ? 5 : 3;
      }
      return MainTime[op];
  }
}


void Machine::setFast(bool value)
{
  if (value == m_fast)
    return;
  m_fast   = value;
  m_loopPC = -1;
  m_video.setFrameSkip(value ? FAST_FRAME_SKIP : 0);
  memset(m_tapeSound, 0, sizeof(m_tapeSound));
}


// The loaders wait for the changes of the tape signal with a loop like this one, executed tens of times for each pulse:
//    loop:  INC B / RET Z / IN A,(C) / XOR C / AND 80h / JR Z,loop
// While the signal doesn't change, every turn is equal to the previous one except for a counter. After two equal turns
// skipLoop() moves the time and the counter forward, up to just before the next change of something the loop can see.
// traceLoop() checks the instructions of the turn: only the ones below, whose effects are known, are accepted


// bits of m_loopUsed: registers B C D E H L (HL) A. The implicit uses of A aren't marked: it is never accepted as a counter
inline void Machine::traceLoop(int op, int op2)
{
  if (op >= 0xa0 && op < 0xb8) {
    // AND, XOR, OR with a register
    if ((op & 7) == 6)
      m_loopValid = false;
    m_loopUsed |= 1 << (op & 7);
    return;
  }
  if (op >= 0x40 && op < 0x80) {
    // LD A,r. The other destinations aren't used
    if ((op & 0xf8) != 0x78 || (op & 7) == 6)
      m_loopValid = false;
    m_loopUsed |= 1 << (op & 7);
    return;
  }
  switch (op) {
    case 0x04: case 0x0c: case 0x14: case 0x1c: case 0x24: case 0x2c:     // INC r
    case 0x05: case 0x0d: case 0x15: case 0x1d: case 0x25: case 0x2d:     // DEC r
    case 0x10:                                                            // DJNZ
    case 0x00:                                                            // NOP
    case 0x3e:                                                            // LD A,n
    case 0x07: case 0x0f: case 0x17: case 0x1f:                           // RLCA, RRCA, RLA, RRA
    case 0x2f: case 0x37:                                                 // CPL, SCF
    case 0xe6: case 0xee: case 0xf6:                                      // AND n, XOR n, OR n
    case 0x18: case 0x20: case 0x28: case 0x30: case 0x38:                // JR
    case 0xc3: case 0xc2: case 0xca: case 0xd2: case 0xda:                // JP, JP NZ, Z, NC, C
    case 0xc0: case 0xc8: case 0xd0: case 0xd8:                           // RET NZ, Z, NC, C
    case 0xdb:                                                            // IN A,(n)
      break;
    case 0xed:
      if ((op2 & 0xc7) == 0x40 && op2 != 0x70)
        m_loopUsed |= 1;                                                  // IN r,(C): the port is B
      else
        m_loopValid = false;
      break;
    default:
      m_loopValid = false;
      break;
  }
}


// The loop of the ROM is different, the counter goes through A:
//    LD A,C / ADD A,2 / LD C,A / JR C,exit / IN A,(C) / XOR L / AND 80h / JR NZ,loop
bool Machine::isROMLoop(int pc)
{
  static const uint8_t code[13] = { 0x79, 0xc6, 0x02, 0x4f, 0x38, 0x0e, 0xed, 0x78, 0xad, 0xe6, 0x80, 0x20, 0xf3 };
  if (peek(pc) != 0xed)
    return false;
  for (int i = 0; i < 13; ++i)
    if (peek((pc - 6 + i) & 0xffff) != code[i])
      return false;
  return true;
}


// Delay of the ROM, two seconds before each block for the motor of the recorder: DEC BC / LD A,B / OR C / JR NZ,(DEC BC).
// The last turn before the event is executed: it sets A and the flags
void Machine::skipMotorDelay(int pc)
{
  if (peek((pc + 1) & 0xffff) != 0x78 || peek((pc + 2) & 0xffff) != 0xb1 || peek((pc + 3) & 0xffff) != 0x20 || peek((pc + 4) & 0xffff) != 0xfb)
    return;
  int BC    = m_Z80.readRegWord(Z80_BC);
  int turns = ((BC - 1) & 0xffff) - 1;
  int end   = m_Z80.getIFF1() && m_videoNext < SLICE_MICROS ? m_videoNext : SLICE_MICROS;
  int max   = (end - 1 - m_t) / 7 - 1;
  if (max < turns)
    turns = max;
  if (turns > 0) {
    m_Z80.writeRegWord(Z80_BC, BC - turns);
    int r = m_Z80.getR();
    m_Z80.setR((r & 0x80) | ((r + turns * 4) & 0x7f));
    m_t += turns * 7;
  }
}


// Delays: DEC A / JR NZ,(DEC A) and DJNZ to itself. Moves forward to the last turn (or to the next event), before the instruction
inline void Machine::skipDelay(int pc, int op)
{
  bool DJNZ = op == 0x10;
  if (DJNZ ? peek((pc + 1) & 0xffff) != 0xfe : (peek((pc + 1) & 0xffff) != 0x20 || peek((pc + 2) & 0xffff) != 0xfd))
    return;
  int reg   = DJNZ ? Z80_B : Z80_A;
  int turns = ((m_Z80.readRegByte(reg) - 1) & 0xff);
  int end   = m_Z80.getIFF1() && m_videoNext < SLICE_MICROS ? m_videoNext : SLICE_MICROS;
  int max   = (end - 1 - m_t) / 4;      // both take 4 microseconds
  if (max < turns)
    turns = max;
  if (turns > 0) {
    m_Z80.writeRegByte(reg, m_Z80.readRegByte(reg) - turns);
    int r = m_Z80.getR();
    m_Z80.setR((r & 0x80) | ((r + turns * (DJNZ ? 1 : 2)) & 0x7f));
    m_t += turns * 4;
  }
}


// called after an instruction that has read the tape
void Machine::skipLoop(int pc)
{
  LoopState s;
  s.t     = m_t;
  s.R     = m_Z80.getR();
  int AF  = m_Z80.readRegWord(Z80_AF);
  s.carry = AF & 1;
  int BC  = m_Z80.readRegWord(Z80_BC), DE = m_Z80.readRegWord(Z80_DE), HL = m_Z80.readRegWord(Z80_HL);
  s.reg[0] = BC >> 8; s.reg[1] = BC;
  s.reg[2] = DE >> 8; s.reg[3] = DE;
  s.reg[4] = HL >> 8; s.reg[5] = HL;
  s.reg[6] = 0;       s.reg[7] = AF >> 8;

  bool ROMLoop = pc == m_loopPC && !m_loopValid && isROMLoop(pc);
  if (pc == m_loopPC && (m_loopValid || ROMLoop) && s.carry == m_loop.carry) {
    int period  = s.t - m_loop.t;
    int counter = -1, step = 0, changed = 0;
    for (int i = 0; i < 8; ++i)
      if (s.reg[i] != m_loop.reg[i]) {
        ++changed;
        counter = i;
        step    = (int8_t) (s.reg[i] - m_loop.reg[i]);
      }
    if (period > 0 && (changed == 0 || (changed == 1 && counter != 7 && (ROMLoop ? counter == 1 && step == 2 : (step == 1 || step == -1) && !(m_loopUsed & (1 << counter)))))) {
      // time in which the loop reads the same value from the port, and isn't interrupted
      int time   = m_tape.timeToEvent() / 7 * 2 - 1;
      int stable = m_video.stableVSyncTime();
      if (stable < time)
        time = stable;
      if (SLICE_MICROS - 1 - m_t < time)
        time = SLICE_MICROS - 1 - m_t;
      if (m_Z80.getIFF1() && m_videoNext - 1 - m_t < time)
        time = m_videoNext - 1 - m_t;
      int turns = time > 0 ? time / period : 0;
      // the counter must not reach 0
      if (changed) {
        int left = step > 0 ? (254 - s.reg[counter]) / step : s.reg[counter] - 2;
        if (left < turns)
          turns = left;
      }
      if (turns > 0) {
        m_t         += turns * period;
        m_tapePolls += turns;
        int dR = (s.R - m_loop.R) & 0x7f;
        s.R = (s.R & 0x80) | ((s.R + turns * dR) & 0x7f);
        m_Z80.setR(s.R);
        if (changed) {
          s.reg[counter] += turns * step;
          int r = counter & ~1;
          m_Z80.writeRegWord(r == 0 ? Z80_BC : (r == 2 ? Z80_DE : Z80_HL), (s.reg[r] << 8) | s.reg[r + 1]);
        }
        s.t = m_t;
      }
    }
  }

  m_loop      = s;
  m_loopPC    = pc;
  m_loopValid = true;
  m_loopUsed  = 0;
}


// runs the CPU up to the end of the slice. FAST = true: skips the loops waiting for the tape
template <bool FAST>
void Machine::execute()
{
  while (m_t < SLICE_MICROS) {

    // interrupts: requested by the Gate Array, not accepted just after EI
    if (m_t >= m_videoNext)
      syncVideo(m_t);
    if (m_video.interruptRequest() && m_Z80.getIFF1() && m_lastStatus != fabgl::Z80_STATUS_EI) {
      m_video.interruptAcknowledge();
      m_loopPC = -1;
      m_Z80.IRQ(0xff);
      m_t         += m_Z80.getIM() == 2 ? 7 : 5;
      m_lastStatus = 0;
      m_halted     = false;
      continue;
    }

    if (m_halted) {
      // the CPU waits for an interrupt (PC already after HALT)
      int next = m_videoNext < SLICE_MICROS ? m_videoNext : SLICE_MICROS;
      int r    = m_Z80.getR();
      m_Z80.setR((r & 0x80) | ((r + next - m_t) & 0x7f));
      m_t = next;
      m_lastStatus = 0;
      continue;
    }

    int pc  = m_Z80.getPC();
    int op  = peek(pc);

    // tape routines of the ROM
    if ((pc == m_ROMRead || pc == m_ROMWrite) && m_read[0] == m_ROM) {
      m_IOTime = m_t;
      if (pc == m_ROMRead ? trapRead() : trapWrite())
        continue;
    }

    if (FAST && m_lastStatus != fabgl::Z80_STATUS_EI) {
      if (op == 0x3d || op == 0x10)
        skipDelay(pc, op);
      else if (op == 0x0b)
        skipMotorDelay(pc);
    }

    int op2 = 0, op4 = 0;
    if (op == 0xed || op == 0xcb) {
      op2      = peek(pc + 1);
      m_IOTime = m_t + (op == 0xed && op2 >= 0xa0 ? 4 : 3);
    } else if (op == 0xdd || op == 0xfd) {
      op2      = peek(pc + 1);
      op4      = op2 == 0xcb ? peek(pc + 3) : 0;
      m_IOTime = m_t + 3;
    } else
      m_IOTime = m_t + 2;

    int T        = m_Z80.step();
    m_lastStatus = m_Z80.getStatus();
    m_halted     = m_lastStatus == fabgl::Z80_STATUS_HALT;
    m_t         += instructionTime(op, op2, op4, T);

    if (FAST) {
      if (m_loopValid)
        traceLoop(op, op2);
      if (m_tapeRead) {
        m_tapeRead = false;
        skipLoop(pc);
      }
    }
  }
}


void Machine::runSlice()
{
  m_tapePolls = 0;

  if (m_fast)
    execute<true>();
  else
    execute<false>();

  // end of the slice (the last instruction may be a few microseconds after it)
  syncVideo(m_t);
  if (m_tape.isPlaying())
    syncTape(m_t);
  flushSound();

  if (m_tape.isPlaying()) {
    // instant loading: stops when the loader has gone but has left the motor on (between two blocks)
    m_idleSlices = m_tapePolls ? 0 : m_idleSlices + 1;
    // The motor is checked here because the ROM clears the port for a moment at every scan of the keyboard
    if (!m_playPressed || !motorOn() || (m_tapeTraps && m_idleSlices > TAPE_IDLE_SLICES && m_tape.betweenBlocks()))
      m_tape.stop();
  } else if (m_playPressed && motorOn() && m_tape.isOpen() && !m_tape.atEnd() && (!m_tapeTraps || m_tapePolls > LOADER_POLLS)) {
    // the tape moves. With the instant loading only when a program waits for the signal
    m_tape.play();
    m_idleSlices = 0;
  }

  m_t         -= SLICE_MICROS;
  m_videoT    -= SLICE_MICROS;
  m_videoNext -= SLICE_MICROS;
  m_tapeT      = m_t;
  m_loop.t    -= SLICE_MICROS;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// tape routines of the ROM


// Looks for CAS READ and CAS WRITE (they are near each other):
//    CAS READ     CALL start / PUSH AF / LD HL,routine / JR ...
//    CAS WRITE    CALL start / PUSH AF / CALL ...
bool Machine::tapeWaiting()
{
  // CAS READ, CAS WRITE and their subroutines (motor delays included) are in the 624 bytes from CAS READ
  int offset = m_Z80.getPC() - m_ROMRead;
  bool inROM = m_ROMRead >= 0 && (m_video.ROMConfig() & 4) == 0 && offset >= 0 && offset < 0x270;
  return inROM && m_tapeTraps && motorOn() && (m_saveFile || (m_tape.isOpen() && m_tape.currentBlock() < m_tape.blockCount()));
}


void Machine::findTapeRoutines()
{
  m_ROMRead = m_ROMWrite = -1;
  auto r = m_ROM;
  for (int i = 0; i < 0x4000 - 16; ++i)
    if (r[i] == 0xcd && r[i + 3] == 0xf5 && r[i + 4] == 0x21 && r[i + 7] == 0x18 && r[i + 9] == 0xcd && r[i + 10] == r[i + 1] &&
        r[i + 11] == r[i + 2] && r[i + 12] == 0xf5 && r[i + 13] == 0xcd) {
      m_ROMRead  = i;
      m_ROMWrite = i + 9;
      return;
    }
}


static uint16_t updateCRC(uint16_t crc, uint8_t value)
{
  crc ^= value << 8;
  for (int i = 0; i < 8; ++i)
    crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
  return crc;
}


// ok: carry and zero. Error: no carry, A = 2 (wrong CRC). The interrupts are enabled
void Machine::returnFromTrap(bool ok)
{
  m_Z80.writeRegByte(Z80_A, ok ? 0 : 2);
  m_Z80.writeRegByte(Z80_F, ok ? 0x41 : 0x00);
  m_Z80.setIFF1(1);
  m_Z80.setIFF2(1);
  int SP = m_Z80.readRegWord(Z80_SP);
  m_Z80.setPC(readWord(this, SP));
  m_Z80.writeRegWord(Z80_SP, (SP + 2) & 0xffff);
}


// CAS READ: HL = address, DE = length, A = identification byte
bool Machine::trapRead()
{
  if (!m_tapeTraps || !m_playPressed || !m_tape.isOpen())
    return false;
  int address = m_Z80.readRegWord(Z80_HL);
  int left    = m_Z80.readRegWord(Z80_DE);
  int sync    = m_Z80.readRegByte(Z80_A);
  if (left == 0)
    left = 65536;

  // the ROM ignores the other blocks
  int length;
  while (true) {
    if (!m_tape.beginTrapBlock(&length, true))
      return false;       // end of the tape, or a signal to be played
    if (length > SEGMENT + 2 && m_tape.trapByte() == sync)
      break;
    m_tape.endTrapBlock();
  }
  --length;

  bool ok = true;
  while (left > 0 && ok) {
    if (length < SEGMENT + 2) {
      ok = false;
      break;
    }
    uint16_t crc = 0xffff;
    for (int i = 0; i < SEGMENT; ++i) {
      int b = m_tape.trapByte();
      crc = updateCRC(crc, b);
      if (left > 0) {
        writeByte(this, address & 0xffff, b);
        ++address;
        --left;
      }
    }
    int check = m_tape.trapByte() << 8;
    check    |= m_tape.trapByte();
    ok        = check == (uint16_t) ~crc;
    length   -= SEGMENT + 2;
  }
  m_tape.endTrapBlock();
  returnFromTrap(ok);
  return true;
}


// CAS WRITE: HL = address, DE = length, A = identification byte
bool Machine::trapWrite()
{
  if (!m_saveFile)
    return false;
  int address = m_Z80.readRegWord(Z80_HL);
  int left    = m_Z80.readRegWord(Z80_DE);
  int sync    = m_Z80.readRegByte(Z80_A);
  if (left == 0)
    left = 65536;
  int segments = (left + SEGMENT - 1) / SEGMENT;
  int size     = 1 + segments * (SEGMENT + 2) + 4;
  auto block   = (uint8_t *) malloc(size);
  if (!block)
    return false;
  auto p = block;
  *p++ = sync;
  for (int s = 0; s < segments; ++s) {
    uint16_t crc = 0xffff;
    for (int i = 0; i < SEGMENT; ++i) {
      uint8_t b = 0;
      if (left > 0) {
        b = m_RAM[(address >> 14) & 3][address & 0x3fff];     // the ROM reads the RAM, also below itself
        ++address;
        --left;
      }
      crc  = updateCRC(crc, b);
      *p++ = b;
    }
    crc  = ~crc;
    *p++ = crc >> 8;
    *p++ = crc;
  }
  memset(p, 0xff, 4);
  bool ok = fabgl::TapeImage::appendTZXBlock(m_saveFile, block, size, SAVE_HALF_ZERO, SAVE_PILOT, sync == 0x2c ? 16 : 2500);
  free(block);
  returnFromTrap(ok);
  return true;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// snapshots


// offsets in the header (256 bytes)
enum {
  SNA_VERSION   = 0x10,
  SNA_REGS      = 0x11,    // F, A, C, B, E, D, L, H, R, I, IFF1, IFF2, IX, IY, SP, PC, IM, F', A', C', B', E', D', L', H'
  SNA_PEN       = 0x2e,
  SNA_INKS      = 0x2f,
  SNA_RMR       = 0x40,
  SNA_CRTC_REG  = 0x42,
  SNA_CRTC      = 0x43,
  SNA_ROM       = 0x55,
  SNA_PPI       = 0x56,    // A, B, C, control
  SNA_PSG_REG   = 0x5a,
  SNA_PSG       = 0x5b,
  SNA_SIZE      = 0x6b,    // KB of memory
  SNA_MODEL     = 0x6d,    // 0 = CPC 464 (version 2)
};


static const int SNARegs8[]  = { Z80_F, Z80_A, Z80_C, Z80_B, Z80_E, Z80_D, Z80_L, Z80_H };


SnapshotResult Machine::loadSnapshot(char const * path)
{
  auto f = fopen(path, "rb");
  if (!f)
    return SnapshotResult::CantOpen;
  uint8_t h[256];
  if (fread(h, 1, sizeof(h), f) != sizeof(h) || memcmp(h, "MV - SNA", 8) != 0) {
    fclose(f);
    return SnapshotResult::NotValid;
  }
  reset();

  // memory: a plain dump, or (version 3) the block MEM0 with the repeated bytes compressed (E5h, count, value)
  int size = h[SNA_SIZE] | (h[SNA_SIZE + 1] << 8);
  bool ok  = false;
  if (size >= 64) {
    ok = true;
    for (auto p : m_RAM)
      ok = ok && fread(p, 1, 16384, f) == 16384;
  } else if (h[SNA_VERSION] >= 3) {
    uint8_t c[8];
    while (!ok && fread(c, 1, 8, f) == 8) {
      long length = c[4] | (c[5] << 8) | (c[6] << 16) | ((long) c[7] << 24);
      if (memcmp(c, "MEM0", 4) != 0) {
        if (length < 0 || fseek(f, length, SEEK_CUR) != 0)
          break;
        continue;
      }
      int pos  = 0;
      bool raw = length == 65536;
      while (pos < 65536 && length > 0) {
        int b = fgetc(f), count = 1;
        --length;
        if (b == 0xe5 && !raw) {
          count = fgetc(f);
          --length;
          if (count == 0)
            count = 1;       // E5h itself
          else {
            b = fgetc(f);
            --length;
          }
        }
        if (b < 0 || count < 0)
          break;
        while (count-- > 0 && pos < 65536) {
          m_RAM[pos >> 14][pos & 0x3fff] = b;
          ++pos;
        }
      }
      ok = pos == 65536;
      break;
    }
  }
  fclose(f);
  if (!ok) {
    reset();
    return SnapshotResult::NotValid;
  }

  auto r = h + SNA_REGS;
  for (int i = 0; i < 8; ++i)
    m_Z80.writeRegByte(SNARegs8[i], r[i]);
  m_Z80.setR(r[8]);
  m_Z80.setI(r[9]);
  m_Z80.setIFF1(r[10] & 1);
  m_Z80.setIFF2(r[11] & 1);
  m_Z80.writeRegWord(Z80_IX, r[12] | (r[13] << 8));
  m_Z80.writeRegWord(Z80_IY, r[14] | (r[15] << 8));
  m_Z80.writeRegWord(Z80_SP, r[16] | (r[17] << 8));
  m_Z80.setPC(r[18] | (r[19] << 8));
  m_Z80.setIM(r[20] & 3);
  m_Z80.writeAltRegWord(Z80_AF, (r[22] << 8) | r[21]);
  m_Z80.writeAltRegWord(Z80_BC, (r[24] << 8) | r[23]);
  m_Z80.writeAltRegWord(Z80_DE, (r[26] << 8) | r[25]);
  m_Z80.writeAltRegWord(Z80_HL, (r[28] << 8) | r[27]);

  for (int i = 0; i < 17; ++i) {
    m_video.writeGateArray(i == 16 ? 0x10 : i);
    m_video.writeGateArray(0x40 | (h[SNA_INKS + i] & 0x1f));
  }
  m_video.writeGateArray(h[SNA_PEN] & 0x1f);
  m_video.writeGateArray(0x80 | (h[SNA_RMR] & 0x0f));
  updatePaging();
  for (int i = 0; i < 16; ++i) {
    m_video.writeCRTC(0, i);
    m_video.writeCRTC(1, h[SNA_CRTC + i]);
  }
  m_video.writeCRTC(0, h[SNA_CRTC_REG]);
  m_videoNext = m_videoT;

  for (int i = 0; i < 16; ++i) {
    m_AY.selectRegister(i);
    m_AY.writeData(h[SNA_PSG + i]);
  }
  m_AY.selectRegister(h[SNA_PSG_REG] & 15);
  m_portA      = h[SNA_PPI];
  m_portB      = h[SNA_PPI + 1];
  m_portC      = h[SNA_PPI + 2];
  m_PPIControl = h[SNA_PPI + 3] | 0x80;
  return size > 64 && h[SNA_VERSION] >= 2 && h[SNA_MODEL] >= 2 ? SnapshotResult::Only64KB : SnapshotResult::OK;
}


bool Machine::saveSnapshot(char const * path)
{
  uint8_t h[256] = { };
  memcpy(h, "MV - SNA", 8);
  h[SNA_VERSION] = 2;
  auto r = h + SNA_REGS;
  auto put16 = [&](int index, int value) { r[index] = value; r[index + 1] = value >> 8; };
  for (int i = 0; i < 8; ++i)
    r[i] = m_Z80.readRegByte(SNARegs8[i]);
  r[8]  = m_Z80.getR();
  r[9]  = m_Z80.getI();
  r[10] = m_Z80.getIFF1() ? 1 : 0;
  r[11] = m_Z80.getIFF2() ? 1 : 0;
  put16(12, m_Z80.readRegWord(Z80_IX));
  put16(14, m_Z80.readRegWord(Z80_IY));
  put16(16, m_Z80.readRegWord(Z80_SP));
  put16(18, (m_Z80.getPC() - (m_halted ? 1 : 0)) & 0xffff);     // the HALT is executed again
  r[20] = m_Z80.getIM();
  put16(21, m_Z80.readAltRegWord(Z80_AF));
  put16(23, m_Z80.readAltRegWord(Z80_BC));
  put16(25, m_Z80.readAltRegWord(Z80_DE));
  put16(27, m_Z80.readAltRegWord(Z80_HL));
  h[SNA_PEN] = m_video.selectedPen();
  for (int i = 0; i < 17; ++i)
    h[SNA_INKS + i] = m_video.ink(i);
  h[SNA_RMR]      = 0x80 | (m_video.ROMConfig() & 0x0f);
  h[SNA_CRTC_REG] = m_video.selectedCRTCRegister();
  for (int i = 0; i < 18; ++i)
    h[SNA_CRTC + i] = m_video.CRTCRegister(i);
  h[SNA_PPI]     = m_portA;
  h[SNA_PPI + 1] = m_portB;
  h[SNA_PPI + 2] = m_portC;
  h[SNA_PPI + 3] = m_PPIControl;
  h[SNA_PSG_REG] = m_AY.selectedRegister();
  for (int i = 0; i < 16; ++i)
    h[SNA_PSG + i] = m_AY.read(i);
  h[SNA_SIZE] = 64;

  auto f = fopen(path, "wb");
  if (!f)
    return false;
  bool ok = fwrite(h, 1, sizeof(h), f) == sizeof(h);
  for (auto p : m_RAM)
    ok = ok && fwrite(p, 1, 16384, f) == 16384;
  return fclose(f) == 0 && ok;
}


}   // namespace cpc
