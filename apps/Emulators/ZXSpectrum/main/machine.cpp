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
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>

#include "esp_heap_caps.h"

#include "machine.h"
#include "roms.h"


using fabgl::Z80;


namespace zx {


// beeper output levels (the AY channels reach fabgl::AY38910::ChannelMax each)
static constexpr int BEEPER_EAR = 8000;
static constexpr int BEEPER_MIC = 1000;

// ROM routines trapped for instant tape loading/saving (48K ROM, also ROM 1 of the 128K)
static constexpr int ROM_LD_BYTES  = 0x0556;
static constexpr int ROM_SA_BYTES  = 0x04c2;
static constexpr int ROM_SA_LD_RET = 0x053f;

// EAR reads in a frame that start the tape (a loader polling the input)
static constexpr int LOADER_READS  = 400;
// frames without EAR reads that stop the tape (between two blocks)
static constexpr int TAPE_IDLE_FRAMES = 100;


Machine::Machine()
  : m_model(Model::Spectrum48K),
    m_RAM(),
    m_ROM(),
    m_readPage(),
    m_port7FFD(0),
    m_screen(nullptr),
    m_kempston(0),
    m_kempstonEnabled(false),
    m_soundContext(nullptr),
    m_soundCallback(nullptr),
    m_tapeTraps(true),
    m_saveFile(nullptr)
{
  m_Z80.setCallbacks(this, readByte, writeByte, readWord, writeWord, readIO, writeIO);
}


Machine::~Machine()
{
  freeMemory();
}


void Machine::freeMemory()
{
  for (int i = 0; i < 8; ++i) {
    heap_caps_free(m_RAM[i]);
    m_RAM[i] = nullptr;
  }
}


bool Machine::begin(Model model, BankAllocator allocator)
{
  freeMemory();
  m_model = model;

  // banks read by the video first (internal RAM)
  static const int banks48[]  = { 5, 2, 0 };
  static const int banks128[] = { 5, 7, 0, 1, 2, 3, 4, 6 };
  int count = is128K() ? 8 : 3;
  for (int i = 0; i < count; ++i) {
    int bank = is128K() ? banks128[i] : banks48[i];
    m_RAM[bank] = allocator(bank == 5 || bank == 7);
    if (!m_RAM[bank]) {
      freeMemory();
      return false;
    }
  }

  if (is128K()) {
    m_clock     = 3546900;
    m_frameT    = 70908;
    m_lineT     = 228;
    m_firstLine = 63;
    m_intLength = 36;
    m_ROM[0]    = ROM128_0;
    m_ROM[1]    = ROM128_1;
  } else {
    m_clock     = 3500000;
    m_frameT    = 69888;
    m_lineT     = 224;
    m_firstLine = 64;
    m_intLength = 32;
    m_ROM[0]    = ROM48;
    m_ROM[1]    = nullptr;
  }
  m_AY.setClock(m_clock / 2, SAMPLE_RATE);
  m_samplePeriod = (uint32_t) (((uint64_t) m_clock << 8) / SAMPLE_RATE);
  m_tape.set48K(!is128K());

  reset();
  return true;
}


void Machine::reset()
{
  for (int i = 0; i < 8; ++i)
    if (m_RAM[i])
      memset(m_RAM[i], 0, 16384);
  m_Z80.reset();
  m_port7FFD = 0;
  updatePaging();

  m_t          = 0;
  m_frameCount = 0;
  m_lastStatus = 0;

  m_border     = 7;
  memset(m_borderLine, 7, sizeof(m_borderLine));
  m_borderFill = 0;
  m_lastFE     = 0;
  releaseAllKeys();

  m_AY.reset();
  m_sampleCount = 0;
  m_AYRendered  = 0;
  m_sampleEnd   = m_samplePeriod;
  m_soundT      = 0;
  m_beeperAcc   = 0;
  m_beeperLevel = 0;
  m_dcIn        = 0;
  m_dcOut       = 0;

  m_tapeT       = 0;
  m_earReads    = 0;
  m_idleFrames  = 0;
}


void Machine::updatePaging()
{
  if (is128K()) {
    m_readPage[0] = (uint8_t *) m_ROM[(m_port7FFD >> 4) & 1];
    m_readPage[1] = m_RAM[5];
    m_readPage[2] = m_RAM[2];
    m_readPage[3] = m_RAM[m_port7FFD & 7];
    m_screen      = (m_port7FFD & 0x08) ? m_RAM[7] : m_RAM[5];
  } else {
    m_readPage[0] = (uint8_t *) m_ROM[0];
    m_readPage[1] = m_RAM[5];
    m_readPage[2] = m_RAM[2];
    m_readPage[3] = m_RAM[0];
    m_screen      = m_RAM[5];
  }
}


void Machine::write7FFD(uint8_t value)
{
  if (!is128K() || (m_port7FFD & 0x20))
    return;   // locked until reset
  m_port7FFD = value;
  updatePaging();
}


void Machine::setKey(int key, bool down)
{
  if (key < 0 || key >= KEY_COUNT)
    return;
  int row = key / 5;
  int bit = 1 << (key % 5);
  if (down)
    m_keyRow[row] &= ~bit;
  else
    m_keyRow[row] |= bit;
}


void Machine::releaseAllKeys()
{
  memset(m_keyRow, 0x1f, sizeof(m_keyRow));
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// CPU callbacks


int Machine::readByte(void * context, int addr)
{
  auto m = (Machine *) context;
  return m->m_readPage[addr >> 14][addr & 0x3fff];
}


void Machine::writeByte(void * context, int addr, int value)
{
  auto m = (Machine *) context;
  if (addr >= 0x4000)
    m->m_readPage[addr >> 14][addr & 0x3fff] = value;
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
  auto m = (Machine *) context;

  if ((addr & 1) == 0) {
    // ULA: keyboard half rows selected by the address lines A8..A15 (low), EAR input on bit 6
    int high = addr >> 8;
    int keys = 0x1f;
    for (int row = 0; row < 8; ++row)
      if ((high & (1 << row)) == 0)
        keys &= m->m_keyRow[row];
    ++m->m_earReads;
    int ear;
    if (m->m_tape.isPlaying()) {
      m->m_tape.advance(m->m_t - m->m_tapeT);
      m->m_tapeT = m->m_t;
      ear = m->m_tape.earLevel();
    } else
      ear = (m->m_lastFE >> 4) & 1;    // issue 3: the EAR output
    return keys | 0xa0 | (ear << 6);
  }

  if (m->is128K() && (addr & 0xc002) == 0xc000) {
    // AY I/O port A (register 14): keypad and RS232 lines. Nothing is connected: the input lines read 1 (bit 5 =
    // 1 tells the ROM there is no keypad; reading back the written value made it scan a "keypad" at every
    // interrupt, selecting register 14 in the middle of the BASIC OUTs to the AY), bit 6 (RS232 CTS) reads 0
    if (m->m_AY.selectedRegister() == 14)
      return (m->m_AY.read(7) & 0x40) ? (m->m_AY.read(14) & 0xbf) : 0xbf;
    return m->m_AY.readData();
  }

  if (m->m_kempstonEnabled && (addr & 0x20) == 0)
    return m->m_kempston;

  return 0xff;
}


void Machine::writeIO(void * context, int addr, int value)
{
  auto m = (Machine *) context;

  if ((addr & 1) == 0) {
    // ULA: border, MIC (bit 3), EAR (bit 4)
    if ((value & 7) != m->m_border)
      m->setBorder(value & 7);
    if ((value ^ m->m_lastFE) & 0x18) {
      m->soundUpdate(m->m_t);
      m->m_beeperLevel = ((value & 0x10) ? BEEPER_EAR : 0) + ((value & 0x08) ? BEEPER_MIC : 0);
    }
    m->m_lastFE = value;
  }

  if (m->is128K()) {
    if ((addr & 0x8002) == 0)
      m->write7FFD(value);
    else if ((addr & 0xc002) == 0xc000)
      m->m_AY.selectRegister(value);
    else if ((addr & 0xc002) == 0x8000) {
      // the AY renders up to now with the old registers
      m->soundUpdate(m->m_t);
      m->m_AY.render(m->m_samples + m->m_AYRendered, m->m_sampleCount - m->m_AYRendered, true);
      m->m_AYRendered = m->m_sampleCount;
      m->m_AY.writeData(value);
    }
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// border and sound


// display lines before "line" are shown with the current border color
void Machine::fillBorder(int line)
{
  if (line > DISPLAY_LINES)
    line = DISPLAY_LINES;
  for (; m_borderFill < line; ++m_borderFill)
    m_borderLine[m_borderFill] = m_border;
}


void Machine::setBorder(int color)
{
  fillBorder(m_t / m_lineT - (m_firstLine - BORDER_TOP));
  m_border = color;
}


// beeper samples up to the T-state t of the frame (each sample = average level over its period)
void Machine::soundUpdate(int t)
{
  uint32_t tt = (uint32_t) t << 8;
  while (m_sampleEnd <= tt && m_sampleCount < MAX_FRAME_SAMPLES) {
    m_beeperAcc += m_beeperLevel * (int32_t) (m_sampleEnd - m_soundT);
    m_soundT = m_sampleEnd;
    m_samples[m_sampleCount++] = m_beeperAcc / (int32_t) m_samplePeriod;
    m_beeperAcc = 0;
    m_sampleEnd += m_samplePeriod;
  }
  if (tt > m_soundT) {
    m_beeperAcc += m_beeperLevel * (int32_t) (tt - m_soundT);
    m_soundT = tt;
  }
}


void Machine::flushSound()
{
  soundUpdate(m_frameT);
  if (is128K())
    m_AY.render(m_samples + m_AYRendered, m_sampleCount - m_AYRendered, true);

  // DC blocker (the beeper and the AY channels are unipolar)
  for (int i = 0; i < m_sampleCount; ++i) {
    int32_t x = m_samples[i];
    m_dcOut = x - m_dcIn + ((m_dcOut * 32604) >> 15);
    m_dcIn  = x;
    int32_t y = m_dcOut;
    m_samples[i] = y > 32767 ? 32767 : (y < -32767 ? -32767 : y);
  }

  if (m_soundCallback)
    m_soundCallback(m_soundContext, m_samples, m_sampleCount);

  uint32_t frame = (uint32_t) m_frameT << 8;
  m_sampleEnd  -= frame;
  m_soundT     -= frame;
  m_sampleCount = 0;
  m_AYRendered  = 0;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// frame


void Machine::runFrame()
{
  uint8_t const * basicROM = is128K() ? m_ROM[1] : m_ROM[0];
  bool intPending = true;
  m_earReads = 0;

  while (m_t < m_frameT) {

    // the interrupt is held for 32 (36) T-states at the start of the frame, not accepted just after EI
    if (intPending) {
      if (m_t >= m_intLength)
        intPending = false;
      else if (m_Z80.getIFF1() && m_lastStatus != fabgl::Z80_STATUS_EI) {
        m_t += m_Z80.IRQ(0xff);
        m_lastStatus = 0;
        intPending = false;
        continue;
      }
    }

    // instant loading/saving through the ROM routines
    if (m_tapeTraps && m_readPage[0] == basicROM) {
      int pc = m_Z80.getPC();
      if ((pc == ROM_LD_BYTES && trapLoad()) || (pc == ROM_SA_BYTES && trapSave()))
        continue;
    }

    m_t += m_Z80.step();
    m_lastStatus = m_Z80.getStatus();

    if (m_lastStatus == fabgl::Z80_STATUS_HALT) {
      // nothing happens until the next interrupt (PC already after HALT): skip to it, the R register counts the
      // M1 cycles of the HALT state
      if (intPending && m_Z80.getIFF1() && m_t < m_intLength)
        continue;
      int skipped = m_frameT - m_t;
      if (skipped > 0) {
        int r = m_Z80.getR();
        m_Z80.setR((r & 0x80) | ((r + skipped / 4) & 0x7f));
        m_t = m_frameT;
      }
    }
  }

  // end of the frame
  fillBorder(DISPLAY_LINES);
  m_borderFill = 0;
  flushSound();

  if (m_tape.isPlaying()) {
    m_tape.advance(m_frameT - m_tapeT);
    // stops by itself when the loader has gone (no EAR reads for 2 seconds, between two blocks)
    m_idleFrames = m_earReads ? 0 : m_idleFrames + 1;
    if (m_idleFrames > TAPE_IDLE_FRAMES && m_tape.betweenBlocks())
      m_tape.stop();
  } else if (m_tape.isOpen() && !m_tape.atEnd() && m_earReads > LOADER_READS) {
    // a loader is polling the EAR input: start the tape
    m_tape.play();
    m_idleFrames = 0;
  }
  m_tapeT = 0;

  m_t -= m_frameT;
  ++m_frameCount;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// tape traps


// RET emulation (PC from the stack)
void Machine::popPC()
{
  int sp = m_Z80.readRegWord(Z80_SP);
  m_Z80.setPC(peek(sp) | (peek(sp + 1) << 8));
  m_Z80.writeRegWord(Z80_SP, sp + 2);
}


// LD-BYTES: A = flag, carry = load (otherwise verify), IX = address, DE = length. Returns with carry set on success
bool Machine::trapLoad()
{
  int length;
  if (!m_tape.beginTrapBlock(&length)) {
    // not a standard speed block: the ROM loads it in real time
    if (m_tape.isOpen() && !m_tape.atEnd())
      m_tape.play();
    return false;
  }

  int A  = m_Z80.readRegByte(Z80_A);
  int F  = m_Z80.readRegByte(Z80_F);
  int IX = m_Z80.readRegWord(Z80_IX);
  int DE = m_Z80.readRegWord(Z80_DE);
  bool verify = (F & Z80_C_FLAG) == 0;

  bool ok = false;
  if (length > 0) {
    int flag = m_tape.trapByte();
    --length;
    if (flag == A) {
      int parity = flag;
      int n = DE;
      ok = true;
      if (length - 1 < n) {
        n = length > 0 ? length - 1 : 0;   // block too short
        ok = false;
      }
      for (int i = 0; i < n; ++i) {
        int b = m_tape.trapByte();
        parity ^= b;
        int addr = (IX + i) & 0xffff;
        if (verify) {
          if (peek(addr) != b)
            ok = false;
        } else
          poke(addr, b);
      }
      if (ok)
        ok = ((parity ^ m_tape.trapByte()) & 0xff) == 0;
      IX = (IX + n) & 0xffff;
      DE -= n;
    }
  }
  m_tape.endTrapBlock();

  m_Z80.writeRegWord(Z80_IX, IX);
  m_Z80.writeRegWord(Z80_DE, DE);
  m_Z80.writeRegByte(Z80_F, ok ? (F | Z80_C_FLAG) : (F & ~Z80_C_FLAG));
  // SA/LD-RET restores the border and the interrupts, then returns to the caller
  m_Z80.setPC(ROM_SA_LD_RET);
  m_t += 1000;

  // a custom loader follows (turbo blocks...): play the tape
  if (!m_tape.nextIsStandard())
    m_tape.play();

  return true;
}


// SA-BYTES: A = flag, IX = address, DE = length
bool Machine::trapSave()
{
  if (!m_saveFile)
    return false;
  int A  = m_Z80.readRegByte(Z80_A);
  int IX = m_Z80.readRegWord(Z80_IX);
  int DE = m_Z80.readRegWord(Z80_DE);
  auto block = (uint8_t *) malloc(DE + 2);
  if (!block)
    return false;
  int parity = A;
  block[0] = A;
  for (int i = 0; i < DE; ++i) {
    int b = peek((IX + i) & 0xffff);
    block[1 + i] = b;
    parity ^= b;
  }
  block[DE + 1] = parity;
  bool ok = fabgl::TapeImage::appendTAPBlock(m_saveFile, block, DE + 2);
  free(block);
  m_Z80.writeRegWord(Z80_IX, (IX + DE) & 0xffff);
  m_Z80.writeRegWord(Z80_DE, 0);
  int F = m_Z80.readRegByte(Z80_F);
  m_Z80.writeRegByte(Z80_F, ok ? (F | Z80_C_FLAG) : (F & ~Z80_C_FLAG));
  m_Z80.setPC(ROM_SA_LD_RET);
  return true;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// snapshots


static int rd16(uint8_t const * p)
{
  return p[0] | (p[1] << 8);
}


static void wr16(uint8_t * p, int value)
{
  p[0] = value & 0xff;
  p[1] = (value >> 8) & 0xff;
}


bool Machine::loadSnapshot(char const * path, BankAllocator allocator)
{
  auto f = fopen(path, "rb");
  if (!f)
    return false;
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  bool ok = false;
  auto ext = strrchr(path, '.');
  if (ext && strcasecmp(ext, ".sna") == 0)
    ok = loadSNA(f, size, allocator);
  else if (ext && strcasecmp(ext, ".z80") == 0)
    ok = loadZ80(f, size, allocator);
  fclose(f);
  return ok;
}


// SNA: 27 bytes of registers, 48 KB of RAM; the 128K version follows with PC, port 7FFD and the other banks
bool Machine::loadSNA(FILE * f, long size, BankAllocator allocator)
{
  bool sna128 = size == 131103 || size == 147487;
  if (size != 49179 && !sna128)
    return false;
  uint8_t h[27];
  if (fread(h, 1, 27, f) != 27)
    return false;

  Model model = sna128 ? Model::Spectrum128K : Model::Spectrum48K;
  if (model != m_model || !m_RAM[5]) {
    if (!begin(model, allocator))
      return false;
  } else
    reset();

  if (sna128) {
    // bank 5, bank 2, the bank paged at C000; then PC, 7FFD, TR-DOS paged, the other banks
    fseek(f, 27 + 49152, SEEK_SET);
    uint8_t e[4];
    fread(e, 1, 4, f);
    m_port7FFD = e[2];
    updatePaging();
    int paged = m_port7FFD & 7;
    fseek(f, 27, SEEK_SET);
    fread(m_RAM[5], 1, 16384, f);
    fread(m_RAM[2], 1, 16384, f);
    fread(m_RAM[paged], 1, 16384, f);
    fseek(f, 4, SEEK_CUR);
    for (int bank = 0; bank < 8; ++bank)
      if (bank != 5 && bank != 2 && bank != paged)
        fread(m_RAM[bank], 1, 16384, f);
    m_Z80.setPC(rd16(e));
  } else {
    fread(m_RAM[5], 1, 16384, f);
    fread(m_RAM[2], 1, 16384, f);
    fread(m_RAM[0], 1, 16384, f);
  }

  m_Z80.setI(h[0]);
  m_Z80.writeAltRegWord(Z80_HL, rd16(h + 1));
  m_Z80.writeAltRegWord(Z80_DE, rd16(h + 3));
  m_Z80.writeAltRegWord(Z80_BC, rd16(h + 5));
  m_Z80.writeAltRegWord(Z80_AF, rd16(h + 7));
  m_Z80.writeRegWord(Z80_HL, rd16(h + 9));
  m_Z80.writeRegWord(Z80_DE, rd16(h + 11));
  m_Z80.writeRegWord(Z80_BC, rd16(h + 13));
  m_Z80.writeRegWord(Z80_IY, rd16(h + 15));
  m_Z80.writeRegWord(Z80_IX, rd16(h + 17));
  m_Z80.setIFF1((h[19] >> 2) & 1);
  m_Z80.setIFF2((h[19] >> 2) & 1);
  m_Z80.setR(h[20]);
  m_Z80.writeRegWord(Z80_AF, rd16(h + 21));
  m_Z80.writeRegWord(Z80_SP, rd16(h + 23));
  m_Z80.setIM(h[25] & 3);
  m_border = h[26] & 7;
  memset(m_borderLine, m_border, sizeof(m_borderLine));
  if (!sna128)
    popPC();     // the 48K version has PC on the stack
  return true;
}


// .Z80 page decompression (ED ED nn bb = nn times bb). srcLen < 0: version 1 data, ends with 00 ED ED 00
template <typename WRITE>
static void unpackZ80(FILE * f, int srcLen, int destLen, WRITE write)
{
  int out = 0;
  while (out < destLen && (srcLen < 0 || srcLen > 0)) {
    int b = fgetc(f);
    if (b == EOF)
      break;
    if (srcLen > 0)
      --srcLen;
    if (b == 0xed) {
      int b2 = fgetc(f);
      if (srcLen > 0)
        --srcLen;
      if (b2 == 0xed) {
        int count = fgetc(f);
        int value = fgetc(f);
        if (srcLen > 0)
          srcLen -= 2;
        for (int i = 0; i < count && out < destLen; ++i)
          write(out++, value);
        continue;
      }
      write(out++, 0xed);
      if (out < destLen && b2 != EOF)
        write(out++, b2);
      continue;
    }
    write(out++, b);
  }
}


bool Machine::loadZ80(FILE * f, long size, BankAllocator allocator)
{
  uint8_t h[30];
  if (fread(h, 1, 30, f) != 30)
    return false;
  int PC = rd16(h + 6);
  uint8_t ext[64] = { };
  bool model128 = false;
  if (PC == 0) {
    // version 2 or 3
    uint8_t lenBytes[2];
    fread(lenBytes, 1, 2, f);
    int extLen = rd16(lenBytes);
    if (extLen > (int) sizeof(ext))
      return false;
    fread(ext, 1, extLen, f);
    PC = rd16(ext);
    int hw = ext[2];
    if (extLen == 23)
      model128 = hw == 3 || hw == 4;
    else
      model128 = hw >= 4;
    if (hw == 7 || hw == 8 || hw == 13)
      printf("Z80 snapshot of a +2A/+3: run as 128K (may not work)\n");
  }

  Model model = model128 ? Model::Spectrum128K : Model::Spectrum48K;
  if (model != m_model || !m_RAM[5]) {
    if (!begin(model, allocator))
      return false;
  } else
    reset();

  if (rd16(h + 6) != 0) {
    // version 1: 48K of RAM, compressed when bit 5 of byte 12 is set
    if (h[12] != 0xff && (h[12] & 0x20))
      unpackZ80(f, -1, 49152, [&](int addr, int value) { poke(0x4000 + addr, value); });
    else
      for (int i = 0; i < 49152; ++i)
        poke(0x4000 + i, fgetc(f));
  } else {
    if (model128) {
      m_port7FFD = ext[3];
      updatePaging();
    }
    while (true) {
      uint8_t ph[3];
      if (fread(ph, 1, 3, f) != 3)
        break;
      int len  = rd16(ph);
      int page = ph[2];
      uint8_t * bank = nullptr;
      if (model128) {
        if (page >= 3 && page <= 10)
          bank = m_RAM[page - 3];
      } else {
        if (page == 4)
          bank = m_RAM[2];
        else if (page == 5)
          bank = m_RAM[0];
        else if (page == 8)
          bank = m_RAM[5];
      }
      if (!bank) {
        fseek(f, len == 0xffff ? 16384 : len, SEEK_CUR);
        continue;
      }
      if (len == 0xffff)
        fread(bank, 1, 16384, f);
      else
        unpackZ80(f, len, 16384, [&](int addr, int value) { bank[addr] = value; });
    }
    if (model128) {
      for (int r = 0; r < 16; ++r)
        m_AY.write(r, ext[7 + r]);
      m_AY.selectRegister(ext[6]);
    }
  }

  int b12 = h[12] == 0xff ? 1 : h[12];
  m_Z80.writeRegByte(Z80_A, h[0]);
  m_Z80.writeRegByte(Z80_F, h[1]);
  m_Z80.writeRegWord(Z80_BC, rd16(h + 2));
  m_Z80.writeRegWord(Z80_HL, rd16(h + 4));
  m_Z80.setPC(PC);
  m_Z80.writeRegWord(Z80_SP, rd16(h + 8));
  m_Z80.setI(h[10]);
  m_Z80.setR((h[11] & 0x7f) | ((b12 & 1) << 7));
  m_border = (b12 >> 1) & 7;
  memset(m_borderLine, m_border, sizeof(m_borderLine));
  m_Z80.writeRegWord(Z80_DE, rd16(h + 13));
  m_Z80.writeAltRegWord(Z80_BC, rd16(h + 15));
  m_Z80.writeAltRegWord(Z80_DE, rd16(h + 17));
  m_Z80.writeAltRegWord(Z80_HL, rd16(h + 19));
  m_Z80.writeAltRegWord(Z80_AF, (h[21] << 8) | h[22]);
  m_Z80.writeRegWord(Z80_IY, rd16(h + 23));
  m_Z80.writeRegWord(Z80_IX, rd16(h + 25));
  m_Z80.setIFF1(h[27] ? 1 : 0);
  m_Z80.setIFF2(h[28] ? 1 : 0);
  m_Z80.setIM(h[29] & 3);
  return true;
}


bool Machine::saveSNA(char const * path)
{
  auto f = fopen(path, "wb");
  if (!f)
    return false;

  int SP = m_Z80.readRegWord(Z80_SP);
  int PC = m_Z80.getPC();
  uint8_t saved[2] = { };
  if (!is128K()) {
    // the 48K version has PC on the stack
    SP = (SP - 2) & 0xffff;
    saved[0] = peek(SP);
    saved[1] = peek(SP + 1);
    poke(SP, PC & 0xff);
    poke(SP + 1, PC >> 8);
  }

  uint8_t h[27];
  h[0] = m_Z80.getI();
  wr16(h + 1, m_Z80.readAltRegWord(Z80_HL));
  wr16(h + 3, m_Z80.readAltRegWord(Z80_DE));
  wr16(h + 5, m_Z80.readAltRegWord(Z80_BC));
  wr16(h + 7, m_Z80.readAltRegWord(Z80_AF));
  wr16(h + 9, m_Z80.readRegWord(Z80_HL));
  wr16(h + 11, m_Z80.readRegWord(Z80_DE));
  wr16(h + 13, m_Z80.readRegWord(Z80_BC));
  wr16(h + 15, m_Z80.readRegWord(Z80_IY));
  wr16(h + 17, m_Z80.readRegWord(Z80_IX));
  h[19] = m_Z80.getIFF2() ? 0x04 : 0;
  h[20] = m_Z80.getR();
  wr16(h + 21, m_Z80.readRegWord(Z80_AF));
  wr16(h + 23, SP);
  h[25] = m_Z80.getIM();
  h[26] = m_border;
  bool ok = fwrite(h, 1, 27, f) == 27;

  int paged = is128K() ? (m_port7FFD & 7) : 0;
  ok = ok && fwrite(m_RAM[5], 1, 16384, f) == 16384;
  ok = ok && fwrite(m_RAM[2], 1, 16384, f) == 16384;
  ok = ok && fwrite(m_RAM[paged], 1, 16384, f) == 16384;
  if (is128K()) {
    uint8_t e[4];
    wr16(e, PC);
    e[2] = m_port7FFD;
    e[3] = 0;
    ok = ok && fwrite(e, 1, 4, f) == 4;
    for (int bank = 0; bank < 8; ++bank)
      if (bank != 5 && bank != 2 && bank != paged)
        ok = ok && fwrite(m_RAM[bank], 1, 16384, f) == 16384;
  } else {
    poke(SP, saved[0]);
    poke(SP + 1, saved[1]);
  }
  fclose(f);
  return ok;
}


}   // namespace zx
