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


#pragma once


/**
 * @file
 *
 * @brief This file contains the fabgl::MC68000 definition.
 */


#include <stdint.h>
#include <setjmp.h>



namespace fabgl {


/**
 * @brief Motorola 68000 CPU emulator
 *
 * Complete 68000 instruction set, supervisor/user modes, exceptions (address error, bus error, illegal, privilege, trace,
 * line A, line F, TRAP, TRAPV, CHK, zero divide), autovectored and vectored interrupts.
 *
 * The 24 bit address space is divided into 256 pages of 64 KB. A page can point directly to memory (big endian, as
 * the 68000 sees it), for reads and/or writes; accesses to the other pages go through the read/write callbacks
 * (I/O). Cycles are counted with a simplified model: 4 cycles for each bus access (word) plus the internal cycles of
 * the instructions (multiply, divide, shifts...).
 *
 * MC68000.cpp has the main loop and the fast versions of the common instructions (to be placed in IRAM by the linker
 * fragment of the application), MC68000_rare.cpp the complete instruction set, used for everything else.
 *
 * @ingroup emulation
 */
class MC68000 {

public:

  typedef uint8_t  (*Read8Callback)(void * context, uint32_t address);
  typedef uint16_t (*Read16Callback)(void * context, uint32_t address);
  typedef void     (*Write8Callback)(void * context, uint32_t address, uint8_t value);
  typedef void     (*Write16Callback)(void * context, uint32_t address, uint16_t value);
  typedef void     (*ResetCallback)(void * context);       // RESET instruction
  // return true to handle the exception (vector) here instead of the CPU (ie for debugging). Optional
  typedef bool     (*ExceptionCallback)(void * context, int vector);

  MC68000();

  void setCallbacks(void * context, Read8Callback read8, Read16Callback read16, Write8Callback write8, Write16Callback write16, ResetCallback resetDevices) {
    m_context  = context;
    m_read8    = read8;
    m_read16   = read16;
    m_write8   = write8;
    m_write16  = write16;
    m_resetDev = resetDevices;
  }

  void setExceptionCallback(ExceptionCallback value)    { m_exceptionCB = value; }

  /**
   * @brief Maps a 64 KB page (address bits 16..23) to memory
   *
   * @param page Page index (0..255)
   * @param readPtr Memory for reads (nullptr = read callbacks), at an even address
   * @param writePtr Memory for writes (nullptr = write callbacks), at an even address
   */
  void setPage(int page, uint8_t * readPtr, uint8_t * writePtr) { m_rdPage[page] = readPtr; m_wrPage[page] = writePtr; }

  /** @brief Memory of a page for reads (nullptr = callbacks) */
  uint8_t * readPage(int page)      { return m_rdPage[page]; }

  /** @brief Memory of a page for writes (nullptr = callbacks or read only) */
  uint8_t * writePage(int page)     { return m_wrPage[page]; }

  // loads SSP and PC from the vectors 0 and 4
  void reset();

  /**
   * @brief Executes instructions
   *
   * @param cycles Cycles to run (at least one instruction is executed)
   *
   * @return Cycles actually executed
   */
  int run(int cycles);

  // interrupt priority level (0 = none, 1..7). Level 7 is not maskable (edge triggered)
  void setIPL(int level);

  /**
   * @brief Vectored interrupt acknowledge (devices that supply their vector, like the MFP 68901)
   *
   * Autovectors are used by default. To supply a vector call this from the exception callback when it is called with
   * 24 + level, then return true.
   *
   * @param level Interrupt level (1..7), the new interrupt mask
   * @param vector Exception vector (64..255)
   */
  void interrupt(int level, int vector);

  /**
   * @brief Bus error: nothing answers at the address
   *
   * To be called only from the read/write callbacks, while the CPU is running: it doesn't return
   *
   * @param address Address
   * @param read True if the CPU was reading
   */
  [[noreturn]] void busError(uint32_t address, bool read);

  /**
   * @brief Makes run() return after the current instruction (ie a callback changed the time of the next event)
   */
  void endRun()                     { m_runCycles -= m_cyclesLeft; m_cyclesLeft = 0; }

