/*
 * CPU Simulator: assembler of the 8 bit CPUs (6502, 65C02, 8080, Z80)
 */


#include <string.h>
#include <strings.h>

#include "instructions.h"


////////////////////////////////////////////////////////////////////////////////////
// 6502, 65C02


enum Mode65 { IMP, ACC, IMM, ZP, ZPX, ZPY, ABS, ABX, ABY, INX, INY, IND, REL, IZP, IAX, Modes65 };

#define __ 0xFF     // not available

struct Opcodes65 {
  char    name[4];
  uint8_t op[Modes65];
};

static const Opcodes65 NMOS[] = {
  //        IMP   ACC   IMM   ZP    ZPX   ZPY   ABS   ABX   ABY   INX   INY   IND   REL   IZP   IAX
  { "LDA", { __,   __,   0xA9, 0xA5, 0xB5, __,   0xAD, 0xBD, 0xB9, 0xA1, 0xB1, __,   __,   __,   __ } },
  { "LDX", { __,   __,   0xA2, 0xA6, __,   0xB6, 0xAE, __,   0xBE, __,   __,   __,   __,   __,   __ } },
  { "LDY", { __,   __,   0xA0, 0xA4, 0xB4, __,   0xAC, 0xBC, __,   __,   __,   __,   __,   __,   __ } },
  { "STA", { __,   __,   __,   0x85, 0x95, __,   0x8D, 0x9D, 0x99, 0x81, 0x91, __,   __,   __,   __ } },
  { "STX", { __,   __,   __,   0x86, __,   0x96, 0x8E, __,   __,   __,   __,   __,   __,   __,   __ } },
  { "STY", { __,   __,   __,   0x84, 0x94, __,   0x8C, __,   __,   __,   __,   __,   __,   __,   __ } },
  { "ADC", { __,   __,   0x69, 0x65, 0x75, __,   0x6D, 0x7D, 0x79, 0x61, 0x71, __,   __,   __,   __ } },
  { "SBC", { __,   __,   0xE9, 0xE5, 0xF5, __,   0xED, 0xFD, 0xF9, 0xE1, 0xF1, __,   __,   __,   __ } },
  { "AND", { __,   __,   0x29, 0x25, 0x35, __,   0x2D, 0x3D, 0x39, 0x21, 0x31, __,   __,   __,   __ } },
  { "ORA", { __,   __,   0x09, 0x05, 0x15, __,   0x0D, 0x1D, 0x19, 0x01, 0x11, __,   __,   __,   __ } },
  { "EOR", { __,   __,   0x49, 0x45, 0x55, __,   0x4D, 0x5D, 0x59, 0x41, 0x51, __,   __,   __,   __ } },
  { "CMP", { __,   __,   0xC9, 0xC5, 0xD5, __,   0xCD, 0xDD, 0xD9, 0xC1, 0xD1, __,   __,   __,   __ } },
  { "CPX", { __,   __,   0xE0, 0xE4, __,   __,   0xEC, __,   __,   __,   __,   __,   __,   __,   __ } },
  { "CPY", { __,   __,   0xC0, 0xC4, __,   __,   0xCC, __,   __,   __,   __,   __,   __,   __,   __ } },
  { "BIT", { __,   __,   __,   0x24, __,   __,   0x2C, __,   __,   __,   __,   __,   __,   __,   __ } },
  { "INC", { __,   __,   __,   0xE6, 0xF6, __,   0xEE, 0xFE, __,   __,   __,   __,   __,   __,   __ } },
  { "DEC", { __,   __,   __,   0xC6, 0xD6, __,   0xCE, 0xDE, __,   __,   __,   __,   __,   __,   __ } },
  { "ASL", { 0x0A, 0x0A, __,   0x06, 0x16, __,   0x0E, 0x1E, __,   __,   __,   __,   __,   __,   __ } },
  { "LSR", { 0x4A, 0x4A, __,   0x46, 0x56, __,   0x4E, 0x5E, __,   __,   __,   __,   __,   __,   __ } },
  { "ROL", { 0x2A, 0x2A, __,   0x26, 0x36, __,   0x2E, 0x3E, __,   __,   __,   __,   __,   __,   __ } },
  { "ROR", { 0x6A, 0x6A, __,   0x66, 0x76, __,   0x6E, 0x7E, __,   __,   __,   __,   __,   __,   __ } },
  { "JMP", { __,   __,   __,   __,   __,   __,   0x4C, __,   __,   __,   __,   0x6C, __,   __,   __ } },
  { "JSR", { __,   __,   __,   __,   __,   __,   0x20, __,   __,   __,   __,   __,   __,   __,   __ } },
};

