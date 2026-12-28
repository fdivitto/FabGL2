/*
 * CPU Simulator: assembler of the supported CPUs
 *
 * The whole program is assembled again at every change of the text (some milliseconds): the editor shows the address, the
 * machine code and the error of each line while the program is written.
 */

#pragma once


#include <stdint.h>
#include <vector>

#include "bigmem.h"


enum class CPUType : uint8_t {
  MOS6502,
  MOS65C02,
  I8080,
  Z80,
  I8086,
  I80286,
  MC68000,
};

constexpr int CPUTypesCount = 7;


struct CPUInfo {
  char const * name;      // shown to the user
  char const * id;        // argument of the CPU directive, folder of the examples
  uint16_t     org;       // default start address of the programs
  bool         bigEndian;
  char const * hexPrefix; // notation of the hexadecimal numbers
  char const * hexSuffix;
};

CPUInfo const & cpuInfo(CPUType cpu);


// An instruction: help for the user (flags, text) and how to assemble it (kind, code: see assembler.cpp)
struct Instruction {
  char const * name;
  char const * flags;     // flags changed
  char const * text;      // what it does
  uint8_t      kind = 0;
  uint16_t     code = 0;
};

int instructionsCount(CPUType cpu);
Instruction const & instruction(CPUType cpu, int index);
Instruction const * findInstruction(CPUType cpu, char const * name, int length);   // nullptr = unknown


// Memory map of the simulated computer (the same for every CPU). The devices are also I/O ports: port = low byte
constexpr int ScreenAddress  = 0xE000;    // 32 x 32 pixels, a byte each (color 0..15)
constexpr int ScreenSize     = 32;
constexpr int StackTop       = 0xE000;    // the stack grows down from here (6502: page 1)
constexpr int DeviceCONOUT   = 0xF000;    // W: writes a character
constexpr int DeviceKEY      = 0xF001;    // R: last key pressed (0 = none), W: 0 = ready for the next key
constexpr int DeviceRND      = 0xF002;    // R: random number
constexpr int DeviceLEDS     = 0xF003;    // W: 8 leds
constexpr int DeviceTICKS    = 0xF004;    // R: increases 50 times per second
constexpr int DeviceTIMER    = 0xF005;    // W: period of the timer interrupt in 1/50 s (0 = off)
constexpr int DevicesCount   = 6;
constexpr int ExitAddress    = 0xFFF0;    // return address of the program: RET / RTS ends it


enum { ClassText, ClassKeyword, ClassDirective, ClassNumber, ClassString, ClassComment, ClassOperator, ClassRegister };


class Assembler {

public:

  static constexpr int MemorySize = 65536;

  // An assembled line
  struct Line {
    uint16_t     address;
    uint16_t     length;     // bytes of machine code or data
    bool         code;       // it is an instruction
    char const * error;      // nullptr = no error
  };

  struct Symbol {
    char     name[28];
    int32_t  value;
    int      line;           // where it is defined, -1 = predefined
    bool     label;          // false = EQU
    bool     forward;        // EQU that uses symbols defined later
    bool     defined;        // in the current pass
  };

  typedef char const * (*GetLine)(void * context, int index, int * length);

  Assembler();
  ~Assembler();

  bool begin();              // allocates the memory image

  void setCPU(CPUType value)               { m_cpu = value; }
  CPUType CPU() const                      { return m_cpu; }

  // assembles the program, returns the number of lines with an error
  int assemble(GetLine getLine, void * context, int lines);

  int linesCount() const                   { return (int) m_lines.size(); }
  Line const & line(int index) const       { return m_lines[index]; }
  int errors() const                       { return m_errors; }
  int firstError() const;                  // line, -1 = none
  int codeSize() const                     { return m_codeSize; }

  // line of the instruction at an address, -1 = none
  int lineAt(uint32_t address) const;

  uint16_t entry() const                   { return m_entry; }        // first instruction, or the operand of END
  uint8_t const * image() const            { return m_image; }        // 64 KB
  int  imageStart() const                  { return m_imageStart; }   // bytes written by the program: imageStart()..imageEnd() - 1,
  int  imageEnd() const                    { return m_imageEnd; }     // the others are 0

