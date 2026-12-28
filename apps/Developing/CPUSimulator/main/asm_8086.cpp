/*
 * CPU Simulator: assembler of the 8086 and 80286 (NASM like syntax)
 *
 * [label] is the content of the memory, label is its address. Memory operands: [bx + si + 4], es:[di], [es:di], table[bx].
 * The size is given by the register, else by BYTE or WORD
 */


#include <string.h>
#include <strings.h>

#include "instructions.h"


enum Type86 { T_REG8, T_REG16, T_SEG, T_MEM, T_IMM, T_FAR };

struct Assembler::Operand86 {
  Type86 type;
  int    reg;          // register number, or r/m field
  int    size;         // 1, 2: known size, 0 = unknown
  int    segment;      // override: ES CS SS DS, -1 = none
  bool   direct;       // memory: only the displacement
  bool   shortJump;
  bool   farPtr;
  Value  value;        // immediate, displacement, offset of a far pointer
  Value  far;          // segment of a far pointer
};


static char const Regs8[]  = "AL CL DL BL AH CH DH BH";
static char const Regs16[] = "AX CX DX BX SP BP SI DI";
static char const Segs[]   = "ES CS SS DS";


// removes a word at the start of the operand
#define TAKE(word) \
  (text.n > (int) sizeof(word) - 1 && strncasecmp(text.s, word, sizeof(word) - 1) == 0 && (text.s[sizeof(word) - 1] == ' ' || text.s[sizeof(word) - 1] == '[') \
    ? (text = text.sub(sizeof(word) - 1), true) : false)


bool Assembler::parse86(Str text, Operand86 * o)
{
  *o = { T_IMM, 0, 0, -1, false, false, false, { 0, true, false }, { 0, true, false } };
  if (text.empty()) {
    error("Operand missing");
    return false;
  }

  for (bool more = true; more; ) {
    more = false;
    if (TAKE("BYTE"))
      { o->size = 1; more = true; }
    else if (TAKE("WORD"))
      { o->size = 2; more = true; }
    else if (TAKE("SHORT"))
      { o->shortJump = true; more = true; }
    else if (TAKE("FAR") || TAKE("DWORD"))
      { o->farPtr = true; more = true; }
    else if (TAKE("NEAR") || TAKE("PTR"))
      more = true;
  }

  int r;
  if ((r = reg8080(text, Regs8)) >= 0) {
    o->type = T_REG8;
    o->reg  = r;
    o->size = 1;
    return true;
  }
  if ((r = reg8080(text, Regs16)) >= 0) {
    o->type = T_REG16;
    o->reg  = r;
    o->size = 2;
    return true;
  }
  if ((r = reg8080(text, Segs)) >= 0) {
    o->type = T_SEG;
    o->reg  = r;
    o->size = 2;
    return true;
  }

  char const * open = (char const *) memchr(text.s, '[', text.n);
  // '[' as a character
  if (open && open > text.s && (open[-1] == '\'' || open[-1] == '"'))
    open = nullptr;
  if (!open) {
    // segment:offset
    char const * colon = (char const *) memchr(text.s, ':', text.n);
    if (colon && text.s[0] != '\'' && text.s[0] != '"') {
      o->type  = T_FAR;
      o->far   = eval(text.sub(0, colon - text.s));
      o->value = eval(text.sub(colon - text.s + 1));
      return true;
    }
    o->value = eval(text);
    return true;
  }

  // memory
  o->type = T_MEM;
  if (text.s[text.n - 1] != ']') {
    error("\"]\" missing");
    return false;
  }
  Str before = text.sub(0, open - text.s);
  Str inside = text.sub(open - text.s + 1, text.n - (open - text.s) - 2);
  if (inside.empty()) {
    error("Address missing");
    return false;
  }

  auto segment = [&](Str * s) {
    char const * colon = (char const *) memchr(s->s, ':', s->n);
    if (colon) {
      int const seg = reg8080(s->sub(0, colon - s->s), Segs);
      if (seg < 0)
        error("Segment register expected: ES CS SS DS");
      else
        o->segment = seg;
      *s = s->sub(colon - s->s + 1);
    }
  };
  segment(&before);
  segment(&inside);

  bool bx = false, bp = false, si = false, di = false, disp = false, bad = false;
  if (!before.empty()) {
    o->value = eval(before);
    disp = true;
  }

  // terms separated by + and -
  int start = 0, depth = 0;
  char quote = 0;
  bool minus = false;
  for (int i = 0; i <= inside.n; ++i) {
    char const c = i < inside.n ? inside.s[i] : '+';
    if (i < inside.n) {
      if (quote) {
        if (c == quote)
          quote = 0;
        continue;
      }
      if (c == '\'' || c == '"') {
        quote = c;
        continue;
      }
      depth += (c == '(') - (c == ')');
    }
    if (depth > 0 || (c != '+' && c != '-'))
      continue;
    Str const term = inside.sub(start, i - start);
    if (term.empty() && start == 0 && c == '-') {     // [-4 + bp]
      minus = true;
      start = i + 1;
      continue;
    }
    int const reg = reg8080(term, "BX BP SI DI");
    if (reg >= 0) {
      bool & flag = reg == 0 ? bx : (reg == 1 ? bp : (reg == 2 ? si : di));
      bad = bad || flag || minus;
      flag = true;
    } else {
      Value v = eval(term);
      o->value.v       = minus ? o->value.v - v.v : o->value.v + v.v;
      o->value.known   = o->value.known && v.known;
      o->value.forward = o->value.forward || v.forward;
      disp = true;
    }
    minus = c == '-';
    start = i + 1;
  }
  if (bad || (bx && bp) || (si && di)) {
    error("Wrong address: use one of BX BP and one of SI DI, plus a constant");
    return false;
  }

  if (bx || bp || si || di)
    o->reg = bx ? (si ? 0 : (di ? 1 : 7)) : (bp ? (si ? 2 : (di ? 3 : 6)) : (si ? 4 : 5));
  else {
    o->direct = true;
    o->reg    = 6;
  }
  (void) disp;
  if (o->value.v < -32768 || o->value.v > 65535)
    error("The value doesn't fit in 16 bits");
  return true;
}