// what the 65C02 adds to the instructions above, and its new ones
static const Opcodes65 CMOS[] = {
  //        IMP   ACC   IMM   ZP    ZPX   ZPY   ABS   ABX   ABY   INX   INY   IND   REL   IZP   IAX
  { "LDA", { __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   0xB2, __ } },
  { "STA", { __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   0x92, __ } },
  { "ADC", { __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   0x72, __ } },
  { "SBC", { __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   0xF2, __ } },
  { "AND", { __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   0x32, __ } },
  { "ORA", { __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   0x12, __ } },
  { "EOR", { __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   0x52, __ } },
  { "CMP", { __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   0xD2, __ } },
  { "BIT", { __,   __,   0x89, __,   0x34, __,   __,   0x3C, __,   __,   __,   __,   __,   __,   __ } },
  { "INC", { 0x1A, 0x1A, __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __ } },
  { "DEC", { 0x3A, 0x3A, __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __ } },
  { "JMP", { __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   __,   0x7C } },
  { "STZ", { __,   __,   __,   0x64, 0x74, __,   0x9C, 0x9E, __,   __,   __,   __,   __,   __,   __ } },
  { "TRB", { __,   __,   __,   0x14, __,   __,   0x1C, __,   __,   __,   __,   __,   __,   __,   __ } },
  { "TSB", { __,   __,   __,   0x04, __,   __,   0x0C, __,   __,   __,   __,   __,   __,   __,   __ } },
};

struct Simple65 { char name[4]; uint8_t op; };

static const Simple65 Branches65[] = {
  { "BPL", 0x10 }, { "BMI", 0x30 }, { "BVC", 0x50 }, { "BVS", 0x70 }, { "BCC", 0x90 }, { "BCS", 0xB0 }, { "BNE", 0xD0 }, { "BEQ", 0xF0 },
  { "BRA", 0x80 },
};

static const Simple65 Implied65[] = {
  { "BRK", 0x00 }, { "PHP", 0x08 }, { "CLC", 0x18 }, { "PLP", 0x28 }, { "SEC", 0x38 }, { "RTI", 0x40 }, { "PHA", 0x48 }, { "CLI", 0x58 },
  { "RTS", 0x60 }, { "PLA", 0x68 }, { "SEI", 0x78 }, { "DEY", 0x88 }, { "TXA", 0x8A }, { "TYA", 0x98 }, { "TXS", 0x9A }, { "TAY", 0xA8 },
  { "TAX", 0xAA }, { "CLV", 0xB8 }, { "TSX", 0xBA }, { "INY", 0xC8 }, { "DEX", 0xCA }, { "CLD", 0xD8 }, { "INX", 0xE8 }, { "NOP", 0xEA },
  { "SED", 0xF8 }, { "PHX", 0xDA }, { "PLX", 0xFA }, { "PHY", 0x5A }, { "PLY", 0x7A },
};


