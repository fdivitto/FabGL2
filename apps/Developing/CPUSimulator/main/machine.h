/*
 * CPU Simulator: the simulated computer
 *
 * One of the CPUs of FabGL, 64 KB of memory (1 MB for the x86 CPUs) and some simple devices mapped at F000h
 * (see the memory map in assembler.h). No task and no user interface here: the application calls run() and step().
 */


#pragma once


#include <stdint.h>

#include <deque>
#include <string>
#include <vector>

#include "emudevs/MOS65C02.h"
#include "emudevs/i8080.h"
#include "emudevs/Z80.h"
#include "emudevs/i8086.h"
#include "emudevs/i80286.h"
#include "emudevs/MC68000.h"

#include "bigmem.h"
#include "assembler.h"


enum class RegisterKind : uint8_t { General, PC, SP, Flags, Segment, Other };

struct RegisterInfo {
  char const * name;
  uint8_t      bits;
  RegisterKind kind;
  bool         readOnly;
};

struct FlagInfo {
  char         letter;
  uint8_t      bit;
  char const * name;
};


enum class StopReason : uint8_t {
  None,         // it can go on
  Breakpoint,
  Reached,      // end of step over, step out, run to cursor
  Finished,     // the program returned to the system
  Halted,       // CPU halted, no interrupt can wake it up
  Fault,        // see message()
};


class Machine {

public:

  static constexpr int MaxRegisters = 20;
  static constexpr int MaxHistory   = 1000;

  struct Change {
    uint32_t address;
    uint8_t  oldValue;
  };

  Machine();
  ~Machine();

  // allocates the memory, false = not enough
  bool begin();

  void setCPU(CPUType value);
  CPUType CPU() const                       { return m_cpu; }

  // clears the memory, copies the program and resets the CPU
  void reset(Assembler const & program);

  // the program was edited: copies only the bytes that are different from the loaded ones
  void update(Assembler const & program);

  // registers
  static int registersCount(CPUType cpu);
  static RegisterInfo const & registerInfo(CPUType cpu, int index);
  static int registerIndex(CPUType cpu, RegisterKind kind);
  static int flagsCount(CPUType cpu);
  static FlagInfo const & flagInfo(CPUType cpu, int index);
  void getRegisters(uint32_t * values);
  void setRegister(int index, uint32_t value);
  uint32_t programCounter();                 // physical address
  uint32_t stackPointer();                   // physical address of the last value pushed

  // memory
  uint32_t memorySize() const               { return isX86() ? 1024 * 1024 : 65536; }
  uint8_t const * memory() const            { return m_mem; }
  void poke(uint32_t address, uint8_t value);

  // runs up to a number of instructions or clock cycles. Not None = stopped
  StopReason run(int instructions, uint32_t cycles);

  // executes an instruction and stores what changed: stepBack() undoes it
  StopReason step();
  bool stepBack();
  int  historySize() const                  { return (int) m_history.size(); }

  // stores the state before run() and what changed after it: stepBack() returns there
  void beginRun();
  void endRun();

  // what the last step or run changed
  BigVector<Change> const & changes() const { return m_changes; }
  uint32_t const * previousRegisters() const  { return m_previous; }

  // conditions that stop run() (once)
  bool setStepOver();                        // false = the instruction is not a call: step() is enough
  void setStepOut();
  void setRunTo(uint32_t address)           { m_until = address; m_untilSP = 0; }
  void clearConditions()                    { m_until = -1; m_stepOut = false; }

  bool breakpoint(uint32_t address) const   { return address < 65536 && (m_breakpoints[address >> 3] >> (address & 7)) & 1; }
  void setBreakpoint(uint32_t address, bool value);
  void clearBreakpoints();

  bool waiting()  const                     { return m_halted; }     // halted until the next interrupt
  char const * message() const              { return m_message; }    // after Fault and Halted

  uint64_t instructions() const             { return m_instructions; }
  uint64_t cycles() const                   { return m_cycles; }
  uint32_t clock() const;                    // Hz

  // devices
  void pressKey(uint8_t value);
  std::string const & console() const       { return m_console; }
  uint32_t consoleVersion() const           { return m_consoleVersion; }
  int consoleAdded() const                  { return m_history.empty() ? 0 : (int) m_console.size() - (int) m_history.back().consoleLength; }   // characters written by the last step or run
  void clearConsole()                       { m_console.clear(); ++m_consoleVersion; }