void Assembler::segment86(Operand86 const & o)
{
  if (o.type == T_MEM && o.segment >= 0)
    emit(0x26 | o.segment << 3);
}


void Assembler::modRM(int reg, Operand86 const & o)
{
  if (o.type != T_MEM) {
    emit(0xC0 | reg << 3 | o.reg);
    return;
  }
  if (o.direct) {
    emit(reg << 3 | 6);
    emit16(o.value.v);
    return;
  }
  int const d = (int16_t) o.value.v;
  bool const fixed = o.value.known && !o.value.forward;
  if (fixed && d == 0 && o.reg != 6)
    emit(reg << 3 | o.reg);
  else if (fixed && d >= -128 && d <= 127) {
    emit(0x40 | reg << 3 | o.reg);
    emit(d);
  } else {
    emit(0x80 | reg << 3 | o.reg);
    emit16(d);
  }
}


// size of the operation: 1 or 2
int Assembler::size86(Operand86 const & a, Operand86 const * b)
{
  bool const regA = a.type <= T_SEG, regB = b && b->type <= T_SEG;
  if (regA && regB && a.size != b->size)
    error("The operands have different sizes");
  int size = regA ? a.size : (regB ? b->size : (a.size ? a.size : (b ? b->size : 0)));
  if (!size) {
    error("Unknown size: write BYTE or WORD before the operand");
    size = 1;
  }
  return size;
}