void Assembler::asm6502(Instruction const & ins, Str const & args)
{
  for (auto const & b : Branches65)
    if (strcmp(b.name, ins.name) == 0) {
      Value v = eval(args);
      emit(b.op);
      emitRelative(v);
      return;
    }
  for (auto const & i : Implied65)
    if (strcmp(i.name, ins.name) == 0) {
      if (!args.empty())
        error("This instruction has no operands");
      emit(i.op);
      return;
    }

  uint8_t op[Modes65];
  memset(op, __, sizeof(op));
  bool cmosMode[Modes65] = { };
  for (auto const & o : NMOS)
    if (strcmp(o.name, ins.name) == 0)
      memcpy(op, o.op, sizeof(op));
  for (auto const & o : CMOS)
    if (strcmp(o.name, ins.name) == 0)
      for (int m = 0; m < Modes65; ++m)
        if (o.op[m] != __) {
          if (m_cpu == CPUType::MOS65C02)
            op[m] = o.op[m];
          else
            cmosMode[m] = true;
        }

  // addressing mode
  auto need = [&](Mode65 mode) {
    if (op[mode] == __)
      error(cmosMode[mode] ? "This addressing mode needs a 65C02" : "This instruction doesn't have this addressing mode");
    emit(op[mode]);
  };

  if (args.empty() || args.is("A")) {
    if (args.empty() && op[IMP] == __ && !cmosMode[IMP])
      error("Operand missing");
    need(args.empty() ? IMP : ACC);
    return;
  }
  if (args.s[0] == '#') {
    Value v = eval(args.sub(1));
    need(IMM);
    emit8(v);
    return;
  }

  Str part[2];
  int count = split(args, part, 2);
  if (count < 0) {
    error("Too many operands");
    return;
  }
  char index = 0;
  if (count == 2) {
    if (part[1].is("X"))
      index = 'X';
    else if (part[1].is("Y"))
      index = 'Y';
    else {
      error("The index can be X or Y");
      return;
    }
  }

  // (...) that covers the whole operand
  Str const & a = part[0];
  bool indirect = a.s[0] == '(' && a.s[a.n - 1] == ')';
  for (int i = 0, depth = 0; indirect && i < a.n - 1; ++i) {
    depth += (a.s[i] == '(') - (a.s[i] == ')');
    indirect = depth > 0;
  }
  if (indirect) {
    Str in[2];
    int n = split(a.sub(1, a.n - 2), in, 2);
    if (n == 2 && in[1].is("X") && !index) {
      Value v = eval(in[0]);
      if (op[IAX] != __ || cmosMode[IAX]) {
        need(IAX);
        emitWord(v);
      } else {
        need(INX);
        emit8(v);
      }
      return;
    }
    if (n == 1 && index == 'Y') {
      Value v = eval(in[0]);
      need(INY);
      emit8(v);
      return;
    }
    if (n == 1 && !index) {
      Value v = eval(in[0]);
      if (op[IND] != __) {
        need(IND);
        emitWord(v);
      } else {
        need(IZP);
        emit8(v);
      }
      return;
    }
    error("Indirect addressing is ($nn,X) or ($nn),Y");
    return;
  }

  Value v = eval(a);
  Mode65 const zp  = index == 'X' ? ZPX : (index == 'Y' ? ZPY : ZP);
  Mode65 const abs = index == 'X' ? ABX : (index == 'Y' ? ABY : ABS);
  bool const small = v.known && !v.forward && v.v >= 0 && v.v < 256;
  if (op[zp] != __ && (small || op[abs] == __)) {
    emit(op[zp]);
    emit8(v);
  } else {
    need(abs);
    emitWord(v);
  }
}


////////////////////////////////////////////////////////////////////////////////////
// 8080


// index of a register in a list of names separated by spaces, -1 = none
int Assembler::reg8080(Str const & op, char const * names)
{
  int index = 0;
  for (char const * p = names; *p; ++index) {
    int n = 0;
    while (p[n] && p[n] != ' ')
      ++n;
    if (n == op.n && strncasecmp(p, op.s, n) == 0)
      return index;
    p += n;
    if (*p)
      ++p;
  }
  return -1;
}


