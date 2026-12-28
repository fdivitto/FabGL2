/*
 * CPU Simulator: assembler of the 68000
 *
 * Operands: Dn, An, (An), (An)+, -(An), d(An), d(An,Xn.W), d(PC), d(PC,Xn.W) - also written (d,An) -, address, address.W,
 * address.L, #constant. In the PC relative ones d is the address of the data
 */


#include <string.h>
#include <strings.h>

#include "instructions.h"


enum {
  E_DN, E_AN, E_IND, E_INC, E_DEC, E_DISP, E_INDEX, E_EXT,        // mode field
  E_REGS = 8,         // register list (MOVEM)
  E_SR, E_CCR, E_USP,
};

enum { X_ABSW, X_ABSL, X_PC, X_PCINDEX, X_IMM };                    // register field of the mode E_EXT


struct Assembler::Operand68 {
  int   mode;
  int   reg;
  Value value;        // displacement, address or constant
  int   ext;          // index register: bits 15..11 of the extension word
};


static int reg68(char const * s, int n)       // 0..7 = D0..D7, 8..15 = A0..A7, -1 = none
{
  if (n != 2)
    return -1;
  char const c = s[0] & 0xDF;
  if (c == 'S' && (s[1] & 0xDF) == 'P')
    return 15;
  if ((c == 'D' || c == 'A') && s[1] >= '0' && s[1] <= '7')
    return (c == 'A' ? 8 : 0) + s[1] - '0';
  return -1;
}


// D0-D3/A0: bit 0 = D0, bit 15 = A7
int Assembler::regList68(Str const & text, bool * ok)
{
  int mask = 0;
  *ok = text.n >= 2;
  for (int i = 0; *ok && i < text.n; ) {
    int const first = reg68(text.s + i, text.n - i >= 2 ? 2 : 0);
    if (first < 0) {
      *ok = false;
      break;
    }
    int last = first;
    i += 2;
    if (i < text.n && text.s[i] == '-') {
      last = reg68(text.s + i + 1, text.n - i - 1 >= 2 ? 2 : 0);
      if (last < first || (last ^ first) & 8) {
        *ok = false;
        break;
      }
      i += 3;
    }
    for (int r = first; r <= last; ++r)
      mask |= 1 << r;
    if (i < text.n && text.s[i++] != '/')
      *ok = false;
  }
  return mask;
}