  // addresses of the last instructions executed: 0 = the last one
  static constexpr int TraceSize = 256;
  int  traceCount() const                   { return m_traceCount < TraceSize ? m_traceCount : TraceSize; }
  uint32_t trace(int index) const           { return m_trace[(m_traceCount - 1 - index) & (TraceSize - 1)]; }

private:

  struct Undo {
    uint32_t            registers[MaxRegisters];
    uint64_t            instructions;
    uint64_t            cycles;
    uint32_t            consoleLength;
    uint32_t            traceCount;
    uint32_t            nextTick;
    bool                halted;
    BigVector<Change> changes;
  };

  bool isX86() const                        { return m_cpu == CPUType::I8086 || m_cpu == CPUType::I80286; }
  bool is6502() const                       { return m_cpu == CPUType::MOS6502 || m_cpu == CPUType::MOS65C02; }

  void resetCPU();
  void setRegisters(uint32_t const * values);
  StopReason execute();
  void interruptCPU();
  bool interruptsEnabled();
  void devices();
  void output(uint8_t value);
  StopReason fault(char const * format, ...) __attribute__ ((format (printf, 2, 3)));
  bool isReturn(uint32_t address) const;
  int  callLength(uint32_t address) const;    // 0 = not a call
  void saveState();
  void findChanges();
  void compare(uint32_t start, uint32_t size);

  int      wordAt(uint32_t address) const   { return m_mem[address & 0xFFFF] | m_mem[(address + 1) & 0xFFFF] << 8; }

  // CPU callbacks
  static int  readByte(void * context, int address);
  static void writeByte(void * context, int address, int value);
  static int  readWord(void * context, int address);
  static void writeWord(void * context, int address, int value);
  static int  readIO(void * context, int address);
  static void writeIO(void * context, int address, int value);
  static uint8_t read8x86(void * context, int address);
  static uint16_t read16x86(void * context, int address);
  static void write8x86(void * context, int address, uint8_t value);
  static void write16x86(void * context, int address, uint16_t value);
  static uint8_t readPort(void * context, int address);
  static void writePort(void * context, int address, uint8_t value);
  static bool interrupt86(void * context, int number);
  static uint8_t read8out(void * context, uint32_t address);
  static uint16_t read16out(void * context, uint32_t address);
  static void write8out(void * context, uint32_t address, uint8_t value);
  static void write16out(void * context, uint32_t address, uint16_t value);
  static bool exception68(void * context, int vector);

  CPUType             m_cpu;
  uint8_t *           m_mem;           // one of the next two
  uint8_t *           m_mem86;         // 1 MB, x86
  uint8_t *           m_mem64;         // 64 KB, the other CPUs
  uint8_t *           m_shadow;        // copy of m_mem at the last step, to find the changes
  uint32_t            m_shadowSize;
  uint8_t *           m_image;         // program loaded, 64 KB
  int                 m_imageStart;    // part used, see Assembler
  int                 m_imageEnd;
  uint8_t *           m_covered;       // bitmap: addresses of the program
  uint8_t *           m_breakpoints;   // bitmap

  fabgl::MOS65C02 *   m_6502;
  fabgl::i8080 *      m_8080;
  fabgl::Z80 *        m_Z80;
  fabgl::MC68000 *    m_68000;

  uint64_t            m_instructions;
  uint64_t            m_cycles;
  uint32_t            m_ticks;         // 1/50 s of simulated time
  uint32_t            m_nextTick;      // low 32 bits of m_cycles at the next tick
  int                 m_timer;         // ticks to the next interrupt
  bool                m_irq;           // timer interrupt request
  bool                m_halted;
  bool                m_enableDelay;   // EI just executed (8080, Z80)
  uint32_t            m_random;

  int64_t             m_until;         // -1 = none
  uint32_t            m_untilSP;       // only with the stack pointer at least here
  bool                m_stepOut;
  uint32_t            m_stepOutSP;

  char                m_message[96];
  bool                m_faulted;

  uint8_t             m_keys[16];
  int                 m_keysCount;

  std::string         m_console;
  uint8_t             m_lastChar;
  uint32_t            m_consoleVersion;

  uint32_t            m_trace[TraceSize];
  uint32_t            m_traceCount;

  std::deque<Undo, BigAllocator<Undo>>    m_history;
  BigVector<Change> m_changes;
  uint32_t            m_previous[MaxRegisters];
};
