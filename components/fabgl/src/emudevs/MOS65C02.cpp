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


#include "MOS65C02.h"
#include "fabutils.h"


#pragma GCC optimize ("O2")


namespace fabgl {


// ALU operations: bits 5-7 of the opcode (group 01)
enum { OP_ORA, OP_AND, OP_EOR, OP_ADC, OP_STA, OP_LDA, OP_CMP, OP_SBC };

// read-modify-write operations: bits 5-7 of the opcode (group 10)
enum { OP_ASL, OP_ROL, OP_LSR, OP_ROR, OP_STX, OP_LDX, OP_DEC, OP_INC };


MOS65C02::MOS65C02()
  : m_context(nullptr), m_ioRead(nullptr), m_ioWrite(nullptr), m_cycles(0), m_PC(0), m_A(0), m_X(0), m_Y(0), m_S(0),
    m_n(0), m_z(1), m_c(0), m_v(0), m_d(0), m_i(1), m_model(Model::NMOS), m_irq(false), m_nmi(false), m_jammed(false)
{
  memset(m_rd, 0, sizeof(m_rd));
  memset(m_wr, 0, sizeof(m_wr));
}


inline uint8_t MOS65C02::rd(uint16_t addr)
{
  ++m_cycles;
  auto p = m_rd[addr >> 8];
  return p ? p[addr & 0xff] : m_ioRead(m_context, addr);
}


inline void MOS65C02::wr(uint16_t addr, uint8_t value)
{
  ++m_cycles;
  auto p = m_wr[addr >> 8];
  if (p) {
    p[addr & 0xff] = value;
    ASM_MEMW    // the page may be in PSRAM (ESP32 before revision 3: a store followed by a load)
  } else
    m_ioWrite(m_context, addr, value);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// addressing modes: they return the effective address


// zp,X and zp,Y (zp already read by the caller's opcode fetch): dummy read of the base address
uint16_t MOS65C02::adrZPX(uint8_t index)
{
  uint8_t zp = fetch();
  rd(zp);
  return (uint8_t) (zp + index);
}


uint16_t MOS65C02::adrAbs()
{
  uint8_t l = fetch();
  return l | (fetch() << 8);
}


// abs,X and abs,Y. always = the extra cycle is made also without page crossing (writes, read-modify-write)
uint16_t MOS65C02::adrAbsX(uint8_t index, bool always)
{
  uint16_t base = adrAbs();
  uint16_t addr = base + index;
  bool     crossed = (base ^ addr) & 0xff00;
  if (crossed || always) {
    if (m_model == Model::NMOS)
      rd((base & 0xff00) | (addr & 0xff));
    else
      rd(m_PC - 1);
  }
  return addr;
}


uint16_t MOS65C02::adrIndX()
{
  uint8_t zp = fetch();
  rd(zp);
  zp += m_X;
  uint8_t l = rd(zp);
  return l | (rd((uint8_t) (zp + 1)) << 8);
}


uint16_t MOS65C02::adrIndY(bool always)
{
  uint8_t  zp   = fetch();
  uint16_t base = rd(zp);
  base |= rd((uint8_t) (zp + 1)) << 8;
  uint16_t addr = base + m_Y;
  bool     crossed = (base ^ addr) & 0xff00;
  if (crossed || always) {
    if (m_model == Model::NMOS)
      rd((base & 0xff00) | (addr & 0xff));
    else
      rd(m_PC - 1);
  }
  return addr;
}


uint16_t MOS65C02::adrZPInd()
{
  uint8_t zp = fetch();
  uint8_t l  = rd(zp);
  return l | (rd((uint8_t) (zp + 1)) << 8);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// operations


void MOS65C02::adc(uint8_t value)
{
  if (!m_d) {
    int t = m_A + value + m_c;
    m_v = ((~(m_A ^ value) & (m_A ^ t)) >> 7) & 1;
    m_c = t >> 8;
    m_A = t;
    setNZ(m_A);
    return;
  }
  // decimal
  int l = (m_A & 0x0f) + (value & 0x0f) + m_c;
  if (l > 9)
    l = ((l + 6) & 0x0f) + 0x10;
  int t = (m_A & 0xf0) + (value & 0xf0) + l;
  // NMOS: N and V come from the sum before the correction of the high digit, Z from the binary sum
  m_z = m_A + value + m_c;
  m_n = t;
  m_v = ((~(m_A ^ value) & (m_A ^ t)) >> 7) & 1;
  if (t > 0x9f)
    t += 0x60;
  m_c = t > 0xff;
  m_A = t;
}


void MOS65C02::sbc(uint8_t value)
{
  int t = m_A - value - (1 - m_c);
  uint8_t v = (((m_A ^ value) & (m_A ^ t)) >> 7) & 1;
  uint8_t c = t >= 0;
  if (m_d) {
    int l = (m_A & 0x0f) - (value & 0x0f) - (1 - m_c);
    int r;
    if (m_model == Model::CMOS) {
      r = t;
      if (r < 0)
        r -= 0x60;
      if (l < 0)
        r -= 0x06;
    } else {
      if (l < 0)
        l = ((l - 6) & 0x0f) - 0x10;
      r = (m_A & 0xf0) - (value & 0xf0) + l;
      if (r < 0)
        r -= 0x60;
    }
    setNZ(t);
    m_A = r;
  } else {
    m_A = t;
    setNZ(m_A);
  }
  m_v = v;
  m_c = c;
}


void MOS65C02::compare(uint8_t reg, uint8_t value)
{
  m_c = reg >= value;
  setNZ(reg - value);
}


// ALU operation with the operand already read
void MOS65C02::alu(int op, uint8_t value)
{
  switch (op) {
    case OP_ORA:
      setNZ(m_A |= value);
      break;
    case OP_AND:
      setNZ(m_A &= value);
      break;
    case OP_EOR:
      setNZ(m_A ^= value);
      break;
    case OP_ADC:
      adc(value);
      break;
    case OP_LDA:
      setNZ(m_A = value);
      break;
    case OP_CMP:
      compare(m_A, value);
      break;
    case OP_SBC:
      sbc(value);
      break;
  }
}


uint8_t MOS65C02::shift(int op, uint8_t value)
{
  uint8_t c = m_c;
  switch (op) {
    case OP_ASL:
      m_c = value >> 7;
      value <<= 1;
      break;
    case OP_ROL:
      m_c = value >> 7;
      value = (value << 1) | c;
      break;
    case OP_LSR:
      m_c = value & 1;
      value >>= 1;
      break;
    case OP_ROR:
      m_c = value & 1;
      value = (value >> 1) | (c << 7);
      break;
    case OP_DEC:
      --value;
      break;
    case OP_INC:
      ++value;
      break;
  }
  setNZ(value);
  return value;
}


void MOS65C02::rmw(int op, uint16_t addr)
{
  uint8_t value = rd(addr);
  if (m_model == Model::NMOS)
    wr(addr, value);
  else
    rd(addr);
  wr(addr, shift(op, value));
}


void MOS65C02::branch(bool taken)
{
  int8_t offset = fetch();
  if (taken) {
    rd(m_PC);
    uint16_t dest = m_PC + offset;
    if ((dest ^ m_PC) & 0xff00)
      rd((m_PC & 0xff00) | (dest & 0xff));
    m_PC = dest;
  }
}


void MOS65C02::interrupt(uint16_t vector, uint8_t status)
{
  push(m_PC >> 8);
  push(m_PC);
  push(status);
  m_i = 1;
  if (m_model == Model::CMOS)
    m_d = 0;
  uint8_t l = rd(vector);
  m_PC = l | (rd(vector + 1) << 8);
}


void MOS65C02::reset()
{
  m_jammed = false;
  m_nmi    = false;
  rd(m_PC);
  rd(m_PC);
  // three pushes with the write line inactive
  for (int i = 0; i < 3; ++i)
    rd(0x100 | m_S--);
  m_i = 1;
  if (m_model == Model::CMOS)
    m_d = 0;
  uint8_t l = rd(0xfffc);
  m_PC = l | (rd(0xfffd) << 8);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// instructions


void MOS65C02::step()
{
  if (m_jammed) {
    rd(0xffff);
    return;
  }

  if (m_nmi || (m_irq && !m_i)) {
    bool nmi = m_nmi;
    m_nmi = false;
    rd(m_PC);
    rd(m_PC);
    interrupt(nmi ? 0xfffa : 0xfffe, P());
    return;
  }

  uint8_t opcode = fetch();

  if (m_model == Model::CMOS && stepCMOS(opcode))
    return;

  int op = opcode >> 5;

  // group 01: ORA AND EOR ADC STA LDA CMP SBC (89 = STA # doesn't exist)
  if ((opcode & 3) == 1 && opcode != 0x89) {
    uint16_t addr;
    bool     store = op == OP_STA;
    switch ((opcode >> 2) & 7) {
      case 0:  addr = adrIndX(); break;
      case 1:  addr = fetch(); break;
      case 2:  addr = m_PC++; break;
      case 3:  addr = adrAbs(); break;
      case 4:  addr = adrIndY(store); break;
      case 5:  addr = adrZPX(m_X); break;
      case 6:  addr = adrAbsX(m_Y, store); break;
      default: addr = adrAbsX(m_X, store); break;
    }
    if (store)
      wr(addr, m_A);
    else {
      alu(op, rd(addr));
      // 65C02: a cycle more in decimal mode, with valid N and Z
      if (m_d && m_model == Model::CMOS && (op == OP_ADC || op == OP_SBC)) {
        rd((opcode & 0x1c) == 0x08 ? m_PC - 1 : addr);
        setNZ(m_A);
      }
    }
    return;
  }

  switch (opcode) {

    // shifts, INC, DEC
    case 0x06: case 0x26: case 0x46: case 0x66: case 0xc6: case 0xe6:
      rmw(op, fetch());
      return;
    case 0x16: case 0x36: case 0x56: case 0x76: case 0xd6: case 0xf6:
      rmw(op, adrZPX(m_X));
      return;
    case 0x0e: case 0x2e: case 0x4e: case 0x6e: case 0xce: case 0xee:
      rmw(op, adrAbs());
      return;
    case 0x1e: case 0x3e: case 0x5e: case 0x7e:
      rmw(op, adrAbsX(m_X, m_model == Model::NMOS));
      return;
    case 0xde: case 0xfe:
      rmw(op, adrAbsX(m_X, true));
      return;
    case 0x0a: case 0x2a: case 0x4a: case 0x6a:
      rd(m_PC);
      m_A = shift(op, m_A);
      return;

    // LDX, LDY, STX, STY
    case 0xa2: setNZ(m_X = fetch()); return;
    case 0xa6: setNZ(m_X = rd(fetch())); return;
    case 0xb6: setNZ(m_X = rd(adrZPX(m_Y))); return;
    case 0xae: setNZ(m_X = rd(adrAbs())); return;
    case 0xbe: setNZ(m_X = rd(adrAbsX(m_Y, false))); return;
    case 0xa0: setNZ(m_Y = fetch()); return;
    case 0xa4: setNZ(m_Y = rd(fetch())); return;
    case 0xb4: setNZ(m_Y = rd(adrZPX(m_X))); return;
    case 0xac: setNZ(m_Y = rd(adrAbs())); return;
    case 0xbc: setNZ(m_Y = rd(adrAbsX(m_X, false))); return;
    case 0x86: wr(fetch(), m_X); return;
    case 0x96: wr(adrZPX(m_Y), m_X); return;
    case 0x8e: wr(adrAbs(), m_X); return;
    case 0x84: wr(fetch(), m_Y); return;
    case 0x94: wr(adrZPX(m_X), m_Y); return;
    case 0x8c: wr(adrAbs(), m_Y); return;

    // CPX, CPY
    case 0xe0: compare(m_X, fetch()); return;
    case 0xe4: compare(m_X, rd(fetch())); return;
    case 0xec: compare(m_X, rd(adrAbs())); return;
    case 0xc0: compare(m_Y, fetch()); return;
    case 0xc4: compare(m_Y, rd(fetch())); return;
    case 0xcc: compare(m_Y, rd(adrAbs())); return;

    // BIT
    case 0x24:
    case 0x2c:
    {
      uint8_t value = rd(opcode == 0x24 ? fetch() : adrAbs());
      m_n = value;
      m_v = (value >> 6) & 1;
      m_z = value & m_A;
      return;
    }

    // branches
    case 0x10: branch(!(m_n & 0x80)); return;
    case 0x30: branch(m_n & 0x80); return;
    case 0x50: branch(!m_v); return;
    case 0x70: branch(m_v); return;
    case 0x90: branch(!m_c); return;
    case 0xb0: branch(m_c); return;
    case 0xd0: branch(m_z); return;
    case 0xf0: branch(!m_z); return;

    // transfers, increments, flags
    case 0xaa: rd(m_PC); setNZ(m_X = m_A); return;
    case 0x8a: rd(m_PC); setNZ(m_A = m_X); return;
    case 0xa8: rd(m_PC); setNZ(m_Y = m_A); return;
    case 0x98: rd(m_PC); setNZ(m_A = m_Y); return;
    case 0xba: rd(m_PC); setNZ(m_X = m_S); return;
    case 0x9a: rd(m_PC); m_S = m_X; return;
    case 0xe8: rd(m_PC); setNZ(++m_X); return;
    case 0xca: rd(m_PC); setNZ(--m_X); return;
    case 0xc8: rd(m_PC); setNZ(++m_Y); return;
    case 0x88: rd(m_PC); setNZ(--m_Y); return;
    case 0x18: rd(m_PC); m_c = 0; return;
    case 0x38: rd(m_PC); m_c = 1; return;
    case 0x58: rd(m_PC); m_i = 0; return;
    case 0x78: rd(m_PC); m_i = 1; return;
    case 0xb8: rd(m_PC); m_v = 0; return;
    case 0xd8: rd(m_PC); m_d = 0; return;
    case 0xf8: rd(m_PC); m_d = 1; return;
    case 0xea: rd(m_PC); return;

    // stack
    case 0x48: rd(m_PC); push(m_A); return;
    case 0x08: rd(m_PC); push(P() | 0x10); return;
    case 0x68: rd(m_PC); rd(0x100 | m_S); setNZ(m_A = pop()); return;
    case 0x28: rd(m_PC); rd(0x100 | m_S); setP(pop()); return;

    // jumps
    case 0x4c:
      m_PC = adrAbs();
      return;
    case 0x6c:   // NMOS only: the page of the pointer is not incremented
    {
      uint16_t ptr = adrAbs();
      uint8_t  l   = rd(ptr);
      m_PC = l | (rd((ptr & 0xff00) | ((ptr + 1) & 0xff)) << 8);
      return;
    }
    case 0x20:
    {
      uint8_t l = fetch();
      rd(0x100 | m_S);
      push(m_PC >> 8);
      push(m_PC);
      m_PC = l | (rd(m_PC) << 8);
      return;
    }
    case 0x60:
    {
      rd(m_PC);
      rd(0x100 | m_S);
      uint8_t l = pop();
      m_PC = l | (pop() << 8);
      rd(m_PC++);
      return;
    }
    case 0x40:
    {
      rd(m_PC);
      rd(0x100 | m_S);
      setP(pop());
      uint8_t l = pop();
      m_PC = l | (pop() << 8);
      return;
    }
    case 0x00:
      fetch();
      interrupt(0xfffe, P() | 0x10);
      return;
  }

  stepIllegal(opcode);
}


// instructions of the 65C02, returns false when the opcode is the same of the 6502
bool MOS65C02::stepCMOS(uint8_t opcode)
{
  switch (opcode) {

    // ALU (zp)
    case 0x12: case 0x32: case 0x52: case 0x72: case 0xb2: case 0xd2: case 0xf2:
    {
      uint16_t addr = adrZPInd();
      int      op   = opcode >> 5;
      alu(op, rd(addr));
      if (m_d && (op == OP_ADC || op == OP_SBC)) {
        rd(addr);
        setNZ(m_A);
      }
      return true;
    }
    case 0x92: wr(adrZPInd(), m_A); return true;

    // STZ
    case 0x64: wr(fetch(), 0); return true;
    case 0x74: wr(adrZPX(m_X), 0); return true;
    case 0x9c: wr(adrAbs(), 0); return true;
    case 0x9e: wr(adrAbsX(m_X, true), 0); return true;

    // TSB, TRB
    case 0x04: case 0x0c: case 0x14: case 0x1c:
    {
      uint16_t addr  = opcode & 8 ? adrAbs() : fetch();
      uint8_t  value = rd(addr);
      rd(addr);
      m_z = value & m_A;
      wr(addr, opcode & 0x10 ? value & ~m_A : value | m_A);
      return true;
    }

    // BIT # (only Z), BIT zp,X, BIT abs,X
    case 0x89: m_z = fetch() & m_A; return true;
    case 0x34:
    case 0x3c:
    {
      uint8_t value = rd(opcode == 0x34 ? adrZPX(m_X) : adrAbsX(m_X, false));
      m_n = value;
      m_v = (value >> 6) & 1;
      m_z = value & m_A;
      return true;
    }

    case 0x1a: rd(m_PC); setNZ(++m_A); return true;
    case 0x3a: rd(m_PC); setNZ(--m_A); return true;
    case 0x80: branch(true); return true;
    case 0xda: rd(m_PC); push(m_X); return true;
    case 0x5a: rd(m_PC); push(m_Y); return true;
    case 0xfa: rd(m_PC); rd(0x100 | m_S); setNZ(m_X = pop()); return true;
    case 0x7a: rd(m_PC); rd(0x100 | m_S); setNZ(m_Y = pop()); return true;

    case 0x6c:
    {
      uint16_t ptr = adrAbs();
      uint8_t  l   = rd(ptr);
      rd(ptr + 1);
      m_PC = l | (rd(ptr + 1) << 8);
      return true;
    }
    case 0x7c:
    {
      uint16_t ptr = adrAbs() + m_X;
      rd(m_PC - 2);
      uint8_t l = rd(ptr);
      m_PC = l | (rd(ptr + 1) << 8);
      return true;
    }

    // reserved opcodes: NOP of different sizes and durations
    case 0x02: case 0x22: case 0x42: case 0x62: case 0x82: case 0xc2: case 0xe2:
      fetch();
      return true;
    case 0x44:
      rd(fetch());
      return true;
    case 0x54: case 0xd4: case 0xf4:
      rd(adrZPX(m_X));
      return true;
    case 0xdc: case 0xfc:
      adrAbs();
      rd(m_PC - 1);
      return true;
    case 0x5c:
    {
      uint16_t addr = adrAbs();
      rd(0xff00 | (addr & 0xff));
      for (int i = 0; i < 4; ++i)
        rd(0xffff);
      return true;
    }
  }
  // x3, x7, xB, xF: one byte, one cycle
  return (opcode & 3) == 3;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// undocumented instructions of the NMOS 6502


// SLO RLA SRE RRA DCP ISC
void MOS65C02::rmwIllegal(int op, uint16_t addr)
{
  uint8_t value = rd(addr);
  wr(addr, value);
  uint8_t n = m_n, z = m_z;
  value = shift(op, value);
  m_n = n;
  m_z = z;
  wr(addr, value);
  static const uint8_t ALUOp[8] = { OP_ORA, OP_AND, OP_EOR, OP_ADC, 0, 0, OP_CMP, OP_SBC };
  alu(ALUOp[op], value);
}


// SHA SHX SHY TAS: the value is ANDed with the high byte of the base address + 1, which also replaces the high byte
// of the address when the page is crossed
void MOS65C02::unstableStore(uint16_t base, uint8_t index, uint8_t value)
{
  uint16_t addr = base + index;
  rd((base & 0xff00) | (addr & 0xff));
  value &= (base >> 8) + 1;
  if ((base ^ addr) & 0xff00)
    addr = (addr & 0xff) | (value << 8);
  wr(addr, value);
}


void MOS65C02::stepIllegal(uint8_t opcode)
{
  int op   = opcode >> 5;
  int mode = (opcode >> 2) & 7;

  if ((opcode & 3) == 3) {

    if (op == OP_STX) {
      switch (mode) {
        case 0: wr(adrIndX(), m_A & m_X); return;
        case 1: wr(fetch(), m_A & m_X); return;
        case 2:   // ANE
          m_A = (m_A | 0xee) & m_X & fetch();
          setNZ(m_A);
          return;
        case 3: wr(adrAbs(), m_A & m_X); return;
        case 4:
          unstableStore(adrZPInd(), m_Y, m_A & m_X);
          return;
        case 5: wr(adrZPX(m_Y), m_A & m_X); return;
        case 6:   // TAS
          m_S = m_A & m_X;
          unstableStore(adrAbs(), m_Y, m_S);
          return;
        case 7:
          unstableStore(adrAbs(), m_Y, m_A & m_X);
          return;
      }
    }

    if (op == OP_LDX) {
      switch (mode) {
        case 0: m_X = rd(adrIndX()); break;
        case 1: m_X = rd(fetch()); break;
        case 2: m_X = (m_A | 0xee) & fetch(); break;   // LXA
        case 3: m_X = rd(adrAbs()); break;
        case 4: m_X = rd(adrIndY(false)); break;
        case 5: m_X = rd(adrZPX(m_Y)); break;
        case 6: m_X = m_S = m_S & rd(adrAbsX(m_Y, false)); break;  // LAS
        case 7: m_X = rd(adrAbsX(m_Y, false)); break;
      }
      setNZ(m_A = m_X);
      return;
    }

    switch (mode) {
      case 0: rmwIllegal(op, adrIndX()); return;
      case 1: rmwIllegal(op, fetch()); return;
      case 3: rmwIllegal(op, adrAbs()); return;
      case 4: rmwIllegal(op, adrIndY(true)); return;
      case 5: rmwIllegal(op, adrZPX(m_X)); return;
      case 6: rmwIllegal(op, adrAbsX(m_Y, true)); return;
      case 7: rmwIllegal(op, adrAbsX(m_X, true)); return;
    }

    uint8_t value = fetch();
    switch (opcode) {
      case 0x0b:    // ANC
      case 0x2b:
        setNZ(m_A &= value);
        m_c = m_A >> 7;
        return;
      case 0x4b:    // ALR
        m_A = shift(OP_LSR, m_A & value);
        return;
      case 0x6b:    // ARR
      {
        uint8_t t = m_A & value;
        m_A = (t >> 1) | (m_c << 7);
        setNZ(m_A);
        m_v = ((t ^ m_A) >> 6) & 1;
        if (m_d) {
          if ((t & 0x0f) + (t & 0x01) > 5)
            m_A = (m_A & 0xf0) | ((m_A + 6) & 0x0f);
          m_c = (t & 0xf0) + (t & 0x10) > 0x50;
          if (m_c)
            m_A += 0x60;
        } else
          m_c = (m_A >> 6) & 1;
        return;
      }
      case 0xcb:    // SBX
      {
        uint8_t t = m_A & m_X;
        m_c = t >= value;
        setNZ(m_X = t - value);
        return;
      }
      case 0xeb:
        sbc(value);
        return;
    }
    return;
  }

  switch (opcode) {

    // SHY, SHX
    case 0x9c: unstableStore(adrAbs(), m_X, m_Y); return;
    case 0x9e: unstableStore(adrAbs(), m_Y, m_X); return;

    // NOP
    case 0x1a: case 0x3a: case 0x5a: case 0x7a: case 0xda: case 0xfa:
      rd(m_PC);
      return;
    case 0x80: case 0x82: case 0x89: case 0xc2: case 0xe2:
      fetch();
      return;
    case 0x04: case 0x44: case 0x64:
      rd(fetch());
      return;
    case 0x14: case 0x34: case 0x54: case 0x74: case 0xd4: case 0xf4:
      rd(adrZPX(m_X));
      return;
    case 0x0c:
      rd(adrAbs());
      return;
    case 0x1c: case 0x3c: case 0x5c: case 0x7c: case 0xdc: case 0xfc:
      rd(adrAbsX(m_X, false));
      return;
  }

  // x2: the CPU stops
  m_jammed = true;
}


}  // namespace fabgl