bool Assembler::parse68(Str text, Operand68 * o)
{
  *o = { E_DN, 0, { 0, true, false }, 0 };
  if (text.empty()) {
    error("Operand missing");
    return false;
  }
  if (text.s[0] == '#') {
    o->mode  = E_EXT;
    o->reg   = X_IMM;
    o->value = eval(text.sub(1));
    return true;
  }
  int r = reg68(text.s, text.n);
  if (r >= 0) {
    o->mode = r >= 8 ? E_AN : E_DN;
    o->reg  = r & 7;
    return true;
  }
  if (text.is("SR") || text.is("CCR") || text.is("USP")) {
    o->mode = text.is("SR") ? E_SR : (text.is("CCR") ? E_CCR : E_USP);
    return true;
  }
  bool ok;
  int const mask = regList68(text, &ok);
  if (ok) {
    o->mode    = E_REGS;
    o->value.v = mask;
    return true;
  }

  // last parenthesis: (An), d(An), d(An,Xn), (d,An,Xn), or the end of an expression
  bool const postInc = text.n > 2 && text.s[text.n - 1] == '+' && text.s[text.n - 2] == ')';
  int  const end     = postInc ? text.n - 1 : text.n;
  if (text.s[end - 1] == ')') {
    int open = end - 1, depth = 0;
    for (; open >= 0; --open) {
      depth += (text.s[open] == ')') - (text.s[open] == '(');
      if (depth == 0)
        break;
    }
    if (open >= 0) {
      Str part[3];
      int count = split(text.sub(open + 1, end - open - 2), part, 3);
      Str disp = text.sub(0, open);
      // (d,An): the displacement goes before the parenthesis
      int first = 0;
      if (count >= 2 && disp.empty() && reg68(part[0].s, part[0].n) < 0 && !part[0].is("PC")) {
        disp  = part[0];
        first = 1;
      }
      int const base = count > first ? reg68(part[first].s, part[first].n) : -1;
      bool const pc  = count > first && part[first].is("PC");
      if (base >= 0 || pc) {
        if (base >= 0 && base < 8) {
          error("The address must be in an address register");
          return false;
        }
        o->reg = base & 7;
        if (count - first == 2) {
          // index
          Str const x = part[first + 1];
          bool const isLong = x.n == 4 && x.s[2] == '.' && (x.s[3] & 0xDF) == 'L';
          bool const isWord = x.n == 2 || (x.n == 4 && x.s[2] == '.' && (x.s[3] & 0xDF) == 'W');
          int const xr = reg68(x.s, 2);
          if (xr < 0 || (!isLong && !isWord)) {
            error("The index must be a register: D0.W, A1.L...");
            return false;
          }
          o->ext  = xr << 12 | (isLong ? 0x800 : 0);
          o->mode = pc ? E_EXT : E_INDEX;
          if (pc)
            o->reg = X_PCINDEX;
          if (!disp.empty())
            o->value = eval(disp);
          if (postInc)
            error("Wrong operand");
          return true;
        }
        if (count - first != 1) {
          error("Wrong operand");
          return false;
        }
        if (pc) {
          o->mode = E_EXT;
          o->reg  = X_PC;
          if (disp.empty())
            error("Address missing before (PC)");
          else
            o->value = eval(disp);
        } else if (postInc) {
          o->mode = E_INC;
          if (!disp.empty())
            error("Wrong operand");
        } else if (disp.n == 1 && disp.s[0] == '-')
          o->mode = E_DEC;
        else if (disp.empty())
          o->mode = E_IND;
        else {
          o->mode  = E_DISP;
          o->value = eval(disp);
        }
        return true;
      }
    }
  }

  // address
  o->mode = E_EXT;
  char size = 0;
  if (text.n > 2 && text.s[text.n - 2] == '.') {
    size = text.s[text.n - 1] & 0xDF;
    if (size != 'W' && size != 'L') {
      error("The size of an address is .W or .L");
      return false;
    }
    text = text.sub(0, text.n - 2);
  }
  o->value = eval(text);
  bool const small = o->value.known && !o->value.forward && o->value.v >= -32768 && o->value.v <= 32767;
  o->reg = size == 'W' || (!size && small) ? X_ABSW : X_ABSL;
  return true;
}


int Assembler::ea68(Operand68 const & o)
{
  return o.mode << 3 | o.reg;
}


// extension words of an operand
void Assembler::ext68(Operand68 const & o, int size)
{
  switch (o.mode) {
    case E_DISP:
      if (o.value.v < -32768 || o.value.v > 32767)
        error("The displacement doesn't fit in 16 bits");
      emit16(o.value.v);
      break;
    case E_INDEX:
      if (o.value.v < -128 || o.value.v > 127)
        error("The displacement with an index must be from -128 to 127");
      emit16(o.ext | (o.value.v & 0xFF));
      break;
    case E_EXT:
      switch (o.reg) {
        case X_ABSW:
          emit16(o.value.v);
          break;
        case X_ABSL:
          emit32(o.value.v);
          break;
        case X_PC:
        case X_PCINDEX:
        {
          int const d = o.value.v - m_pc;
          if (o.value.known && (o.reg == X_PC ? d < -32768 || d > 32767 : d < -128 || d > 127))
            error("Too far from the instruction");
          emit16(o.reg == X_PC ? d : o.ext | (d & 0xFF));
          break;
        }
        default:
          if (size == 4)
            emit32(o.value.v);
          else if (size == 2)
            emitWord(o.value);
          else {
            if (o.value.v < -128 || o.value.v > 255)
              error("The value doesn't fit in 8 bits");
            emit16(o.value.v & 0xFF);
          }
          break;
      }
      break;
    default:
      break;
  }
}