void Assembler::asm8080(Instruction const & ins, Str * op, int count)
{
  static char const Regs[] = "B C D E H L M A";

  int needed = ins.kind == K80_NONE ? 0 : (ins.kind == K80_MOV || ins.kind == K80_MVI || ins.kind == K80_LXI ? 2 : 1);
  if (count != needed) {
    error(needed == 0 ? "This instruction has no operands" : (needed == 1 ? "This instruction has one operand" : "This instruction has two operands"));
    for (int i = count; i < needed; ++i)
      op[i] = { "0", 1 };
  }

  auto reg = [&](Str const & s) {
    int r = reg8080(s, Regs);
    if (r < 0)
      error("Register expected: A B C D E H L M");
    return r < 0 ? 0 : r;
  };

  switch (ins.kind) {
    case K80_NONE:
      emit(ins.code);
      break;
    case K80_MOV:
    {
      int d = reg(op[0]), s = reg(op[1]);
      if (d == 6 && s == 6)
        error("MOV M,M doesn't exist");
      emit(0x40 | d << 3 | s);
      break;
    }
    case K80_MVI:
      emit(ins.code | reg(op[0]) << 3);
      emit8(eval(op[1]));
      break;
    case K80_DST:
      emit(ins.code | reg(op[0]) << 3);
      break;
    case K80_SRC:
      emit(ins.code | reg(op[0]));
      break;
    case K80_LXI:
    case K80_RP:
    case K80_PUSH:
    case K80_BD:
    {
      int r = reg8080(op[0], ins.kind == K80_PUSH ? "B D H PSW" : (ins.kind == K80_BD ? "B D" : "B D H SP"));
      if (r < 0) {
        error(ins.kind == K80_PUSH ? "Register pair expected: B D H PSW" : (ins.kind == K80_BD ? "Register pair expected: B D" : "Register pair expected: B D H SP"));
        r = 0;
      }
      emit(ins.code | r << 4);
      if (ins.kind == K80_LXI)
        emitWord(eval(op[1]));
      break;
    }
    case K80_IMM8:
      emit(ins.code);
      emit8(eval(op[0]));
      break;
    case K80_PORT:
      emit(ins.code);
      emit8(evalPort(op[0]));
      break;
    case K80_IMM16:
      emit(ins.code);
      emitWord(eval(op[0]));
      break;
    case K80_RST:
    {
      Value v = eval(op[0]);
      if (v.v < 0 || v.v > 7)
        error("The number must be from 0 to 7");
      emit(ins.code | (v.v & 7) << 3);
      break;
    }
  }
}


////////////////////////////////////////////////////////////////////////////////////
// Z80


// "(...)" that covers the whole operand
static bool enclosed(char const * s, int n)
{
  if (n < 2 || s[0] != '(' || s[n - 1] != ')')
    return false;
  int depth = 0;
  for (int i = 0; i < n - 1; ++i) {
    depth += (s[i] == '(') - (s[i] == ')');
    if (depth == 0)
      return false;
  }
  return true;
}


// (HL) (BC) (DE) (SP) (C): 'H' 'B' 'D' 'S' 'C'; (IX) (IY) without displacement: 'X' 'Y'; (expression): 'N'; 0 = no parentheses
int Assembler::z80Indirect(Str const & op)
{
  if (!enclosed(op.s, op.n))
    return 0;
  Str const in = op.sub(1, op.n - 2);
  static const struct { char const * name; char id; } Names[] = { { "HL", 'H' }, { "BC", 'B' }, { "DE", 'D' }, { "SP", 'S' }, { "C", 'C' }, { "IX", 'X' }, { "IY", 'Y' } };
  for (auto const & n : Names)
    if (in.is(n.name))
      return n.id;
  return 'N';
}


// B C D E H L (HL) A, IXH IXL IYH IYL, (IX+d) (IY+d)
bool Assembler::z80Reg8(Str const & op, int * code, int * prefix, Value * disp, bool * indexed)
{
  *prefix  = 0;
  *indexed = false;
  *disp    = { 0, true, false };
  int r = reg8080(op, "B C D E H L (HL) A");
  if (r < 0 && z80Indirect(op) == 'H')
    r = 6;
  if (r >= 0) {
    *code = r;
    return true;
  }
  r = reg8080(op, "IXH IXL IYH IYL");
  if (r >= 0) {
    *prefix = r < 2 ? 0xDD : 0xFD;
    *code   = 4 + (r & 1);
    return true;
  }
  if (enclosed(op.s, op.n)) {
    Str in = op.sub(1, op.n - 2);
    Str const reg = in.sub(0, 2);
    bool const x = reg.is("IX"), y = reg.is("IY");
    Str const rest = in.sub(2);
    if ((x || y) && (rest.empty() || rest.s[0] == '+' || rest.s[0] == '-')) {
      *prefix  = x ? 0xDD : 0xFD;
      *code    = 6;
      *indexed = true;
      if (!rest.empty())
        *disp = eval(rest);
      if (disp->v < -128 || disp->v > 127)
        error("The displacement must be from -128 to 127");
      return true;
    }
  }
  return false;
}