  // registers
  uint32_t D(int n)                 { return m_D[n]; }
  uint32_t A(int n)                 { return m_A[n]; }
  void setD(int n, uint32_t value)  { m_D[n] = value; }
  void setA(int n, uint32_t value)  { m_A[n] = value; }
  uint32_t PC()                     { return m_PC; }
  void setPC(uint32_t value)        { m_PC = value; }
  uint16_t SR()                     { return getSR(); }
  void setSR(uint16_t value)        { putSR(value); }
  uint32_t USP()                    { return m_S ? m_otherSP : m_A[7]; }
  uint32_t SSP()                    { return m_S ? m_A[7] : m_otherSP; }
  bool stopped()                    { return m_stopped; }

  // total executed cycles (wraps)
  uint32_t cycles()                 { return m_totCycles + (m_runCycles - m_cyclesLeft); }

  // memory access (through the page table and the callbacks), usable outside the CPU
  uint8_t  peek8(uint32_t address);
  uint16_t peek16(uint32_t address);
  uint32_t peek32(uint32_t address)             { return (peek16(address) << 16) | peek16(address + 2); }
  void     poke8(uint32_t address, uint8_t value);
  void     poke16(uint32_t address, uint16_t value);

  // executes one instruction ignoring the cycle budget (for debuggers)
  int step();


private:

  // effective address
  struct EA {
    uint8_t  kind;    // 0 = data register, 1 = address register, 2 = memory, 3 = immediate
    uint8_t  reg;
    uint32_t addr;    // memory address or immediate value
  };

  typedef void (*Handler)(MC68000 * c, uint32_t op);

  static const Handler s_handlers[128];

  void loop();
  void slowStep();
  void updateAttention()  { m_attention = m_IPL > m_IMask || m_NMIPending || m_stopped || m_T; }

  // executes any instruction (MC68000_rare.cpp)
  void execute(uint16_t op);

  uint16_t getSR()  { return (m_T << 15) | (m_S << 13) | (m_IMask << 8) | getCCR(); }
  uint8_t  getCCR() { return (m_X << 4) | ((m_N >> 31) << 3) | ((m_Z == 0) << 2) | ((m_V >> 31) << 1) | (m_C != 0); }
  void     putSR(uint16_t value);
  void     putCCR(uint8_t value);

  void     checkInterrupts();
  void     exception(int vector);
  void     groupZeroException(int vector, uint32_t address, bool read, bool instruction);
  [[noreturn]] void addressError(uint32_t address, bool read, bool instruction);
  void     privilegeViolation();

  // bus access (cycles counted)
  uint8_t  read8(uint32_t a);
  uint16_t read16(uint32_t a);
  uint32_t read32(uint32_t a);
  void     write8(uint32_t a, uint8_t v);
  void     write16(uint32_t a, uint16_t v);
  void     write32(uint32_t a, uint32_t v);

  uint16_t fetch16();
  uint32_t fetch32();

  void     push16(uint16_t v)    { m_A[7] -= 2; write16(m_A[7], v); }
  void     push32(uint32_t v)    { m_A[7] -= 4; write32(m_A[7], v); }
  uint16_t pop16()               { uint16_t r = read16(m_A[7]); m_A[7] += 2; return r; }
  uint32_t pop32()               { uint32_t r = read32(m_A[7]); m_A[7] += 4; return r; }

  // effective address
  uint32_t indexed(uint32_t base);
  void     getEA(EA & ea, int mode, int reg, int size);   // size: 1, 2, 4
  uint32_t readEA(EA const & ea, int size);
  void     writeEA(EA const & ea, int size, uint32_t value);
  uint32_t controlAddress(int mode, int reg);             // for LEA, PEA, JMP, JSR, MOVEM

  bool     testCC(int cc);

  // arithmetic with flags
  uint32_t doAdd(uint32_t s, uint32_t d, int size, bool withX);
  uint32_t doSub(uint32_t s, uint32_t d, int size, bool withX, bool setX = true);
  void     doCmp(uint32_t s, uint32_t d, int size)    { doSub(s, d, size, false, false); }
  void     setLogicFlags(uint32_t r, int size);

  // instruction groups
  void op0(uint16_t op);
  void opMove(uint16_t op);
  void op4(uint16_t op);
  void op5(uint16_t op);
  void op6(uint16_t op);
  void op8(uint16_t op);
  void op9D(uint16_t op);
  void opB(uint16_t op);
  void opC(uint16_t op);
  void opE(uint16_t op);
  void movem(uint16_t op);
  void movemSlow(uint16_t op, uint32_t mask, uint32_t addr);
  void bitOp(uint16_t op, int bitNum, int kind);
  uint8_t bcdAdd(uint8_t s, uint8_t d);
  uint8_t bcdSub(uint8_t s, uint8_t d);
  void shiftMem(uint16_t op);
  uint32_t shiftReg(int kind, bool left, uint32_t v, int count, int size);
  void illegal()                     { exception(4); }