void Assembler::asm68000(Instruction const & ins, char sizeChar, Str * text, int count)
{
  static char const WrongOperands[] = "This instruction doesn't have these operands";

  // size
  int size = 2;
  switch (sizeChar) {
    case 0:   break;
    case 'B': size = 1; break;
    case 'W': size = 2; break;
    case 'L': size = 4; break;
    case 'S':
      if (ins.kind == K68_BRANCH)
        break;
      [[fallthrough]];
    default:
      error("The size can be .B .W .L");
      break;
  }
  int const sizeBits = size == 1 ? 0x00 : (size == 2 ? 0x40 : 0x80);

  int minCount = 2, maxCount = 2;
  switch (ins.kind) {
    case K68_NONE:    minCount = maxCount = 0; break;
    case K68_UNARY:
    case K68_BYTE:
    case K68_CONTROL:
    case K68_SWAP:
    case K68_EXT:
    case K68_UNLK:
    case K68_TRAP:
    case K68_STOP:
    case K68_BRANCH:  minCount = maxCount = 1; break;
    case K68_SHIFT:   minCount = 1; break;
    default:          break;
  }
  if (count < minCount || count > maxCount) {
    error(count < minCount ? "Operand missing" : (maxCount ? "Too many operands" : "This instruction has no operands"));
    emit16(0x4E71);
    return;
  }

  // branches
  if (ins.kind == K68_BRANCH) {
    Value v = eval(text[0]);
    int const d = v.v - (m_pc + 2);
    bool const isShort = sizeChar == 'S' || sizeChar == 'B' || (!sizeChar && v.known && !v.forward && d >= -128 && d <= 127 && d != 0);
    if (sizeChar == 'L')
      error("The 68000 has only .S and .W branches");
    if (isShort) {
      if (v.known && (d < -128 || d > 127))
        error("Too far: the destination must be within -128..+127 bytes");
      if (v.known && d == 0)
        error("A short branch can't go to the next instruction");
      emit16(ins.code | (d & 0xFF));
    } else {
      if (v.known && (d < -32768 || d > 32767))
        error("Too far from the instruction");
      emit16(ins.code);
      emit16(d);
    }
    return;
  }

  Operand68 a, b;
  if ((count > 0 && !parse68(text[0], &a)) || (count > 1 && !parse68(text[1], &b))) {
    emit16(0x4E71);
    return;
  }

  // categories of operands
  auto isEA       = [](Operand68 const & o) { return o.mode < 8; };
  auto isImm      = [](Operand68 const & o) { return o.mode == E_EXT && o.reg == X_IMM; };
  auto isAlter    = [](Operand68 const & o) { return o.mode < 7 || (o.mode == E_EXT && o.reg <= X_ABSL); };
  auto dataAlter  = [&](Operand68 const & o) { return isAlter(o) && o.mode != E_AN; };
  auto memAlter   = [&](Operand68 const & o) { return dataAlter(o) && o.mode != E_DN; };
  auto isControl  = [](Operand68 const & o) { return o.mode == E_IND || o.mode == E_DISP || o.mode == E_INDEX || (o.mode == E_EXT && o.reg != X_IMM); };
  auto wrong      = [&]() { error(WrongOperands); emit16(0x4E71); };
  auto range      = [&](Value const & v, int lo, int hi, char const * message) { if (v.v < lo || v.v > hi) error(message); };

  // the instruction that is really used: MOVE.L #1,A0 = MOVEA, ADD #1,D0 = ADDI...
  int kind = ins.kind;
  int code = ins.code;
  if (kind == K68_MOVE && b.mode == E_AN && isEA(a))
    kind = K68_MOVEA;
  if (kind == K68_ARITH) {
    if (b.mode == E_AN && (code == 0xD000 || code == 0x9000 || code == 0xB000))
      kind = K68_ADDA;
    else if (isImm(a) && (b.mode != E_DN || code == 0xB100)) {
      kind = K68_IMM;
      code = code == 0xD000 ? 0x0600 : (code == 0x9000 ? 0x0400 : (code == 0xB000 ? 0x0C00 : (code == 0xC000 ? 0x0200 : (code == 0x8000 ? 0x0000 : 0x0A00))));
    } else if (code == 0xB000 && a.mode == E_INC && b.mode == E_INC) {
      kind = K68_CMPM;
      code = 0xB108;
    }
  }

  switch (kind) {

    case K68_NONE:
      emit16(code);
      return;

    case K68_MOVE:
      if (a.mode == E_USP || b.mode == E_USP) {
        Operand68 const & r = a.mode == E_USP ? b : a;
        if (r.mode != E_AN)
          return wrong();
        emit16(0x4E60 | (a.mode == E_USP ? 8 : 0) | r.reg);
        return;
      }
      if (b.mode == E_CCR || b.mode == E_SR) {
        if (!isEA(a) || a.mode == E_AN)
          return wrong();
        emit16((b.mode == E_CCR ? 0x44C0 : 0x46C0) | ea68(a));
        ext68(a, 2);
        return;
      }
      if (a.mode == E_SR) {
        if (!dataAlter(b))
          return wrong();
        emit16(0x40C0 | ea68(b));
        ext68(b, 2);
        return;
      }
      if (!isEA(a) || !dataAlter(b))
        return wrong();
      if (a.mode == E_AN && size == 1)
        error("Bytes can't be used with the address registers");
      emit16((size == 1 ? 0x1000 : (size == 2 ? 0x3000 : 0x2000)) | b.reg << 9 | b.mode << 6 | ea68(a));
      ext68(a, size);
      ext68(b, size);
      return;

    case K68_MOVEA:
      if (!isEA(a) || b.mode != E_AN)
        return wrong();
      if (size == 1)
        error("Bytes can't be used with the address registers");
      emit16((size == 4 ? 0x2000 : 0x3000) | b.reg << 9 | 0x40 | ea68(a));
      ext68(a, size);
      return;

    case K68_MOVEQ:
      if (!isImm(a) || b.mode != E_DN)
        return wrong();
      range(a.value, -128, 255, "The constant must be from -128 to 127");
      emit16(0x7000 | b.reg << 9 | (a.value.v & 0xFF));
      return;

    case K68_MOVEM:
    {
      if (size == 1)
        error("The size can be .W or .L");
      bool const store = a.mode == E_REGS || a.mode == E_DN || (a.mode == E_AN && b.mode != E_REGS);
      Operand68 regs = store ? a : b;
      Operand68 const & ea = store ? b : a;
      if (regs.mode == E_DN || regs.mode == E_AN)
        regs.value.v = 1 << (regs.reg + (regs.mode == E_AN ? 8 : 0));
      else if (regs.mode != E_REGS)
        return wrong();
      if (!(isControl(ea) || (store ? ea.mode == E_DEC : ea.mode == E_INC)) || (store && !isAlter(ea)))
        return wrong();
      int mask = regs.value.v;
      if (ea.mode == E_DEC) {     // reversed: bit 0 = A7
        int m = 0;
        for (int i = 0; i < 16; ++i)
          if (mask & (1 << i))
            m |= 0x8000 >> i;
        mask = m;
      }
      emit16((store ? 0x4880 : 0x4C80) | (size == 4 ? 0x40 : 0) | ea68(ea));
      emit16(mask);
      ext68(ea, size);
      return;
    }

    case K68_MOVEP:
    {
      bool const store = a.mode == E_DN;
      Operand68 const & d  = store ? a : b;
      Operand68 const & ea = store ? b : a;
      if (d.mode != E_DN || (ea.mode != E_DISP && ea.mode != E_IND))
        return wrong();
      if (size == 1)
        error("The size can be .W or .L");
      emit16(0x0108 | d.reg << 9 | (store ? 0x80 : 0) | (size == 4 ? 0x40 : 0) | ea.reg);
      emit16(ea.value.v);
      return;
    }

    case K68_ARITH:
      if (code != 0xB100 && b.mode == E_DN && isEA(a)) {
        if (a.mode == E_AN && (code == 0xC000 || code == 0x8000))
          return wrong();
        if (a.mode == E_AN && size == 1)
          error("Bytes can't be used with the address registers");
        emit16(code | b.reg << 9 | sizeBits | ea68(a));
        ext68(a, size);
        return;
      }
      if (a.mode != E_DN || code == 0xB000 || !(code == 0xB100 ? dataAlter(b) : memAlter(b))) {
        if (code == 0xB000)
          error("The second operand of CMP must be a register");
        return wrong();
      }
      emit16((code & 0xF000) | 0x100 | a.reg << 9 | sizeBits | ea68(b));
      ext68(b, size);
      return;

    case K68_ADDA:
      if (!isEA(a) || b.mode != E_AN)
        return wrong();
      if (size == 1)
        error("Bytes can't be used with the address registers");
      emit16((code & 0xF000) | b.reg << 9 | (size == 4 ? 0x1C0 : 0xC0) | ea68(a));
      ext68(a, size);
      return;

    case K68_IMM:
      if (!isImm(a))
        return wrong();
      if ((b.mode == E_CCR || b.mode == E_SR) && (code == 0x0200 || code == 0x0000 || code == 0x0A00)) {
        emit16(code | (b.mode == E_CCR ? 0x3C : 0x7C));
        ext68(a, b.mode == E_CCR ? 1 : 2);
        return;
      }
      if (!dataAlter(b))
        return wrong();
      emit16(code | sizeBits | ea68(b));
      ext68(a, size);
      ext68(b, size);
      return;

    case K68_QUICK:
      if (!isImm(a) || !isAlter(b))
        return wrong();
      if (b.mode == E_AN && size == 1)
        error("Bytes can't be used with the address registers");
      range(a.value, 1, 8, "The constant must be from 1 to 8");
      emit16(code | (a.value.v & 7) << 9 | sizeBits | ea68(b));
      ext68(b, size);
      return;

    case K68_EXTEND:
    {
      bool const bcd = (code & 0xF000) == 0xC000 || (code & 0xF000) == 0x8000;
      if (!((a.mode == E_DN && b.mode == E_DN) || (a.mode == E_DEC && b.mode == E_DEC)))
        return wrong();
      if (bcd && sizeChar && size != 1)
        error("The size can be only .B");
      emit16(code | b.reg << 9 | (bcd ? 0 : sizeBits) | (a.mode == E_DEC ? 8 : 0) | a.reg);
      return;
    }

    case K68_CMPM:
      if (a.mode != E_INC || b.mode != E_INC)
        return wrong();
      emit16(code | b.reg << 9 | sizeBits | a.reg);
      return;

    case K68_UNARY:
      if (!dataAlter(a))
        return wrong();
      emit16(code | sizeBits | ea68(a));
      ext68(a, size);
      return;

    case K68_BYTE:
      if (!dataAlter(a))
        return wrong();
      if (sizeChar && size != 1)
        error("The size can be only .B");
      emit16(code | ea68(a));
      ext68(a, 1);
      return;

    case K68_CONTROL:
      if (!isControl(a))
        return wrong();
      emit16(code | ea68(a));
      ext68(a, 4);
      return;

    case K68_LEA:
      if (!isControl(a) || b.mode != E_AN)
        return wrong();
      emit16(0x41C0 | b.reg << 9 | ea68(a));
      ext68(a, 4);
      return;

    case K68_WORD:
      if (!isEA(a) || a.mode == E_AN || b.mode != E_DN)
        return wrong();
      if (sizeChar && size != 2)
        error("The size can be only .W");
      emit16(code | b.reg << 9 | ea68(a));
      ext68(a, 2);
      return;

    case K68_SWAP:
      if (a.mode != E_DN)
        return wrong();
      emit16(0x4840 | a.reg);
      return;

    case K68_EXT:
      if (a.mode != E_DN)
        return wrong();
      if (size == 1)
        error("The size can be .W or .L");
      emit16((size == 4 ? 0x48C0 : 0x4880) | a.reg);
      return;

    case K68_EXG:
      if (a.mode > E_AN || b.mode > E_AN)
        return wrong();
      if (a.mode == b.mode)
        emit16(0xC100 | a.reg << 9 | (a.mode == E_DN ? 0x40 : 0x48) | b.reg);
      else {
        Operand68 const & d = a.mode == E_DN ? a : b;
        Operand68 const & n = a.mode == E_DN ? b : a;
        emit16(0xC188 | d.reg << 9 | n.reg);
      }
      return;

    case K68_LINK:
      if (a.mode != E_AN || !isImm(b))
        return wrong();
      range(b.value, -32768, 32767, "The displacement doesn't fit in 16 bits");
      emit16(0x4E50 | a.reg);
      emit16(b.value.v);
      return;

    case K68_UNLK:
      if (a.mode != E_AN)
        return wrong();
      emit16(0x4E58 | a.reg);
      return;

    case K68_TRAP:
      if (!isImm(a))
        return wrong();
      range(a.value, 0, 15, "The number must be from 0 to 15");
      emit16(0x4E40 | (a.value.v & 15));
      return;

    case K68_STOP:
      if (!isImm(a))
        return wrong();
      emit16(0x4E72);
      emitWord(a.value);
      return;

    case K68_DBCC:
    {
      if (a.mode != E_DN)
        return wrong();
      Value v = eval(text[1]);
      int const d = v.v - (m_pc + 2);
      if (v.known && (d < -32768 || d > 32767))
        error("Too far from the instruction");
      emit16(code | a.reg);
      emit16(d);
      return;
    }

    case K68_SHIFT:
    {
      int const type = code >> 1, left = code & 1;
      if (count == 1) {
        if (a.mode == E_DN) {      // ASL D0 = ASL #1,D0
          emit16(0xE000 | 1 << 9 | left << 8 | sizeBits | type << 3 | a.reg);
          return;
        }
        if (!memAlter(a))
          return wrong();
        if (size != 2)
          error("In memory only words can be shifted");
        emit16(0xE0C0 | type << 9 | left << 8 | ea68(a));
        ext68(a, 2);
        return;
      }
      if (b.mode != E_DN || (a.mode != E_DN && !isImm(a)))
        return wrong();
      if (isImm(a))
        range(a.value, 1, 8, "The constant must be from 1 to 8");
      emit16(0xE000 | (isImm(a) ? a.value.v & 7 : a.reg) << 9 | left << 8 | sizeBits | (isImm(a) ? 0 : 0x20) | type << 3 | b.reg);
      return;
    }

    case K68_BIT:
      if (!(dataAlter(b) || (code == 0 && isEA(b) && b.mode != E_AN && (a.mode == E_DN || !isImm(b)))) || (a.mode != E_DN && !isImm(a)))
        return wrong();
      if (sizeChar && size != (b.mode == E_DN ? 4 : 1))
        error(b.mode == E_DN ? "With a data register the size is .L" : "In memory the size is .B");
      if (isImm(a)) {
        range(a.value, 0, b.mode == E_DN ? 31 : 7, b.mode == E_DN ? "The bit must be from 0 to 31" : "The bit must be from 0 to 7");
        emit16(0x0800 | code << 6 | ea68(b));
        emit16(a.value.v & 0xFF);
      } else
        emit16(0x0100 | a.reg << 9 | code << 6 | ea68(b));
      ext68(b, 1);
      return;
  }
}