void Assembler::asm8086(Instruction const & ins, Str const & args)
{
  static char const WrongOperands[] = "This instruction doesn't have these operands";
  bool const is286 = m_cpu == CPUType::I80286;

  // the prefixes are followed by another instruction
  if (ins.kind == K86_PREFIX) {
    emit(ins.code);
    if (args.empty())
      return;
    int n = 0;
    while (n < args.n && args.s[n] != ' ')
      ++n;
    auto next = findInstruction(m_cpu, args.s, n);
    if (!next) {
      error("Unknown instruction after the prefix");
      return;
    }
    asm8086(*next, args.sub(n));
    return;
  }

  Str text[MaxOperands];
  int count = split(args, text, MaxOperands);
  if (count < 0)
    count = MaxOperands;

  int minCount = 0, maxCount = 0;
  switch (ins.kind) {
    case K86_NONE:   break;
    case K86_STRING: maxCount = 2; break;
    case K86_RET:
    case K86_AAM:    maxCount = 1; break;
    case K86_UNARY:
    case K86_INCDEC:
    case K86_PUSH:
    case K86_POP:
    case K86_JMP:
    case K86_CALL:
    case K86_SHORT:
    case K86_SYS:
    case K86_INT:    minCount = maxCount = 1; break;
    case K86_IMUL:   minCount = 1; maxCount = 3; break;
    default:         minCount = maxCount = 2; break;
  }
  if (count < minCount || count > maxCount) {
    error(count < minCount ? "Operand missing" : (maxCount ? "Too many operands" : "This instruction has no operands"));
    emit(ins.code);
    return;
  }

  Operand86 o[3];
  if (ins.kind != K86_STRING)
    for (int i = 0; i < count; ++i)
      if (!parse86(text[i], &o[i])) {
        emit(ins.code);
        return;
      }

  auto isRM     = [](Operand86 const & a) { return a.type == T_REG8 || a.type == T_REG16 || a.type == T_MEM; };
  auto isReg    = [](Operand86 const & a) { return a.type == T_REG8 || a.type == T_REG16; };
  auto isAcc    = [&](Operand86 const & a) { return isReg(a) && a.reg == 0; };
  auto emitSize = [&](int size, Value const & v) { if (size == 1) emit8(v); else emitWord(v); };
  auto wrong    = [&]() { error(WrongOperands); emit(0x90); };
  // the constant can be a byte with the sign extended to 16 bits
  auto isSmall  = [](Value const & v) { int const d = (int16_t) v.v; return v.known && !v.forward && d >= -128 && d <= 127; };

  switch (ins.kind) {

    case K86_NONE:
    case K86_STRING:
      if (ins.code > 0xFF)
        emit(ins.code >> 8);
      emit(ins.code);
      return;

    case K86_ALU:
    {
      if (!isRM(o[0]) || (o[0].type == T_MEM && o[1].type == T_MEM) || o[1].type == T_SEG || o[1].type == T_FAR)
        return wrong();
      int const size = size86(o[0], &o[1]);
      int const w = size - 1;
      if (o[1].type == T_IMM) {
        segment86(o[0]);
        if (size == 2 && isSmall(o[1].value)) {
          emit(0x83);
          modRM(ins.code, o[0]);
          emit(o[1].value.v);
        } else {
          if (isAcc(o[0]))
            emit(ins.code << 3 | 4 | w);
          else {
            emit(0x80 | w);
            modRM(ins.code, o[0]);
          }
          emitSize(size, o[1].value);
        }
      } else if (o[1].type == T_MEM) {
        segment86(o[1]);
        emit(ins.code << 3 | 2 | w);
        modRM(o[0].reg, o[1]);
      } else {
        segment86(o[0]);
        emit(ins.code << 3 | w);
        modRM(o[1].reg, o[0]);
      }
      return;
    }

    case K86_TEST:
    {
      if (o[1].type == T_MEM) {
        Operand86 t = o[0];
        o[0] = o[1];
        o[1] = t;
      }
      if (!isRM(o[0]) || (!isReg(o[1]) && o[1].type != T_IMM))
        return wrong();
      int const size = size86(o[0], &o[1]);
      segment86(o[0]);
      if (o[1].type == T_IMM) {
        if (isAcc(o[0]))
          emit(0xA8 | (size - 1));
        else {
          emit(0xF6 | (size - 1));
          modRM(0, o[0]);
        }
        emitSize(size, o[1].value);
      } else {
        emit(0x84 | (size - 1));
        modRM(o[1].reg, o[0]);
      }
      return;
    }

    case K86_SHIFT:
    {
      if (!isRM(o[0]))
        return wrong();
      int const size = size86(o[0]);
      bool const byCL = o[1].type == T_REG8 && o[1].reg == 1;
      if (!byCL && o[1].type != T_IMM)
        return wrong();
      segment86(o[0]);
      if (byCL) {
        emit(0xD2 | (size - 1));
        modRM(ins.code, o[0]);
      } else if (o[1].value.v == 1) {
        emit(0xD0 | (size - 1));
        modRM(ins.code, o[0]);
      } else {
        if (!is286)
          error("The 8086 shifts by 1 or by CL");
        emit(0xC0 | (size - 1));
        modRM(ins.code, o[0]);
        emit8(o[1].value);
      }
      return;
    }

    case K86_IMUL:
      if (count > 1) {
        if (!is286)
          error("This form of IMUL needs an 80286");
        if (count == 2) {      // IMUL AX,5 = IMUL AX,AX,5
          o[2] = o[1];
          o[1] = o[0];
        }
        if (o[0].type != T_REG16 || (o[1].type != T_REG16 && o[1].type != T_MEM) || o[2].type != T_IMM)
          return wrong();
        segment86(o[1]);
        bool const small = isSmall(o[2].value);
        emit(small ? 0x6B : 0x69);
        modRM(o[0].reg, o[1]);
        if (small)
          emit(o[2].value.v);
        else
          emitWord(o[2].value);
        return;
      }
      [[fallthrough]];
    case K86_UNARY:
    {
      if (!isRM(o[0]))
        return wrong();
      int const size = size86(o[0]);
      segment86(o[0]);
      emit(0xF6 | (size - 1));
      modRM(ins.code, o[0]);
      return;
    }

    case K86_INCDEC:
    {
      if (!isRM(o[0]))
        return wrong();
      if (o[0].type == T_REG16) {
        emit((ins.code ? 0x48 : 0x40) | o[0].reg);
        return;
      }
      int const size = size86(o[0]);
      segment86(o[0]);
      emit(0xFE | (size - 1));
      modRM(ins.code, o[0]);
      return;
    }

    case K86_MOV:
    {
      if (o[0].type == T_SEG || o[1].type == T_SEG) {
        bool const toSeg = o[0].type == T_SEG;
        Operand86 const & rm = o[toSeg ? 1 : 0];
        if (rm.type != T_REG16 && rm.type != T_MEM) {
          error(rm.type == T_IMM ? "A segment register can't be loaded with a constant: use a register" : WrongOperands);
          emit(0x90);
          return;
        }
        if (toSeg && o[0].reg == 1)
          error("CS changes only with a far jump");
        segment86(rm);
        emit(toSeg ? 0x8E : 0x8C);
        modRM(o[toSeg ? 0 : 1].reg, rm);
        return;
      }
      if (!isRM(o[0]) || (o[0].type == T_MEM && o[1].type == T_MEM) || o[1].type == T_FAR) {
        if (o[0].type == T_MEM && o[1].type == T_MEM)
          error("Only one operand can be in memory");
        return wrong();
      }
      int const size = size86(o[0], &o[1]);
      int const w = size - 1;
      if (o[1].type == T_IMM) {
        segment86(o[0]);
        if (o[0].type == T_MEM) {
          emit(0xC6 | w);
          modRM(0, o[0]);
        } else
          emit(0xB0 | w << 3 | o[0].reg);
        emitSize(size, o[1].value);
      } else if (o[1].type == T_MEM) {
        segment86(o[1]);
        if (isAcc(o[0]) && o[1].direct) {
          emit(0xA0 | w);
          emit16(o[1].value.v);
        } else {
          emit(0x8A | w);
          modRM(o[0].reg, o[1]);
        }
      } else {
        segment86(o[0]);
        if (isAcc(o[1]) && o[0].type == T_MEM && o[0].direct) {
          emit(0xA2 | w);
          emit16(o[0].value.v);
        } else {
          emit(0x88 | w);
          modRM(o[1].reg, o[0]);
        }
      }
      return;
    }

    case K86_XCHG:
    {
      if (o[1].type == T_MEM) {
        Operand86 t = o[0];
        o[0] = o[1];
        o[1] = t;
      }
      if (!isRM(o[0]) || !isReg(o[1]))
        return wrong();
      int const size = size86(o[0], &o[1]);
      if (size == 2 && o[0].type == T_REG16 && (o[0].reg == 0 || o[1].reg == 0)) {
        emit(0x90 | o[0].reg | o[1].reg);
        return;
      }
      segment86(o[0]);
      emit(0x86 | (size - 1));
      modRM(o[1].reg, o[0]);
      return;
    }

    case K86_LEA:
      if (o[0].type != T_REG16 || o[1].type != T_MEM) {
        error("The operands must be a 16 bit register and a [memory address]");
        emit(0x90);
        return;
      }
      segment86(o[1]);
      emit(ins.code);
      modRM(o[0].reg, o[1]);
      return;

    case K86_PUSH:
    case K86_POP:
    {
      bool const push = ins.kind == K86_PUSH;
      if (o[0].type == T_REG16)
        emit((push ? 0x50 : 0x58) | o[0].reg);
      else if (o[0].type == T_SEG) {
        if (!push && o[0].reg == 1)
          error("POP CS doesn't exist");
        emit((push ? 0x06 : 0x07) | o[0].reg << 3);
      } else if (o[0].type == T_MEM) {
        if (o[0].size == 1)
          error("Only words can be pushed on the stack");
        segment86(o[0]);
        emit(push ? 0xFF : 0x8F);
        modRM(push ? 6 : 0, o[0]);
      } else if (push && o[0].type == T_IMM) {
        if (!is286)
          error("PUSH of a constant needs an 80286");
        bool const small = isSmall(o[0].value);
        emit(small ? 0x6A : 0x68);
        if (small)
          emit(o[0].value.v);
        else
          emitWord(o[0].value);
      } else {
        error("Only 16 bit registers and words can be used");
        emit(0x90);
      }
      return;
    }

    case K86_JMP:
    case K86_CALL:
    {
      bool const jmp = ins.kind == K86_JMP;
      if (o[0].type == T_FAR) {
        emit(jmp ? 0xEA : 0x9A);
        emitWord(o[0].value);
        emitWord(o[0].far);
      } else if (o[0].type == T_REG16 || o[0].type == T_MEM) {
        segment86(o[0]);
        emit(0xFF);
        modRM((jmp ? 4 : 2) + (o[0].farPtr ? 1 : 0), o[0]);
      } else if (o[0].type == T_IMM) {
        Value const & v = o[0].value;
        int const d = v.v - (m_pc + 2);
        if (jmp && (o[0].shortJump || (v.known && !v.forward && d >= -128 && d <= 127))) {
          emit(0xEB);
          emitRelative(v);
        } else {
          emit(jmp ? 0xE9 : 0xE8);
          emit16(v.v - (m_pc + 2));
        }
      } else
        wrong();
      return;
    }

    case K86_SHORT:
      if (o[0].type != T_IMM)
        return wrong();
      emit(ins.code);
      emitRelative(o[0].value);
      return;

    case K86_RET:
      emit(count ? ins.code - 1 : ins.code);
      if (count)
        emitWord(o[0].value);
      return;

    case K86_INT:
      emit(0xCD);
      emit8(o[0].value);
      return;

    case K86_IN:
    case K86_OUT:
    {
      bool const in = ins.kind == K86_IN;
      Operand86 const & acc  = o[in ? 0 : 1];
      Operand86 const & port = o[in ? 1 : 0];
      bool const byDX = port.type == T_REG16 && port.reg == 2;
      if (!isAcc(acc) || (!byDX && port.type != T_IMM)) {
        error("The operands must be AL or AX, and DX or a port 0..255");
        emit(0x90);
        return;
      }
      emit((byDX ? 0xEC : 0xE4) | (in ? 0 : 2) | (acc.size - 1));
      if (!byDX)
        emit8(evalPort(text[in ? 1 : 0]));
      return;
    }

    case K86_AAM:
      emit(ins.code);
      if (count)
        emit8(o[0].value);
      else
        emit(10);
      return;

    case K86_ENTER:
      if (o[0].type != T_IMM || o[1].type != T_IMM)
        return wrong();
      emit(ins.code);
      emitWord(o[0].value);
      emit8(o[1].value);
      return;

    case K86_SYS:
      if ((o[0].type != T_REG16 && o[0].type != T_MEM) || (o[0].type == T_REG16 && (ins.code >> 8) == 1 && (ins.code & 7) < 4))
        return wrong();
      segment86(o[0]);
      emit(0x0F);
      emit(ins.code >> 8);
      modRM(ins.code & 7, o[0]);
      return;

    case K86_LAR:
    case K86_ARPL:
    {
      bool const lar = ins.kind == K86_LAR;
      Operand86 const & reg = o[lar ? 0 : 1];
      Operand86 const & rm  = o[lar ? 1 : 0];
      if (reg.type != T_REG16 || (rm.type != T_REG16 && rm.type != T_MEM))
        return wrong();
      segment86(rm);
      if (lar)
        emit(0x0F);
      emit(ins.code);
      modRM(reg.reg, rm);
      return;
    }
  }
}
