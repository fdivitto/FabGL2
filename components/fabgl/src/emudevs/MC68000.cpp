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

#include "MC68000.h"


#pragma GCC optimize ("O2")

#if defined(__GNUC__) && !defined(__clang__)
  #define MC68K_INLINE __attribute__((always_inline)) inline
#else
  #define MC68K_INLINE inline
#endif



namespace fabgl {


static MC68K_INLINE uint32_t sizeMask(int size)  { return size == 1 ? 0xff : (size == 2 ? 0xffff : 0xffffffff); }
static MC68K_INLINE uint32_t sizeMSB(int size)   { return size == 1 ? 0x80 : (size == 2 ? 0x8000 : 0x80000000); }

// size field in bits 7-6 (00 = byte, 01 = word, 10 = long, 11 = invalid -> 0)
static MC68K_INLINE int sizeField(uint16_t op)   { static const uint8_t s[4] = { 1, 2, 4, 0 }; return s[(op >> 6) & 3]; }

static MC68K_INLINE int32_t signExtend(uint32_t v, int size)
{
  return size == 1 ? (int32_t)(int8_t) v : (size == 2 ? (int32_t)(int16_t) v : (int32_t) v);
}



MC68000::MC68000()
  : m_context(nullptr),
    m_read8(nullptr),
    m_read16(nullptr),
    m_write8(nullptr),
    m_write16(nullptr),
    m_resetDev(nullptr),
    m_exceptionCB(nullptr)
{
  memset(m_rdPage, 0, sizeof(m_rdPage));
  memset(m_wrPage, 0, sizeof(m_wrPage));
  memset(m_D, 0, sizeof(m_D));
  memset(m_A, 0, sizeof(m_A));
  m_otherSP    = 0;
  m_PC         = 0;
  m_instrPC    = 0;
  m_IR         = 0;
  m_N = m_Z = m_V = m_C = 0;
  m_X = m_T = 0;
  m_S          = 1;
  m_IMask      = 7;
  m_IPL        = 0;
  m_prevIPL    = 0;
  m_NMIPending = false;
  m_stopped    = false;
  m_traceThis  = false;
  m_cyclesLeft = 0;
  m_runCycles  = 0;
  m_totCycles  = 0;
}


void MC68000::reset()
{
  m_S          = 1;
  m_T          = 0;
  m_IMask      = 7;
  m_stopped    = false;
  m_NMIPending = false;
  m_traceThis  = false;
  m_A[7]       = peek32(0);
  m_PC         = peek32(4) & 0xffffff;
}


void MC68000::setIPL(int level)
{
  if (level == 7 && m_IPL != 7)
    m_NMIPending = true;
  m_IPL = level;
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// memory access


uint8_t MC68000::peek8(uint32_t a)
{
  a &= 0xffffff;
  auto p = m_rdPage[a >> 16];
  return p ? p[a & 0xffff] : m_read8(m_context, a);
}


uint16_t MC68000::peek16(uint32_t a)
{
  a &= 0xfffffe;
  auto p = m_rdPage[a >> 16];
  if (p) {
    p += a & 0xffff;
    return (p[0] << 8) | p[1];
  }
  return m_read16(m_context, a);
}


void MC68000::poke8(uint32_t a, uint8_t value)
{
  a &= 0xffffff;
  auto p = m_wrPage[a >> 16];
  if (p)
    p[a & 0xffff] = value;
  else
    m_write8(m_context, a, value);
}


void MC68000::poke16(uint32_t a, uint16_t value)
{
  a &= 0xfffffe;
  auto p = m_wrPage[a >> 16];
  if (p) {
    p += a & 0xffff;
    p[0] = value >> 8;
    p[1] = value;
  } else
    m_write16(m_context, a, value);
}


MC68K_INLINE uint8_t MC68000::read8(uint32_t a)
{
  m_cyclesLeft -= 4;
  a &= 0xffffff;
  auto p = m_rdPage[a >> 16];
  return p ? p[a & 0xffff] : m_read8(m_context, a);
}


MC68K_INLINE uint16_t MC68000::read16(uint32_t a)
{
  if (a & 1)
    addressError(a, true, false);
  m_cyclesLeft -= 4;
  a &= 0xffffff;
  auto p = m_rdPage[a >> 16];
  if (p) {
    p += a & 0xffff;
    return (p[0] << 8) | p[1];
  }
  return m_read16(m_context, a);
}


MC68K_INLINE uint32_t MC68000::read32(uint32_t a)
{
  uint32_t h = read16(a);
  return (h << 16) | read16(a + 2);
}


MC68K_INLINE void MC68000::write8(uint32_t a, uint8_t v)
{
  m_cyclesLeft -= 4;
  a &= 0xffffff;
  auto p = m_wrPage[a >> 16];
  if (p)
    p[a & 0xffff] = v;
  else
    m_write8(m_context, a, v);
}


MC68K_INLINE void MC68000::write16(uint32_t a, uint16_t v)
{
  if (a & 1)
    addressError(a, false, false);
  m_cyclesLeft -= 4;
  a &= 0xffffff;
  auto p = m_wrPage[a >> 16];
  if (p) {
    p += a & 0xffff;
    p[0] = v >> 8;
    p[1] = v;
  } else
    m_write16(m_context, a, v);
}


MC68K_INLINE void MC68000::write32(uint32_t a, uint32_t v)
{
  write16(a, v >> 16);
  write16(a + 2, v);
}


MC68K_INLINE uint16_t MC68000::fetch16()
{
  uint32_t a = m_PC;
  if (a & 1)
    addressError(a, true, true);
  m_PC += 2;
  m_cyclesLeft -= 4;
  a &= 0xffffff;
  auto p = m_rdPage[a >> 16];
  if (p) {
    p += a & 0xffff;
    return (p[0] << 8) | p[1];
  }
  return m_read16(m_context, a);
}


MC68K_INLINE uint32_t MC68000::fetch32()
{
  uint32_t h = fetch16();
  return (h << 16) | fetch16();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// status register and exceptions


void MC68000::putCCR(uint8_t value)
{
  m_X = (value >> 4) & 1;
  m_N = value & 8;
  m_Z = (value & 4) ? 0 : 1;
  m_V = value & 2;
  m_C = value & 1;
}


void MC68000::putSR(uint16_t value)
{
  uint8_t newS = (value >> 13) & 1;
  if (newS != m_S) {
    uint32_t t = m_A[7];
    m_A[7]     = m_otherSP;
    m_otherSP  = t;
    m_S        = newS;
  }
  m_T     = (value >> 15) & 1;
  m_IMask = (value >> 8) & 7;
  putCCR(value);
}


// group 1 and group 2 exceptions: m_PC is the address to push
void MC68000::exception(int vector)
{
  if (m_exceptionCB && m_exceptionCB(m_context, vector))
    return;
  uint16_t sr = getSR();
  putSR((sr & ~0x8000) | 0x2000);   // supervisor, no trace
  push32(m_PC);
  push16(sr);
  m_PC = read32(vector * 4);
  m_cyclesLeft -= 34 - 12;           // about 34 cycles in total (pushes and vector read already counted)
  m_traceThis = false;
}


void MC68000::groupZeroException(int vector, uint32_t address, bool read, bool instruction)
{
  uint16_t sr = getSR();
  putSR((sr & ~0x8000) | 0x2000);
  push32(m_PC);
  push16(sr);
  push16(m_IR);
  push32(address);
  // function code: supervisor/user program/data
  uint16_t fc = (m_S ? 4 : 0) | (instruction ? 2 : 1);
  push16((read ? 0x10 : 0) | (instruction ? 0 : 0x08) | fc);
  m_PC = read32(vector * 4);
  m_cyclesLeft -= 50 - 28;
  m_traceThis = false;
  m_stopped   = false;
}


void MC68000::addressError(uint32_t address, bool read, bool instruction)
{
  // the frame is written with even addresses only: a stack at odd address would recurse
  if (m_A[7] & 1)
    m_A[7] &= ~1;
  groupZeroException(3, address, read, instruction);
  longjmp(m_jmp, 1);
}


void MC68000::privilegeViolation()
{
  m_PC = m_instrPC;
  exception(8);
}


void MC68000::checkInterrupts()
{
  int level = 0;
  if (m_NMIPending) {
    m_NMIPending = false;
    level = 7;
  } else if (m_IPL > m_IMask)
    level = m_IPL;
  if (level) {
    m_stopped = false;
    if (m_exceptionCB && m_exceptionCB(m_context, 24 + level))
      return;
    uint16_t sr = getSR();
    putSR((sr & ~0x8000) | 0x2000);
    m_IMask = level;
    push32(m_PC);
    push16(sr);
    m_PC = read32((24 + level) * 4);   // autovector
    m_cyclesLeft -= 44 - 12;
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// run


int MC68000::run(int cycles)
{
  m_runCycles  = cycles;
  m_cyclesLeft = cycles;

  // an address error returns here (the exception has already been started)
  setjmp(m_jmp);

  while (m_cyclesLeft > 0) {
    if (m_IPL > m_IMask || m_NMIPending)
      checkInterrupts();
    if (m_stopped) {
      m_cyclesLeft = 0;
      break;
    }
    m_traceThis = m_T;
    m_instrPC   = m_PC;
    #ifdef MC68000_INSTRUCTION_HOOK
    // debug: called before each instruction with vector -1
    if (m_exceptionCB)
      m_exceptionCB(m_context, -1);
    #endif
    m_IR        = fetch16();
    execute(m_IR);
    if (m_traceThis) {
      m_traceThis = false;
      exception(9);
    }
  }

  int done = m_runCycles - m_cyclesLeft;
  m_totCycles += done;
  m_runCycles  = 0;
  m_cyclesLeft = 0;
  return done;
}


int MC68000::step()
{
  return run(1);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// effective address


MC68K_INLINE uint32_t MC68000::indexed(uint32_t base)
{
  uint16_t ext = fetch16();
  int r = (ext >> 12) & 7;
  uint32_t idx = (ext & 0x8000) ? m_A[r] : m_D[r];
  if (!(ext & 0x800))
    idx = (int32_t)(int16_t) idx;
  m_cyclesLeft -= 2;
  return base + (int8_t)(ext & 0xff) + idx;
}


void MC68000::getEA(EA & ea, int mode, int reg, int size)
{
  ea.reg = reg;
  switch (mode) {
    case 0:
      ea.kind = 0;
      break;
    case 1:
      ea.kind = 1;
      break;
    case 2:
      ea.kind = 2;
      ea.addr = m_A[reg];
      break;
    case 3:
      ea.kind = 2;
      ea.addr = m_A[reg];
      m_A[reg] += (reg == 7 && size == 1) ? 2 : size;
      break;
    case 4:
      ea.kind = 2;
      m_A[reg] -= (reg == 7 && size == 1) ? 2 : size;
      ea.addr = m_A[reg];
      m_cyclesLeft -= 2;
      break;
    case 5:
      ea.kind = 2;
      ea.addr = m_A[reg] + (int16_t) fetch16();
      break;
    case 6:
      ea.kind = 2;
      ea.addr = indexed(m_A[reg]);
      break;
    default:
      switch (reg) {
        case 0:
          ea.kind = 2;
          ea.addr = (int16_t) fetch16();
          break;
        case 1:
          ea.kind = 2;
          ea.addr = fetch32();
          break;
        case 2:
        {
          ea.kind = 2;
          uint32_t base = m_PC;
          ea.addr = base + (int16_t) fetch16();
          break;
        }
        case 3:
          ea.kind = 2;
          ea.addr = indexed(m_PC);
          break;
        case 4:
          ea.kind = 3;
          ea.addr = (size == 4) ? fetch32() : (size == 2 ? fetch16() : (fetch16() & 0xff));
          break;
        default:
          m_PC = m_instrPC;
          exception(4);
          longjmp(m_jmp, 1);
      }
      break;
  }
}


MC68K_INLINE uint32_t MC68000::readEA(EA const & ea, int size)
{
  switch (ea.kind) {
    case 0:
      return m_D[ea.reg] & sizeMask(size);
    case 1:
      return m_A[ea.reg] & sizeMask(size);
    case 2:
      return size == 1 ? read8(ea.addr) : (size == 2 ? read16(ea.addr) : read32(ea.addr));
    default:
      return ea.addr;
  }
}


MC68K_INLINE void MC68000::writeEA(EA const & ea, int size, uint32_t value)
{
  switch (ea.kind) {
    case 0:
    {
      uint32_t m = sizeMask(size);
      m_D[ea.reg] = (m_D[ea.reg] & ~m) | (value & m);
      break;
    }
    case 1:
      m_A[ea.reg] = value;
      break;
    case 2:
      if (size == 1)
        write8(ea.addr, value);
      else if (size == 2)
        write16(ea.addr, value);
      else
        write32(ea.addr, value);
      break;
    default:
      // immediate is not a valid destination
      m_PC = m_instrPC;
      exception(4);
      longjmp(m_jmp, 1);
  }
}


// control addressing modes: (An), d16(An), d8(An,Xn), abs.W, abs.L, d16(PC), d8(PC,Xn)
uint32_t MC68000::controlAddress(int mode, int reg)
{
  switch (mode) {
    case 2:
      return m_A[reg];
    case 5:
      return m_A[reg] + (int16_t) fetch16();
    case 6:
      return indexed(m_A[reg]);
    case 7:
      switch (reg) {
        case 0:
          return (int16_t) fetch16();
        case 1:
          return fetch32();
        case 2:
        {
          uint32_t base = m_PC;
          return base + (int16_t) fetch16();
        }
        case 3:
          return indexed(m_PC);
      }
      // fall through
    default:
      m_PC = m_instrPC;
      exception(4);
      longjmp(m_jmp, 1);
  }
}


bool MC68000::testCC(int cc)
{
  bool N = m_N != 0, Z = m_Z == 0, V = m_V != 0, C = m_C != 0;
  switch (cc) {
    case 0:  return true;              // T
    case 1:  return false;             // F
    case 2:  return !C && !Z;          // HI
    case 3:  return C || Z;            // LS
    case 4:  return !C;                // CC
    case 5:  return C;                 // CS
    case 6:  return !Z;                // NE
    case 7:  return Z;                 // EQ
    case 8:  return !V;                // VC
    case 9:  return V;                 // VS
    case 10: return !N;                // PL
    case 11: return N;                 // MI
    case 12: return N == V;            // GE
    case 13: return N != V;            // LT
    case 14: return !Z && (N == V);    // GT
    default: return Z || (N != V);     // LE
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// arithmetic


uint32_t MC68000::doAdd(uint32_t s, uint32_t d, int size, bool withX)
{
  uint32_t m   = sizeMask(size);
  uint32_t msb = sizeMSB(size);
  s &= m;
  d &= m;
  uint64_t full = (uint64_t) s + d + (withX ? m_X : 0);
  uint32_t r = (uint32_t) full & m;
  m_C = (full > m);
  m_X = m_C ? 1 : 0;
  m_V = (s ^ r) & (d ^ r) & msb;
  m_N = r & msb;
  if (withX) {
    if (r)
      m_Z = 1;
  } else
    m_Z = r;
  return r;
}


uint32_t MC68000::doSub(uint32_t s, uint32_t d, int size, bool withX, bool setX)
{
  uint32_t m   = sizeMask(size);
  uint32_t msb = sizeMSB(size);
  s &= m;
  d &= m;
  uint64_t sub = (uint64_t) s + (withX ? m_X : 0);
  uint32_t r = (uint32_t)(d - sub) & m;
  m_C = (sub > d);
  if (setX)
    m_X = m_C ? 1 : 0;
  m_V = (s ^ d) & (r ^ d) & msb;
  m_N = r & msb;
  if (withX) {
    if (r)
      m_Z = 1;
  } else
    m_Z = r;
  return r;
}


MC68K_INLINE void MC68000::setLogicFlags(uint32_t r, int size)
{
  m_N = r & sizeMSB(size);
  m_Z = r & sizeMask(size);
  m_V = 0;
  m_C = 0;
}


uint8_t MC68000::bcdAdd(uint8_t s, uint8_t d)
{
  uint32_t res = (s & 0x0f) + (d & 0x0f) + m_X;
  if (res > 9)
    res += 6;
  res += (s & 0xf0) + (d & 0xf0);
  m_C = res > 0x99;
  m_X = m_C ? 1 : 0;
  if (m_C)
    res -= 0xa0;
  res &= 0xff;
  m_V = 0;
  m_N = res & 0x80;
  if (res)
    m_Z = 1;
  return res;
}


uint8_t MC68000::bcdSub(uint8_t s, uint8_t d)
{
  uint32_t res = (d & 0x0f) - (s & 0x0f) - m_X;
  if (res > 9)
    res -= 6;
  res += (d & 0xf0) - (s & 0xf0);
  m_C = res > 0x99;
  m_X = m_C ? 1 : 0;
  if (m_C)
    res += 0xa0;
  res &= 0xff;
  m_V = 0;
  m_N = res & 0x80;
  if (res)
    m_Z = 1;
  return res;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// instructions


void MC68000::execute(uint16_t op)
{
  switch (op >> 12) {
    case 0x0:
      op0(op);
      break;
    case 0x1:
    case 0x2:
    case 0x3:
      opMove(op);
      break;
    case 0x4:
      op4(op);
      break;
    case 0x5:
      op5(op);
      break;
    case 0x6:
      op6(op);
      break;
    case 0x7:
      if (op & 0x100)
        illegal();
      else {
        uint32_t v = (int32_t)(int8_t)(op & 0xff);
        m_D[(op >> 9) & 7] = v;
        setLogicFlags(v, 4);
      }
      break;
    case 0x8:
      op8(op);
      break;
    case 0x9:
    case 0xd:
      op9D(op);
      break;
    case 0xa:
      // line A
      m_PC = m_instrPC;
      exception(10);
      break;
    case 0xb:
      opB(op);
      break;
    case 0xc:
      opC(op);
      break;
    case 0xe:
      opE(op);
      break;
    case 0xf:
      // line F
      m_PC = m_instrPC;
      exception(11);
      break;
  }
}


// bit operations. kind: 0 = BTST, 1 = BCHG, 2 = BCLR, 3 = BSET
void MC68000::bitOp(uint16_t op, int bitNum, int kind)
{
  int mode = (op >> 3) & 7;
  int reg  = op & 7;
  if (mode == 0) {
    uint32_t mask = 1u << (bitNum & 31);
    m_Z = m_D[reg] & mask;
    switch (kind) {
      case 1: m_D[reg] ^= mask;  break;
      case 2: m_D[reg] &= ~mask; break;
      case 3: m_D[reg] |= mask;  break;
    }
    m_cyclesLeft -= kind ? 4 : 2;
  } else {
    if (mode == 1)
      illegal();
    else {
      EA ea;
      getEA(ea, mode, reg, 1);
      uint8_t v = readEA(ea, 1);
      uint8_t mask = 1 << (bitNum & 7);
      m_Z = v & mask;
      if (kind) {
        switch (kind) {
          case 1: v ^= mask;  break;
          case 2: v &= ~mask; break;
          case 3: v |= mask;  break;
        }
        writeEA(ea, 1, v);
      }
    }
  }
}


void MC68000::op0(uint16_t op)
{
  int mode = (op >> 3) & 7;
  int reg  = op & 7;

  if (op & 0x100) {
    if (mode == 1) {
      // MOVEP
      int dn = (op >> 9) & 7;
      uint32_t addr = m_A[reg] + (int16_t) fetch16();
      switch ((op >> 6) & 3) {
        case 0:   // word, memory to register
          m_D[dn] = (m_D[dn] & 0xffff0000) | (read8(addr) << 8) | read8(addr + 2);
          break;
        case 1:   // long, memory to register
          m_D[dn] = (read8(addr) << 24) | (read8(addr + 2) << 16) | (read8(addr + 4) << 8) | read8(addr + 6);
          break;
        case 2:   // word, register to memory
          write8(addr, m_D[dn] >> 8);
          write8(addr + 2, m_D[dn]);
          break;
        case 3:   // long, register to memory
          write8(addr, m_D[dn] >> 24);
          write8(addr + 2, m_D[dn] >> 16);
          write8(addr + 4, m_D[dn] >> 8);
          write8(addr + 6, m_D[dn]);
          break;
      }
    } else {
      // dynamic bit operation
      int kind = (op >> 6) & 3;
      int bitNum = m_D[(op >> 9) & 7];
      if (kind == 0 && mode == 7 && reg == 4) {
        // BTST Dn,#imm
        uint8_t v = fetch16();
        m_Z = v & (1 << (bitNum & 7));
      } else
        bitOp(op, bitNum, kind);
    }
    return;
  }

  int sub = (op >> 9) & 7;

  if (sub == 4) {
    // static bit operation
    int bitNum = fetch16() & 0xff;
    int kind = (op >> 6) & 3;
    if (kind == 0 && mode == 7 && reg >= 2 && reg <= 3) {
      // BTST #n with PC relative
      EA ea;
      getEA(ea, mode, reg, 1);
      m_Z = readEA(ea, 1) & (1 << (bitNum & 7));
    } else
      bitOp(op, bitNum, kind);
    return;
  }

  int size = sizeField(op);
  if (size == 0 || sub == 7) {
    illegal();
    return;
  }

  // ORI/ANDI/EORI to CCR/SR
  if (mode == 7 && reg == 4 && (sub == 0 || sub == 1 || sub == 5)) {
    uint16_t imm = fetch16();
    if (size == 1) {
      uint8_t ccr = getCCR();
      ccr = sub == 0 ? (ccr | imm) : (sub == 1 ? (ccr & imm) : (ccr ^ imm));
      putCCR(ccr & 0x1f);
    } else if (size == 2) {
      if (!m_S) {
        privilegeViolation();
        return;
      }
      uint16_t sr = getSR();
      sr = sub == 0 ? (sr | imm) : (sub == 1 ? (sr & imm) : (sr ^ imm));
      putSR(sr & 0xa71f);
    } else
      illegal();
    m_cyclesLeft -= 12;
    return;
  }

  uint32_t imm = (size == 4) ? fetch32() : (size == 2 ? fetch16() : (fetch16() & 0xff));
  EA ea;
  if (mode == 1) {
    illegal();
    return;
  }
  getEA(ea, mode, reg, size);
  uint32_t d = readEA(ea, size);
  switch (sub) {
    case 0:   // ORI
      d |= imm;
      setLogicFlags(d, size);
      writeEA(ea, size, d);
      break;
    case 1:   // ANDI
      d &= imm;
      setLogicFlags(d, size);
      writeEA(ea, size, d);
      break;
    case 2:   // SUBI
      writeEA(ea, size, doSub(imm, d, size, false));
      break;
    case 3:   // ADDI
      writeEA(ea, size, doAdd(imm, d, size, false));
      break;
    case 5:   // EORI
      d ^= imm;
      setLogicFlags(d, size);
      writeEA(ea, size, d);
      break;
    case 6:   // CMPI
      doCmp(imm, d, size);
      break;
  }
}


void MC68000::opMove(uint16_t op)
{
  static const uint8_t sizes[4] = { 0, 1, 4, 2 };
  int size = sizes[op >> 12];
  int dmode = (op >> 6) & 7;
  int dreg  = (op >> 9) & 7;

  EA src;
  getEA(src, (op >> 3) & 7, op & 7, size);
  if (size == 1 && src.kind == 1) {
    illegal();
    return;
  }
  uint32_t v = readEA(src, size);

  if (dmode == 1) {
    // MOVEA
    if (size == 1)
      illegal();
    else
      m_A[dreg] = signExtend(v, size);
    return;
  }

  if (dmode == 7 && dreg > 1) {
    illegal();
    return;
  }

  EA dst;
  getEA(dst, dmode, dreg, size);
  setLogicFlags(v, size);
  writeEA(dst, size, v);
}


void MC68000::movem(uint16_t op)
{
  bool toRegs = op & 0x400;
  int  size   = (op & 0x40) ? 4 : 2;
  int  mode   = (op >> 3) & 7;
  int  reg    = op & 7;
  uint16_t mask = fetch16();

  if (toRegs) {
    // memory to registers
    uint32_t addr;
    if (mode == 3)
      addr = m_A[reg];
    else if (mode == 0 || mode == 1 || mode == 4) {
      illegal();
      return;
    } else
      addr = controlAddress(mode, reg);
    for (int i = 0; i < 16; ++i) {
      if (mask & (1 << i)) {
        uint32_t v = size == 4 ? read32(addr) : (uint32_t)(int32_t)(int16_t) read16(addr);
        if (i < 8)
          m_D[i] = v;
        else
          m_A[i - 8] = v;
        addr += size;
      }
    }
    if (mode == 3)
      m_A[reg] = addr;
    // the 68000 reads one more word
    m_cyclesLeft -= 4;
  } else {
    // registers to memory
    if (mode == 4) {
      // predecrement: bit 0 = A7 ... bit 15 = D0
      uint32_t addr = m_A[reg];
      uint32_t initial = addr;
      for (int i = 0; i < 16; ++i) {
        if (mask & (1 << i)) {
          int r = 15 - i;
          addr -= size;
          uint32_t v = r < 8 ? m_D[r] : (r - 8 == reg ? initial : m_A[r - 8]);
          if (size == 4)
            write32(addr, v);
          else
            write16(addr, v);
        }
      }
      m_A[reg] = addr;
    } else {
      if (mode == 0 || mode == 1 || mode == 3 || (mode == 7 && reg >= 2)) {
        illegal();
        return;
      }
      uint32_t addr = controlAddress(mode, reg);
      for (int i = 0; i < 16; ++i) {
        if (mask & (1 << i)) {
          uint32_t v = i < 8 ? m_D[i] : m_A[i - 8];
          if (size == 4)
            write32(addr, v);
          else
            write16(addr, v);
          addr += size;
        }
      }
    }
  }
}


void MC68000::op4(uint16_t op)
{
  int mode = (op >> 3) & 7;
  int reg  = op & 7;

  // LEA
  if ((op & 0xf1c0) == 0x41c0) {
    m_A[(op >> 9) & 7] = controlAddress(mode, reg);
    return;
  }

  // CHK
  if ((op & 0xf1c0) == 0x4180) {
    if (mode == 1) {
      illegal();
      return;
    }
    EA ea;
    getEA(ea, mode, reg, 2);
    int16_t bound = readEA(ea, 2);
    int16_t v = m_D[(op >> 9) & 7];
    m_cyclesLeft -= 6;
    if (v < 0) {
      m_N = 1;
      exception(6);
    } else if (v > bound) {
      m_N = 0;
      exception(6);
    }
    return;
  }

  switch ((op >> 8) & 0xf) {

    case 0x0:
      if ((op & 0xc0) == 0xc0) {
        // MOVE from SR
        if (mode == 1) {
          illegal();
          return;
        }
        EA ea;
        getEA(ea, mode, reg, 2);
        if (ea.kind == 2)
          readEA(ea, 2);
        writeEA(ea, 2, getSR());
      } else {
        // NEGX
        int size = sizeField(op);
        if (mode == 1) {
          illegal();
          return;
        }
        EA ea;
        getEA(ea, mode, reg, size);
        uint32_t v = readEA(ea, size);
        writeEA(ea, size, doSub(v, 0, size, true));
      }
      return;

    case 0x2:
    {
      // CLR
      int size = sizeField(op);
      if (size == 0 || mode == 1) {
        illegal();
        return;
      }
      EA ea;
      getEA(ea, mode, reg, size);
      if (ea.kind == 2)
        readEA(ea, size);   // the 68000 reads before writing
      writeEA(ea, size, 0);
      m_N = m_V = m_C = 0;
      m_Z = 0;
      return;
    }

    case 0x4:
      if ((op & 0xc0) == 0xc0) {
        // MOVE to CCR
        if (mode == 1) {
          illegal();
          return;
        }
        EA ea;
        getEA(ea, mode, reg, 2);
        putCCR(readEA(ea, 2) & 0x1f);
        m_cyclesLeft -= 8;
      } else {
        // NEG
        int size = sizeField(op);
        if (mode == 1) {
          illegal();
          return;
        }
        EA ea;
        getEA(ea, mode, reg, size);
        uint32_t v = readEA(ea, size);
        writeEA(ea, size, doSub(v, 0, size, false));
      }
      return;

    case 0x6:
      if ((op & 0xc0) == 0xc0) {
        // MOVE to SR
        if (!m_S) {
          privilegeViolation();
          return;
        }
        if (mode == 1) {
          illegal();
          return;
        }
        EA ea;
        getEA(ea, mode, reg, 2);
        putSR(readEA(ea, 2) & 0xa71f);
        m_cyclesLeft -= 8;
      } else {
        // NOT
        int size = sizeField(op);
        if (mode == 1) {
          illegal();
          return;
        }
        EA ea;
        getEA(ea, mode, reg, size);
        uint32_t v = ~readEA(ea, size) & sizeMask(size);
        setLogicFlags(v, size);
        writeEA(ea, size, v);
      }
      return;

    case 0x8:
      switch ((op >> 6) & 3) {
        case 0:
        {
          // NBCD
          if (mode == 1) {
            illegal();
            return;
          }
          EA ea;
          getEA(ea, mode, reg, 1);
          uint8_t v = readEA(ea, 1);
          writeEA(ea, 1, bcdSub(v, 0));
          return;
        }
        case 1:
          if (mode == 0) {
            // SWAP
            uint32_t v = (m_D[reg] >> 16) | (m_D[reg] << 16);
            m_D[reg] = v;
            setLogicFlags(v, 4);
          } else {
            // PEA
            uint32_t a = controlAddress(mode, reg);
            push32(a);
          }
          return;
        case 2:
          if (mode == 0) {
            // EXT.W
            uint16_t v = (int16_t)(int8_t) m_D[reg];
            m_D[reg] = (m_D[reg] & 0xffff0000) | v;
            setLogicFlags(v, 2);
            return;
          }
          movem(op);
          return;
        case 3:
          if (mode == 0) {
            // EXT.L
            uint32_t v = (int32_t)(int16_t) m_D[reg];
            m_D[reg] = v;
            setLogicFlags(v, 4);
            return;
          }
          movem(op);
          return;
      }
      return;

    case 0xa:
      if (op == 0x4afc) {
        illegal();
        return;
      }
      if ((op & 0xc0) == 0xc0) {
        // TAS
        if (mode == 1) {
          illegal();
          return;
        }
        EA ea;
        getEA(ea, mode, reg, 1);
        uint8_t v = readEA(ea, 1);
        setLogicFlags(v, 1);
        writeEA(ea, 1, v | 0x80);
      } else {
        // TST
        int size = sizeField(op);
        if (size == 0 || (mode == 1 && size == 1)) {
          illegal();
          return;
        }
        EA ea;
        getEA(ea, mode, reg, size);
        setLogicFlags(readEA(ea, size), size);
      }
      return;

    case 0xc:
      if ((op & 0x80) == 0x80) {
        movem(op);
        return;
      }
      illegal();
      return;

    case 0xe:
      if ((op & 0xfff0) == 0x4e40) {
        // TRAP
        exception(32 + (op & 15));
        return;
      }
      if ((op & 0xfff8) == 0x4e50) {
        // LINK
        int16_t disp = fetch16();
        push32(m_A[reg]);
        m_A[reg] = m_A[7];
        m_A[7] += disp;
        return;
      }
      if ((op & 0xfff8) == 0x4e58) {
        // UNLK
        m_A[7] = m_A[reg];
        m_A[reg] = pop32();
        return;
      }
      if ((op & 0xfff0) == 0x4e60) {
        // MOVE USP
        if (!m_S) {
          privilegeViolation();
          return;
        }
        if (op & 8)
          m_A[reg] = m_otherSP;
        else
          m_otherSP = m_A[reg];
        return;
      }
      switch (op) {
        case 0x4e70:
          // RESET
          if (!m_S) {
            privilegeViolation();
            return;
          }
          if (m_resetDev)
            m_resetDev(m_context);
          m_cyclesLeft -= 128;
          return;
        case 0x4e71:
          // NOP
          return;
        case 0x4e72:
        {
          // STOP
          if (!m_S) {
            privilegeViolation();
            return;
          }
          uint16_t sr = fetch16();
          putSR(sr & 0xa71f);
          m_stopped = true;
          return;
        }
        case 0x4e73:
        {
          // RTE
          if (!m_S) {
            privilegeViolation();
            return;
          }
          uint16_t sr = read16(m_A[7]);
          uint32_t pc = read32(m_A[7] + 2);
          m_A[7] += 6;
          putSR(sr & 0xa71f);
          m_PC = pc;
          return;
        }
        case 0x4e75:
          // RTS
          m_PC = pop32();
          return;
        case 0x4e76:
          // TRAPV
          if (m_V)
            exception(7);
          return;
        case 0x4e77:
        {
          // RTR
          putCCR(pop16() & 0x1f);
          m_PC = pop32();
          return;
        }
      }
      if ((op & 0xffc0) == 0x4e80) {
        // JSR
        uint32_t a = controlAddress(mode, reg);
        push32(m_PC);
        m_PC = a;
        return;
      }
      if ((op & 0xffc0) == 0x4ec0) {
        // JMP
        m_PC = controlAddress(mode, reg);
        return;
      }
      illegal();
      return;

    default:
      illegal();
      return;
  }
}


void MC68000::op5(uint16_t op)
{
  int mode = (op >> 3) & 7;
  int reg  = op & 7;

  if ((op & 0xc0) == 0xc0) {
    int cc = (op >> 8) & 0xf;
    if (mode == 1) {
      // DBcc
      uint32_t base = m_PC;
      int16_t disp = fetch16();
      if (!testCC(cc)) {
        uint16_t c = (m_D[reg] & 0xffff) - 1;
        m_D[reg] = (m_D[reg] & 0xffff0000) | c;
        if (c != 0xffff)
          m_PC = base + disp;
        m_cyclesLeft -= 2;
      }
    } else {
      // Scc
      EA ea;
      getEA(ea, mode, reg, 1);
      if (ea.kind == 2)
        readEA(ea, 1);
      writeEA(ea, 1, testCC(cc) ? 0xff : 0x00);
    }
    return;
  }

  // ADDQ / SUBQ
  int size = sizeField(op);
  uint32_t data = (op >> 9) & 7;
  if (data == 0)
    data = 8;
  bool sub = op & 0x100;
  if (mode == 1) {
    if (size == 1) {
      illegal();
      return;
    }
    m_A[reg] += sub ? -data : data;
    m_cyclesLeft -= 4;
    return;
  }
  EA ea;
  getEA(ea, mode, reg, size);
  uint32_t d = readEA(ea, size);
  writeEA(ea, size, sub ? doSub(data, d, size, false) : doAdd(data, d, size, false));
}


void MC68000::op6(uint16_t op)
{
  int cc = (op >> 8) & 0xf;
  uint32_t base = m_PC;
  int32_t disp = (int8_t)(op & 0xff);
  if (disp == 0)
    disp = (int16_t) fetch16();
  if (cc == 1) {
    // BSR
    push32(m_PC);
    m_PC = base + disp;
    return;
  }
  if (testCC(cc)) {
    m_PC = base + disp;
    m_cyclesLeft -= 2;
  }
}


void MC68000::op8(uint16_t op)
{
  int mode = (op >> 3) & 7;
  int reg  = op & 7;
  int dn   = (op >> 9) & 7;

  if ((op & 0x1c0) == 0x0c0) {
    // DIVU
    if (mode == 1) {
      illegal();
      return;
    }
    EA ea;
    getEA(ea, mode, reg, 2);
    uint32_t s = readEA(ea, 2);
    if (s == 0) {
      m_C = 0;
      exception(5);
      return;
    }
    uint32_t q = m_D[dn] / s;
    uint32_t r = m_D[dn] % s;
    m_cyclesLeft -= 136;
    m_C = 0;
    if (q > 0xffff) {
      m_V = 1;
      m_N = 1;
      return;
    }
    m_D[dn] = (r << 16) | q;
    m_V = 0;
    m_N = q & 0x8000;
    m_Z = q;
    return;
  }

  if ((op & 0x1c0) == 0x1c0) {
    // DIVS
    if (mode == 1) {
      illegal();
      return;
    }
    EA ea;
    getEA(ea, mode, reg, 2);
    int32_t s = (int16_t) readEA(ea, 2);
    if (s == 0) {
      m_C = 0;
      exception(5);
      return;
    }
    int64_t d = (int32_t) m_D[dn];
    int64_t q = d / s;
    int64_t r = d % s;
    m_cyclesLeft -= 154;
    m_C = 0;
    if (q > 32767 || q < -32768) {
      m_V = 1;
      m_N = 1;
      return;
    }
    m_D[dn] = ((uint32_t)(r & 0xffff) << 16) | (uint32_t)(q & 0xffff);
    m_V = 0;
    m_N = q & 0x8000;
    m_Z = q & 0xffff;
    return;
  }

  if ((op & 0x1f0) == 0x100) {
    // SBCD
    if (op & 8) {
      m_A[reg] -= (reg == 7) ? 2 : 1;
      uint8_t s = read8(m_A[reg]);
      m_A[dn] -= (dn == 7) ? 2 : 1;
      uint8_t d = read8(m_A[dn]);
      write8(m_A[dn], bcdSub(s, d));
    } else {
      uint8_t r = bcdSub(m_D[reg], m_D[dn]);
      m_D[dn] = (m_D[dn] & 0xffffff00) | r;
      m_cyclesLeft -= 2;
    }
    return;
  }

  // OR
  int size = sizeField(op);
  if (mode == 1) {
    illegal();
    return;
  }
  EA ea;
  getEA(ea, mode, reg, size);
  uint32_t v = readEA(ea, size) | m_D[dn];
  setLogicFlags(v, size);
  if (op & 0x100)
    writeEA(ea, size, v);
  else {
    uint32_t m = sizeMask(size);
    m_D[dn] = (m_D[dn] & ~m) | (v & m);
  }
}


// SUB (0x9) and ADD (0xD)
void MC68000::op9D(uint16_t op)
{
  bool isAdd = (op >> 12) == 0xd;
  int mode = (op >> 3) & 7;
  int reg  = op & 7;
  int rn   = (op >> 9) & 7;

  if ((op & 0xc0) == 0xc0) {
    // ADDA / SUBA
    int size = (op & 0x100) ? 4 : 2;
    EA ea;
    getEA(ea, mode, reg, size);
    uint32_t s = signExtend(readEA(ea, size), size);
    m_A[rn] += isAdd ? s : -s;
    m_cyclesLeft -= 4;
    return;
  }

  int size = sizeField(op);

  if ((op & 0x130) == 0x100) {
    // ADDX / SUBX
    if (op & 8) {
      m_A[reg] -= (reg == 7 && size == 1) ? 2 : size;
      uint32_t s = size == 1 ? read8(m_A[reg]) : (size == 2 ? read16(m_A[reg]) : read32(m_A[reg]));
      m_A[rn] -= (rn == 7 && size == 1) ? 2 : size;
      uint32_t d = size == 1 ? read8(m_A[rn]) : (size == 2 ? read16(m_A[rn]) : read32(m_A[rn]));
      uint32_t r = isAdd ? doAdd(s, d, size, true) : doSub(s, d, size, true);
      if (size == 1)
        write8(m_A[rn], r);
      else if (size == 2)
        write16(m_A[rn], r);
      else
        write32(m_A[rn], r);
    } else {
      uint32_t r = isAdd ? doAdd(m_D[reg], m_D[rn], size, true) : doSub(m_D[reg], m_D[rn], size, true);
      uint32_t m = sizeMask(size);
      m_D[rn] = (m_D[rn] & ~m) | r;
    }
    return;
  }

  EA ea;
  if (op & 0x100) {
    // Dn op <ea> -> <ea>
    if (mode <= 1) {
      illegal();
      return;
    }
    getEA(ea, mode, reg, size);
    uint32_t d = readEA(ea, size);
    writeEA(ea, size, isAdd ? doAdd(m_D[rn], d, size, false) : doSub(m_D[rn], d, size, false));
  } else {
    // <ea> op Dn -> Dn
    if (mode == 1 && size == 1) {
      illegal();
      return;
    }
    getEA(ea, mode, reg, size);
    uint32_t s = readEA(ea, size);
    uint32_t r = isAdd ? doAdd(s, m_D[rn], size, false) : doSub(s, m_D[rn], size, false);
    uint32_t m = sizeMask(size);
    m_D[rn] = (m_D[rn] & ~m) | r;
  }
}


void MC68000::opB(uint16_t op)
{
  int mode = (op >> 3) & 7;
  int reg  = op & 7;
  int rn   = (op >> 9) & 7;

  if ((op & 0xc0) == 0xc0) {
    // CMPA
    int size = (op & 0x100) ? 4 : 2;
    EA ea;
    getEA(ea, mode, reg, size);
    uint32_t s = signExtend(readEA(ea, size), size);
    doCmp(s, m_A[rn], 4);
    m_cyclesLeft -= 2;
    return;
  }

  int size = sizeField(op);

  if (!(op & 0x100)) {
    // CMP
    if (mode == 1 && size == 1) {
      illegal();
      return;
    }
    EA ea;
    getEA(ea, mode, reg, size);
    doCmp(readEA(ea, size), m_D[rn], size);
    return;
  }

  if (mode == 1) {
    // CMPM (Ay)+,(Ax)+
    uint32_t s = size == 1 ? read8(m_A[reg]) : (size == 2 ? read16(m_A[reg]) : read32(m_A[reg]));
    m_A[reg] += (reg == 7 && size == 1) ? 2 : size;
    uint32_t d = size == 1 ? read8(m_A[rn]) : (size == 2 ? read16(m_A[rn]) : read32(m_A[rn]));
    m_A[rn] += (rn == 7 && size == 1) ? 2 : size;
    doCmp(s, d, size);
    return;
  }

  // EOR
  EA ea;
  getEA(ea, mode, reg, size);
  uint32_t v = readEA(ea, size) ^ m_D[rn];
  setLogicFlags(v, size);
  writeEA(ea, size, v);
}


void MC68000::opC(uint16_t op)
{
  int mode = (op >> 3) & 7;
  int reg  = op & 7;
  int rn   = (op >> 9) & 7;

  if ((op & 0x1c0) == 0x0c0) {
    // MULU
    if (mode == 1) {
      illegal();
      return;
    }
    EA ea;
    getEA(ea, mode, reg, 2);
    uint32_t s = readEA(ea, 2);
    uint32_t r = (m_D[rn] & 0xffff) * s;
    m_D[rn] = r;
    setLogicFlags(r, 4);
    m_cyclesLeft -= 38 + 2 * __builtin_popcount(s);
    return;
  }

  if ((op & 0x1c0) == 0x1c0) {
    // MULS
    if (mode == 1) {
      illegal();
      return;
    }
    EA ea;
    getEA(ea, mode, reg, 2);
    int32_t s = (int16_t) readEA(ea, 2);
    uint32_t r = (uint32_t)((int32_t)(int16_t) m_D[rn] * s);
    m_D[rn] = r;
    setLogicFlags(r, 4);
    m_cyclesLeft -= 38 + 2 * __builtin_popcount((s ^ (s << 1)) & 0xffff);
    return;
  }

  if ((op & 0x1f0) == 0x100) {
    // ABCD
    if (op & 8) {
      m_A[reg] -= (reg == 7) ? 2 : 1;
      uint8_t s = read8(m_A[reg]);
      m_A[rn] -= (rn == 7) ? 2 : 1;
      uint8_t d = read8(m_A[rn]);
      write8(m_A[rn], bcdAdd(s, d));
    } else {
      uint8_t r = bcdAdd(m_D[reg], m_D[rn]);
      m_D[rn] = (m_D[rn] & 0xffffff00) | r;
      m_cyclesLeft -= 2;
    }
    return;
  }

  // EXG
  switch (op & 0x1f8) {
    case 0x140:
    {
      uint32_t t = m_D[rn];
      m_D[rn] = m_D[reg];
      m_D[reg] = t;
      m_cyclesLeft -= 2;
      return;
    }
    case 0x148:
    {
      uint32_t t = m_A[rn];
      m_A[rn] = m_A[reg];
      m_A[reg] = t;
      m_cyclesLeft -= 2;
      return;
    }
    case 0x188:
    {
      uint32_t t = m_D[rn];
      m_D[rn] = m_A[reg];
      m_A[reg] = t;
      m_cyclesLeft -= 2;
      return;
    }
  }

  // AND
  int size = sizeField(op);
  if (mode == 1) {
    illegal();
    return;
  }
  EA ea;
  getEA(ea, mode, reg, size);
  uint32_t v = readEA(ea, size) & m_D[rn];
  setLogicFlags(v, size);
  if (op & 0x100)
    writeEA(ea, size, v);
  else {
    uint32_t m = sizeMask(size);
    m_D[rn] = (m_D[rn] & ~m) | (v & m);
  }
}


// kind: 0 = AS, 1 = LS, 2 = ROX, 3 = RO
uint32_t MC68000::shiftReg(int kind, bool left, uint32_t v, int count, int size)
{
  uint32_t m    = sizeMask(size);
  uint32_t msb  = sizeMSB(size);
  v &= m;
  m_V = 0;
  m_cyclesLeft -= 2 + 2 * count;
  if (count == 0) {
    m_C = (kind == 2) ? m_X : 0;
    m_N = v & msb;
    m_Z = v;
    return v;
  }
  uint32_t c = 0;
  switch (kind) {
    case 0:   // AS
      if (left) {
        uint32_t vflag = 0;
        for (int i = 0; i < count; ++i) {
          c = v & msb;
          v = (v << 1) & m;
          if ((v & msb) != c)
            vflag = 1;
        }
        m_V = vflag;
      } else {
        for (int i = 0; i < count; ++i) {
          c = v & 1;
          v = (v >> 1) | (v & msb);
        }
      }
      m_X = c ? 1 : 0;
      break;
    case 1:   // LS
      for (int i = 0; i < count; ++i) {
        if (left) {
          c = v & msb;
          v = (v << 1) & m;
        } else {
          c = v & 1;
          v >>= 1;
        }
      }
      m_X = c ? 1 : 0;
      break;
    case 2:   // ROX
    {
      uint32_t x = m_X;
      for (int i = 0; i < count; ++i) {
        if (left) {
          c = (v & msb) ? 1 : 0;
          v = ((v << 1) | x) & m;
        } else {
          c = v & 1;
          v = (v >> 1) | (x ? msb : 0);
        }
        x = c;
      }
      m_X = x;
      c = x;
      break;
    }
    case 3:   // RO
      for (int i = 0; i < count; ++i) {
        if (left) {
          c = (v & msb) ? 1 : 0;
          v = ((v << 1) | c) & m;
        } else {
          c = v & 1;
          v = (v >> 1) | (c ? msb : 0);
        }
      }
      break;
  }
  m_C = c ? 1 : 0;
  m_N = v & msb;
  m_Z = v;
  return v;
}


void MC68000::opE(uint16_t op)
{
  bool left = op & 0x100;

  if ((op & 0xc0) == 0xc0) {
    // memory shift, word, count 1
    int mode = (op >> 3) & 7;
    if ((op & 0x800) || mode <= 1) {
      illegal();
      return;
    }
    EA ea;
    getEA(ea, mode, op & 7, 2);
    uint32_t v = readEA(ea, 2);
    v = shiftReg((op >> 9) & 3, left, v, 1, 2);
    writeEA(ea, 2, v);
    return;
  }

  int size = sizeField(op);
  int reg  = op & 7;
  int count;
  if (op & 0x20)
    count = m_D[(op >> 9) & 7] & 63;
  else {
    count = (op >> 9) & 7;
    if (count == 0)
      count = 8;
  }
  uint32_t v = shiftReg((op >> 3) & 3, left, m_D[reg], count, size);
  uint32_t m = sizeMask(size);
  m_D[reg] = (m_D[reg] & ~m) | v;
  if (size == 4)
    m_cyclesLeft -= 2;
}



} // namespace fabgl