// BC DE HL SP (or AF), IX IY = HL with a prefix. -1 = none
int Assembler::z80Reg16(Str const & op, bool withAF, int * prefix)
{
  *prefix = 0;
  int r = reg8080(op, withAF ? "BC DE HL AF" : "BC DE HL SP");
  if (r < 0) {
    r = reg8080(op, "IX IY");
    if (r >= 0) {
      *prefix = r ? 0xFD : 0xDD;
      r = 2;
    }
  }
  return r;
}


void Assembler::asmZ80(Instruction const & ins, Str * op, int count)
{
  auto operands = [&](int minCount, int maxCount) {
    if (count < minCount)
      error("Operand missing");
    else if (count > maxCount)
      error(maxCount ? "Too many operands" : "This instruction has no operands");
    for (int i = count; i < 3; ++i)
      op[i] = { "0", 1 };
    return count >= minCount && count <= maxCount;
  };
  static char const WrongOperands[] = "This instruction doesn't have these operands";

  int code0, code1, prefix0, prefix1;
  Value disp0, disp1;
  bool indexed0, indexed1;

  // opcode with an 8 bit register operand: prefix, opcode, displacement
  auto emitReg8 = [&](int opcode, int prefix, bool indexed, Value const & disp) {
    z80Prefix(prefix);
    emit(opcode);
    if (indexed)
      emit(disp.v);
  };

  switch (ins.kind) {

    case KZ_NONE:
      operands(0, 0);
      if (ins.code > 0xFF)
        emit(ins.code >> 8);
      emit(ins.code);
      return;

    case KZ_LD:
    {
      if (!operands(2, 2)) {
        emit(0);
        return;
      }
      bool const reg0 = z80Reg8(op[0], &code0, &prefix0, &disp0, &indexed0);
      bool const reg1 = z80Reg8(op[1], &code1, &prefix1, &disp1, &indexed1);
      int const ind0 = reg0 ? 0 : z80Indirect(op[0]);
      int const ind1 = reg1 ? 0 : z80Indirect(op[1]);
      if (reg0 && reg1) {
        bool bad = code0 == 6 && code1 == 6;
        // H and L can be used with (IX+d), not with IXH; only one of the prefixes
        if (prefix0 && prefix1 && prefix0 != prefix1)
          bad = true;
        if ((prefix0 && !indexed0 && ((!prefix1 && (code1 == 4 || code1 == 5 || code1 == 6)) || indexed1)) ||
            (prefix1 && !indexed1 && ((!prefix0 && (code0 == 4 || code0 == 5 || code0 == 6)) || indexed0)))
          bad = true;
        if (bad)
          error(WrongOperands);
        emitReg8(0x40 | code0 << 3 | code1, prefix0 | prefix1, indexed0 || indexed1, indexed0 ? disp0 : disp1);
        return;
      }
      if (op[0].is("A") && ind1) {
        if (ind1 == 'B' || ind1 == 'D')
          emit(ind1 == 'B' ? 0x0A : 0x1A);
        else {
          if (ind1 != 'N')
            error(WrongOperands);
          emit(0x3A);
          emitWord(eval(op[1]));
        }
        return;
      }
      if (op[1].is("A") && ind0) {
        if (ind0 == 'B' || ind0 == 'D')
          emit(ind0 == 'B' ? 0x02 : 0x12);
        else {
          if (ind0 != 'N')
            error(WrongOperands);
          emit(0x32);
          emitWord(eval(op[0]));
        }
        return;
      }
      if (op[0].is("A") && (op[1].is("I") || op[1].is("R"))) {
        emit(0xED);
        emit(op[1].is("I") ? 0x57 : 0x5F);
        return;
      }
      if (op[1].is("A") && (op[0].is("I") || op[0].is("R"))) {
        emit(0xED);
        emit(op[0].is("I") ? 0x47 : 0x4F);
        return;
      }
      int prefixRP;
      int const rp0 = z80Reg16(op[0], false, &prefixRP);
      if (rp0 >= 0) {
        int const rp1 = z80Reg16(op[1], false, &prefix1);
        if (rp1 >= 0) {
          if (rp0 != 3 || rp1 != 2)
            error("Only SP can be loaded from another pair (HL, IX, IY)");
          z80Prefix(prefix1);
          emit(0xF9);
          return;
        }
        if (reg1 || (ind1 && ind1 != 'N')) {
          error(WrongOperands);
          emit(0);
          return;
        }
        Value v = eval(op[1]);
        z80Prefix(prefixRP);
        if (ind1) {
          if (rp0 == 2)
            emit(0x2A);
          else {
            emit(0xED);
            emit(0x4B | rp0 << 4);
          }
        } else
          emit(0x01 | rp0 << 4);
        emitWord(v);
        return;
      }
      if (ind0 == 'N') {
        int const rp1 = z80Reg16(op[1], false, &prefix1);
        if (rp1 >= 0) {
          Value v = eval(op[0]);
          z80Prefix(prefix1);
          if (rp1 == 2)
            emit(0x22);
          else {
            emit(0xED);
            emit(0x43 | rp1 << 4);
          }
          emitWord(v);
          return;
        }
      }
      if (reg0 && !ind1) {
        Value v = eval(op[1]);
        emitReg8(0x06 | code0 << 3, prefix0, indexed0, disp0);
        emit8(v);
        return;
      }
      error(WrongOperands);
      emit(0);
      return;
    }

    case KZ_PUSH:
    {
      operands(1, 1);
      int r = z80Reg16(op[0], true, &prefix0);
      if (r < 0) {
        error("Register pair expected: BC DE HL AF IX IY");
        r = 0;
      }
      z80Prefix(prefix0);
      emit(ins.code | r << 4);
      return;
    }

    case KZ_EX:
      operands(2, 2);
      if (op[0].is("AF") && op[1].is("AF'"))
        emit(0x08);
      else if (op[0].is("DE") && op[1].is("HL"))
        emit(0xEB);
      else {
        int const r = z80Reg16(op[1], false, &prefix1);
        if (z80Indirect(op[0]) != 'S' || r != 2)
          error("EX has the forms: DE,HL  AF,AF'  (SP),HL  (SP),IX  (SP),IY");
        z80Prefix(prefix1);
        emit(0xE3);
      }
      return;

    case KZ_ADD:
    case KZ_ALU:
    {
      if (!operands(1, 2)) {
        emit(0);
        return;
      }
      if (ins.kind == KZ_ADD && count == 2) {
        int const rp0 = z80Reg16(op[0], false, &prefix0);
        if (rp0 >= 0) {
          int const rp1 = z80Reg16(op[1], false, &prefix1);
          bool ok = rp0 == 2 && rp1 >= 0;
          if (ins.code == 0)
            ok = ok && (rp1 == 2 ? prefix1 == prefix0 : true);        // ADD IX,IX
          else
            ok = ok && !prefix0 && !prefix1;                          // ADC, SBC: only HL
          if (!ok)
            error(WrongOperands);
          if (ins.code == 0) {
            z80Prefix(prefix0);
            emit(0x09 | (rp1 & 3) << 4);
          } else {
            emit(0xED);
            emit((ins.code == 1 ? 0x4A : 0x42) | (rp1 & 3) << 4);
          }
          return;
        }
      }
      if (count == 2 && !op[0].is("A"))
        error("The first operand must be A");
      Str const & src = op[count - 1];
      if (z80Reg8(src, &code1, &prefix1, &disp1, &indexed1))
        emitReg8(0x80 | ins.code << 3 | code1, prefix1, indexed1, disp1);
      else {
        if (z80Indirect(src))
          error(WrongOperands);
        Value v = eval(src);
        emit(0xC6 | ins.code << 3);
        emit8(v);
      }
      return;
    }

    case KZ_INCDEC:
      operands(1, 1);
      if (z80Reg8(op[0], &code0, &prefix0, &disp0, &indexed0))
        emitReg8(0x04 | code0 << 3 | ins.code, prefix0, indexed0, disp0);
      else {
        int r = z80Reg16(op[0], false, &prefix0);
        if (r < 0) {
          error(WrongOperands);
          r = 0;
        }
        z80Prefix(prefix0);
        emit((ins.code ? 0x0B : 0x03) | r << 4);
      }
      return;

    case KZ_ROT:
    case KZ_BIT:
    {
      int const n = ins.kind == KZ_BIT ? 2 : 1;
      operands(n, n);
      int opcode = ins.code;
      if (ins.kind == KZ_BIT) {
        Value v = eval(op[0]);
        if (v.v < 0 || v.v > 7)
          error("The bit must be from 0 to 7");
        opcode |= (v.v & 7) << 3;
      }
      if (!z80Reg8(op[n - 1], &code0, &prefix0, &disp0, &indexed0) || (prefix0 && !indexed0)) {
        error(WrongOperands);
        code0 = prefix0 = 0;
        indexed0 = false;
      }
      z80Prefix(prefix0);
      emit(0xCB);
      if (indexed0)
        emit(disp0.v);
      emit(opcode | code0);
      return;
    }

    case KZ_JP:
    case KZ_JR:
    case KZ_CALL:
    case KZ_RET:
    {
      bool const ret = ins.kind == KZ_RET;
      operands(ret ? 0 : 1, ret ? 1 : 2);
      int cc = -1;
      if (count == (ret ? 1 : 2)) {
        cc = reg8080(op[0], ins.kind == KZ_JR ? "NZ Z NC C" : "NZ Z NC C PO PE P M");
        if (cc < 0)
          error(ins.kind == KZ_JR ? "Condition expected: NZ Z NC C" : "Condition expected: NZ Z NC C PO PE P M");
      }
      if (ret) {
        emit(cc < 0 ? 0xC9 : 0xC0 | cc << 3);
        return;
      }
      Str const & target = op[count == 2 ? 1 : 0];
      if (ins.kind == KZ_JP && count == 1) {
        int const ind = z80Indirect(target);
        if (ind == 'H' || ind == 'X' || ind == 'Y') {
          z80Prefix(ind == 'X' ? 0xDD : (ind == 'Y' ? 0xFD : 0));
          emit(0xE9);
          return;
        }
      }
      Value v = eval(target);
      if (ins.kind == KZ_JR) {
        emit(cc < 0 ? 0x18 : 0x20 | cc << 3);
        emitRelative(v);
      } else {
        emit(ins.kind == KZ_JP ? (cc < 0 ? 0xC3 : 0xC2 | cc << 3) : (cc < 0 ? 0xCD : 0xC4 | cc << 3));
        emitWord(v);
      }
      return;
    }

    case KZ_DJNZ:
    {
      operands(1, 1);
      Value v = eval(op[0]);
      emit(0x10);
      emitRelative(v);
      return;
    }

    case KZ_RST:
    {
      operands(1, 1);
      Value v = eval(op[0]);
      if (v.v & ~0x38)
        error("The address must be 00h 08h 10h 18h 20h 28h 30h 38h");
      emit(0xC7 | (v.v & 0x38));
      return;
    }

    case KZ_IM:
    {
      operands(1, 1);
      Value v = eval(op[0]);
      if (v.v < 0 || v.v > 2)
        error("The interrupt mode can be 0, 1 or 2");
      emit(0xED);
      emit(v.v == 0 ? 0x46 : (v.v == 1 ? 0x56 : 0x5E));
      return;
    }

    case KZ_IN:
    case KZ_OUT:
    {
      operands(2, 2);
      bool const in = ins.kind == KZ_IN;
      Str const & port = op[in ? 1 : 0];
      Str const & reg  = op[in ? 0 : 1];
      int const ind = z80Indirect(port);
      if (ind == 'C') {
        int r = reg8080(reg, "B C D E H L - A");
        if (r < 0) {
          error("Register expected: A B C D E H L");
          r = 0;
        }
        emit(0xED);
        emit((in ? 0x40 : 0x41) | r << 3);
      } else {
        if (ind != 'N' || !reg.is("A"))
          error(in ? "IN has the forms: A,(n)  r,(C)" : "OUT has the forms: (n),A  (C),r");
        emit(in ? 0xDB : 0xD3);
        emit8(evalPort(port));
      }
      return;
    }
  }
}