  // fast versions of the common instructions (MC68000.cpp). S = size (1, 2, 4), ea = mode and register (6 bits)
  template <int S> uint32_t readMem(uint32_t a);
  template <int S> void     writeMem(uint32_t a, uint32_t v);
  template <int S> void     setD(uint32_t n, uint32_t v);
  template <int S> uint32_t address(uint32_t ea);
  template <int S> uint32_t memAddress(uint32_t ea);
  template <int S> uint32_t memOperand(uint32_t ea);
  template <int S> uint32_t operand(uint32_t ea);
  template <int S> uint32_t add(uint32_t s, uint32_t d);
  template <int S> uint32_t sub(uint32_t s, uint32_t d);
  template <int S> void     cmp(uint32_t s, uint32_t d);
  template <int S> uint32_t logic(uint32_t v);
  template <int S, int KIND> uint32_t alu(uint32_t s, uint32_t d);
  bool condition(uint32_t cc);
  void fastMovem(uint32_t op);

  static void fRare(MC68000 * c, uint32_t op);
  template <int S> static void fImmediate(MC68000 * c, uint32_t op);
  template <int KIND> static void fBit(MC68000 * c, uint32_t op);
  template <int S, int DMODE> static void fMove(MC68000 * c, uint32_t op);
  template <int S> static void fMisc(MC68000 * c, uint32_t op);
  static void fMisc1(MC68000 * c, uint32_t op);
  static void fMisc2(MC68000 * c, uint32_t op);
  static void fMisc3(MC68000 * c, uint32_t op);
  static void fLEA(MC68000 * c, uint32_t op);
  template <int S, int KIND> static void fQuick(MC68000 * c, uint32_t op);
  static void fCondition(MC68000 * c, uint32_t op);
  static void fBranch(MC68000 * c, uint32_t op);
  static void fMoveQ(MC68000 * c, uint32_t op);
  template <int S, int KIND> static void fToReg(MC68000 * c, uint32_t op);
  template <int S, int KIND> static void fToMem(MC68000 * c, uint32_t op);
  template <int S, int KIND> static void fAddress(MC68000 * c, uint32_t op);
  template <bool SIGNED> static void fMul(MC68000 * c, uint32_t op);
  template <int S, bool LEFT> static void fShift(MC68000 * c, uint32_t op);


  // registers
  union {
    uint32_t    m_R[16];       // D0..D7, A0..A7
    struct {
      uint32_t  m_D[8];
      uint32_t  m_A[8];        // A[7] is the active stack pointer
    };
  };
  uint32_t      m_otherSP;     // USP when in supervisor mode, SSP in user mode
  uint32_t      m_PC;
  uint32_t      m_instrPC;     // address of the current instruction
  uint16_t      m_IR;          // current opcode

  // status register (flags kept "lazy": N and V are the bit 31, Z is the result (0 = Z set), C is nonzero/zero)
  uint32_t      m_N;
  uint32_t      m_Z;
  uint32_t      m_V;
  uint32_t      m_C;
  uint8_t       m_X;
  uint8_t       m_T;
  uint8_t       m_S;
  uint8_t       m_IMask;

  uint8_t       m_IPL;
  uint8_t       m_prevIPL;     // for NMI edge detection
  bool          m_NMIPending;
  bool          m_stopped;
  bool          m_attention;   // interrupt, trace or stop: the main loop calls slowStep(). May be true without reason
  bool          m_traceThis;   // trace exception after the current instruction

  int           m_cyclesLeft;
  int           m_runCycles;
  uint32_t      m_totCycles;

  jmp_buf       m_jmp;         // group 0 exceptions (address error) inside the instruction

  uint8_t *     m_rdPage[256];
  uint8_t *     m_wrPage[256];

  void *          m_context;
  Read8Callback   m_read8;
  Read16Callback  m_read16;
  Write8Callback  m_write8;
  Write16Callback m_write16;
  ResetCallback   m_resetDev;
  ExceptionCallback m_exceptionCB;
};


} // namespace fabgl
