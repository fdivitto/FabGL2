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

// Main loop and fast versions of the common instructions. This file is small: applications place it in IRAM (linker
// fragment "MC68000 (noflash)"). What isn't here is executed by MC68000_rare.cpp, from flash.
//
// The results (registers, flags, cycles, order of the bus accesses) must be the same of the complete version.

#include "MC68000_inline.h"


namespace fabgl {


enum { ADD, SUB, CMP, AND, OR, EOR };


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// run


int MC68000::run(int cycles)
{
  m_runCycles  = cycles;
  m_cyclesLeft = cycles;

  // an address error returns here (the exception has already been started)
  setjmp(m_jmp);

  loop();

  int done = m_runCycles - m_cyclesLeft;
  m_totCycles += done;
  m_runCycles  = 0;
  m_cyclesLeft = 0;
  return done;
}


// not in run(): there setjmp() keeps the variables out of the registers
__attribute__((noinline)) void MC68000::loop()
{
  while (m_cyclesLeft > 0) {
    #ifdef MC68000_INSTRUCTION_HOOK
    // debug: called before each instruction with vector -1
    if (m_exceptionCB)
      m_exceptionCB(m_context, -1);
    #endif
    if (MC68K_LIKELY(!m_attention)) {
      m_instrPC   = m_PC;
      uint32_t op = fetch16();
      m_IR        = op;
      s_handlers[((op >> 9) & 0x78) | ((op >> 6) & 7)](this, op);
    } else
      slowStep();
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// operands


template <int S> MC68K_INLINE uint32_t MC68000::readMem(uint32_t a)
{
  if (S == 1)
    return read8(a);
  if (S == 2)
    return read16(a);
  auto p = m_rdPage[(a >> 16) & 0xff];
  uint32_t offset = a & 0xffff;
  if (MC68K_LIKELY(p && !(a & 1) && offset != 0xfffe)) {
    m_cyclesLeft -= 8;
    p += offset;
    return __builtin_bswap32(((uint16_t const *) p)[0] | (((uint16_t const *) p)[1] << 16));
  }
  return read32(a);
}


template <int S> MC68K_INLINE void MC68000::writeMem(uint32_t a, uint32_t v)
{
  if (S == 1)
    write8(a, v);
  else if (S == 2)
    write16(a, v);
  else {
    auto p = m_wrPage[(a >> 16) & 0xff];
    uint32_t offset = a & 0xffff;
    if (MC68K_LIKELY(p && !(a & 1) && offset != 0xfffe)) {
      m_cyclesLeft -= 8;
      p += offset;
      v = __builtin_bswap32(v);
      ((uint16_t *) p)[0] = v;
      ((uint16_t *) p)[1] = v >> 16;
    } else
      write32(a, v);
  }
}


// low part of a data register (little endian host)
template <int S> MC68K_INLINE void MC68000::setD(uint32_t n, uint32_t v)
{
  if (S == 1)
    *(uint8_t *) &m_D[n] = v;
  else if (S == 2)
    *(uint16_t *) &m_D[n] = v;
  else
    m_D[n] = v;
}


// address of a memory operand, not immediate (modes 2..7)
template <int S> MC68K_INLINE uint32_t MC68000::address(uint32_t ea)
{
  uint32_t mode = ea >> 3;
  uint32_t reg  = ea & 7;
  uint32_t a    = m_A[reg];
  if (mode == 5)
    return a + (int16_t) fetch16();
  if (mode < 5) {
    if (mode == 2)
      return a;
    uint32_t step = (S == 1 && reg == 7) ? 2 : S;
    if (mode == 3)
      m_A[reg] = a + step;
    else {
      a -= step;
      m_A[reg]      = a;
      m_cyclesLeft -= 2;
    }
    return a;
  }
  if (mode == 6)
    return indexed(a);
  if (reg == 0)
    return (int16_t) fetch16();
  if (reg == 1)
    return fetch32();
  if (reg == 2) {
    uint32_t base = m_PC;
    return base + (int16_t) fetch16();
  }
  if (reg == 3)
    return indexed(m_PC);
  m_PC = m_instrPC;
  exception(4);
  longjmp(m_jmp, 1);
}


template <int S> __attribute__((noinline)) uint32_t MC68000::memAddress(uint32_t ea)
{
  return address<S>(ea);
}


template <int S> __attribute__((noinline)) uint32_t MC68000::memOperand(uint32_t ea)
{
  if (ea == 0x3c)
    return S == 4 ? fetch32() : (S == 2 ? fetch16() : (fetch16() & 0xff));
  return readMem<S>(address<S>(ea));
}


// value of an operand of any kind, the bits over the size are garbage when it is a register
template <int S> MC68K_INLINE uint32_t MC68000::operand(uint32_t ea)
{
  return ea < 16 ? m_R[ea] : memOperand<S>(ea);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// arithmetic: the operands are moved to the top of the 32 bits, so the flags are calculated in the same way for every size


template <int S> MC68K_INLINE uint32_t MC68000::add(uint32_t s, uint32_t d)
{
  constexpr int SHIFT = 32 - S * 8;
  s <<= SHIFT;
  d <<= SHIFT;
  uint32_t r = s + d;
  uint32_t c = r < s;
  m_C = c;
  m_X = c;
  m_V = (s ^ r) & (d ^ r);
  m_N = r;
  m_Z = r;
  return r >> SHIFT;
}


template <int S> MC68K_INLINE void MC68000::cmp(uint32_t s, uint32_t d)
{
  constexpr int SHIFT = 32 - S * 8;
  s <<= SHIFT;
  d <<= SHIFT;
  uint32_t r = d - s;
  m_C = d < s;
  m_V = (s ^ d) & (r ^ d);
  m_N = r;
  m_Z = r;
}


template <int S> MC68K_INLINE uint32_t MC68000::sub(uint32_t s, uint32_t d)
{
  cmp<S>(s, d);
  m_X = m_C;
  return d - s;
}


template <int S> MC68K_INLINE uint32_t MC68000::logic(uint32_t v)
{
  uint32_t t = v << (32 - S * 8);
  m_N = t;
  m_Z = t;
  m_V = 0;
  m_C = 0;
  return v;
}


template <int S, int KIND> MC68K_INLINE uint32_t MC68000::alu(uint32_t s, uint32_t d)
{
  switch (KIND) {
    case ADD: return add<S>(s, d);
    case SUB: return sub<S>(s, d);
    case AND: return logic<S>(s & d);
    case OR:  return logic<S>(s | d);
    default:  return logic<S>(s ^ d);
  }
}


MC68K_INLINE bool MC68000::condition(uint32_t cc)
{
  bool r;
  switch (cc >> 1) {
    case 0:  r = true;                                     break;  // T, F
    case 1:  r = !m_C && m_Z;                              break;  // HI, LS
    case 2:  r = !m_C;                                     break;  // CC, CS
    case 3:  r = m_Z;                                      break;  // NE, EQ
    case 4:  r = (int32_t) m_V >= 0;                       break;  // VC, VS
    case 5:  r = (int32_t) m_N >= 0;                       break;  // PL, MI
    case 6:  r = (int32_t)(m_N ^ m_V) >= 0;                break;  // GE, LT
    default: r = m_Z && (int32_t)(m_N ^ m_V) >= 0;         break;  // GT, LE
  }
  return r != (bool)(cc & 1);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// instructions


void MC68000::fRare(MC68000 * c, uint32_t op)
{
  c->execute(op);
}


// memory operand that can be written: modes 2..6, absolute
static MC68K_INLINE bool isMemory(uint32_t ea)     { return ea >= 0x10 && ea <= 0x39; }


// ORI, ANDI, SUBI, ADDI, EORI, CMPI, static bit operations
template <int S> void MC68000::fImmediate(MC68000 * c, uint32_t op)
{
  uint32_t ea   = op & 0x3f;
  uint32_t kind = (op >> 9) & 7;
  if (ea > 0x39 || (ea >> 3) == 1 || kind == 7 || kind == 4) {
    if (kind == 4 && S == 1 && ea < 8) {
      // BTST #n,Dn
      c->m_Z = c->m_D[ea] & (1u << (c->fetch16() & 31));
      c->m_cyclesLeft -= 2;
    } else
      c->execute(op);
    return;
  }
  uint32_t s = S == 4 ? c->fetch32() : c->fetch16();
  uint32_t a = 0;
  uint32_t d;
  if (ea < 8)
    d = c->m_D[ea];
  else {
    a = c->memAddress<S>(ea);
    d = c->readMem<S>(a);
  }
  switch (kind) {
    case 0:  d = c->logic<S>(d | s);  break;
    case 1:  d = c->logic<S>(d & s);  break;
    case 2:  d = c->sub<S>(s, d);     break;
    case 3:  d = c->add<S>(s, d);     break;
    case 5:  d = c->logic<S>(d ^ s);  break;
    default: c->cmp<S>(s, d);         return;
  }
  if (ea < 8)
    c->setD<S>(ea, d);
  else
    c->writeMem<S>(a, d);
}


// dynamic bit operations on a data register. KIND: 0 = BTST, 1 = BCHG, 2 = BCLR, 3 = BSET
template <int KIND> void MC68000::fBit(MC68000 * c, uint32_t op)
{
  uint32_t ea = op & 0x3f;
  if (ea >= 8) {
    c->execute(op);
    return;
  }
  uint32_t mask = 1u << (c->m_D[(op >> 9) & 7] & 31);
  uint32_t v    = c->m_D[ea];
  c->m_Z = v & mask;
  if (KIND)
    c->m_D[ea] = KIND == 1 ? (v ^ mask) : (KIND == 2 ? (v & ~mask) : (v | mask));
  c->m_cyclesLeft -= KIND ? 4 : 2;
}


template <int S, int DMODE> void MC68000::fMove(MC68000 * c, uint32_t op)
{
  uint32_t ea  = op & 0x3f;
  uint32_t reg = (op >> 9) & 7;
  if ((S == 1 && (DMODE == 1 || (ea >> 3) == 1)) || (DMODE == 7 && reg > 1)) {
    c->execute(op);
    return;
  }
  uint32_t v = c->operand<S>(ea);
  if (DMODE == 0) {
    c->logic<S>(v);
    c->setD<S>(reg, v);
    return;
  }
  if (DMODE == 1) {
    c->m_A[reg] = S == 2 ? (uint32_t)(int32_t)(int16_t) v : v;
    return;
  }
  uint32_t a = c->address<S>((DMODE << 3) | reg);
  c->logic<S>(v);
  c->writeMem<S>(a, v);
}


void MC68000::fMoveQ(MC68000 * c, uint32_t op)
{
  c->m_D[(op >> 9) & 7] = c->logic<4>((int32_t)(int8_t) op);
}


void MC68000::fLEA(MC68000 * c, uint32_t op)
{
  uint32_t ea = op & 0x3f;
  if (ea < 0x10 || (ea >= 0x18 && ea < 0x28) || ea > 0x3b)
    c->execute(op);
  else {
    uint32_t a = c->memAddress<4>(ea);
    c->m_A[(op >> 9) & 7] = a;
  }
}


// CLR, TST, NEG, NOT
template <int S> void MC68000::fMisc(MC68000 * c, uint32_t op)
{
  uint32_t ea   = op & 0x3f;
  uint32_t kind = op & 0xf00;
  if (kind == 0xa00 && ea != 0x3c && (S > 1 || (ea >> 3) != 1)) {
    c->logic<S>(c->operand<S>(ea));
  } else if (kind == 0x200 && (ea < 8 || isMemory(ea))) {
    if (ea < 8)
      c->setD<S>(ea, 0);
    else {
      uint32_t a = c->memAddress<S>(ea);
      c->readMem<S>(a);   // the 68000 reads before writing
      c->writeMem<S>(a, 0);
    }
    c->logic<S>(0);
  } else if (kind == 0x400 && ea < 8)
    c->setD<S>(ea, c->sub<S>(c->m_D[ea], 0));
  else if (kind == 0x600 && ea < 8)
    c->setD<S>(ea, c->logic<S>(~c->m_D[ea]));
  else
    c->execute(op);
}


// SWAP, PEA, LINK, UNLK, NOP, RTS and word instructions
void MC68000::fMisc1(MC68000 * c, uint32_t op)
{
  uint32_t reg = op & 7;
  switch (op & 0xff8) {
    case 0x840:   // SWAP
    {
      uint32_t v = c->m_D[reg];
      c->m_D[reg] = c->logic<4>((v >> 16) | (v << 16));
      return;
    }
    case 0xe50:   // LINK
    {
      int disp = (int16_t) c->fetch16();
      uint32_t v  = c->m_A[reg];
      uint32_t sp = c->m_A[7] - 4;
      c->m_A[7] = sp;
      c->writeMem<4>(sp, v);
      c->m_A[reg] = sp;
      c->m_A[7]   = sp + disp;
      return;
    }
    case 0xe58:   // UNLK
    {
      uint32_t sp = c->m_A[reg];
      c->m_A[7]   = sp;
      uint32_t v  = c->readMem<4>(sp);
      c->m_A[7]   = sp + 4;
      c->m_A[reg] = v;
      return;
    }
    case 0xe70:
      if (op == 0x4e71)
        return;     // NOP
      if (op == 0x4e75) {
        // RTS
        uint32_t sp = c->m_A[7];
        uint32_t pc = c->readMem<4>(sp);
        c->m_A[7] = sp + 4;
        c->m_PC   = pc;
        return;
      }
      break;
  }
  if ((op & 0xf00) == 0xe00 || (op & 0xf00) == 0x800)
    c->execute(op);
  else
    fMisc<2>(c, op);
}


// EXT.W, MOVEM.W, JSR and long instructions
void MC68000::fMisc2(MC68000 * c, uint32_t op)
{
  uint32_t ea = op & 0x3f;
  switch (op & 0xf00) {
    case 0xe00:   // JSR
      if (ea >= 0x10 && (ea < 0x18 || ea >= 0x28) && ea <= 0x3b) {
        uint32_t a  = c->memAddress<4>(ea);
        uint32_t sp = c->m_A[7] - 4;
        c->m_A[7] = sp;
        c->writeMem<4>(sp, c->m_PC);
        c->m_PC = a;
        return;
      }
      break;
    case 0x800:
      if (ea < 8) {
        c->setD<2>(ea, c->logic<2>((int32_t)(int8_t) c->m_D[ea]));
        return;
      }
      // fall through
    case 0xc00:
      c->fastMovem(op);
      return;
    default:
      fMisc<4>(c, op);
      return;
  }
  c->execute(op);
}


// EXT.L, MOVEM.L, JMP
void MC68000::fMisc3(MC68000 * c, uint32_t op)
{
  uint32_t ea = op & 0x3f;
  switch (op & 0xf00) {
    case 0xe00:   // JMP
      if (ea < 0x10 || (ea >= 0x18 && ea < 0x28) || ea > 0x3b)
        break;
      c->m_PC = c->memAddress<4>(ea);
      return;
    case 0x800:
      if (ea < 8) {
        c->m_D[ea] = c->logic<4>((int32_t)(int16_t) c->m_D[ea]);
        return;
      }
      // fall through
    case 0xc00:
      c->fastMovem(op);
      return;
  }
  c->execute(op);
}


static MC68K_INLINE uint32_t bitCount16(uint32_t v)
{
  v = v - ((v >> 1) & 0x5555);
  v = (v & 0x3333) + ((v >> 2) & 0x3333);
  v = (v + (v >> 4)) & 0x0f0f;
  return (v + (v >> 8)) & 0x1f;
}


// all the memory in one page: one check for all the registers
void MC68000::fastMovem(uint32_t op)
{
  bool     toRegs = op & 0x400;
  uint32_t ea     = op & 0x3f;
  uint32_t mode   = ea >> 3;
  if (mode <= 1 || (toRegs ? (mode == 4 || ea > 0x3b) : (mode == 3 || ea > 0x39))) {
    movem(op);
    return;
  }
  uint32_t mask  = fetch16();
  uint32_t addr  = (mode == 3 || mode == 4) ? m_A[ea & 7] : memAddress<4>(ea);
  bool     isLong = op & 0x40;
  uint32_t count = bitCount16(mask) << (isLong ? 2 : 1);     // bytes
  uint32_t start = mode == 4 ? addr - count : addr;
  uint32_t offset = start & 0xffff;
  auto p = (toRegs ? m_rdPage : m_wrPage)[(start >> 16) & 0xff];
  if (!p || (start & 1) || offset + count > 0x10000) {
    movemSlow(op, mask, addr);
    return;
  }
  auto w = (uint16_t *)(p + offset);
  m_cyclesLeft -= count * 2 + (toRegs ? 4 : 0);
  auto r = m_R;
  if (toRegs) {
    if (isLong) {
      for (; mask; mask >>= 1, ++r)
        if (mask & 1) {
          *r = __builtin_bswap32(w[0] | (w[1] << 16));
          w += 2;
        }
    } else {
      for (; mask; mask >>= 1, ++r)
        if (mask & 1)
          *r = (int32_t)(int16_t) __builtin_bswap16(*w++);
    }
    if (mode == 3)
      m_A[ea & 7] = addr + count;
  } else {
    // predecrement: the mask is reversed (bit 15 = D0)
    uint32_t bit = mode == 4 ? 0x8000 : 1;
    if (isLong) {
      for (; mask; ++r) {
        if (mask & bit) {
          uint32_t v = __builtin_bswap32(*r);
          w[0] = v;
          w[1] = v >> 16;
          w += 2;
        }
        mask = bit == 1 ? mask >> 1 : (mask << 1) & 0xffff;
      }
    } else {
      for (; mask; ++r) {
        if (mask & bit)
          *w++ = __builtin_bswap16(*r);
        mask = bit == 1 ? mask >> 1 : (mask << 1) & 0xffff;
      }
    }
    if (mode == 4)
      m_A[ea & 7] = start;
  }
}


// ADDQ, SUBQ
template <int S, int KIND> void MC68000::fQuick(MC68000 * c, uint32_t op)
{
  uint32_t ea   = op & 0x3f;
  uint32_t data = (((op >> 9) - 1) & 7) + 1;
  if (ea < 8)
    c->setD<S>(ea, c->alu<S, KIND>(data, c->m_D[ea]));
  else if (ea < 16 && S > 1) {
    c->m_R[ea] += KIND == ADD ? data : -data;
    c->m_cyclesLeft -= 4;
  } else if (isMemory(ea)) {
    uint32_t a = c->memAddress<S>(ea);
    uint32_t v = c->alu<S, KIND>(data, c->readMem<S>(a));
    c->writeMem<S>(a, v);
  } else
    c->execute(op);
}


// DBcc, Scc
void MC68000::fCondition(MC68000 * c, uint32_t op)
{
  uint32_t cc  = (op >> 8) & 15;
  uint32_t reg = op & 7;
  uint32_t mode = (op >> 3) & 7;
  if (mode == 1) {
    uint32_t base = c->m_PC;
    int      disp = (int16_t) c->fetch16();
    if (cc == 1 || !c->condition(cc)) {
      uint32_t n = (c->m_D[reg] - 1) & 0xffff;
      c->setD<2>(reg, n);
      if (n != 0xffff)
        c->m_PC = base + disp;
      c->m_cyclesLeft -= 2;
    }
  } else if (mode == 0)
    c->setD<1>(reg, c->condition(cc) ? 0xff : 0);
  else
    c->execute(op);
}


// Bcc, BRA, BSR
void MC68000::fBranch(MC68000 * c, uint32_t op)
{
  uint32_t cc   = (op >> 8) & 15;
  uint32_t base = c->m_PC;
  int32_t  disp = (int8_t) op;
  if (disp == 0)
    disp = (int16_t) c->fetch16();
  if (cc == 1) {
    uint32_t sp = c->m_A[7] - 4;
    c->m_A[7] = sp;
    c->writeMem<4>(sp, c->m_PC);
    c->m_PC = base + disp;
  } else if (c->condition(cc)) {
    c->m_PC = base + disp;
    c->m_cyclesLeft -= 2;
  }
}


// <ea> op Dn -> Dn
template <int S, int KIND> void MC68000::fToReg(MC68000 * c, uint32_t op)
{
  uint32_t ea = op & 0x3f;
  uint32_t rn = (op >> 9) & 7;
  // An: only ADD, SUB, CMP, not bytes
  if ((ea >> 3) == 1 && (S == 1 || KIND >= AND)) {
    c->execute(op);
    return;
  }
  uint32_t s = c->operand<S>(ea);
  uint32_t d = c->m_D[rn];
  if (KIND == CMP)
    c->cmp<S>(s, d);
  else
    c->setD<S>(rn, c->alu<S, KIND>(s, d));
}


// Dn op <ea> -> <ea>
template <int S, int KIND> void MC68000::fToMem(MC68000 * c, uint32_t op)
{
  uint32_t ea = op & 0x3f;
  uint32_t s  = c->m_D[(op >> 9) & 7];
  if (KIND == EOR && ea < 8)
    c->setD<S>(ea, c->alu<S, KIND>(s, c->m_D[ea]));
  else if (isMemory(ea)) {
    uint32_t a = c->memAddress<S>(ea);
    uint32_t v = c->alu<S, KIND>(s, c->readMem<S>(a));
    c->writeMem<S>(a, v);
  } else
    c->execute(op);
}


// ADDA, SUBA, CMPA
template <int S, int KIND> void MC68000::fAddress(MC68000 * c, uint32_t op)
{
  uint32_t s = c->operand<S>(op & 0x3f);
  if (S == 2)
    s = (int32_t)(int16_t) s;
  uint32_t rn = (op >> 9) & 7;
  if (KIND == CMP) {
    c->cmp<4>(s, c->m_A[rn]);
    c->m_cyclesLeft -= 2;
  } else {
    c->m_A[rn] += KIND == ADD ? s : -s;
    c->m_cyclesLeft -= 4;
  }
}


template <bool SIGNED> void MC68000::fMul(MC68000 * c, uint32_t op)
{
  uint32_t ea = op & 0x3f;
  uint32_t rn = (op >> 9) & 7;
  if ((ea >> 3) == 1) {
    c->execute(op);
    return;
  }
  uint32_t s = c->operand<2>(ea);
  uint32_t r, bits;
  if (SIGNED) {
    r    = (int32_t)(int16_t) c->m_D[rn] * (int32_t)(int16_t) s;
    bits = (s ^ (s << 1)) & 0xffff;
  } else {
    r    = (c->m_D[rn] & 0xffff) * (s & 0xffff);
    bits = s & 0xffff;
  }
  c->m_D[rn] = c->logic<4>(r);
  c->m_cyclesLeft -= 38 + 2 * bitCount16(bits);
}


// shifts and rotations of a data register
template <int S, bool LEFT> void MC68000::fShift(MC68000 * c, uint32_t op)
{
  constexpr int      BITS = S * 8;
  constexpr uint32_t MASK = 0xffffffffu >> (32 - BITS);

  uint32_t kind = (op >> 3) & 3;
  uint32_t n    = (op >> 9) & 7;
  if (op & 0x20)
    n = c->m_D[n] & 63;
  else if (n == 0)
    n = 8;
  if (kind == 2 || n == 0) {
    // ROXL, ROXR
    c->execute(op);
    return;
  }

  uint32_t reg = op & 7;
  uint32_t v   = c->m_D[reg] & MASK;
  uint32_t r, carry, overflow = 0;
  if (kind == 3) {
    uint32_t k = n & (BITS - 1);
    if (LEFT) {
      r     = k ? ((v << k) | (v >> (BITS - k))) : v;
      carry = r & 1;
    } else {
      r     = k ? ((v >> k) | (v << (BITS - k))) : v;
      carry = (r >> (BITS - 1)) & 1;
    }
  } else {
    if (LEFT) {
      if (kind == 0) {
        // V: the sign changed during the shift
        int32_t sv = (int32_t)(v << (32 - BITS));
        overflow = n < BITS ? (((sv << (n - 1) << 1) >> (n - 1) >> 1) != sv) : (v != 0);
      }
      r     = n < BITS ? v << n : 0;
      carry = n <= BITS ? (v >> (BITS - n)) & 1 : 0;
    } else if (kind == 0) {
      int32_t  sv = (int32_t)(v << (32 - BITS)) >> (32 - BITS);
      uint32_t k  = n < 32 ? n : 31;
      r     = sv >> k;
      carry = (sv >> (n <= 32 ? n - 1 : 31)) & 1;
    } else {
      r     = n < BITS ? v >> n : 0;
      carry = n <= BITS ? (v >> (n - 1)) & 1 : 0;
    }
    c->m_X = carry;
  }
  c->setD<S>(reg, r);
  r <<= 32 - BITS;
  c->m_N = r;
  c->m_Z = r;
  c->m_C = carry;
  c->m_V = overflow << 31;
  c->m_cyclesLeft -= (S == 4 ? 4 : 2) + 2 * n;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// index: bits 15..12 (line) and 8..6 of the instruction


#define MOVE_LINE(S) &fMove<S, 0>, &fMove<S, 1>, &fMove<S, 2>, &fMove<S, 3>, &fMove<S, 4>, &fMove<S, 5>, &fMove<S, 6>, &fMove<S, 7>

MC68000::Handler const MC68000::s_handlers[128] = {
  &fImmediate<1>, &fImmediate<2>, &fImmediate<4>, &fRare, &fBit<0>, &fBit<1>, &fBit<2>, &fBit<3>,
  MOVE_LINE(1),
  MOVE_LINE(4),
  MOVE_LINE(2),
  &fMisc<1>, &fMisc1, &fMisc2, &fMisc3, &fRare, &fRare, &fRare, &fLEA,
  &fQuick<1, ADD>, &fQuick<2, ADD>, &fQuick<4, ADD>, &fCondition, &fQuick<1, SUB>, &fQuick<2, SUB>, &fQuick<4, SUB>, &fCondition,
  &fBranch, &fBranch, &fBranch, &fBranch, &fBranch, &fBranch, &fBranch, &fBranch,
  &fMoveQ, &fMoveQ, &fMoveQ, &fMoveQ, &fRare, &fRare, &fRare, &fRare,
  &fToReg<1, OR>, &fToReg<2, OR>, &fToReg<4, OR>, &fRare, &fToMem<1, OR>, &fToMem<2, OR>, &fToMem<4, OR>, &fRare,
  &fToReg<1, SUB>, &fToReg<2, SUB>, &fToReg<4, SUB>, &fAddress<2, SUB>, &fToMem<1, SUB>, &fToMem<2, SUB>, &fToMem<4, SUB>, &fAddress<4, SUB>,
  &fRare, &fRare, &fRare, &fRare, &fRare, &fRare, &fRare, &fRare,
  &fToReg<1, CMP>, &fToReg<2, CMP>, &fToReg<4, CMP>, &fAddress<2, CMP>, &fToMem<1, EOR>, &fToMem<2, EOR>, &fToMem<4, EOR>, &fAddress<4, CMP>,
  &fToReg<1, AND>, &fToReg<2, AND>, &fToReg<4, AND>, &fMul<false>, &fToMem<1, AND>, &fToMem<2, AND>, &fToMem<4, AND>, &fMul<true>,
  &fToReg<1, ADD>, &fToReg<2, ADD>, &fToReg<4, ADD>, &fAddress<2, ADD>, &fToMem<1, ADD>, &fToMem<2, ADD>, &fToMem<4, ADD>, &fAddress<4, ADD>,
  &fShift<1, false>, &fShift<2, false>, &fShift<4, false>, &fRare, &fShift<1, true>, &fShift<2, true>, &fShift<4, true>, &fRare,
  &fRare, &fRare, &fRare, &fRare, &fRare, &fRare, &fRare, &fRare,
};



} // namespace fabgl