  BigVector<Symbol> const & symbols() const { return m_symbols; }
  Symbol const * labelAt(uint32_t address) const;                     // nullptr = none

  // finds the instruction of a line (label, comment and operands skipped), nullptr = none
  static Instruction const * lineInstruction(CPUType cpu, char const * text, int length);

  // CPU directive in the first lines of a program, false = none
  static bool programCPU(char const * text, CPUType * cpu);

  // syntax coloring (uiCodeEditor::onHighlight)
  static void highlight(CPUType cpu, char const * text, int length, uint8_t * classes);

private:

  struct Value {
    int32_t v;
    bool    known;
    bool    forward;         // uses a symbol defined in one of the next lines: the long form of the instruction is used
  };

  // text without spaces at the ends
  struct Str {
    char const * s;
    int          n;
    bool is(char const * name) const;                 // case insensitive
    bool empty() const                     { return n == 0; }
    char at(int i) const                   { return i < n ? s[i] : 0; }
    Str  sub(int start, int count = 1 << 20) const;   // trimmed
  };

  static constexpr int MaxOperands = 4;

  struct Operand86;
  struct Operand68;

  void pass(GetLine getLine, void * context, int lines);
  void assembleLine(char const * text, int length);
  bool directive(Str const & name, Str const & args);
  void data(int size, Str const & args);
  void defineSymbol(Str const & name, Value const & value, bool label);
  Symbol * findSymbol(char const * name, int length);
  int  fullName(Str const & name, char * buffer, int size);
  static bool isRegister(CPUType cpu, Str const & name);
  int  split(Str const & args, Str * operands, int maxOperands);

  void error(char const * message)         { if (!m_error) m_error = message; }
  void emit(int value);
  void emit16(int value);                             // byte order of the CPU
  void emit32(int32_t value)               { emit16(value >> 16); emit16(value); }     // only big endian
  void emit8(Value const & v);
  void emitWord(Value const & v);
  void emitRelative(Value const & v);                 // 8 bit displacement from the next byte

  Value eval(Str const & text);
  Value evalPort(Str const & text);
  Value expression(char const * & p, char const * end, int level);
  Value primary(char const * & p, char const * end);

  void asm6502(Instruction const & ins, Str const & args);

  void asm8080(Instruction const & ins, Str * op, int count);
  int  reg8080(Str const & op, char const * names);

  void asmZ80(Instruction const & ins, Str * op, int count);
  bool z80Reg8(Str const & op, int * code, int * prefix, Value * disp, bool * indexed);
  int  z80Reg16(Str const & op, bool withAF, int * prefix);
  void z80Prefix(int prefix)               { if (prefix) emit(prefix); }
  int  z80Indirect(Str const & op);

  void asm8086(Instruction const & ins, Str const & args);
  bool parse86(Str text, Operand86 * o);
  void modRM(int reg, Operand86 const & o);
  void segment86(Operand86 const & o);
  int  size86(Operand86 const & a, Operand86 const * b = nullptr);

  void asm68000(Instruction const & ins, char size, Str * op, int count);
  bool parse68(Str text, Operand68 * o);
  int  ea68(Operand68 const & o);
  void ext68(Operand68 const & o, int size);
  int  regList68(Str const & text, bool * ok);

  CPUType             m_cpu;
  uint8_t *           m_image;
  int                 m_imageStart;
  int                 m_imageEnd;
  BigVector<Line>     m_lines;
  BigVector<Symbol>   m_symbols;
  int                 m_errors;
  int                 m_codeSize;
  uint16_t            m_entry;
  bool                m_entrySet;    // by END

  // current line
  bool                m_final;       // last pass: errors are reported, the machine code is stored
  bool                m_changed;     // a symbol has a new value
  int                 m_line;
  int32_t             m_pc;          // address of the next byte
  int32_t             m_start;       // address of the line
  bool                m_ended;       // END found
  char const *        m_error;
  char                m_scope[28];   // last label, for the local ones (.name)
};
