/*
 * CPU Simulator: assembler, parts common to all the CPUs (symbols, expressions, directives, syntax coloring)
 *
 * Line:        [label[:]] [instruction [operands]] [; comment]
 * Symbols:     name = expression, name EQU expression. Labels that start with a dot are local to the previous one
 * Numbers:     123, $7F, 7Fh, 0x7F, %101, 101b, 0b101, 'A'
 * Operators:   + - * / % & | ^ ~ << >> ( ), <x and LOW(x) low byte, >x and HIGH(x) high byte, $ or * current address
 * Directives:  ORG, DB, DW, DS, EVEN, CPU, END and their variants (.BYTE, DEFB, DC.B...)
 */


#include <algorithm>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "instructions.h"


static bool isAlpha(char c)     { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static bool isDigit(char c)     { return c >= '0' && c <= '9'; }
static bool isNameStart(char c) { return isAlpha(c) || c == '.' || c == '@' || c == '?'; }
static bool isNameChar(char c)  { return isAlpha(c) || isDigit(c) || c == '@' || c == '?'; }

static int hexDigit(char c)
{
  if (isDigit(c))
    return c - '0';
  c &= 0xDF;
  return c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}


enum Directive { DirNone, DirOrg, DirEqu, DirByte, DirWord, DirLong, DirSpace, DirSpace2, DirSpace4, DirStringZ, DirEven, DirAlign, DirCPU, DirEnd };

static const struct { char const * name; Directive id; } Directives[] = {
  { "ORG", DirOrg },     { "EQU", DirEqu },      { "DB", DirByte },      { "BYTE", DirByte },     { "DEFB", DirByte },
  { "DC.B", DirByte },   { "DEFM", DirByte },    { "TEXT", DirByte },  { "ASCII", DirByte },    { "DW", DirWord },
  { "WORD", DirWord },   { "DEFW", DirWord },    { "DC.W", DirWord },    { "DD", DirLong },       { "LONG", DirLong },
  { "DC.L", DirLong },   { "DS", DirSpace },     { "DEFS", DirSpace },
  { "DS.B", DirSpace },  { "RESB", DirSpace },   { "DS.W", DirSpace2 },  { "RESW", DirSpace2 },   { "DS.L", DirSpace4 },
  { "ASCIIZ", DirStringZ }, { "ASCIZ", DirStringZ }, { "EVEN", DirEven }, { "ALIGN", DirAlign },  { "CPU", DirCPU },
  { "END", DirEnd },
};

static Directive findDirective(char const * s, int n)
{
  if (n > 1 && s[0] == '.') {
    ++s;
    --n;
  }
  if (n < 1)
    return DirNone;
  char const c = s[0] & 0xDF;
  for (auto const & d : Directives)
    if (d.name[0] == c && strncasecmp(d.name, s, n) == 0 && d.name[n] == 0)
      return d.id;
  return DirNone;
}


// A5h: a number without the 0 at the start
static bool isHexNumber(char const * s, int n)
{
  if (n < 2 || (s[n - 1] & 0xDF) != 'H')
    return false;
  for (int i = 0; i < n - 1; ++i)
    if (!isxdigit((uint8_t) s[i]))
      return false;
  return true;
}


// length of the text before the comment (; outside quotes, or * in the first column with the 68000)
static int commentStart(CPUType cpu, char const * s, int n)
{
  if (cpu == CPUType::MC68000 && n > 0 && s[0] == '*')
    return 0;
  char quote = 0;
  for (int i = 0; i < n; ++i) {
    char const c = s[i];
    if (quote) {
      if (c == quote)
        quote = 0;
    } else if (c == '"' || (c == '\'' && !(i > 0 && isNameChar(s[i - 1]))))   // not in AF'
      quote = c;
    else if (c == ';')
      return i;
  }
  return n;
}


// The three parts of a line: label, operation (instruction or directive) and operands. Without a label its length is 0
struct Parts {
  int label, labelLen;
  int op, opLen;
  int args;
  bool colon;
  bool assign;     // name = value
};

static Parts splitLine(CPUType cpu, char const * s, int n)
{
  Parts p = { 0, 0, n, 0, n, false, false };
  auto skip = [&](int i) { while (i < n && s[i] == ' ') ++i; return i; };
  auto word = [&](int i) { while (i < n && s[i] != ' ' && s[i] != ':' && s[i] != '=') ++i; return i; };

  int i = skip(0);
  if (i == n)
    return p;
  int e = word(i);
  int next = skip(e);
  if (e < n && s[e] == ':') {
    p.colon = true;
    next = skip(e + 1);
  }
  auto mnemonicLen = [&](int start, int end) { int k = start; while (k < end && s[k] != '.') ++k; return k - start; };
  // a label may have the name of a directive: "end RTS", "text DB 1"
  int const nextLen = word(next) - next;
  bool const directive = findDirective(s, e) != DirNone &&
                         !(next < n && (findDirective(s + next, nextLen) != DirNone || findInstruction(cpu, s + next, mnemonicLen(next, next + nextLen))));
  bool const equ = !p.colon && next < n && (s[next] == '=' || findDirective(s + next, word(next) - next) == DirEqu);
  if (p.colon || equ || (i == 0 && !directive && !findInstruction(cpu, s, mnemonicLen(0, e)))) {
    p.label    = i;
    p.labelLen = e - i;
    if (next < n && s[next] == '=') {
      p.assign = true;
      p.args   = skip(next + 1);
      return p;
    }
    i = next;
    if (i == n)
      return p;
    e = word(i);
    next = skip(e);
  }
  p.op    = i;
  p.opLen = e - i;
  p.args  = next;
  return p;
}


////////////////////////////////////////////////////////////////////////////////////
// Str


bool Assembler::Str::is(char const * name) const
{
  return strncasecmp(s, name, n) == 0 && name[n] == 0;
}


Assembler::Str Assembler::Str::sub(int start, int count) const
{
  if (start > n)
    start = n;
  if (count > n - start)
    count = n - start;
  Str r = { s + start, count };
  while (r.n > 0 && r.s[0] == ' ') {
    ++r.s;
    --r.n;
  }
  while (r.n > 0 && r.s[r.n - 1] == ' ')
    --r.n;
  return r;
}


////////////////////////////////////////////////////////////////////////////////////
// program


Assembler::Assembler()
  : m_cpu(CPUType::MOS6502),
    m_image(nullptr),
    m_imageStart(MemorySize),
    m_imageEnd(0),
    m_errors(0),
    m_codeSize(0),
    m_entry(0)
{
}


Assembler::~Assembler()
{
  free(m_image);
}


bool Assembler::begin()
{
  if (!m_image)
    m_image = (uint8_t *) bigAlloc(MemorySize);
  return m_image != nullptr;
}


int Assembler::assemble(GetLine getLine, void * context, int lines)
{
  m_lines.assign(lines, Line { 0, 0, false, nullptr });
  m_symbols.clear();

  static const struct { char const * name; int value; } Predefined[] = {
    { "SCREEN", ScreenAddress }, { "CONOUT", DeviceCONOUT }, { "KEY", DeviceKEY }, { "RND", DeviceRND },
    { "LEDS", DeviceLEDS }, { "TICKS", DeviceTICKS }, { "TIMER", DeviceTIMER },
  };
  for (auto const & p : Predefined) {
    Symbol sym;
    strcpy(sym.name, p.name);
    sym.value   = p.value;
    sym.line    = -1;
    sym.label   = false;
    sym.forward = false;
    sym.defined = true;
    m_symbols.push_back(sym);
  }

  if (m_imageEnd > m_imageStart)
    memset(m_image + m_imageStart, 0, m_imageEnd - m_imageStart);
  m_imageStart = MemorySize;
  m_imageEnd   = 0;
  m_errors = 0;

  // the size of an instruction doesn't depend on the value of the symbols defined after it (Value::forward), so two passes
  // are enough for the labels, more for the EQUs that use the next ones
  m_final = false;
  for (int i = 0; i < 6; ++i) {
    m_changed = false;
    pass(getLine, context, lines);
    if (!m_changed)
      break;
  }
  m_final = true;
  pass(getLine, context, lines);
  return m_errors;
}


void Assembler::pass(GetLine getLine, void * context, int lines)
{
  m_pc       = cpuInfo(m_cpu).org;
  m_entry    = m_pc;
  m_entrySet = false;
  m_ended    = false;
  m_scope[0] = 0;
  m_codeSize = 0;
  for (auto & s : m_symbols)
    s.defined = s.line < 0;

  bool first = true;
  for (m_line = 0; m_line < lines; ++m_line) {
    int length;
    char const * text = getLine(context, m_line, &length);
    m_start = m_pc;
    m_error = nullptr;
    auto & l = m_lines[m_line];
    l.code = false;
    if (!m_ended)
      assembleLine(text, length);
    int size = m_pc - m_start;
    if (size < 0 || m_pc > MemorySize) {
      error("The program goes over the 64 KB of memory");
      m_pc = m_start;
      size = 0;
    }
    l.address = m_start;
    l.length  = size;
    if (l.code && first) {
      first = false;
      if (!m_entrySet)
        m_entry = m_start;
    }
    if (m_final) {
      l.error = m_error;
      if (m_error)
        ++m_errors;
    }
    m_codeSize += size;
  }
}


int Assembler::firstError() const
{
  for (int i = 0; i < linesCount(); ++i)
    if (m_lines[i].error)
      return i;
  return -1;
}


int Assembler::lineAt(uint32_t address) const
{
  for (int i = 0, n = linesCount(); i < n; ++i)
    if (m_lines[i].code && m_lines[i].address == address && m_lines[i].length)
      return i;
  return -1;
}


Assembler::Symbol const * Assembler::labelAt(uint32_t address) const
{
  for (auto const & s : m_symbols)
    if (s.label && (uint32_t) s.value == address)
      return &s;
  return nullptr;
}


void Assembler::assembleLine(char const * text, int length)
{
  length = commentStart(m_cpu, text, length);
  Str const line = { text, length };
  Parts const p = splitLine(m_cpu, text, length);

  Str const label = line.sub(p.label, p.labelLen);
  Str const op    = line.sub(p.op, p.opLen);
  Str const args  = line.sub(p.args);

  if (label.n) {
    if (p.assign || findDirective(op.s, op.n) == DirEqu) {
      defineSymbol(label, eval(args), false);
      return;
    }
    // ORG: the label is the new address
    if (findDirective(op.s, op.n) == DirOrg) {
      directive(op, args);
      defineSymbol(label, { m_pc, true, false }, true);
      return;
    }
    defineSymbol(label, { m_pc, true, false }, true);
  }
  if (!op.n)
    return;

  if (directive(op, args))
    return;

  // size of the 68000 operands: MOVE.L
  char size = 0;
  int  nameLen = op.n;
  if (m_cpu == CPUType::MC68000)
    for (int i = 0; i < op.n; ++i)
      if (op.s[i] == '.') {
        nameLen = i;
        size = i + 2 == op.n ? op.s[i + 1] & 0xDF : '?';
        break;
      }

  auto ins = findInstruction(m_cpu, op.s, nameLen);
  if (!ins) {
    if (m_cpu == CPUType::MOS6502 && findInstruction(CPUType::MOS65C02, op.s, op.n))
      error("This instruction needs a 65C02");
    else if (m_cpu == CPUType::I8086 && findInstruction(CPUType::I80286, op.s, op.n))
      error("This instruction needs an 80286");
    else
      error("Unknown instruction");
    return;
  }
  m_lines[m_line].code = true;

  if (m_cpu == CPUType::MOS6502 || m_cpu == CPUType::MOS65C02) {
    asm6502(*ins, args);
    return;
  }
  if (m_cpu == CPUType::I8086 || m_cpu == CPUType::I80286) {
    asm8086(*ins, args);
    return;
  }

  Str operands[MaxOperands];
  int count = split(args, operands, MaxOperands);
  if (count < 0) {
    error("Too many operands");
    return;
  }
  if (m_cpu == CPUType::I8080)
    asm8080(*ins, operands, count);
  else if (m_cpu == CPUType::Z80)
    asmZ80(*ins, operands, count);
  else {
    if (m_pc & 1)
      error("Instruction at an odd address: use EVEN before it");
    asm68000(*ins, size, operands, count);
  }
}


Instruction const * Assembler::lineInstruction(CPUType cpu, char const * text, int length)
{
  length = commentStart(cpu, text, length);
  Parts const p = splitLine(cpu, text, length);
  int n = 0;
  while (n < p.opLen && text[p.op + n] != '.')
    ++n;
  return p.assign ? nullptr : findInstruction(cpu, text + p.op, n);
}


bool Assembler::programCPU(char const * text, CPUType * cpu)
{
  for (int line = 0; line < 20 && *text; ++line) {
    int n = strcspn(text, "\r\n");
    int i = 0;
    while (i < n && text[i] == ' ')
      ++i;
    int e = i;
    while (e < n && text[e] != ' ')
      ++e;
    if (findDirective(text + i, e - i) == DirCPU) {
      while (e < n && text[e] == ' ')
        ++e;
      for (int c = 0; c < CPUTypesCount; ++c) {
        int const len = strlen(cpuInfo((CPUType) c).id);
        if (n - e >= len && strncasecmp(text + e, cpuInfo((CPUType) c).id, len) == 0 && (n - e == len || !isNameChar(text[e + len]))) {
          *cpu = (CPUType) c;
          return true;
        }
      }
      return false;
    }
    text += n;
    while (*text == '\r' || *text == '\n')
      ++text;
  }
  return false;
}


////////////////////////////////////////////////////////////////////////////////////
// symbols


// adds the last label to the local names (.name). Returns the length, 0 = too long
int Assembler::fullName(Str const & name, char * buffer, int size)
{
  int n = name.s[0] == '.' ? strlen(m_scope) : 0;
  if (n + name.n >= size)
    return 0;
  memcpy(buffer, m_scope, n);
  memcpy(buffer + n, name.s, name.n);
  buffer[n + name.n] = 0;
  return n + name.n;
}


Assembler::Symbol * Assembler::findSymbol(char const * name, int length)
{
  char const c = name[0] & 0xDF;
  for (auto & s : m_symbols)
    if ((s.name[0] & 0xDF) == c && strncasecmp(s.name, name, length) == 0 && s.name[length] == 0)
      return &s;
  return nullptr;
}


void Assembler::defineSymbol(Str const & name, Value const & value, bool label)
{
  bool valid = isNameStart(name.s[0]) && !(name.n == 1 && !isAlpha(name.s[0]));
  for (int i = 1; i < name.n; ++i)
    valid = valid && isNameChar(name.s[i]);
  if (!valid) {
    error(isDigit(name.s[0]) ? "A name can't start with a digit" : "Wrong character in the name");
    return;
  }
  if (isRegister(m_cpu, name)) {
    error("This name is a register");
    return;
  }
  char full[sizeof(Symbol::name)];
  int n = fullName(name, full, sizeof(full));
  if (!n) {
    error("Name too long");
    return;
  }
  if (label && name.s[0] != '.')
    strcpy(m_scope, full);

  auto s = findSymbol(full, n);
  if (!s) {
    Symbol sym;
    strcpy(sym.name, full);
    sym.value   = value.v;
    sym.line    = m_line;
    sym.label   = label;
    sym.forward = value.forward;
    sym.defined = true;
    m_symbols.push_back(sym);
    m_changed = true;
    return;
  }
  if (s->line < 0) {
    error("This name is already used by the simulator");
    return;
  }
  if (s->line != m_line) {
    error("Name already defined in another line");
    return;
  }
  s->defined = true;
  if (s->value != value.v || s->forward != value.forward) {
    s->value   = value.v;
    s->forward = value.forward;
    m_changed  = true;
  }
}


bool Assembler::isRegister(CPUType cpu, Str const & name)
{
  static char const * const Names[CPUTypesCount] = {
    "A X Y ", "A X Y ", "A B C D E H L M SP PSW ",
    "A B C D E H L I R AF BC DE HL IX IY SP IXH IXL IYH IYL NZ Z NC PO PE P ",
    "AL AH BL BH CL CH DL DH AX BX CX DX SI DI BP SP CS DS ES SS ", "AL AH BL BH CL CH DL DH AX BX CX DX SI DI BP SP CS DS ES SS ",
    "D0 D1 D2 D3 D4 D5 D6 D7 A0 A1 A2 A3 A4 A5 A6 A7 SP PC SR CCR USP ",
  };
  if (name.n > 3)
    return false;
  for (char const * p = Names[(int) cpu]; *p; ) {
    int n = strchr(p, ' ') - p;
    if (n == name.n && strncasecmp(p, name.s, n) == 0)
      return true;
    p += n + 1;
  }
  return false;
}


////////////////////////////////////////////////////////////////////////////////////
// expressions


Assembler::Value Assembler::eval(Str const & text)
{
  if (text.empty()) {
    error("Operand missing");
    return { 0, false, false };
  }
  char const * p = text.s;
  // <expression, >expression: low and high byte of the whole expression
  char const part = *p == '<' || *p == '>' ? *p++ : 0;
  Value v = expression(p, text.s + text.n, 0);
  if (part)
    v.v = (part == '<' ? v.v : v.v >> 8) & 0xFF;
  while (p < text.s + text.n && *p == ' ')
    ++p;
  if (p < text.s + text.n)
    error("Wrong operand");
  return v;
}


// I/O port: the names of the devices are memory addresses, the port is the low byte
Assembler::Value Assembler::evalPort(Str const & text)
{
  Value v = eval(text);
  if (v.v >= DeviceCONOUT && v.v < DeviceCONOUT + DevicesCount)
    v.v &= 0xFF;
  return v;
}


Assembler::Value Assembler::expression(char const * & p, char const * end, int level)
{
  // levels: 0 | ^, 1 &, 2 << >>, 3 + -, 4 * / %
  if (level == 5)
    return primary(p, end);
  Value a = expression(p, end, level + 1);
  while (true) {
    while (p < end && *p == ' ')
      ++p;
    if (p == end)
      return a;
    char const op   = *p;
    char const next = p + 1 < end ? p[1] : 0;
    bool ok;
    switch (level) {
      case 0:  ok = op == '|' || op == '^'; break;
      case 1:  ok = op == '&'; break;
      case 2:  ok = (op == '<' && next == '<') || (op == '>' && next == '>'); break;
      case 3:  ok = op == '+' || op == '-'; break;
      default: ok = op == '*' || op == '/' || op == '%'; break;
    }
    if (!ok)
      return a;
    p += level == 2 ? 2 : 1;
    Value b = expression(p, end, level + 1);
    uint32_t const x = a.v, y = b.v;
    switch (op) {
      case '|': a.v = x | y; break;
      case '^': a.v = x ^ y; break;
      case '&': a.v = x & y; break;
      case '<': a.v = y < 32 ? x << y : 0; break;
      case '>': a.v = y < 32 ? x >> y : 0; break;
      case '+': a.v = x + y; break;
      case '-': a.v = x - y; break;
      case '*': a.v = x * y; break;
      default:
        if (y == 0) {
          if (b.known)
            error("Division by zero");
          a.v = 0;
        } else if (b.v == -1)
          a.v = op == '/' ? 0 - x : 0;
        else
          a.v = op == '/' ? a.v / b.v : a.v % b.v;
        break;
    }
    a.known   = a.known && b.known;
    a.forward = a.forward || b.forward;
  }
}


Assembler::Value Assembler::primary(char const * & p, char const * end)
{
  while (p < end && *p == ' ')
    ++p;
  Value v = { 0, true, false };
  if (p == end) {
    error("Operand missing");
    return v;
  }
  char const c = *p;

  switch (c) {
    case '(':
      ++p;
      v = expression(p, end, 0);
      while (p < end && *p == ' ')
        ++p;
      if (p < end && *p == ')')
        ++p;
      else
        error("\")\" missing");
      return v;
    case '-': ++p; v = primary(p, end); v.v = 0u - (uint32_t) v.v; return v;
    case '~': ++p; v = primary(p, end); v.v = ~v.v; return v;
    case '+': ++p; return primary(p, end);
    case '<': ++p; v = primary(p, end); v.v &= 0xFF; return v;
    case '>': ++p; v = primary(p, end); v.v = (v.v >> 8) & 0xFF; return v;
    case '\'':
    case '"':
      if (p + 2 < end && p[2] == c) {
        v.v = (uint8_t) p[1];
        p += 3;
      } else {
        error("A character is written 'A'");
        p = end;
      }
      return v;
    case '*':
      ++p;
      v.v = m_start;
      return v;
    case '%':
      ++p;
      if (p == end || (*p != '0' && *p != '1'))
        error("Wrong binary number");
      while (p < end && (*p == '0' || *p == '1'))
        v.v = v.v << 1 | (*p++ - '0');
      if (p < end && isNameChar(*p))
        error("Wrong binary number");
      return v;
    case '$':
      ++p;
      if (p == end || hexDigit(*p) < 0) {
        v.v = m_start;
        return v;
      }
      while (p < end && hexDigit(*p) >= 0)
        v.v = (uint32_t) v.v << 4 | hexDigit(*p++);
      if (p < end && isNameChar(*p))
        error("Wrong hexadecimal number");
      return v;
    default:
      break;
  }

  char const * start = p;
  if (isDigit(c)) {
    while (p < end && isNameChar(*p))
      ++p;
    int n = p - start;
    int base = 10;
    char const last = start[n - 1] & 0xDF;
    if (n > 2 && start[0] == '0' && (start[1] & 0xDF) == 'X') {
      base = 16;
      start += 2;
      n -= 2;
    } else if (last == 'H') {
      base = 16;
      --n;
    } else if (n > 2 && start[0] == '0' && (start[1] & 0xDF) == 'B') {
      base = 2;
      start += 2;
      n -= 2;
    } else if (last == 'B') {
      base = 2;
      --n;
    } else if (last == 'D')
      --n;
    for (int i = 0; i < n; ++i) {
      int d = hexDigit(start[i]);
      if (d < 0 || d >= base) {
        error(base == 16 ? "Wrong hexadecimal number" : (base == 2 ? "Wrong binary number" : "Wrong number (hexadecimal: $1F or 1Fh)"));
        break;
      }
      v.v = (uint32_t) v.v * base + d;
    }
    return v;
  }

  if (isNameStart(c)) {
    ++p;
    while (p < end && isNameChar(*p))
      ++p;
    Str const name = { start, (int) (p - start) };
    if (name.is("LOW") || name.is("HIGH")) {
      v = primary(p, end);
      v.v = (name.n == 3 ? v.v : v.v >> 8) & 0xFF;
      return v;
    }
    if (name.is("OFFSET"))
      return primary(p, end);
    if (isRegister(m_cpu, name)) {
      error("A register can't be used here");
      return v;
    }
    char full[sizeof(Symbol::name)];
    int n = fullName(name, full, sizeof(full));
    auto s = n ? findSymbol(full, n) : nullptr;
    if (!s) {
      error(isHexNumber(name.s, name.n) ? "Unknown name. A number must start with a digit: 0A5h" : "Unknown name");
      return { 0, false, true };
    }
    return { s->value, true, s->forward || !s->defined };
  }

  error("Wrong operand");
  p = end;
  return v;
}


////////////////////////////////////////////////////////////////////////////////////
// output


void Assembler::emit(int value)
{
  if (m_final && m_pc < MemorySize) {
    m_image[m_pc] = value;
    m_imageStart  = std::min<int>(m_imageStart, m_pc);
    m_imageEnd    = std::max<int>(m_imageEnd, m_pc + 1);
  }
  ++m_pc;
}


void Assembler::emit16(int value)
{
  bool const big = cpuInfo(m_cpu).bigEndian;
  emit(big ? value >> 8 : value);
  emit(big ? value : value >> 8);
}


void Assembler::emit8(Value const & v)
{
  if (v.v < -128 || v.v > 255)
    error("The value doesn't fit in 8 bits");
  emit(v.v);
}


void Assembler::emitWord(Value const & v)
{
  if (v.v < -32768 || v.v > 65535)
    error("The value doesn't fit in 16 bits");
  emit16(v.v);
}


void Assembler::emitRelative(Value const & v)
{
  int const d = v.v - (m_pc + 1);
  if (v.known && (d < -128 || d > 127))
    error("Too far: the destination must be within -128..+127 bytes");
  emit(d);
}


// splits the operands at the commas outside quotes and parentheses. -1 = too many
int Assembler::split(Str const & args, Str * operands, int maxOperands)
{
  if (args.empty())
    return 0;
  int count = 0, depth = 0, start = 0;
  char quote = 0;
  for (int i = 0; i <= args.n; ++i) {
    char const c = i < args.n ? args.s[i] : ',';
    if (i < args.n) {
      if (quote) {
        if (c == quote)
          quote = 0;
        continue;
      }
      if (c == '"' || (c == '\'' && !(i > 0 && isNameChar(args.s[i - 1])))) {
        quote = c;
        continue;
      }
      if (c == '(' || c == '[')
        ++depth;
      else if (c == ')' || c == ']')
        --depth;
      if (c != ',' || depth > 0)
        continue;
    }
    if (count == maxOperands)
      return -1;
    operands[count++] = args.sub(start, i - start);
    start = i + 1;
  }
  return count;
}


////////////////////////////////////////////////////////////////////////////////////
// directives


void Assembler::data(int size, Str const & args)
{
  if (args.empty()) {
    error("Value missing");
    return;
  }
  if (size > 1 && m_cpu == CPUType::MC68000 && (m_pc & 1))
    error("Words at an odd address: use EVEN before them");
  // operands one by one: there is no limit
  int start = 0, depth = 0;
  char quote = 0;
  for (int i = 0; i <= args.n; ++i) {
    char const c = i < args.n ? args.s[i] : 0;
    if (i < args.n) {
      if (quote) {
        if (c == quote)
          quote = 0;
        continue;
      }
      if (c == '"' || c == '\'') {
        quote = c;
        continue;
      }
      depth += (c == '(') - (c == ')');
      if (c != ',' || depth > 0)
        continue;
    }
    Str const item = args.sub(start, i - start);
    start = i + 1;
    if (size == 1 && item.n >= 2 && (item.s[0] == '"' || item.s[0] == '\'') && item.s[item.n - 1] == item.s[0] &&
        memchr(item.s + 1, item.s[0], item.n - 2) == nullptr) {
      for (int k = 1; k < item.n - 1; ++k)
        emit(item.s[k]);
      continue;
    }
    if (quote) {
      error("Quote missing at the end of the text");
      return;
    }
    Value v = eval(item);
    if (size == 1)
      emit8(v);
    else if (size == 2)
      emitWord(v);
    else if (cpuInfo(m_cpu).bigEndian)
      emit32(v.v);
    else {
      emit16(v.v);
      emit16(v.v >> 16);
    }
  }
}


bool Assembler::directive(Str const & name, Str const & args)
{
  Directive const d = findDirective(name.s, name.n);
  switch (d) {
    case DirNone:
      return false;

    case DirOrg:
    {
      Value v = eval(args);
      if (v.forward || !v.known)
        error("ORG needs a value already defined");
      else if (v.v < 0 || v.v >= MemorySize)
        error("The address must be in the 64 KB of memory");
      else
        m_pc = m_start = v.v;
      break;
    }

    case DirEqu:
      error("Name missing before EQU");
      break;

    case DirByte: data(1, args); break;
    case DirWord: data(2, args); break;
    case DirLong: data(4, args); break;

    case DirStringZ:
      data(1, args);
      emit(0);
      break;

    case DirSpace:
    case DirSpace2:
    case DirSpace4:
    {
      Str op[2];
      int n = split(args, op, 2);
      if (n < 1) {
        error("Number of bytes missing");
        break;
      }
      Value v = eval(op[0]);
      Value fill = { 0, true, false };
      if (n == 2)
        fill = eval(op[1]);
      int const size = d == DirSpace ? 1 : (d == DirSpace2 ? 2 : 4);
      if (v.forward || !v.known)
        error("The size needs a value already defined");
      else if (v.v < 0 || v.v > MemorySize || m_pc + v.v * size > MemorySize)
        error("The program goes over the 64 KB of memory");
      else
        for (int i = 0; i < v.v * size; ++i)
          emit(fill.v);
      break;
    }

    case DirEven:
      if (m_pc & 1)
        emit(0);
      break;

    case DirAlign:
    {
      Value v = eval(args);
      if (!v.known || v.forward || v.v < 1 || v.v > 4096)
        error("ALIGN needs a value from 1 to 4096");
      else
        while (m_pc % v.v)
          emit(0);
      break;
    }

    case DirCPU:
      if (!args.is(cpuInfo(m_cpu).id))
        error("The program is for another CPU: change it in the toolbar");
      break;

    case DirEnd:
      if (args.n) {
        m_entry    = eval(args).v;
        m_entrySet = true;
      }
      m_ended = true;
      break;
  }
  return true;
}


////////////////////////////////////////////////////////////////////////////////////
// syntax coloring


void Assembler::highlight(CPUType cpu, char const * s, int length, uint8_t * classes)
{
  int const n = commentStart(cpu, s, length);
  memset(classes + n, ClassComment, length - n);
  Parts const p = splitLine(cpu, s, n);
  memset(classes, ClassText, n);
  if (p.labelLen)
    memset(classes + p.label, ClassOperator, p.labelLen);
  if (p.opLen) {
    int k = 0;
    while (k < p.opLen && s[p.op + k] != '.')
      ++k;
    int cls = findDirective(s + p.op, p.opLen) != DirNone ? ClassDirective : (findInstruction(cpu, s + p.op, k) ? ClassKeyword : ClassText);
    memset(classes + p.op, cls, p.opLen);
  }

  for (int i = p.args; i < n; ) {
    char const c = s[i];
    int e = i + 1;
    int cls = ClassText;
    if (c == '"' || (c == '\'' && !(i > 0 && isNameChar(s[i - 1])))) {
      while (e < n && s[e] != c)
        ++e;
      if (e < n)
        ++e;
      cls = ClassString;
    } else if (isDigit(c) || (c == '$' && e < n && hexDigit(s[e]) >= 0) || (c == '%' && e < n && (s[e] == '0' || s[e] == '1'))) {
      while (e < n && isNameChar(s[e]))
        ++e;
      cls = ClassNumber;
    } else if (isNameStart(c)) {
      while (e < n && isNameChar(s[e]))
        ++e;
      if (e - i <= 4) {
        if (isRegister(cpu, { s + i, e - i }))
          cls = ClassRegister;
      }
      // REP MOVSB
      if (cls == ClassText && i == p.args && (cpu == CPUType::I8086 || cpu == CPUType::I80286) && findInstruction(cpu, s + i, e - i))
        cls = ClassKeyword;
    }
    memset(classes + i, cls, e - i);
    i = e;
  }
}
