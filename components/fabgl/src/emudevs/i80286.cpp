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


// Intel 80286 CPU emulator
//
// Written from scratch by Fabrizio Di Vittorio, same structure of the i8086 emulator (i8086.cpp).
//
// Implementation notes:
//   - direct switch on the opcode, prefixes decoded in the same step of the instruction they apply to
//   - each segment register keeps its descriptor cache (base, limit, access rights) plus the ranges of offsets
//     valid for reads and writes, so a memory access is checked with two compares (real mode included:
//     a word at offset 0xFFFF raises #GP/#SS as on a real 80286)
//   - physical memory goes through a table of 256 pages of 64 KB: plain RAM pages point to host memory, the
//     others (video memory, unmapped addresses) are nullptr and use the slow path. The A20 gate and the ROM mirror
//     at the top of the 16 MB are implemented by remapping pages, so they cost nothing per access
//   - ModRM memory operands are checked (limit and rights for read or read/write) when decoded, before the
//     instruction changes anything
//   - faults abort the instruction with longjmp() back into run() (one setjmp() per run() call, not per
//     instruction), which restores IP and SP saved at the instruction start and delivers the exception.
//     Instructions that change more state (far transfers, task switches) check everything before committing
//   - flags computed directly by specialized 8/16 bit ALU functions, lazy parity
//   - REP MOVS/STOS on plain RAM executed with memmove/memset when semantically equivalent
//   - ESC opcodes go to i8087 when a coprocessor is installed (see opESC()), else they are NOPs unless MSW.EM/MSW.TS
//     raise #NM


#include <stdio.h>
#include <string.h>
#include <setjmp.h>
#include <initializer_list>

#include "i80286.h"
#include "i8087.h"

#if !defined(FABGL_EMULATED) && defined(CONFIG_IDF_TARGET_ESP32)
  #include "esp_chip_info.h"
#endif


namespace fabgl {



#pragma GCC optimize ("O3")

#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"


#define VIDEOMEM_START 0xA0000
#define VIDEOMEM_END   0xC0000

#define ISVIDEO(addr)  ((uint32_t)(addr) - VIDEOMEM_START < (uint32_t)(VIDEOMEM_END - VIDEOMEM_START))

#define I286_LIKELY(x)   __builtin_expect(!!(x), 1)
#define I286_UNLIKELY(x) __builtin_expect(!!(x), 0)

#define I286_INLINE   inline __attribute__((always_inline))
#define I286_NOINLINE __attribute__((noinline))
#define I286_NORETURN __attribute__((noreturn))


// 16 bit type usable to access memory at any (even odd) address
typedef uint16_t __attribute__((__may_alias__)) u16a;


// 16 bit registers indexes (same order of x86 encoding)
enum { AXi, CXi, DXi, BXi, SPi, BPi, SIi, DIi };

// segment registers indexes (same order of x86 encoding)
enum { ESi, CSi, SSi, DSi };

// exceptions
enum {
  EXC_DE = 0,     // divide error
  EXC_DB = 1,     // single step
  EXC_BP = 3,     // breakpoint
  EXC_OF = 4,     // INTO
  EXC_BR = 5,     // BOUND
  EXC_UD = 6,     // invalid opcode
  EXC_NM = 7,     // processor extension not available
  EXC_DF = 8,     // double fault
  EXC_TS = 10,    // invalid TSS
  EXC_NP = 11,    // segment not present
  EXC_SS = 12,    // stack fault
  EXC_GP = 13,    // general protection
};

// MSW bits
#define MSW_PE 0x0001
#define MSW_MP 0x0002
#define MSW_EM 0x0004
#define MSW_TS 0x0008

// access rights byte
#define AR_P        0x80        // present
#define AR_S        0x10        // segment (code/data) descriptor (0 = system)
#define AR_CODE     0x08        // executable
#define AR_CONF     0x04        // conforming (code)
#define AR_EXPDOWN  0x04        // expand down (data)
#define AR_READ     0x02        // readable (code)
#define AR_WRITE    0x02        // writable (data)
#define AR_ACCESSED 0x01

#define AR_DPL(ar)  (((ar) >> 5) & 3)

// system descriptor types (80286)
enum {
  SYS_TSS_AVAIL = 1,
  SYS_LDT       = 2,
  SYS_TSS_BUSY  = 3,
  SYS_CALLGATE  = 4,
  SYS_TASKGATE  = 5,
  SYS_INTGATE   = 6,
  SYS_TRAPGATE  = 7,
};

// task switch reasons
enum { TS_JMP, TS_CALL, TS_IRET, TS_INT };

// 80286 TSS fields
enum {
  TSS_BACKLINK = 0,
  TSS_SP0      = 2,
  TSS_SS0      = 4,
  TSS_IP       = 14,
  TSS_FLAGS    = 16,
  TSS_AX       = 18,   // AX, CX, DX, BX, SP, BP, SI, DI
  TSS_ES       = 34,   // ES, CS, SS, DS
  TSS_LDT      = 42,
  TSS_MINLIMIT = 43,
};


namespace {

// segment register with its descriptor cache
struct Seg {
  uint32_t base;        // 24 bit
  uint32_t rlo, rhi;    // offsets valid for reads  (rlo > rhi: no reads allowed)
  uint32_t wlo, whi;    // offsets valid for writes (wlo > whi: no writes allowed)
  uint16_t sel;
  uint16_t limit;
  uint8_t  ar;
  bool     valid;       // false when a null selector has been loaded (protected mode)
};

// LDTR, TR
struct SysSeg {
  uint32_t base;
  uint16_t sel;
  uint16_t limit;
  uint8_t  ar;
  bool     valid;
};

// GDTR, IDTR
struct DTR {
  uint32_t base;
  uint16_t limit;
};

// raw descriptor
struct Desc {
  uint16_t w0;          // segment: limit,      gate: offset
  uint16_t w1;          // segment: base 0..15, gate: selector
  uint8_t  b4;          // segment: base 16..23, gate: word count
  uint8_t  ar;          // access rights
  uint32_t base()  const { return w1 | ((uint32_t)b4 << 16); }
  bool     isSeg() const { return ar & AR_S; }
  bool     isCode() const { return (ar & (AR_S | AR_CODE)) == (AR_S | AR_CODE); }
  bool     isData() const { return (ar & (AR_S | AR_CODE)) == AR_S; }
  bool     present() const { return ar & AR_P; }
  int      dpl() const { return AR_DPL(ar); }
  int      type() const { return ar & 0x1f; }   // system type (S = 0), 0x10+ for segments
};

struct CPUState {

  // general registers
  union {
    uint16_t w[8];    // AX, CX, DX, BX, SP, BP, SI, DI
    uint8_t  b[16];   // AL, AH, CL, CH, DL, DH, BL, BH, ... (little endian host required)
  } r;

  // segment registers: ES, CS, SS, DS
  Seg      s[4];

  uint16_t ip;

  // flags (each one 0 or 1, IOPL 0..3)
  // PF is lazy: PFb holds the byte whose parity is the flag (parity[PFb])
  uint8_t  CF, PFb, AF, ZF, SF, TF, IF, DF, OF, NT, IOPL;

  uint8_t  pe;          // protected mode (MSW.PE)
  uint8_t  cpl;         // current privilege level (0 in real mode)
  uint16_t msw;         // low 4 bits of MSW

  DTR      gdtr;
  DTR      idtr;
  SysSeg   ldtr;
  SysSeg   tr;

  bool     halted;
  bool     shutdown;

  // single step (TF = 1): no INT 1 after the current instruction, because it loaded SS or it took an interrupt
  bool     noTrap;

  // step(): one instruction at a time, and the last one delays the interrupts (STI, MOV SS, POP SS)
  bool     single;
  bool     inhibitIRQ;

  // set when run() must call the tick callback before the end of the instructions interval: interrupts enabled
  // (a request held by the interrupt controller is delivered at once), CPU halted
  bool     breakRun;
  int      tickInterval;
  bool     pendingIRQ;
  uint8_t  pendingIRQIndex;

  // true on ESP32 before rev.3: PSRAM to PSRAM copies must interleave stores and loads with MEMW (see PSRAM_WORKAROUND2)
  bool     psramBug;

  bool     a20;

  // instruction start state (restored when a fault aborts the instruction)
  uint16_t ip0;
  uint16_t sp0;

  // fault being raised
  int      excVector;
  int      excError;    // -1 = no error code

  // exception being delivered (-1 = none): a fault while delivering it may become a double fault or shutdown
  int      delivering;

  uint8_t *                  mem;
  uint32_t                   memSize;

  // physical pages (64 KB each): host pointer, or nullptr for video memory and unmapped addresses
  uint8_t *                  page[256];

  // same as page[], but nullptr also for the BIOS ROM (0xF0000-0xFFFFF): writes go through the slow path
  uint8_t *                  wpage[256];

  // instruction bytes fetched through the slow path
  uint8_t                    fetchBuf[16];

  jmp_buf                    jb;

  void *                     context;
  i80286::ReadPort           readPort;
  i80286::WritePort          writePort;
  i80286::WriteVideoMemory8  writeVideoMemory8;
  i80286::WriteVideoMemory16 writeVideoMemory16;
  i80286::ReadVideoMemory8   readVideoMemory8;
  i80286::ReadVideoMemory16  readVideoMemory16;
  i80286::Interrupt          interrupt;
  i80286::Shutdown           shutdownCallback;
  i80286::Tick               tick;

};

// Operand decoded from ModRM.
// p != nullptr : direct pointer to register or RAM
// p == nullptr : slow memory (video or unmapped), a is the linear address
struct Opnd {
  uint8_t * p;
  uint32_t  a;
};

}


static CPUState g;


#define vAX g.r.w[AXi]
#define vCX g.r.w[CXi]
#define vDX g.r.w[DXi]
#define vBX g.r.w[BXi]
#define vSP g.r.w[SPi]
#define vBP g.r.w[BPi]
#define vSI g.r.w[SIi]
#define vDI g.r.w[DIi]

#define vAL g.r.b[0]
#define vAH g.r.b[1]
#define vCL g.r.b[2]
#define vCH g.r.b[3]
#define vDL g.r.b[4]
#define vDH g.r.b[5]
#define vBL g.r.b[6]
#define vBH g.r.b[7]

// 16 bit register by x86 encoding index (0..7)
#define REG16(n)   g.r.w[n]

// 8 bit register by x86 encoding index (0 = AL, 1 = CL, 2 = DL, 3 = BL, 4 = AH, 5 = CH, 6 = DH, 7 = BH)
#define REG8(n)    g.r.b[(((n) & 3) << 1) | (((n) >> 2) & 1)]


// Parity flag loop-up table (1 = even number of bits set)
static const uint8_t parity[256] = {  1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1,
                                      0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0,
                                      0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0,
                                      1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1,
                                      0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0,
                                      1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1,
                                      1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1,
                                      0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0,
                                      0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0,
                                      1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1,
                                      1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1,
                                      0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0,
                                      1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1,
                                      0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0,
                                      0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 1, 0,
                                      1, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1 };



/////////////////////////////////////////////////////////////////////////////
// Faults


// aborts current instruction raising an exception (err = -1, no error code)
static I286_NOINLINE I286_NORETURN void fault(int vector, int err)
{
  g.excVector = vector;
  g.excError  = err;
#ifdef I286_DEBUG_FAULTS
  { static int n = 0; if (n++ < 40) printf("FAULT %d err=%d at %04X:%04X pe=%d\n", vector, err, g.s[1].sel, g.ip0, g.pe); }
#endif
  longjmp(g.jb, 1);
}


#define FAULT_GP(e) fault(EXC_GP, (e))
#define FAULT_NP(e) fault(EXC_NP, (e))
#define FAULT_SS(e) fault(EXC_SS, (e))
#define FAULT_TS(e) fault(EXC_TS, (e))
#define FAULT_UD()  fault(EXC_UD, -1)


// segment limit or rights violation
static I286_NOINLINE I286_NORETURN void segFault(int sr)
{
  fault(sr == SSi ? EXC_SS : EXC_GP, 0);
}



/////////////////////////////////////////////////////////////////////////////
// Physical memory


static void buildPageTable()
{
  for (int i = 0; i < 256; ++i) {
    int p = i;
    // top 128 KB (0xFE0000-0xFFFFFF) mirror 0xE0000-0xFFFFF (BIOS ROM)
    if (p >= 0xfe)
      p -= 0xf0;
    // A20 gate disabled: address bit 20 is 0
    if (!g.a20)
      p &= ~0x10;
    if (ISVIDEO((uint32_t)p << 16) || ((uint32_t)p << 16) + 0x10000 > g.memSize || g.mem == nullptr)
      g.page[i] = nullptr;
    else
      g.page[i] = g.mem + ((uint32_t)p << 16);
    g.wpage[i] = p == 0x0f ? nullptr : g.page[i];
  }
}


// physical address as seen by the memory bus, after the A20 gate and ROM mirror
static I286_INLINE uint32_t busAddr(uint32_t a)
{
  a &= 0xffffff;
  if (a >= 0xfe0000)
    a -= 0xf00000;
  if (!g.a20)
    a &= ~0x100000;
  return a;
}


static I286_NOINLINE uint8_t slowRd8(uint32_t a)
{
  a = busAddr(a);
  if (ISVIDEO(a))
    return g.readVideoMemory8(g.context, a);
  if (a < g.memSize && g.mem)
    return g.mem[a];
  return 0xff;
}


static I286_NOINLINE uint16_t slowRd16(uint32_t a)
{
  uint32_t b = busAddr(a);
  if (ISVIDEO(b) && ISVIDEO(b + 1))
    return g.readVideoMemory16(g.context, b);
  return slowRd8(a) | (slowRd8(a + 1) << 8);
}


static I286_NOINLINE void slowWr8(uint32_t a, uint8_t value)
{
  a = busAddr(a);
  if (ISVIDEO(a))
    g.writeVideoMemory8(g.context, a, value);
  else if (a < g.memSize && g.mem) {
    // 0xF0000-0xFFFFF is ROM: writes are ignored (HIMEM 3.10 clears part of it while probing the machine).
    // The emulated BIOS keeps some variables in its own segment, so the code running from it can still write.
    if (a < 0xf0000 || a > 0xfffff || g.s[CSi].base == 0xf0000)
      g.mem[a] = value;
  }
}


static I286_NOINLINE void slowWr16(uint32_t a, uint16_t value)
{
  uint32_t b = busAddr(a);
  if (ISVIDEO(b) && ISVIDEO(b + 1))
    g.writeVideoMemory16(g.context, b, value);
  else {
    slowWr8(a, value & 0xff);
    slowWr8(a + 1, value >> 8);
  }
}


// host pointer of a linear (physical) address, nullptr for the slow path
static I286_INLINE uint8_t * hostPtr(uint32_t a)
{
  uint8_t * p = g.page[(a >> 16) & 0xff];
  return p ? p + (a & 0xffff) : nullptr;
}


// host pointer for writing, nullptr for the slow path (also ROM)
static I286_INLINE uint8_t * hostPtrW(uint32_t a)
{
  uint8_t * p = g.wpage[(a >> 16) & 0xff];
  return p ? p + (a & 0xffff) : nullptr;
}


static I286_INLINE uint8_t physRd8(uint32_t a)
{
  uint8_t * p = hostPtr(a);
  return I286_LIKELY(p != nullptr) ? *p : slowRd8(a);
}


static I286_INLINE uint16_t physRd16(uint32_t a)
{
  uint8_t * p = hostPtr(a);
  return I286_LIKELY(p != nullptr) ? *(u16a *)p : slowRd16(a);
}


static I286_INLINE void physWr8(uint32_t a, uint8_t value)
{
  uint8_t * p = hostPtrW(a);
  if (I286_LIKELY(p != nullptr))
    *p = value;
  else
    slowWr8(a, value);
}


static I286_INLINE void physWr16(uint32_t a, uint16_t value)
{
  uint8_t * p = hostPtrW(a);
  if (I286_LIKELY(p != nullptr))
    *(u16a *)p = value;
  else
    slowWr16(a, value);
}


// returns host pointer if [a, a + len) is plain RAM, contiguous in host memory (writable RAM when W is true)
template <bool W>
static uint8_t * contiguousRAM(uint32_t a, uint32_t len)
{
  uint8_t * const * pages = W ? g.wpage : g.page;
  a &= 0xffffff;
  uint32_t last = a + len - 1;
  if (last > 0xffffff)
    return nullptr;
  uint8_t * p0 = pages[a >> 16];
  if (!p0)
    return nullptr;
  for (uint32_t i = (a >> 16) + 1; i <= (last >> 16); ++i)
    if (pages[i] != p0 + ((i - (a >> 16)) << 16))
      return nullptr;
  return p0 + (a & 0xffff);
}



/////////////////////////////////////////////////////////////////////////////
// Segments


// recalculates the ranges of valid offsets
static void recalcSeg(Seg & s)
{
  constexpr uint32_t EMPTY_LO = 0x20000, EMPTY_HI = 0;
  uint32_t lo, hi;
  if (s.ar & AR_EXPDOWN && (s.ar & (AR_S | AR_CODE)) == AR_S) {
    // expand down data segment
    lo = (uint32_t)s.limit + 1;
    hi = 0xffff;
  } else {
    lo = 0;
    hi = s.limit;
  }
  if (!g.pe) {
    // real mode: limit only
    s.rlo = s.wlo = lo;
    s.rhi = s.whi = hi;
  } else if (!s.valid || (s.ar & AR_S) == 0) {
    s.rlo = s.wlo = EMPTY_LO;
    s.rhi = s.whi = EMPTY_HI;
  } else if (s.ar & AR_CODE) {
    // code: readable or execute only, never writable
    s.rlo = (s.ar & AR_READ) ? lo : EMPTY_LO;
    s.rhi = (s.ar & AR_READ) ? hi : EMPTY_HI;
    s.wlo = EMPTY_LO;
    s.whi = EMPTY_HI;
  } else {
    // data: always readable
    s.rlo = lo;
    s.rhi = hi;
    s.wlo = (s.ar & AR_WRITE) ? lo : EMPTY_LO;
    s.whi = (s.ar & AR_WRITE) ? hi : EMPTY_HI;
  }
}


static void recalcAllSegs()
{
  for (int i = 0; i < 4; ++i)
    recalcSeg(g.s[i]);
}


// checks a read of N bytes at seg:off and returns the linear address
template <int N>
static I286_INLINE uint32_t linR(int sr, uint32_t off)
{
  Seg const & s = g.s[sr];
  if (I286_UNLIKELY(off < s.rlo || off + (N - 1) > s.rhi))
    segFault(sr);
  return s.base + off;
}


// checks a write (or read/write) of N bytes at seg:off and returns the linear address
template <int N>
static I286_INLINE uint32_t linW(int sr, uint32_t off)
{
  Seg const & s = g.s[sr];
  if (I286_UNLIKELY(off < s.wlo || off + (N - 1) > s.whi))
    segFault(sr);
  return s.base + off;
}


static I286_INLINE uint8_t rdMem8(int sr, uint16_t off)
{
  return physRd8(linR<1>(sr, off));
}


static I286_INLINE uint16_t rdMem16(int sr, uint16_t off)
{
  return physRd16(linR<2>(sr, off));
}


static I286_INLINE void wrMem8(int sr, uint16_t off, uint8_t value)
{
  physWr8(linW<1>(sr, off), value);
}


static I286_INLINE void wrMem16(int sr, uint16_t off, uint16_t value)
{
  physWr16(linW<2>(sr, off), value);
}


// real mode segment load (base = selector * 16, limit and rights unchanged)
static I286_INLINE void loadSegReal(int sr, uint16_t sel)
{
  Seg & s = g.s[sr];
  s.sel   = sel;
  s.base  = (uint32_t)sel << 4;
  s.valid = true;
}


static void setSegFromDesc(Seg & s, uint16_t sel, Desc const & d)
{
  s.sel   = sel;
  s.base  = d.base();
  s.limit = d.w0;
  s.ar    = d.ar | AR_ACCESSED;
  s.valid = true;
  recalcSeg(s);
}



/////////////////////////////////////////////////////////////////////////////
// Descriptors


// reads the descriptor of a selector, returns false if outside table limit (or LDT not loaded)
static bool readDesc(uint16_t sel, Desc & d, uint32_t * addr = nullptr)
{
  uint32_t base;
  uint16_t limit;
  if (sel & 4) {
    if (!g.ldtr.valid)
      return false;
    base  = g.ldtr.base;
    limit = g.ldtr.limit;
  } else {
    base  = g.gdtr.base;
    limit = g.gdtr.limit;
  }
  if ((uint32_t)(sel | 7) > limit)
    return false;
  uint32_t a = base + (sel & 0xfff8);
  d.w0 = physRd16(a);
  d.w1 = physRd16(a + 2);
  d.b4 = physRd8(a + 4);
  d.ar = physRd8(a + 5);
  if (addr)
    *addr = a;
  return true;
}


// reads descriptor, raising fault(vector, sel) when outside the table
static I286_INLINE void readDescOrFault(uint16_t sel, Desc & d, int vector, int ext = 0, uint32_t * addr = nullptr)
{
  if (!readDesc(sel, d, addr))
    fault(vector, (sel & 0xfffc) | ext);
}


// sets accessed bit of a code/data descriptor
static void setAccessed(uint16_t sel, Desc const & d)
{
  if ((d.ar & AR_ACCESSED) == 0) {
    uint32_t a = ((sel & 4) ? g.ldtr.base : g.gdtr.base) + (sel & 0xfff8);
    physWr8(a + 5, d.ar | AR_ACCESSED);
  }
}


// writable data segment?
static I286_INLINE bool isWritableData(Desc const & d)
{
  return (d.ar & (AR_S | AR_CODE | AR_WRITE)) == (AR_S | AR_WRITE);
}


// validates a stack segment selector for a privilege level change
// faultVector: EXC_TS (from TSS) or EXC_GP (from stack, RET/IRET)
static void validateStackSeg(uint16_t sel, int rpl, Desc & d, int faultVector, int ext = 0)
{
  if ((sel & 0xfffc) == 0)
    fault(faultVector, ext);
  readDescOrFault(sel, d, faultVector, ext);
  if ((sel & 3) != rpl || d.dpl() != rpl || !isWritableData(d))
    fault(faultVector, (sel & 0xfffc) | ext);
  if (!d.present())
    FAULT_SS((sel & 0xfffc) | ext);
}


// loads DS, ES or SS (MOV, POP, LDS, LES)
static void loadSeg(int sr, uint16_t sel)
{
  if (!g.pe) {
    loadSegReal(sr, sel);
    return;
  }

  Desc d;
  if (sr == SSi) {
    if ((sel & 0xfffc) == 0)
      FAULT_GP(0);
    readDescOrFault(sel, d, EXC_GP);
    if ((sel & 3) != g.cpl || d.dpl() != g.cpl || !isWritableData(d))
      FAULT_GP(sel & 0xfffc);
    if (!d.present())
      FAULT_SS(sel & 0xfffc);
  } else {
    if ((sel & 0xfffc) == 0) {
      // null selector: allowed, faults when used
      Seg & s = g.s[sr];
      s.sel   = sel;
      s.valid = false;
      recalcSeg(s);
      return;
    }
    readDescOrFault(sel, d, EXC_GP);
    if (!d.isSeg() || (d.isCode() && (d.ar & AR_READ) == 0))
      FAULT_GP(sel & 0xfffc);
    if (d.isData() || (d.ar & AR_CONF) == 0) {
      int rpl = sel & 3;
      if ((rpl > g.cpl ? rpl : g.cpl) > d.dpl())
        FAULT_GP(sel & 0xfffc);
    }
    if (!d.present())
      FAULT_NP(sel & 0xfffc);
  }
  setAccessed(sel, d);
  setSegFromDesc(g.s[sr], sel, d);
}


// loads CS from a validated descriptor: RPL becomes the new CPL
static void setCS(uint16_t sel, Desc const & d, int cpl, uint32_t * addr = nullptr)
{
  setAccessed(sel, d);
  setSegFromDesc(g.s[CSi], (sel & 0xfffc) | cpl, d);
  g.cpl = cpl;
}


// after a privilege level decrease: DS and ES not accessible at the new CPL are nulled
static void nullInaccessibleSegs()
{
  for (int sr : { ESi, DSi }) {
    Seg & s = g.s[sr];
    if (!s.valid)
      continue;
    bool confCode = (s.ar & (AR_S | AR_CODE | AR_CONF)) == (AR_S | AR_CODE | AR_CONF);
    if (!confCode && AR_DPL(s.ar) < g.cpl) {
      s.sel   = 0;
      s.valid = false;
      recalcSeg(s);
    }
  }
}



/////////////////////////////////////////////////////////////////////////////
// Stack


static I286_INLINE void push16(uint16_t value)
{
  uint16_t sp = vSP - 2;
  physWr16(linW<2>(SSi, sp), value);
  vSP = sp;
}


static I286_INLINE uint16_t pop16()
{
  uint16_t sp = vSP;
  uint16_t r = physRd16(linR<2>(SSi, sp));
  vSP = sp + 2;
  return r;
}


// reads word at SS:(SP + disp)
static I286_INLINE uint16_t peekStack(uint16_t disp)
{
  return physRd16(linR<2>(SSi, (uint16_t)(vSP + disp)));
}


// checks that count bytes (even) can be pushed on the stack, otherwise raise #SS(err)
static void checkPushRoom(Seg const & s, uint16_t sp, int count, int err)
{
  for (int i = 2; i <= count; i += 2) {
    uint32_t off = (uint16_t)(sp - i);
    if (off < s.wlo || off + 1 > s.whi)
      FAULT_SS(err);
  }
}


// checks that count bytes (even) can be popped from the stack, starting at SP + disp
static void checkPopRoom(uint16_t disp, int count)
{
  Seg const & s = g.s[SSi];
  for (int i = 0; i < count; i += 2) {
    uint32_t off = (uint16_t)(vSP + disp + i);
    if (off < s.rlo || off + 1 > s.rhi)
      FAULT_SS(0);
  }
}



/////////////////////////////////////////////////////////////////////////////
// Flags


static I286_INLINE uint16_t makeFlags()
{
  uint16_t f = 0x0002 | g.CF | parity[g.PFb] << 2 | g.AF << 4 | g.ZF << 6 | g.SF << 7 | g.TF << 8 | g.IF << 9 | g.DF << 10 | g.OF << 11;
  // real mode: bits 12..15 always 0
  if (g.pe)
    f |= (g.IOPL << 12) | (g.NT << 14);
  return f;
}


static I286_INLINE void setArithFlags(uint16_t f)
{
  g.CF = (f >>  0) & 1;
  g.PFb = (~f >> 2) & 1;   // 0 -> PF = 1, 1 -> PF = 0
  g.AF = (f >>  4) & 1;
  g.ZF = (f >>  6) & 1;
  g.SF = (f >>  7) & 1;
}


// all flags, with privilege rules (POPF, IRET):
//   IOPL changed only when CPL = 0, IF only when CPL <= IOPL
//   real mode: IOPL and NT always 0
static void setFlags(uint16_t f, int cpl)
{
  uint8_t oldIF = g.IF;
  setArithFlags(f);
  g.TF = (f >>  8) & 1;
  g.DF = (f >> 10) & 1;
  g.OF = (f >> 11) & 1;
  if (g.pe) {
    if (cpl <= g.IOPL)
      g.IF = (f >> 9) & 1;
    if (cpl == 0)
      g.IOPL = (f >> 12) & 3;
    g.NT = (f >> 14) & 1;
  } else {
    g.IF = (f >> 9) & 1;
    g.IOPL = 0;
    g.NT = 0;
  }
  g.breakRun |= g.IF > oldIF;
}


// all flags without privilege checks (task switch, LOADALL)
static void setFlagsAll(uint16_t f)
{
  uint8_t oldIF = g.IF;
  setArithFlags(f);
  g.TF = (f >>  8) & 1;
  g.IF = (f >>  9) & 1;
  g.breakRun |= g.IF > oldIF;
  g.DF = (f >> 10) & 1;
  g.OF = (f >> 11) & 1;
  g.IOPL = (f >> 12) & 3;
  g.NT = (f >> 14) & 1;
}


// IN, OUT, INS, OUTS, CLI, STI, LOCK: CPL must be <= IOPL in protected mode
static I286_INLINE void checkIOPL()
{
  if (g.pe && g.cpl > g.IOPL)
    FAULT_GP(0);
}


// privileged instructions: CPL must be 0 in protected mode
static I286_INLINE void checkCPL0()
{
  if (g.pe && g.cpl != 0)
    FAULT_GP(0);
}



/////////////////////////////////////////////////////////////////////////////
// Public interface


void i80286::setCallbacks(void * context, ReadPort readPort, WritePort writePort, WriteVideoMemory8 writeVideoMemory8, WriteVideoMemory16 writeVideoMemory16, ReadVideoMemory8 readVideoMemory8, ReadVideoMemory16 readVideoMemory16, Interrupt interrupt)
{
  g.context            = context;
  g.readPort           = readPort;
  g.writePort          = writePort;
  g.writeVideoMemory8  = writeVideoMemory8;
  g.writeVideoMemory16 = writeVideoMemory16;
  g.readVideoMemory8   = readVideoMemory8;
  g.readVideoMemory16  = readVideoMemory16;
  g.interrupt          = interrupt;
}


void i80286::setShutdownCallback(Shutdown shutdown)
{
  g.shutdownCallback = shutdown;
}


void i80286::setMemory(uint8_t * memory, uint32_t size)
{
  g.mem     = memory;
  g.memSize = size;
  buildPageTable();

  #if !defined(FABGL_EMULATED) && defined(CONFIG_IDF_TARGET_ESP32)
  // ESP32 rev.0, rev.1 and rev.1.1 PSRAM cache bug, fixed in rev.3 (revision format is MXX)
  esp_chip_info_t info;
  esp_chip_info(&info);
  g.psramBug = info.revision < 300;
  #else
  g.psramBug = false;
  #endif
}


void i80286::setA20(bool value)
{
  if (g.a20 != value) {
    g.a20 = value;
    buildPageTable();
  }
}


bool i80286::A20()                           { return g.a20; }

void i80286::setAL(uint8_t value)            { vAL = value; }
void i80286::setAH(uint8_t value)            { vAH = value; }
void i80286::setBL(uint8_t value)            { vBL = value; }
void i80286::setBH(uint8_t value)            { vBH = value; }
void i80286::setCL(uint8_t value)            { vCL = value; }
void i80286::setCH(uint8_t value)            { vCH = value; }
void i80286::setDL(uint8_t value)            { vDL = value; }
void i80286::setDH(uint8_t value)            { vDH = value; }

uint8_t i80286::AL()                         { return vAL; }
uint8_t i80286::AH()                         { return vAH; }
uint8_t i80286::BL()                         { return vBL; }
uint8_t i80286::BH()                         { return vBH; }
uint8_t i80286::CL()                         { return vCL; }
uint8_t i80286::CH()                         { return vCH; }
uint8_t i80286::DL()                         { return vDL; }
uint8_t i80286::DH()                         { return vDH; }

void i80286::setAX(uint16_t value)           { vAX = value; }
void i80286::setBX(uint16_t value)           { vBX = value; }
void i80286::setCX(uint16_t value)           { vCX = value; }
void i80286::setDX(uint16_t value)           { vDX = value; }
void i80286::setSI(uint16_t value)           { vSI = value; }
void i80286::setDI(uint16_t value)           { vDI = value; }
void i80286::setBP(uint16_t value)           { vBP = value; }
void i80286::setSP(uint16_t value)           { vSP = value; }
void i80286::setIP(uint16_t value)           { g.ip = value; }

void i80286::setCS(uint16_t value)           { loadSegReal(CSi, value); }
void i80286::setDS(uint16_t value)           { loadSegReal(DSi, value); }
void i80286::setSS(uint16_t value)           { loadSegReal(SSi, value); }
void i80286::setES(uint16_t value)           { loadSegReal(ESi, value); }

uint16_t i80286::AX()                        { return vAX; }
uint16_t i80286::BX()                        { return vBX; }
uint16_t i80286::CX()                        { return vCX; }
uint16_t i80286::DX()                        { return vDX; }
uint16_t i80286::BP()                        { return vBP; }
uint16_t i80286::SI()                        { return vSI; }
uint16_t i80286::DI()                        { return vDI; }
uint16_t i80286::SP()                        { return vSP; }

uint16_t i80286::CS()                        { return g.s[CSi].sel; }
uint16_t i80286::ES()                        { return g.s[ESi].sel; }
uint16_t i80286::DS()                        { return g.s[DSi].sel; }
uint16_t i80286::SS()                        { return g.s[SSi].sel; }

uint32_t i80286::CSBase()                    { return g.s[CSi].base; }
uint32_t i80286::ESBase()                    { return g.s[ESi].base; }
uint32_t i80286::DSBase()                    { return g.s[DSi].base; }
uint32_t i80286::SSBase()                    { return g.s[SSi].base; }

uint16_t i80286::IP()                        { return g.ip; }

uint16_t i80286::flags()                     { return makeFlags(); }
void i80286::setFlags(uint16_t value)        { setFlagsAll(value); }
uint16_t i80286::MSW()                       { return 0xfff0 | g.msw; }
bool i80286::protectedMode()                 { return g.pe; }
int i80286::CPL()                            { return g.cpl; }

bool i80286::flagIF()                        { return g.IF; }
bool i80286::flagTF()                        { return g.TF; }
bool i80286::flagCF()                        { return g.CF; }
bool i80286::flagZF()                        { return g.ZF; }
bool i80286::flagOF()                        { return g.OF; }
bool i80286::flagDF()                        { return g.DF; }
bool i80286::flagSF()                        { return g.SF; }
bool i80286::flagAF()                        { return g.AF; }
bool i80286::flagPF()                        { return parity[g.PFb]; }

void i80286::setFlagZF(bool value)           { g.ZF = value; }
void i80286::setFlagCF(bool value)           { g.CF = value; }

bool i80286::halted()                        { return g.halted || g.shutdown; }


// ret false if not acked
// The request is taken only when the CPU can serve it (IF set), as the real INTA cycle: while interrupts are
// disabled it stays in the PIC (IRR), which can still mask it, change its vector base or report it.
// Taking it earlier latched a stale vector (DOS extenders reprogram the PIC base and switch mode with IF=0).
bool i80286::IRQ(uint8_t interrupt_num)
{
  if (!g.pendingIRQ && g.IF) {
    g.pendingIRQ      = true;
    g.pendingIRQIndex = interrupt_num;
    return true;
  } else {
    return false;
  }
}


void i80286::reset()
{
  memset(&g.r, 0, sizeof(g.r));

  g.CF = g.AF = g.ZF = g.SF = g.TF = g.IF = g.DF = g.OF = g.NT = g.IOPL = 0;
  g.PFb = 1;  // PF = 0
  g.inhibitIRQ = false;

  g.pe  = 0;
  g.cpl = 0;
  g.msw = 0;

  for (int i = 0; i < 4; ++i) {
    Seg & s = g.s[i];
    s.sel   = 0;
    s.base  = 0;
    s.limit = 0xffff;
    s.ar    = AR_P | AR_S | AR_WRITE | AR_ACCESSED;   // present, data, writable
    s.valid = true;
  }
  // CS = F000, base FF0000: first instruction at FFFFF0
  g.s[CSi].sel  = 0xf000;
  g.s[CSi].base = 0xff0000;
  g.s[CSi].ar   = AR_P | AR_S | AR_CODE | AR_READ | AR_ACCESSED;
  recalcAllSegs();

  g.ip = 0xfff0;

  g.gdtr  = { 0, 0 };
  g.idtr  = { 0, 0x3ff };
  g.ldtr  = { 0, 0, 0, 0, false };
  g.tr    = { 0, 0, 0, 0, false };

  g.halted     = false;
  g.shutdown   = false;
  // g.pendingIRQ is kept: the interrupt request line isn't affected by a CPU reset. The interrupt controller
  // already acknowledged it, so losing it would leave its level in service forever (DOS extenders reset the
  // CPU to return to real mode, often with interrupts disabled and a request pending).
  g.delivering = -1;
}



/////////////////////////////////////////////////////////////////////////////
// ModRM decoding


static I286_INLINE uint16_t fetch16(uint8_t const * & pc)
{
  uint16_t r = *(u16a const *)pc;
  pc += 2;
  return r;
}


// calculates effective address offset (without segment), consuming displacement bytes
// mod must be 0, 1 or 2
static I286_INLINE uint16_t eaOffset(uint8_t modrm, uint8_t const * & pc, int & seg)
{
  uint16_t off;
  uint8_t const mod = modrm >> 6;
  switch (modrm & 7) {
    case 0:  off = vBX + vSI; break;
    case 1:  off = vBX + vDI; break;
    case 2:  off = vBP + vSI; seg = SSi; break;
    case 3:  off = vBP + vDI; seg = SSi; break;
    case 4:  off = vSI;       break;
    case 5:  off = vDI;       break;
    case 6:
      if (mod == 0)
        return fetch16(pc);
      off = vBP;
      seg = SSi;
      break;
    default: off = vBX;       break;
  }
  if (mod == 1)
    off += (int8_t) *pc++;
  else if (mod == 2)
    off += fetch16(pc);
  return off;
}


// segment and offset of a memory operand (mod must be 0, 1 or 2)
static I286_INLINE uint16_t eaSegOff(uint8_t modrm, uint8_t const * & pc, int ovr, int & seg)
{
  seg = DSi;
  uint16_t off = eaOffset(modrm, pc, seg);
  if (ovr >= 0)
    seg = ovr;
  return off;
}


template <bool W>
static I286_INLINE Opnd physOpnd(uint32_t lin)
{
  Opnd o;
  o.a = lin & 0xffffff;
  o.p = W ? hostPtrW(o.a) : hostPtr(o.a);
  return o;
}


// memory operand of N bytes, W = writable (or read/write) access
template <int N, bool W>
static I286_INLINE Opnd decodeMem(uint8_t modrm, uint8_t const * & pc, int ovr)
{
  int seg;
  uint16_t off = eaSegOff(modrm, pc, ovr, seg);
  return physOpnd<W>(W ? linW<N>(seg, off) : linR<N>(seg, off));
}


template <bool W>
static I286_INLINE Opnd decodeRM8(uint8_t modrm, uint8_t const * & pc, int ovr)
{
  if (modrm >= 0xc0) {
    Opnd o;
    o.p = &REG8(modrm & 7);
    o.a = 0;
    return o;
  }
  return decodeMem<1, W>(modrm, pc, ovr);
}


template <bool W>
static I286_INLINE Opnd decodeRM16(uint8_t modrm, uint8_t const * & pc, int ovr)
{
  if (modrm >= 0xc0) {
    Opnd o;
    o.p = (uint8_t *) &REG16(modrm & 7);
    o.a = 0;
    return o;
  }
  return decodeMem<2, W>(modrm, pc, ovr);
}


static I286_INLINE uint8_t rd8(Opnd const & o)
{
  return I286_LIKELY(o.p != nullptr) ? *o.p : slowRd8(o.a);
}


static I286_INLINE uint16_t rd16(Opnd const & o)
{
  return I286_LIKELY(o.p != nullptr) ? *(u16a *)o.p : slowRd16(o.a);
}


// reads second word of a far pointer (operand decoded with N = 4)
static I286_INLINE uint16_t rd16hi(Opnd const & o)
{
  return I286_LIKELY(o.p != nullptr) ? *(u16a *)(o.p + 2) : slowRd16(o.a + 2);
}


static I286_INLINE void wr8(Opnd const & o, uint8_t value)
{
  if (I286_LIKELY(o.p != nullptr))
    *o.p = value;
  else
    slowWr8(o.a, value);
}


static I286_INLINE void wr16(Opnd const & o, uint16_t value)
{
  if (I286_LIKELY(o.p != nullptr))
    *(u16a *)o.p = value;
  else
    slowWr16(o.a, value);
}



/////////////////////////////////////////////////////////////////////////////
// ALU


template <int N>
static I286_INLINE void setSZP(uint32_t r)
{
  g.SF = (r >> (N - 1)) & 1;
  g.ZF = (r & ((1u << N) - 1)) == 0;
  g.PFb = r;
}


template <int N>
static I286_INLINE uint32_t opADD(uint32_t a, uint32_t b, uint32_t carry)
{
  uint32_t r = a + b + carry;
  g.CF = (r >> N) & 1;
  g.OF = (((r ^ a) & (r ^ b)) >> (N - 1)) & 1;
  g.AF = ((a ^ b ^ r) >> 4) & 1;
  setSZP<N>(r);
  return r & ((1u << N) - 1);
}


template <int N>
static I286_INLINE uint32_t opSUB(uint32_t a, uint32_t b, uint32_t borrow)
{
  uint32_t r = a - b - borrow;
  g.CF = (r >> N) & 1;
  g.OF = (((a ^ b) & (a ^ r)) >> (N - 1)) & 1;
  g.AF = ((a ^ b ^ r) >> 4) & 1;
  setSZP<N>(r);
  return r & ((1u << N) - 1);
}


// logic operations: AF cleared (as real 80286)
template <int N>
static I286_INLINE uint32_t opLOG(uint32_t r)
{
  g.CF = g.OF = g.AF = 0;
  setSZP<N>(r);
  return r;
}


// CF unchanged
template <int N>
static I286_INLINE uint32_t opINC(uint32_t a)
{
  uint32_t r = (a + 1) & ((1u << N) - 1);
  g.OF = r == (1u << (N - 1));
  g.AF = ((a ^ r) >> 4) & 1;
  setSZP<N>(r);
  return r;
}


// CF unchanged
template <int N>
static I286_INLINE uint32_t opDEC(uint32_t a)
{
  uint32_t r = (a - 1) & ((1u << N) - 1);
  g.OF = a == (1u << (N - 1));
  g.AF = ((a ^ r) >> 4) & 1;
  setSZP<N>(r);
  return r;
}


// op: 0 = ADD, 1 = OR, 2 = ADC, 3 = SBB, 4 = AND, 5 = SUB, 6 = XOR, 7 = CMP
template <int N>
static I286_INLINE uint32_t alu(int op, uint32_t a, uint32_t b)
{
  switch (op) {
    case 0:  return opADD<N>(a, b, 0);
    case 1:  return opLOG<N>(a | b);
    case 2:  return opADD<N>(a, b, g.CF);
    case 3:  return opSUB<N>(a, b, g.CF);
    case 4:  return opLOG<N>(a & b);
    case 6:  return opLOG<N>(a ^ b);
    default: return opSUB<N>(a, b, 0);  // SUB, CMP
  }
}


// op: 0 = ROL, 1 = ROR, 2 = RCL, 3 = RCR, 4 = SHL, 5 = SHR, 6 = SHL (undocumented), 7 = SAR
// count: 1..31
template <int N>
static I286_NOINLINE uint32_t shiftOp(int op, uint32_t v, uint32_t count)
{
  constexpr uint32_t MASK = (1u << N) - 1;
  uint32_t r;
  switch (op) {

    case 0: // ROL
    {
      uint32_t c = count & (N - 1);
      r = c ? ((v << c) | (v >> (N - c))) & MASK : v;
      g.CF = r & 1;
      g.OF = ((r >> (N - 1)) ^ r) & 1;
      return r;
    }

    case 1: // ROR
    {
      uint32_t c = count & (N - 1);
      r = c ? ((v >> c) | (v << (N - c))) & MASK : v;
      g.CF = (r >> (N - 1)) & 1;
      g.OF = ((r >> (N - 1)) ^ (r >> (N - 2))) & 1;
      return r;
    }

    case 2: // RCL
    {
      uint32_t c = count % (N + 1);
      if (c == 0)
        return v;
      r = ((v << c) | ((uint32_t)g.CF << (c - 1)) | (v >> (N + 1 - c))) & MASK;
      g.CF = (v >> (N - c)) & 1;
      g.OF = ((r >> (N - 1)) ^ g.CF) & 1;
      return r;
    }

    case 3: // RCR
    {
      uint32_t c = count % (N + 1);
      if (c == 0)
        return v;
      r = ((v >> c) | ((uint32_t)g.CF << (N - c)) | (v << (N + 1 - c))) & MASK;
      g.CF = (v >> (c - 1)) & 1;
      g.OF = ((r >> (N - 1)) ^ (r >> (N - 2))) & 1;
      return r;
    }

    case 4: // SHL
    case 6:
      r = (v << count) & MASK;
      g.CF = count <= N ? (v >> (N - count)) & 1 : 0;
      g.OF = ((r >> (N - 1)) ^ g.CF) & 1;
      break;

    case 5: // SHR
      r = count < 32 ? v >> count : 0;
      g.CF = count <= N ? (v >> (count - 1)) & 1 : 0;
      g.OF = count == 1 ? (v >> (N - 1)) & 1 : 0;
      break;

    default: // SAR
    {
      int32_t sv = (N == 8) ? (int32_t)(int8_t)v : (int32_t)(int16_t)v;
      uint32_t c = count < N ? count : N;
      r = (uint32_t)(sv >> c) & MASK;
      g.CF = (sv >> (c - 1)) & 1;
      g.OF = 0;
      break;
    }

  }
  g.AF = 0;
  setSZP<N>(r);
  return r;
}


// MUL, IMUL, DIV, IDIV
// op: 4 = MUL, 5 = IMUL, 6 = DIV, 7 = IDIV
// returns false on divide error
static I286_NOINLINE bool mulDiv(int op, bool w, uint32_t v)
{
  switch (op) {

    case 4: // MUL
      if (w) {
        uint32_t p = v * vAX;
        vAX  = p;
        vDX  = p >> 16;
        g.CF = g.OF = (p >> 16) != 0;
        g.SF = (p >> 15) & 1;
        g.ZF = (p & 0xffff) == 0;
        g.PFb = p;
      } else {
        uint32_t p = v * vAL;
        vAX  = p;
        g.CF = g.OF = (p >> 8) != 0;
        g.SF = (p >> 7) & 1;
        g.ZF = (p & 0xff) == 0;
        g.PFb = p;
      }
      return true;

    case 5: // IMUL
      if (w) {
        int32_t p = (int32_t)(int16_t)v * (int16_t)vAX;
        vAX  = p;
        vDX  = (uint32_t)p >> 16;
        g.CF = g.OF = p != (int16_t)p;
        g.SF = (p >> 15) & 1;
        g.ZF = (p & 0xffff) == 0;
      } else {
        int32_t p = (int32_t)(int8_t)v * (int8_t)vAL;
        vAX  = p;
        g.CF = g.OF = p != (int8_t)p;
        g.SF = (p >> 7) & 1;
        g.ZF = (p & 0xff) == 0;
      }
      g.PFb = vAL;
      return true;

    case 6: // DIV
      if (v == 0)
        return false;
      if (w) {
        uint32_t n = ((uint32_t)vDX << 16) | vAX;
        uint32_t q = n / v;
        if (q > 0xffff)
          return false;
        vDX = n - q * v;
        vAX = q;
      } else {
        uint32_t n = vAX;
        uint32_t q = n / v;
        if (q > 0xff)
          return false;
        vAH = n - q * v;
        vAL = q;
      }
      return true;

    default: // IDIV
      if (w) {
        int32_t d = (int16_t)v;
        int32_t n = (int32_t)(((uint32_t)vDX << 16) | vAX);
        if (d == 0 || (n == INT32_MIN && d == -1))
          return false;
        int32_t q = n / d;
        if (q != (int16_t)q)
          return false;
        vDX = n - q * d;
        vAX = q;
      } else {
        int32_t d = (int8_t)v;
        if (d == 0)
          return false;
        int32_t n = (int16_t)vAX;
        int32_t q = n / d;
        if (q != (int8_t)q)
          return false;
        vAH = n - q * d;
        vAL = q;
      }
      return true;

  }
}


static I286_NOINLINE void opDAA_DAS(bool das)
{
  uint8_t  oldAL = vAL;
  uint8_t  oldCF = g.CF;
  g.CF = 0;
  if ((vAL & 0x0f) > 9 || g.AF) {
    if (das) {
      g.CF = oldCF | (vAL < 6);
      vAL -= 6;
    } else {
      g.CF = oldCF | (vAL > 0xf9);
      vAL += 6;
    }
    g.AF = 1;
  } else
    g.AF = 0;
  if (oldAL > 0x99 || oldCF) {
    vAL += das ? -0x60 : 0x60;
    g.CF = 1;
  }
  setSZP<8>(vAL);
}


static I286_NOINLINE void opAAA_AAS(bool aas)
{
  if ((vAL & 0x0f) > 9 || g.AF) {
    vAX += aas ? -0x106 : 0x106;
    g.AF = g.CF = 1;
  } else
    g.AF = g.CF = 0;
  vAL &= 0x0f;
  setSZP<8>(vAL);
}


// evaluates condition of Jcc (opcodes 0x70..0x7f)
static I286_INLINE bool condition(uint8_t op)
{
  bool r;
  switch ((op >> 1) & 7) {
    case 0:  r = g.OF;                   break;  // JO
    case 1:  r = g.CF;                   break;  // JB
    case 2:  r = g.ZF;                   break;  // JZ
    case 3:  r = g.CF | g.ZF;            break;  // JBE
    case 4:  r = g.SF;                   break;  // JS
    case 5:  r = parity[g.PFb];          break;  // JP
    case 6:  r = g.SF ^ g.OF;            break;  // JL
    default: r = g.ZF | (g.SF ^ g.OF);   break;  // JLE
  }
  return r ^ (op & 1);
}



/////////////////////////////////////////////////////////////////////////////
// Task switch


static void taskSwitch(uint16_t sel, int reason, uint16_t nextIP);


// reads SS:SP for privilege level pl from current TSS
static void stackFromTSS(int pl, uint16_t & ss, uint16_t & sp, int ext)
{
  uint32_t off = TSS_SP0 + pl * 4;
  if (!g.tr.valid || off + 3 > g.tr.limit)
    FAULT_TS((g.tr.sel & 0xfffc) | ext);
  sp = physRd16(g.tr.base + off);
  ss = physRd16(g.tr.base + off + 2);
}


static void taskSwitch(uint16_t sel, int reason, uint16_t nextIP)
{
  // new TSS descriptor (must be in GDT)
  Desc nd;
  uint32_t ndAddr;
  int errVector = reason == TS_IRET ? EXC_TS : EXC_GP;
  if (sel & 4)
    fault(errVector, sel & 0xfffc);
  readDescOrFault(sel, nd, errVector, 0, &ndAddr);
  int expectedType = reason == TS_IRET ? SYS_TSS_BUSY : SYS_TSS_AVAIL;
  if (nd.isSeg() || nd.type() != expectedType)
    fault(errVector, sel & 0xfffc);
  if (!nd.present())
    FAULT_NP(sel & 0xfffc);
  if (nd.w0 < TSS_MINLIMIT)
    FAULT_TS(sel & 0xfffc);

  // current TSS
  if (!g.tr.valid || g.tr.limit < TSS_MINLIMIT)
    FAULT_TS(g.tr.sel & 0xfffc);

  uint32_t const ob = g.tr.base;
  uint32_t const nb = nd.base();

  // save current state
  uint16_t flags = makeFlags();
  if (reason == TS_IRET)
    flags &= ~0x4000;   // clear NT
  physWr16(ob + TSS_IP, nextIP);
  physWr16(ob + TSS_FLAGS, flags);
  for (int i = 0; i < 8; ++i)
    physWr16(ob + TSS_AX + i * 2, g.r.w[i]);
  for (int i = 0; i < 4; ++i)
    physWr16(ob + TSS_ES + i * 2, g.s[i].sel);

  // old TSS no more busy (JMP, IRET)
  if (reason == TS_JMP || reason == TS_IRET) {
    Desc od;
    uint32_t odAddr;
    if (readDesc(g.tr.sel, od, &odAddr))
      physWr8(odAddr + 5, od.ar & ~0x02);
  }

  // nested task (CALL, INT): backlink
  if (reason == TS_CALL || reason == TS_INT)
    physWr16(nb + TSS_BACKLINK, g.tr.sel);

  // new TSS busy
  if (reason != TS_IRET)
    physWr8(ndAddr + 5, nd.ar | 0x02);

  // load TR
  g.tr.sel   = sel;
  g.tr.base  = nb;
  g.tr.limit = nd.w0;
  g.tr.ar    = nd.ar | 0x02;
  g.tr.valid = true;

  g.msw |= MSW_TS;

  // load state from the new TSS
  g.ip = physRd16(nb + TSS_IP);
  setFlagsAll(physRd16(nb + TSS_FLAGS));
  if (reason == TS_CALL || reason == TS_INT)
    g.NT = 1;
  for (int i = 0; i < 8; ++i)
    g.r.w[i] = physRd16(nb + TSS_AX + i * 2);
  uint16_t sels[4];
  for (int i = 0; i < 4; ++i)
    sels[i] = physRd16(nb + TSS_ES + i * 2);
  uint16_t ldtSel = physRd16(nb + TSS_LDT);

  // from now on faults belong to the new task
  for (int i = 0; i < 4; ++i) {
    g.s[i].sel   = sels[i];
    g.s[i].valid = false;
    recalcSeg(g.s[i]);
  }
  g.ldtr.sel   = ldtSel;
  g.ldtr.valid = false;
  g.cpl        = sels[CSi] & 3;
  g.ip0        = g.ip;
  g.sp0        = vSP;

  // LDT
  if ((ldtSel & 0xfffc) != 0) {
    Desc ld;
    if ((ldtSel & 4) || !readDesc(ldtSel, ld) || ld.isSeg() || ld.type() != SYS_LDT)
      FAULT_TS(ldtSel & 0xfffc);
    if (!ld.present())
      FAULT_TS(ldtSel & 0xfffc);
    g.ldtr.base  = ld.base();
    g.ldtr.limit = ld.w0;
    g.ldtr.ar    = ld.ar;
    g.ldtr.valid = true;
  }

  // CS
  {
    uint16_t cs = sels[CSi];
    Desc d;
    if ((cs & 0xfffc) == 0 || !readDesc(cs, d) || !d.isCode())
      FAULT_TS(cs & 0xfffc);
    if ((d.ar & AR_CONF) ? d.dpl() > (cs & 3) : d.dpl() != (cs & 3))
      FAULT_TS(cs & 0xfffc);
    if (!d.present())
      FAULT_NP(cs & 0xfffc);
    setCS(cs, d, cs & 3);
  }

  // SS
  {
    uint16_t ss = sels[SSi];
    Desc d;
    if ((ss & 0xfffc) == 0 || !readDesc(ss, d) || !isWritableData(d) || (ss & 3) != g.cpl || d.dpl() != g.cpl)
      FAULT_TS(ss & 0xfffc);
    if (!d.present())
      FAULT_SS(ss & 0xfffc);
    setAccessed(ss, d);
    setSegFromDesc(g.s[SSi], ss, d);
  }

  // DS, ES
  for (int sr : { DSi, ESi }) {
    uint16_t s = sels[sr];
    if ((s & 0xfffc) == 0)
      continue;
    Desc d;
    if (!readDesc(s, d) || !d.isSeg() || (d.isCode() && (d.ar & AR_READ) == 0))
      FAULT_TS(s & 0xfffc);
    if (d.isData() || (d.ar & AR_CONF) == 0) {
      int rpl = s & 3;
      if ((rpl > g.cpl ? rpl : g.cpl) > d.dpl())
        FAULT_TS(s & 0xfffc);
    }
    if (!d.present())
      FAULT_NP(s & 0xfffc);
    setAccessed(s, d);
    setSegFromDesc(g.s[sr], s, d);
  }

  if (g.ip > g.s[CSi].limit)
    FAULT_GP(0);
}



/////////////////////////////////////////////////////////////////////////////
// Interrupts and exceptions


static void shutdownCPU()
{
  g.shutdown = true;
  if (g.shutdownCallback)
    g.shutdownCallback(g.context);
}


// real mode interrupt: retIP is the return address
static void realInterrupt(uint8_t num, uint16_t retIP)
{
  g.ip = retIP;

  // host handled interrupt?
  if (g.interrupt && g.interrupt(g.context, num))
    return;

  uint32_t vaddr = (uint32_t)num * 4;
  if (vaddr + 3 > g.idtr.limit) {
    if (num == EXC_DF)
      shutdownCPU();
    else
      fault(EXC_DF, -1);
    return;
  }
  uint16_t newIP = physRd16(g.idtr.base + vaddr);
  uint16_t newCS = physRd16(g.idtr.base + vaddr + 2);

  push16(makeFlags());
  push16(g.s[CSi].sel);
  push16(retIP);

  loadSegReal(CSi, newCS);
  g.ip = newIP;

  g.TF = g.IF = 0;
  g.noTrap = true;
}


// protected mode interrupt or exception
//   soft : INT n, INT 3, INTO (the gate DPL is checked)
//   ext  : 1 for hardware interrupts and exceptions (EXT bit of error codes)
//   err  : error code to push (-1 = none)
static void pmInterrupt(uint8_t vec, uint16_t retIP, int err, bool soft, int ext)
{
  int const idtErr = vec * 8 + 2 + ext;

  if ((uint32_t)vec * 8 + 7 > g.idtr.limit)
    FAULT_GP(idtErr);

  uint32_t ga = g.idtr.base + vec * 8;
  Desc gate;
  gate.w0 = physRd16(ga);
  gate.w1 = physRd16(ga + 2);
  gate.b4 = physRd8(ga + 4);
  gate.ar = physRd8(ga + 5);

  int type = gate.type();
  if (gate.isSeg() || (type != SYS_TASKGATE && type != SYS_INTGATE && type != SYS_TRAPGATE))
    FAULT_GP(idtErr);
  if (soft && gate.dpl() < g.cpl)
    FAULT_GP(idtErr);
  if (!gate.present())
    FAULT_NP(idtErr);

  if (type == SYS_TASKGATE) {
    taskSwitch(gate.w1, TS_INT, retIP);
    if (err >= 0) {
      checkPushRoom(g.s[SSi], vSP, 2, 0);
      push16(err);
    }
    return;
  }

  // interrupt or trap gate
  uint16_t csSel = gate.w1;
  if ((csSel & 0xfffc) == 0)
    FAULT_GP(ext);
  Desc cs;
  readDescOrFault(csSel, cs, EXC_GP, ext);
  if (!cs.isCode() || cs.dpl() > g.cpl)
    FAULT_GP((csSel & 0xfffc) | ext);
  if (!cs.present())
    FAULT_NP((csSel & 0xfffc) | ext);

  uint16_t const flags = makeFlags();
  int const frameSize = err >= 0 ? 8 : 6;

  if ((cs.ar & AR_CONF) == 0 && cs.dpl() < g.cpl) {

    // inner privilege level, stack from TSS
    int newCPL = cs.dpl();
    uint16_t newSS, newSP;
    stackFromTSS(newCPL, newSS, newSP, ext);
    Desc ssd;
    validateStackSeg(newSS, newCPL, ssd, EXC_TS, ext);
    Seg ns;
    setSegFromDesc(ns, newSS, ssd);
    checkPushRoom(ns, newSP, frameSize + 4, (newSS & 0xfffc) | ext);
    if (gate.w0 > cs.w0)
      FAULT_GP(ext);

    // commit
    uint16_t oldSS = g.s[SSi].sel;
    uint16_t oldSP = vSP;
    uint16_t oldCS = g.s[CSi].sel;
    setAccessed(newSS, ssd);
    g.s[SSi] = ns;
    vSP = newSP;
    push16(oldSS);
    push16(oldSP);
    push16(flags);
    push16(oldCS);
    push16(retIP);
    if (err >= 0)
      push16(err);
    setCS(csSel, cs, newCPL);

  } else if ((cs.ar & AR_CONF) || cs.dpl() == g.cpl) {

    // same privilege level
    checkPushRoom(g.s[SSi], vSP, frameSize, ext);
    if (gate.w0 > cs.w0)
      FAULT_GP(ext);
    push16(flags);
    push16(g.s[CSi].sel);
    push16(retIP);
    if (err >= 0)
      push16(err);
    setCS(csSel, cs, g.cpl);

  } else
    FAULT_GP((csSel & 0xfffc) | ext);

  g.ip = gate.w0;
  g.TF = 0;
  g.noTrap = true;
  g.NT = 0;
  if (type == SYS_INTGATE)
    g.IF = 0;
}


static void interrupt(uint8_t vec, uint16_t retIP, int err, bool soft, int ext)
{
  g.halted = false;
  if (g.pe)
    pmInterrupt(vec, retIP, err, soft, ext);
  else
    realInterrupt(vec, retIP);
}


// software interrupt (INT n, INT 3, INTO)
static void softInterrupt(uint8_t vec, uint16_t retIP)
{
  interrupt(vec, retIP, -1, true, 0);
}


static bool hasErrorCode(int vec)
{
  return vec == EXC_DF || (vec >= EXC_TS && vec <= EXC_GP);
}


static bool contributory(int vec)
{
  return vec == EXC_DE || (vec >= EXC_TS && vec <= EXC_GP);
}


// called (by run()) after a fault aborted an instruction
static void handleFault()
{
  int vec = g.excVector;
  int err = g.excError;

  // restart the faulting instruction
  g.ip = g.ip0;
  vSP  = g.sp0;

  if (g.delivering >= 0) {
    // fault while delivering an exception
    if (g.delivering == EXC_DF) {
      g.delivering = -1;
      shutdownCPU();
      return;
    }
    if (contributory(g.delivering) && contributory(vec)) {
      vec = EXC_DF;
      err = 0;
    }
  }

  if (g.pe && hasErrorCode(vec) && err < 0)
    err = 0;
  if (!g.pe)
    err = -1;

  g.delivering = vec;
  interrupt(vec, g.ip, err, false, 1);
  g.delivering = -1;
}



/////////////////////////////////////////////////////////////////////////////
// Far transfers


static void jmpFar(uint16_t sel, uint16_t off, uint16_t nextIP)
{
  if (!g.pe) {
    loadSegReal(CSi, sel);
    g.ip = off;
    return;
  }

  if ((sel & 0xfffc) == 0)
    FAULT_GP(0);
  Desc d;
  readDescOrFault(sel, d, EXC_GP);
  int rpl = sel & 3;

  if (d.isSeg()) {
    if (!d.isCode())
      FAULT_GP(sel & 0xfffc);
    if (d.ar & AR_CONF) {
      if (d.dpl() > g.cpl)
        FAULT_GP(sel & 0xfffc);
    } else if (rpl > g.cpl || d.dpl() != g.cpl)
      FAULT_GP(sel & 0xfffc);
    if (!d.present())
      FAULT_NP(sel & 0xfffc);
    if (off > d.w0)
      FAULT_GP(0);
    setCS(sel, d, g.cpl);
    g.ip = off;
    return;
  }

  switch (d.type()) {

    case SYS_CALLGATE:
    {
      if (d.dpl() < g.cpl || d.dpl() < rpl)
        FAULT_GP(sel & 0xfffc);
      if (!d.present())
        FAULT_NP(sel & 0xfffc);
      uint16_t tsel = d.w1;
      if ((tsel & 0xfffc) == 0)
        FAULT_GP(0);
      Desc t;
      readDescOrFault(tsel, t, EXC_GP);
      if (!t.isCode())
        FAULT_GP(tsel & 0xfffc);
      if ((t.ar & AR_CONF) ? t.dpl() > g.cpl : t.dpl() != g.cpl)
        FAULT_GP(tsel & 0xfffc);
      if (!t.present())
        FAULT_NP(tsel & 0xfffc);
      if (d.w0 > t.w0)
        FAULT_GP(0);
      setCS(tsel, t, g.cpl);
      g.ip = d.w0;
      return;
    }

    case SYS_TASKGATE:
      if (d.dpl() < g.cpl || d.dpl() < rpl)
        FAULT_GP(sel & 0xfffc);
      if (!d.present())
        FAULT_NP(sel & 0xfffc);
      taskSwitch(d.w1, TS_JMP, nextIP);
      return;

    case SYS_TSS_AVAIL:
      if (d.dpl() < g.cpl || d.dpl() < rpl)
        FAULT_GP(sel & 0xfffc);
      taskSwitch(sel, TS_JMP, nextIP);
      return;

    default:
      FAULT_GP(sel & 0xfffc);

  }
}


static void callFar(uint16_t sel, uint16_t off, uint16_t retIP)
{
  if (!g.pe) {
    uint16_t sp = vSP;
    physWr16(linW<2>(SSi, (uint16_t)(sp - 2)), g.s[CSi].sel);
    physWr16(linW<2>(SSi, (uint16_t)(sp - 4)), retIP);
    vSP = sp - 4;
    loadSegReal(CSi, sel);
    g.ip = off;
    return;
  }

  if ((sel & 0xfffc) == 0)
    FAULT_GP(0);
  Desc d;
  readDescOrFault(sel, d, EXC_GP);
  int rpl = sel & 3;

  if (d.isSeg()) {
    if (!d.isCode())
      FAULT_GP(sel & 0xfffc);
    if (d.ar & AR_CONF) {
      if (d.dpl() > g.cpl)
        FAULT_GP(sel & 0xfffc);
    } else if (rpl > g.cpl || d.dpl() != g.cpl)
      FAULT_GP(sel & 0xfffc);
    if (!d.present())
      FAULT_NP(sel & 0xfffc);
    checkPushRoom(g.s[SSi], vSP, 4, 0);
    if (off > d.w0)
      FAULT_GP(0);
    push16(g.s[CSi].sel);
    push16(retIP);
    setCS(sel, d, g.cpl);
    g.ip = off;
    return;
  }

  switch (d.type()) {

    case SYS_CALLGATE:
    {
      if (d.dpl() < g.cpl || d.dpl() < rpl)
        FAULT_GP(sel & 0xfffc);
      if (!d.present())
        FAULT_NP(sel & 0xfffc);
      uint16_t tsel = d.w1;
      if ((tsel & 0xfffc) == 0)
        FAULT_GP(0);
      Desc t;
      readDescOrFault(tsel, t, EXC_GP);
      if (!t.isCode() || t.dpl() > g.cpl)
        FAULT_GP(tsel & 0xfffc);
      if (!t.present())
        FAULT_NP(tsel & 0xfffc);

      if ((t.ar & AR_CONF) == 0 && t.dpl() < g.cpl) {

        // more privileged: stack switch
        int newCPL = t.dpl();
        uint16_t newSS, newSP;
        stackFromTSS(newCPL, newSS, newSP, 0);
        Desc ssd;
        validateStackSeg(newSS, newCPL, ssd, EXC_TS);
        Seg ns;
        setSegFromDesc(ns, newSS, ssd);
        int params = d.b4 & 0x1f;
        checkPushRoom(ns, newSP, 8 + params * 2, newSS & 0xfffc);
        if (d.w0 > t.w0)
          FAULT_GP(0);

        // parameters from old stack
        uint16_t pv[32];
        if (params) {
          checkPopRoom(0, params * 2);
          for (int i = 0; i < params; ++i)
            pv[i] = peekStack(i * 2);
        }

        // commit
        uint16_t oldSS = g.s[SSi].sel;
        uint16_t oldSP = vSP;
        uint16_t oldCS = g.s[CSi].sel;
        setAccessed(newSS, ssd);
        g.s[SSi] = ns;
        vSP = newSP;
        push16(oldSS);
        push16(oldSP);
        for (int i = params - 1; i >= 0; --i)
          push16(pv[i]);
        push16(oldCS);
        push16(retIP);
        setCS(tsel, t, newCPL);

      } else {

        // same privilege
        checkPushRoom(g.s[SSi], vSP, 4, 0);
        if (d.w0 > t.w0)
          FAULT_GP(0);
        push16(g.s[CSi].sel);
        push16(retIP);
        setCS(tsel, t, g.cpl);

      }
      g.ip = d.w0;
      return;
    }

    case SYS_TASKGATE:
      if (d.dpl() < g.cpl || d.dpl() < rpl)
        FAULT_GP(sel & 0xfffc);
      if (!d.present())
        FAULT_NP(sel & 0xfffc);
      taskSwitch(d.w1, TS_CALL, retIP);
      return;

    case SYS_TSS_AVAIL:
      if (d.dpl() < g.cpl || d.dpl() < rpl)
        FAULT_GP(sel & 0xfffc);
      taskSwitch(sel, TS_CALL, retIP);
      return;

    default:
      FAULT_GP(sel & 0xfffc);

  }
}


// RETF n (iret = false), IRET (iret = true)
static void retFar(uint16_t n, bool iret)
{
  if (!g.pe) {
    uint16_t sp = vSP;
    uint16_t newIP = physRd16(linR<2>(SSi, sp));
    uint16_t newCS = physRd16(linR<2>(SSi, (uint16_t)(sp + 2)));
    if (iret) {
      uint16_t f = physRd16(linR<2>(SSi, (uint16_t)(sp + 4)));
      setFlags(f, 0);
      vSP = sp + 6;
    } else
      vSP = sp + 4 + n;
    loadSegReal(CSi, newCS);
    g.ip = newIP;
    return;
  }

  if (iret && g.NT) {
    // return from nested task
    if (!g.tr.valid)
      FAULT_TS(0);
    uint16_t backlink = physRd16(g.tr.base + TSS_BACKLINK);
    taskSwitch(backlink, TS_IRET, g.ip);
    return;
  }

  int const frame = iret ? 6 : 4;
  checkPopRoom(0, frame);
  uint16_t newIP = peekStack(0);
  uint16_t newCS = peekStack(2);
  uint16_t newFlags = iret ? peekStack(4) : 0;

  if ((newCS & 0xfffc) == 0)
    FAULT_GP(0);
  Desc d;
  readDescOrFault(newCS, d, EXC_GP);
  int rpl = newCS & 3;
  if (rpl < g.cpl || !d.isCode())
    FAULT_GP(newCS & 0xfffc);
  if ((d.ar & AR_CONF) ? d.dpl() > rpl : d.dpl() != rpl)
    FAULT_GP(newCS & 0xfffc);
  if (!d.present())
    FAULT_NP(newCS & 0xfffc);

  int const oldCPL = g.cpl;

  if (rpl == g.cpl) {

    // same privilege level
    if (newIP > d.w0)
      FAULT_GP(0);
    setCS(newCS, d, g.cpl);
    g.ip = newIP;
    vSP += frame + n;
    if (iret)
      setFlags(newFlags, oldCPL);

  } else {

    // outer privilege level
    checkPopRoom(frame + n, 4);
    uint16_t newSP = peekStack(frame + n);
    uint16_t newSS = peekStack(frame + n + 2);
    Desc ssd;
    validateStackSeg(newSS, rpl, ssd, EXC_GP);
    if (newIP > d.w0)
      FAULT_GP(0);

    // commit
    setCS(newCS, d, rpl);
    g.ip = newIP;
    setAccessed(newSS, ssd);
    setSegFromDesc(g.s[SSi], newSS, ssd);
    vSP = newSP + n;
    if (iret)
      setFlags(newFlags, oldCPL);
    nullInaccessibleSegs();

  }
}



/////////////////////////////////////////////////////////////////////////////
// System instructions


// 0F 00: SLDT, STR, LLDT, LTR, VERR, VERW
static void opGroup6(uint8_t const * & pc, int ovr)
{
  uint8_t m = *pc++;
  int sub = (m >> 3) & 7;
  if (!g.pe)
    FAULT_UD();   // all are protected mode only
  switch (sub) {

    case 0: // SLDT
    {
      Opnd o = decodeRM16<true>(m, pc, ovr);
      wr16(o, g.ldtr.sel);
      break;
    }

    case 1: // STR
    {
      Opnd o = decodeRM16<true>(m, pc, ovr);
      wr16(o, g.tr.sel);
      break;
    }

    case 2: // LLDT
    {
      Opnd o = decodeRM16<false>(m, pc, ovr);
      checkCPL0();
      uint16_t sel = rd16(o);
      if ((sel & 0xfffc) == 0) {
        g.ldtr.sel   = sel;
        g.ldtr.valid = false;
        break;
      }
      Desc d;
      if (sel & 4)
        FAULT_GP(sel & 0xfffc);
      readDescOrFault(sel, d, EXC_GP);
      if (d.isSeg() || d.type() != SYS_LDT)
        FAULT_GP(sel & 0xfffc);
      if (!d.present())
        FAULT_NP(sel & 0xfffc);
      g.ldtr.sel   = sel;
      g.ldtr.base  = d.base();
      g.ldtr.limit = d.w0;
      g.ldtr.ar    = d.ar;
      g.ldtr.valid = true;
      break;
    }

    case 3: // LTR
    {
      Opnd o = decodeRM16<false>(m, pc, ovr);
      checkCPL0();
      uint16_t sel = rd16(o);
      if ((sel & 0xfffc) == 0 || (sel & 4))
        FAULT_GP(sel & 0xfffc);
      Desc d;
      uint32_t addr;
      readDescOrFault(sel, d, EXC_GP, 0, &addr);
      if (d.isSeg() || d.type() != SYS_TSS_AVAIL)
        FAULT_GP(sel & 0xfffc);
      if (!d.present())
        FAULT_NP(sel & 0xfffc);
      physWr8(addr + 5, d.ar | 0x02);  // busy
      g.tr.sel   = sel;
      g.tr.base  = d.base();
      g.tr.limit = d.w0;
      g.tr.ar    = d.ar | 0x02;
      g.tr.valid = true;
      break;
    }

    case 4: // VERR
    case 5: // VERW
    {
      Opnd o = decodeRM16<false>(m, pc, ovr);
      uint16_t sel = rd16(o);
      Desc d;
      bool ok = false;
      if ((sel & 0xfffc) != 0 && readDesc(sel, d) && d.isSeg()) {
        int rpl = sel & 3;
        bool privOK = (d.isCode() && (d.ar & AR_CONF)) || (d.dpl() >= g.cpl && d.dpl() >= rpl);
        if (sub == 4)
          ok = privOK && (d.isData() || (d.ar & AR_READ));
        else
          ok = privOK && isWritableData(d);
      }
      g.ZF = ok;
      break;
    }

    default:
      FAULT_UD();

  }
}


// 0F 01: SGDT, SIDT, LGDT, LIDT, SMSW, LMSW
static void opGroup7(uint8_t const * & pc, int ovr)
{
  uint8_t m = *pc++;
  int sub = (m >> 3) & 7;
  switch (sub) {

    case 0: // SGDT
    case 1: // SIDT
    {
      if (m >= 0xc0)
        FAULT_UD();
      int seg;
      uint16_t off = eaSegOff(m, pc, ovr, seg);
      DTR const & t = sub == 0 ? g.gdtr : g.idtr;
      uint32_t a = linW<6>(seg, off);
      physWr16(a, t.limit);
      physWr16(a + 2, t.base & 0xffff);
      physWr8(a + 4, t.base >> 16);
      physWr8(a + 5, 0xff);   // 80286 stores 0xFF in the 6th byte
      break;
    }

    case 2: // LGDT
    case 3: // LIDT
    {
      if (m >= 0xc0)
        FAULT_UD();
      int seg;
      uint16_t off = eaSegOff(m, pc, ovr, seg);
      checkCPL0();
      uint32_t a = linR<6>(seg, off);
      DTR & t = sub == 2 ? g.gdtr : g.idtr;
      t.limit = physRd16(a);
      t.base  = physRd16(a + 2) | ((uint32_t)physRd8(a + 4) << 16);
      break;
    }

    case 4: // SMSW
    {
      Opnd o = decodeRM16<true>(m, pc, ovr);
      wr16(o, 0xfff0 | g.msw);
      break;
    }

    case 6: // LMSW
    {
      Opnd o = decodeRM16<false>(m, pc, ovr);
      checkCPL0();
      uint16_t v = rd16(o);
      g.msw = (v & 0x0f) | (g.msw & MSW_PE);  // PE can't be cleared
      if ((g.msw & MSW_PE) && !g.pe) {
        g.pe = 1;
        recalcAllSegs();
      }
      break;
    }

    default:
      FAULT_UD();

  }
}


// LAR (lar = true), LSL (lar = false)
static void opLARLSL(uint8_t const * & pc, int ovr, bool lar)
{
  if (!g.pe)
    FAULT_UD();
  uint8_t m = *pc++;
  Opnd o = decodeRM16<false>(m, pc, ovr);
  uint16_t sel = rd16(o);
  Desc d;
  bool ok = false;
  if ((sel & 0xfffc) != 0 && readDesc(sel, d)) {
    int rpl = sel & 3;
    if (d.isSeg()) {
      ok = (d.isCode() && (d.ar & AR_CONF)) || (d.dpl() >= g.cpl && d.dpl() >= rpl);
    } else {
      int t = d.type();
      bool validType = lar ? (t >= SYS_TSS_AVAIL && t <= SYS_TASKGATE) : (t >= SYS_TSS_AVAIL && t <= SYS_TSS_BUSY);
      ok = validType && d.dpl() >= g.cpl && d.dpl() >= rpl;
    }
  }
  g.ZF = ok;
  if (ok)
    REG16((m >> 3) & 7) = lar ? (uint16_t)d.ar << 8 : d.w0;
}


// LOADALL (0F 05): loads the whole CPU state from physical address 0x800
static void opLOADALL()
{
  checkCPL0();

  auto rd = [](uint32_t a) { return physRd16(a); };

  auto loadCache = [](uint32_t a, uint32_t & base, uint16_t & limit, uint8_t & ar) {
    base  = physRd16(a) | ((uint32_t)physRd8(a + 2) << 16);
    ar    = physRd8(a + 3);
    limit = physRd16(a + 4);
  };

  uint16_t msw = rd(0x806);
  g.msw = (msw & 0x0f) | (g.msw & MSW_PE);  // PE can't be cleared
  g.pe  = g.msw & MSW_PE;

  g.tr.sel   = rd(0x816);
  setFlagsAll(rd(0x818));
  g.ip       = rd(0x81a);
  g.ldtr.sel = rd(0x81c);
  g.s[DSi].sel = rd(0x81e);
  g.s[SSi].sel = rd(0x820);
  g.s[CSi].sel = rd(0x822);
  g.s[ESi].sel = rd(0x824);
  vDI = rd(0x826);
  vSI = rd(0x828);
  vBP = rd(0x82a);
  vSP = rd(0x82c);
  vBX = rd(0x82e);
  vDX = rd(0x830);
  vCX = rd(0x832);
  vAX = rd(0x834);

  static const struct { int sr; uint32_t addr; } SEGCACHE[] = { { ESi, 0x836 }, { CSi, 0x83c }, { SSi, 0x842 }, { DSi, 0x848 } };
  for (auto const & sc : SEGCACHE) {
    Seg & s = g.s[sc.sr];
    loadCache(sc.addr, s.base, s.limit, s.ar);
    s.valid = true;
  }

  uint8_t dummy;
  loadCache(0x84e, g.gdtr.base, g.gdtr.limit, dummy);
  loadCache(0x854, g.ldtr.base, g.ldtr.limit, g.ldtr.ar);
  g.ldtr.valid = (g.ldtr.sel & 0xfffc) != 0;
  loadCache(0x85a, g.idtr.base, g.idtr.limit, dummy);
  loadCache(0x860, g.tr.base, g.tr.limit, g.tr.ar);
  g.tr.valid = (g.tr.sel & 0xfffc) != 0;

  g.cpl = g.pe ? AR_DPL(g.s[CSi].ar) : 0;
  recalcAllSegs();
}


// ARPL r/m16, r16 (63)
static void opARPL(uint8_t const * & pc, int ovr)
{
  if (!g.pe)
    FAULT_UD();
  uint8_t m = *pc++;
  Opnd o = decodeRM16<true>(m, pc, ovr);
  uint16_t dst = rd16(o);
  uint16_t src = REG16((m >> 3) & 7);
  if ((dst & 3) < (src & 3)) {
    wr16(o, (dst & ~3) | (src & 3));
    g.ZF = 1;
  } else
    g.ZF = 0;
}



/////////////////////////////////////////////////////////////////////////////
// String instructions


// op: string opcode (0x6c..0x6f, 0xa4..0xa7, 0xaa..0xaf)
// rep: 0 = no REP, 1 = REPNE/REPNZ, 2 = REP/REPE/REPZ
// registers are updated at every iteration: a fault leaves the instruction restartable
static I286_NOINLINE void stringOp(uint8_t op, int rep, int ovr)
{
  if (rep && vCX == 0)
    return;

  int const      srcSeg = ovr >= 0 ? ovr : DSi;
  bool const     w      = op & 1;
  uint32_t const size   = w ? 2 : 1;
  uint16_t const delta  = g.DF ? -size : size;

  switch (op) {

    // MOVSB, MOVSW
    case 0xa4:
    case 0xa5:
      // memmove() interleaves PSRAM loads and stores without MEMW, so it is not usable on ESP32 rev.1
      if (rep && !g.DF && !g.psramBug) {
        uint32_t total = (uint32_t)vCX * size;
        Seg const & ss = g.s[srcSeg];
        Seg const & ds = g.s[ESi];
        if (vSI >= ss.rlo && vSI + total - 1 <= ss.rhi && vDI >= ds.wlo && vDI + total - 1 <= ds.whi) {
          uint32_t src = (ss.base + vSI) & 0xffffff;
          uint32_t dst = (ds.base + vDI) & 0xffffff;
          uint8_t * ps = contiguousRAM<false>(src, total);
          uint8_t * pd = contiguousRAM<true>(dst, total);
          // fast path when equivalent to a sequential copy
          if (ps && pd && (pd <= ps || pd >= ps + total)) {
            memmove(pd, ps, total);
            vSI += total;
            vDI += total;
            vCX  = 0;
            return;
          }
        }
      }
      do {
        if (w)
          physWr16(linW<2>(ESi, vDI), physRd16(linR<2>(srcSeg, vSI)));
        else
          physWr8(linW<1>(ESi, vDI), physRd8(linR<1>(srcSeg, vSI)));
        PSRAM_WORKAROUND2
        vSI += delta;
        vDI += delta;
      } while (rep && --vCX);
      break;

    // STOSB, STOSW
    case 0xaa:
    case 0xab:
      if (rep && !g.DF) {
        uint32_t total = (uint32_t)vCX * size;
        Seg const & ds = g.s[ESi];
        if (vDI >= ds.wlo && vDI + total - 1 <= ds.whi) {
          uint8_t * pd = contiguousRAM<true>(ds.base + vDI, total);
          if (pd) {
            if (!w || vAL == vAH) {
              memset(pd, vAL, total);
            } else {
              u16a * p = (u16a *)pd;
              uint16_t v = vAX;
              for (uint32_t i = 0, n = vCX; i < n; ++i)
                p[i] = v;
            }
            vDI += total;
            vCX  = 0;
            return;
          }
        }
      }
      do {
        if (w)
          physWr16(linW<2>(ESi, vDI), vAX);
        else
          physWr8(linW<1>(ESi, vDI), vAL);
        PSRAM_WORKAROUND2
        vDI += delta;
      } while (rep && --vCX);
      break;

    // LODSB, LODSW
    case 0xac:
    case 0xad:
      do {
        if (w)
          vAX = physRd16(linR<2>(srcSeg, vSI));
        else
          vAL = physRd8(linR<1>(srcSeg, vSI));
        vSI += delta;
      } while (rep && --vCX);
      break;

    // CMPSB, CMPSW, SCASB, SCASW
    case 0xa6:
    case 0xa7:
    case 0xae:
    case 0xaf:
    {
      bool const scas       = op >= 0xae;
      bool const whileEqual = (rep == 2);
      while (true) {
        uint32_t a, b;
        if (scas) {
          a = w ? vAX : vAL;
          b = w ? physRd16(linR<2>(ESi, vDI)) : physRd8(linR<1>(ESi, vDI));
        } else {
          a = w ? physRd16(linR<2>(srcSeg, vSI)) : physRd8(linR<1>(srcSeg, vSI));
          b = w ? physRd16(linR<2>(ESi, vDI)) : physRd8(linR<1>(ESi, vDI));
          vSI += delta;
        }
        vDI += delta;
        if (w)
          opSUB<16>(a, b, 0);
        else
          opSUB<8>(a, b, 0);
        if (!rep || --vCX == 0 || g.ZF != whileEqual)
          break;
      }
      break;
    }

    // INSB, INSW
    case 0x6c:
    case 0x6d:
      checkIOPL();
      do {
        uint32_t dst = w ? linW<2>(ESi, vDI) : linW<1>(ESi, vDI);
        if (w)
          physWr16(dst, g.readPort(g.context, vDX) | (g.readPort(g.context, (uint16_t)(vDX + 1)) << 8));
        else
          physWr8(dst, g.readPort(g.context, vDX));
        vDI += delta;
      } while (rep && --vCX);
      break;

    // OUTSB, OUTSW
    default:
      checkIOPL();
      do {
        if (w) {
          uint16_t v = physRd16(linR<2>(srcSeg, vSI));
          g.writePort(g.context, vDX, v & 0xff);
          g.writePort(g.context, (uint16_t)(vDX + 1), v >> 8);
        } else
          g.writePort(g.context, vDX, physRd8(linR<1>(srcSeg, vSI)));
        vSI += delta;
      } while (rep && --vCX);
      break;

  }
}



// ESC (0xD8..0xDF): 80287 instructions, NOPs without the coprocessor. pc = ModRM byte, returns the next instruction.
// The operand is checked before the coprocessor executes the instruction, which can't fault later. A segment limit
// violation is always #GP or #SS (not the "processor extension segment overrun", exception 9)
static I286_NOINLINE uint8_t const * opESC(uint8_t op, uint8_t const * pc, int ovr)
{
  uint8_t m = *pc++;
  if (m >= 0xc0) {
    if (i8087::installed()) {
      bool irq = i8087::interruptRequest();
      i8087::setPointers(g.s[CSi].sel, g.ip0, 0, 0);
      i8087::execute(op, m, nullptr);
      if (op == 0xdf && m == 0xe0)    // FSTSW AX
        vAX = i8087::statusWord();
      // unmasked exception: the interrupt request is delivered at once
      g.breakRun |= i8087::interruptRequest() && !irq;
    }
    return pc;
  }

  int seg;
  uint16_t off = eaSegOff(m, pc, ovr, seg);
  if (!i8087::installed())
    return pc;

  int size = i8087::memOperand(op, m);
  uint8_t data[94];
  uint32_t lin = 0;
  if (size) {
    Seg const & s = g.s[seg];
    uint32_t last = (uint32_t)off + (size > 0 ? size : -size) - 1;
    if (size > 0 ? (off < s.rlo || last > s.rhi) : (off < s.wlo || last > s.whi))
      segFault(seg);
    lin = s.base + off;
    for (int i = 0; i < size; ++i)
      data[i] = physRd8(lin + i);
  }
  bool irq = i8087::interruptRequest();
  i8087::setPointers(g.s[CSi].sel, g.ip0, g.s[seg].sel, off);
  if (i8087::execute(op, m, data))
    for (int i = 0; i < -size; ++i)
      physWr8(lin + i, data[i]);
  g.breakRun |= i8087::interruptRequest() && !irq;
  return pc;
}



/////////////////////////////////////////////////////////////////////////////
// Instructions execution


// code pointer at CS:ip
static I286_INLINE uint8_t const * codePtr(uint16_t ip)
{
  Seg const & cs = g.s[CSi];
  if (I286_UNLIKELY(ip > cs.limit))
    FAULT_GP(0);
  uint32_t lin = (cs.base + ip) & 0xffffff;
  uint8_t * p = hostPtr(lin);
  if (I286_LIKELY(p != nullptr))
    return p;
  // slow path (video memory, unmapped)
  for (int i = 0; i < (int)sizeof(g.fetchBuf); ++i)
    g.fetchBuf[i] = slowRd8(lin + i);
  return g.fetchBuf;
}


// Executes a single instruction (including its prefixes).
// Returns true when the next instruction must be executed immediately (interrupts inhibited).
static I286_INLINE bool execInstruction()
{
  uint16_t const        ip0   = g.ip;
  uint8_t const * const start = codePtr(ip0);
  uint8_t const *       pc    = start;

  int  ovr    = -1;   // segment override (-1 = none)
  int  rep    = 0;    // 0 = none, 1 = REPNE/REPNZ, 2 = REP/REPE/REPZ
  bool reloop = false;

  // used by ALU instructions group
  int      aluOp;
  Opnd     aluDst = { nullptr, 0 };
  uint32_t aluA, aluB;
  bool     aluW;

  uint8_t op;

  #define NEXTIP ((uint16_t)(ip0 + (uint16_t)(pc - start)))

fetch:
  op = *pc++;

  switch (op) {

    // ADD, OR, ADC, SBB, AND, SUB, XOR, CMP  (r/m,reg  reg,r/m  acc,imm)
    // Register-register and accumulator-immediate forms have their own case for each operation (constant operation,
    // no operand descriptor); memory operands go through the generic code below
    #define ALU_FAST(OPC) \
    case OPC + 0: \
      if (*pc >= 0xc0) { \
        uint8_t m = *pc++; \
        uint8_t & d = REG8(m & 7); \
        uint32_t r = alu<8>(OPC >> 3, d, REG8((m >> 3) & 7)); \
        if ((OPC >> 3) != 7) d = r; \
        goto done; \
      } \
      goto aluGeneric; \
    case OPC + 1: \
      if (*pc >= 0xc0) { \
        uint8_t m = *pc++; \
        auto & d = REG16(m & 7); \
        uint32_t r = alu<16>(OPC >> 3, d, REG16((m >> 3) & 7)); \
        if ((OPC >> 3) != 7) d = r; \
        goto done; \
      } \
      goto aluGeneric; \
    case OPC + 2: \
      if (*pc >= 0xc0) { \
        uint8_t m = *pc++; \
        uint8_t & d = REG8((m >> 3) & 7); \
        uint32_t r = alu<8>(OPC >> 3, d, REG8(m & 7)); \
        if ((OPC >> 3) != 7) d = r; \
        goto done; \
      } \
      goto aluGeneric; \
    case OPC + 3: \
      if (*pc >= 0xc0) { \
        uint8_t m = *pc++; \
        auto & d = REG16((m >> 3) & 7); \
        uint32_t r = alu<16>(OPC >> 3, d, REG16(m & 7)); \
        if ((OPC >> 3) != 7) d = r; \
        goto done; \
      } \
      goto aluGeneric; \
    case OPC + 4: \
    { \
      uint32_t r = alu<8>(OPC >> 3, vAL, *pc++); \
      if ((OPC >> 3) != 7) vAL = r; \
      goto done; \
    } \
    case OPC + 5: \
    { \
      uint32_t r = alu<16>(OPC >> 3, vAX, fetch16(pc)); \
      if ((OPC >> 3) != 7) vAX = r; \
      goto done; \
    }
    ALU_FAST(0x00)
    ALU_FAST(0x08)
    ALU_FAST(0x10)
    ALU_FAST(0x18)
    ALU_FAST(0x20)
    ALU_FAST(0x28)
    ALU_FAST(0x30)
    ALU_FAST(0x38)
    #undef ALU_FAST
    {
    aluGeneric:
      aluOp = op >> 3;
      switch (op & 7) {
        case 0: // r/m8, reg8
        {
          uint8_t m = *pc++;
          aluDst = aluOp == 7 ? decodeRM8<false>(m, pc, ovr) : decodeRM8<true>(m, pc, ovr);
          aluA   = rd8(aluDst);
          aluB   = REG8((m >> 3) & 7);
          aluW   = false;
          break;
        }
        case 1: // r/m16, reg16
        {
          uint8_t m = *pc++;
          aluDst = aluOp == 7 ? decodeRM16<false>(m, pc, ovr) : decodeRM16<true>(m, pc, ovr);
          aluA   = rd16(aluDst);
          aluB   = REG16((m >> 3) & 7);
          aluW   = true;
          break;
        }
        case 2: // reg8, r/m8
        {
          uint8_t m = *pc++;
          Opnd s = decodeRM8<false>(m, pc, ovr);
          aluB     = rd8(s);
          aluDst.p = &REG8((m >> 3) & 7);
          aluA     = *aluDst.p;
          aluW     = false;
          break;
        }
        case 3: // reg16, r/m16
        {
          uint8_t m = *pc++;
          Opnd s = decodeRM16<false>(m, pc, ovr);
          aluB     = rd16(s);
          aluDst.p = (uint8_t *) &REG16((m >> 3) & 7);
          aluA     = *(u16a *)aluDst.p;
          aluW     = true;
          break;
        }
        case 4: // AL, imm8
          aluDst.p = &vAL;
          aluA     = vAL;
          aluB     = *pc++;
          aluW     = false;
          break;
        default: // AX, imm16
          aluDst.p = (uint8_t *) &vAX;
          aluA     = vAX;
          aluB     = fetch16(pc);
          aluW     = true;
          break;
      }
      goto aluExec;
    }

    // PUSH ES, PUSH CS, PUSH SS, PUSH DS
    case 0x06:
    case 0x0e:
    case 0x16:
    case 0x1e:
      push16(g.s[op >> 3].sel);
      break;

    // POP ES, POP SS, POP DS
    case 0x07:
    case 0x17:
    case 0x1f:
    {
      uint16_t v = peekStack(0);
      loadSeg(op >> 3, v);
      vSP += 2;
      reloop = (op == 0x17);  // POP SS inhibits interrupts until next instruction
      g.noTrap |= reloop;
      break;
    }

    // two bytes opcodes (80286 system instructions)
    case 0x0f:
    {
      uint8_t op2 = *pc++;
      switch (op2) {
        case 0x00:
          opGroup6(pc, ovr);
          break;
        case 0x01:
          opGroup7(pc, ovr);
          break;
        case 0x02:  // LAR
        case 0x03:  // LSL
          opLARLSL(pc, ovr, op2 == 0x02);
          break;
        case 0x05:  // LOADALL
          opLOADALL();
          return false;
        case 0x06:  // CLTS
          checkCPL0();
          g.msw &= ~MSW_TS;
          break;
        default:
          FAULT_UD();
      }
      break;
    }

    // SEG ES, SEG CS, SEG SS, SEG DS
    case 0x26:
    case 0x2e:
    case 0x36:
    case 0x3e:
      ovr = (op >> 3) & 3;
      goto fetch;

    // DAA
    case 0x27:
      opDAA_DAS(false);
      break;

    // DAS
    case 0x2f:
      opDAA_DAS(true);
      break;

    // AAA
    case 0x37:
      opAAA_AAS(false);
      break;

    // AAS
    case 0x3f:
      opAAA_AAS(true);
      break;

    // INC reg16
    case 0x40 ... 0x47:
      REG16(op & 7) = opINC<16>(REG16(op & 7));
      break;

    // DEC reg16
    case 0x48 ... 0x4f:
      REG16(op & 7) = opDEC<16>(REG16(op & 7));
      break;

    // PUSH reg16 (PUSH SP pushes the value before decrement, as 80286)
    case 0x50 ... 0x57:
      push16(REG16(op & 7));
      break;

    // POP reg16
    case 0x58 ... 0x5f:
    {
      uint16_t v = pop16();
      REG16(op & 7) = v;
      break;
    }

    // PUSHA
    case 0x60:
    {
      checkPushRoom(g.s[SSi], vSP, 16, 0);
      uint16_t t = vSP;
      push16(vAX);
      push16(vCX);
      push16(vDX);
      push16(vBX);
      push16(t);
      push16(vBP);
      push16(vSI);
      push16(vDI);
      break;
    }

    // POPA
    case 0x61:
    {
      checkPopRoom(0, 16);
      vDI = peekStack(0);
      vSI = peekStack(2);
      vBP = peekStack(4);
      vBX = peekStack(8);
      vDX = peekStack(10);
      vCX = peekStack(12);
      vAX = peekStack(14);
      vSP += 16;
      break;
    }

    // BOUND reg16, m16&16
    case 0x62:
    {
      uint8_t m = *pc++;
      if (m >= 0xc0)
        FAULT_UD();
      int seg;
      uint16_t off = eaSegOff(m, pc, ovr, seg);
      uint32_t a = linR<4>(seg, off);
      int16_t v = REG16((m >> 3) & 7);
      if (v < (int16_t)physRd16(a) || v > (int16_t)physRd16(a + 2))
        fault(EXC_BR, -1);
      break;
    }

    // ARPL r/m16, r16
    case 0x63:
      opARPL(pc, ovr);
      break;

    // PUSH imm16
    case 0x68:
      push16(fetch16(pc));
      break;

    // IMUL reg16, r/m16, imm16
    // IMUL reg16, r/m16, imm8
    case 0x69:
    case 0x6b:
    {
      uint8_t m = *pc++;
      Opnd s = decodeRM16<false>(m, pc, ovr);
      int32_t a = (int16_t)rd16(s);
      int32_t b = (op == 0x69) ? (int16_t)fetch16(pc) : (int8_t)*pc++;
      int32_t p = a * b;
      REG16((m >> 3) & 7) = p;
      g.CF = g.OF = p != (int16_t)p;
      setSZP<16>(p);
      break;
    }

    // PUSH imm8
    case 0x6a:
      push16((int8_t)*pc++);
      break;

    // INSB, INSW, OUTSB, OUTSW
    case 0x6c ... 0x6f:
      g.ip = NEXTIP;
      stringOp(op, rep, ovr);
      return false;

    // Jcc
    case 0x70 ... 0x7f:
    {
      int8_t d = *pc++;
      g.ip = NEXTIP + (condition(op) ? d : 0);
      return false;
    }

    // ADD, OR, ADC, SBB, AND, SUB, XOR, CMP  r/m, imm
    case 0x80 ... 0x83:
    {
      uint8_t m = *pc++;
      aluOp = (m >> 3) & 7;
      if (op & 1) {
        aluDst = aluOp == 7 ? decodeRM16<false>(m, pc, ovr) : decodeRM16<true>(m, pc, ovr);
        aluA   = rd16(aluDst);
        aluB   = (op == 0x83) ? (uint16_t)(int8_t)*pc++ : fetch16(pc);
        aluW   = true;
      } else {
        aluDst = aluOp == 7 ? decodeRM8<false>(m, pc, ovr) : decodeRM8<true>(m, pc, ovr);
        aluA   = rd8(aluDst);
        aluB   = *pc++;
        aluW   = false;
      }
      goto aluExec;
    }

    // TEST r/m8, reg8
    case 0x84:
    {
      uint8_t m = *pc++;
      Opnd o = decodeRM8<false>(m, pc, ovr);
      opLOG<8>(rd8(o) & REG8((m >> 3) & 7));
      break;
    }

    // TEST r/m16, reg16
    case 0x85:
    {
      uint8_t m = *pc++;
      Opnd o = decodeRM16<false>(m, pc, ovr);
      opLOG<16>(rd16(o) & REG16((m >> 3) & 7));
      break;
    }

    // XCHG reg8, r/m8
    case 0x86:
    {
      uint8_t m = *pc++;
      Opnd o = decodeRM8<true>(m, pc, ovr);
      uint8_t & r = REG8((m >> 3) & 7);
      uint8_t t = rd8(o);
      wr8(o, r);
      r = t;
      break;
    }

    // XCHG reg16, r/m16
    case 0x87:
    {
      uint8_t m = *pc++;
      Opnd o = decodeRM16<true>(m, pc, ovr);
      uint16_t & r = REG16((m >> 3) & 7);
      uint16_t t = rd16(o);
      wr16(o, r);
      r = t;
      break;
    }

    // MOV r/m8, reg8
    case 0x88:
    {
      uint8_t m = *pc++;
      Opnd o = decodeRM8<true>(m, pc, ovr);
      wr8(o, REG8((m >> 3) & 7));
      break;
    }

    // MOV r/m16, reg16
    case 0x89:
    {
      uint8_t m = *pc++;
      Opnd o = decodeRM16<true>(m, pc, ovr);
      wr16(o, REG16((m >> 3) & 7));
      break;
    }

    // MOV reg8, r/m8
    case 0x8a:
    {
      uint8_t m = *pc++;
      Opnd o = decodeRM8<false>(m, pc, ovr);
      REG8((m >> 3) & 7) = rd8(o);
      break;
    }

    // MOV reg16, r/m16
    case 0x8b:
    {
      uint8_t m = *pc++;
      Opnd o = decodeRM16<false>(m, pc, ovr);
      REG16((m >> 3) & 7) = rd16(o);
      break;
    }

    // MOV r/m16, sreg
    case 0x8c:
    {
      uint8_t m = *pc++;
      if (m & 0x20)
        FAULT_UD();
      Opnd o = decodeRM16<true>(m, pc, ovr);
      wr16(o, g.s[(m >> 3) & 3].sel);
      break;
    }

    // LEA reg16, mem
    case 0x8d:
    {
      uint8_t m = *pc++;
      if (m >= 0xc0)
        FAULT_UD();
      int seg;
      REG16((m >> 3) & 7) = eaOffset(m, pc, seg);
      break;
    }

    // MOV sreg, r/m16
    case 0x8e:
    {
      uint8_t m = *pc++;
      int sr = (m >> 3) & 7;
      if (sr == CSi || sr > 3)
        FAULT_UD();
      Opnd o = decodeRM16<false>(m, pc, ovr);
      loadSeg(sr, rd16(o));
      reloop = (sr == SSi);  // MOV SS inhibits interrupts until next instruction
      g.noTrap |= reloop;
      break;
    }

    // POP r/m16
    case 0x8f:
    {
      uint8_t m = *pc++;
      uint16_t v = peekStack(0);
      vSP += 2;   // operand address computed with SP already incremented
      Opnd o = decodeRM16<true>(m, pc, ovr);
      wr16(o, v);
      break;
    }

    // NOP
    case 0x90:
      break;

    // XCHG AX, reg16
    case 0x91 ... 0x97:
    {
      uint16_t t = vAX;
      vAX = REG16(op & 7);
      REG16(op & 7) = t;
      break;
    }

    // CBW
    case 0x98:
      vAH = (vAL & 0x80) ? 0xff : 0x00;
      break;

    // CWD
    case 0x99:
      vDX = (vAX & 0x8000) ? 0xffff : 0x0000;
      break;

    // CALL far imm16:imm16
    case 0x9a:
    {
      uint16_t newIP = fetch16(pc);
      uint16_t newCS = fetch16(pc);
      callFar(newCS, newIP, NEXTIP);
      return false;
    }

    // WAIT
    case 0x9b:
      if ((g.msw & (MSW_MP | MSW_TS)) == (MSW_MP | MSW_TS))
        fault(EXC_NM, -1);
      break;

    // PUSHF
    case 0x9c:
      push16(makeFlags());
      break;

    // POPF
    case 0x9d:
    {
      uint16_t f = pop16();
      setFlags(f, g.cpl);
      break;
    }

    // SAHF
    case 0x9e:
      setArithFlags((makeFlags() & 0xff00) | vAH);
      break;

    // LAHF
    case 0x9f:
      vAH = makeFlags();
      break;

    // MOV AL, [moffs]
    case 0xa0:
      vAL = rdMem8(ovr >= 0 ? ovr : DSi, fetch16(pc));
      break;

    // MOV AX, [moffs]
    case 0xa1:
      vAX = rdMem16(ovr >= 0 ? ovr : DSi, fetch16(pc));
      break;

    // MOV [moffs], AL
    case 0xa2:
      wrMem8(ovr >= 0 ? ovr : DSi, fetch16(pc), vAL);
      break;

    // MOV [moffs], AX
    case 0xa3:
      wrMem16(ovr >= 0 ? ovr : DSi, fetch16(pc), vAX);
      break;

    // MOVSB, MOVSW, CMPSB, CMPSW
    case 0xa4 ... 0xa7:
      g.ip = NEXTIP;
      stringOp(op, rep, ovr);
      return false;

    // TEST AL, imm8
    case 0xa8:
      opLOG<8>(vAL & *pc++);
      break;

    // TEST AX, imm16
    case 0xa9:
      opLOG<16>(vAX & fetch16(pc));
      break;

    // STOSB, STOSW, LODSB, LODSW, SCASB, SCASW
    case 0xaa ... 0xaf:
      g.ip = NEXTIP;
      stringOp(op, rep, ovr);
      return false;

    // MOV reg8, imm8
    case 0xb0 ... 0xb7:
      REG8(op & 7) = *pc++;
      break;

    // MOV reg16, imm16
    case 0xb8 ... 0xbf:
      REG16(op & 7) = fetch16(pc);
      break;

    // ROL, ROR, RCL, RCR, SHL, SHR, SAL, SAR  r/m, imm8 / 1 / CL
    case 0xc0:
    case 0xc1:
    case 0xd0 ... 0xd3:
    {
      uint8_t m = *pc++;
      if (op & 1) {
        Opnd o = decodeRM16<true>(m, pc, ovr);
        uint32_t count = (op < 0xd0) ? (*pc++ & 31) : (op & 2) ? (vCL & 31) : 1;
        if (count)
          wr16(o, shiftOp<16>((m >> 3) & 7, rd16(o), count));
      } else {
        Opnd o = decodeRM8<true>(m, pc, ovr);
        uint32_t count = (op < 0xd0) ? (*pc++ & 31) : (op & 2) ? (vCL & 31) : 1;
        if (count)
          wr8(o, shiftOp<8>((m >> 3) & 7, rd8(o), count));
      }
      break;
    }

    // RET imm16
    case 0xc2:
    {
      uint16_t n = fetch16(pc);
      uint16_t newIP = pop16();
      if (newIP > g.s[CSi].limit)
        FAULT_GP(0);
      g.ip = newIP;
      vSP += n;
      return false;
    }

    // RET
    case 0xc3:
    {
      uint16_t newIP = pop16();
      if (newIP > g.s[CSi].limit)
        FAULT_GP(0);
      g.ip = newIP;
      return false;
    }

    // LES reg16, mem
    // LDS reg16, mem
    case 0xc4:
    case 0xc5:
    {
      uint8_t m = *pc++;
      if (m >= 0xc0)
        FAULT_UD();
      int seg;
      uint16_t off = eaSegOff(m, pc, ovr, seg);
      uint32_t a = linR<4>(seg, off);
      uint16_t v = physRd16(a);
      loadSeg(op == 0xc4 ? ESi : DSi, physRd16(a + 2));
      REG16((m >> 3) & 7) = v;
      break;
    }

    // MOV r/m8, imm8
    case 0xc6:
    {
      uint8_t m = *pc++;
      Opnd o = decodeRM8<true>(m, pc, ovr);
      wr8(o, *pc++);
      break;
    }

    // MOV r/m16, imm16
    case 0xc7:
    {
      uint8_t m = *pc++;
      Opnd o = decodeRM16<true>(m, pc, ovr);
      wr16(o, fetch16(pc));
      break;
    }

    // ENTER imm16, imm8
    case 0xc8:
    {
      uint16_t size  = fetch16(pc);
      int      level = *pc++ & 31;
      push16(vBP);
      uint16_t framePtr = vSP;
      if (level > 0) {
        uint16_t bp = vBP;
        while (--level) {
          bp -= 2;
          push16(rdMem16(SSi, bp));
        }
        push16(framePtr);
      }
      uint16_t newSP = vSP - size;
      if (size)
        linW<1>(SSi, newSP);   // new stack top must be valid
      vBP = framePtr;
      vSP = newSP;
      break;
    }

    // LEAVE
    case 0xc9:
    {
      uint16_t v = physRd16(linR<2>(SSi, vBP));
      vSP = vBP + 2;
      vBP = v;
      break;
    }

    // RETF imm16
    case 0xca:
      retFar(fetch16(pc), false);
      return false;

    // RETF
    case 0xcb:
      retFar(0, false);
      return false;

    // INT 3
    case 0xcc:
      softInterrupt(EXC_BP, NEXTIP);
      return false;

    // INT imm8
    case 0xcd:
    {
      uint8_t n = *pc++;
      softInterrupt(n, NEXTIP);
      return false;
    }

    // INTO
    case 0xce:
      if (g.OF)
        softInterrupt(EXC_OF, NEXTIP);
      else
        g.ip = NEXTIP;
      return false;

    // IRET
    case 0xcf:
      g.ip = NEXTIP;
      retFar(0, true);
      return false;

    // AAM imm8
    case 0xd4:
    {
      uint8_t d = *pc++;
      if (d == 0)
        fault(EXC_DE, -1);
      vAH = vAL / d;
      vAL = vAL % d;
      opLOG<8>(vAL);
      break;
    }

    // AAD imm8
    case 0xd5:
    {
      uint8_t d = *pc++;
      vAX = (uint8_t)(vAL + d * vAH);
      opLOG<8>(vAL);
      break;
    }

    // SALC (undocumented)
    case 0xd6:
      vAL = g.CF ? 0xff : 0x00;
      break;

    // XLAT
    case 0xd7:
      vAL = rdMem8(ovr >= 0 ? ovr : DSi, (uint16_t)(vBX + vAL));
      break;

    // ESC (80287)
    case 0xd8 ... 0xdf:
      if (g.msw & (MSW_EM | MSW_TS))
        fault(EXC_NM, -1);
      pc = opESC(op, pc, ovr);
      break;

    // LOOPNZ, LOOPZ, LOOP
    case 0xe0 ... 0xe2:
    {
      int8_t d = *pc++;
      uint16_t nextIP = NEXTIP;
      if (--vCX && (op == 0xe2 || g.ZF == (op & 1)))
        nextIP += d;
      g.ip = nextIP;
      return false;
    }

    // JCXZ
    case 0xe3:
    {
      int8_t d = *pc++;
      g.ip = NEXTIP + (vCX == 0 ? d : 0);
      return false;
    }

    // IN AL, imm8
    case 0xe4:
      checkIOPL();
      vAL = g.readPort(g.context, *pc++);
      break;

    // IN AX, imm8
    case 0xe5:
    {
      checkIOPL();
      uint8_t port = *pc++;
      vAL = g.readPort(g.context, port);
      vAH = g.readPort(g.context, port + 1);
      break;
    }

    // OUT imm8, AL
    case 0xe6:
      checkIOPL();
      g.writePort(g.context, *pc++, vAL);
      break;

    // OUT imm8, AX
    case 0xe7:
    {
      checkIOPL();
      uint8_t port = *pc++;
      g.writePort(g.context, port, vAL);
      g.writePort(g.context, port + 1, vAH);
      break;
    }

    // CALL rel16
    case 0xe8:
    {
      uint16_t d = fetch16(pc);
      uint16_t nextIP = NEXTIP;
      uint16_t newIP = nextIP + d;
      if (newIP > g.s[CSi].limit)
        FAULT_GP(0);
      push16(nextIP);
      g.ip = newIP;
      return false;
    }

    // JMP rel16
    case 0xe9:
    {
      uint16_t d = fetch16(pc);
      g.ip = NEXTIP + d;
      return false;
    }

    // JMP far imm16:imm16
    case 0xea:
    {
      uint16_t newIP = fetch16(pc);
      uint16_t newCS = fetch16(pc);
      jmpFar(newCS, newIP, NEXTIP);
      return false;
    }

    // JMP rel8
    case 0xeb:
    {
      int8_t d = *pc++;
      g.ip = NEXTIP + d;
      return false;
    }

    // IN AL, DX
    case 0xec:
      checkIOPL();
      vAL = g.readPort(g.context, vDX);
      break;

    // IN AX, DX
    case 0xed:
      checkIOPL();
      vAL = g.readPort(g.context, vDX);
      vAH = g.readPort(g.context, (uint16_t)(vDX + 1));
      break;

    // OUT DX, AL
    case 0xee:
      checkIOPL();
      g.writePort(g.context, vDX, vAL);
      break;

    // OUT DX, AX
    case 0xef:
      checkIOPL();
      g.writePort(g.context, vDX, vAL);
      g.writePort(g.context, (uint16_t)(vDX + 1), vAH);
      break;

    // LOCK (0xf1 is an undocumented alias)
    case 0xf0:
    case 0xf1:
      checkIOPL();
      goto fetch;

    // REPNE/REPNZ
    case 0xf2:
      rep = 1;
      goto fetch;

    // REP/REPE/REPZ
    case 0xf3:
      rep = 2;
      goto fetch;

    // HLT
    case 0xf4:
      checkCPL0();
      g.ip     = NEXTIP;
      g.halted   = true;
      g.breakRun = true;
      return false;

    // CMC
    case 0xf5:
      g.CF ^= 1;
      break;

    // TEST, NOT, NEG, MUL, IMUL, DIV, IDIV  r/m
    case 0xf6:
    case 0xf7:
    {
      uint8_t m  = *pc++;
      int     sub = (m >> 3) & 7;
      bool const wr = sub == 2 || sub == 3;  // NOT, NEG write the operand
      if (op & 1) {
        Opnd o = wr ? decodeRM16<true>(m, pc, ovr) : decodeRM16<false>(m, pc, ovr);
        switch (sub) {
          case 0:   // TEST r/m16, imm16
          case 1:   // (undocumented alias)
            opLOG<16>(rd16(o) & fetch16(pc));
            break;
          case 2:   // NOT
            wr16(o, ~rd16(o));
            break;
          case 3:   // NEG
            wr16(o, opSUB<16>(0, rd16(o), 0));
            break;
          default:  // MUL, IMUL, DIV, IDIV
            if (!mulDiv(sub, true, rd16(o)))
              fault(EXC_DE, -1);
            break;
        }
      } else {
        Opnd o = wr ? decodeRM8<true>(m, pc, ovr) : decodeRM8<false>(m, pc, ovr);
        switch (sub) {
          case 0:   // TEST r/m8, imm8
          case 1:   // (undocumented alias)
            opLOG<8>(rd8(o) & *pc++);
            break;
          case 2:   // NOT
            wr8(o, ~rd8(o));
            break;
          case 3:   // NEG
            wr8(o, opSUB<8>(0, rd8(o), 0));
            break;
          default:  // MUL, IMUL, DIV, IDIV
            if (!mulDiv(sub, false, rd8(o)))
              fault(EXC_DE, -1);
            break;
        }
      }
      break;
    }

    // CLC, STC
    case 0xf8:
    case 0xf9:
      g.CF = op & 1;
      break;

    // CLI, STI
    case 0xfa:
    case 0xfb:
      checkIOPL();
      // STI: interrupts enabled after the next instruction
      reloop = (op == 0xfb) && !g.IF;
      g.breakRun |= reloop;
      g.IF = op & 1;
      break;

    // CLD, STD
    case 0xfc:
    case 0xfd:
      g.DF = op & 1;
      break;

    // INC r/m8, DEC r/m8
    case 0xfe:
    {
      uint8_t m = *pc++;
      int sub = (m >> 3) & 7;
      if (sub > 1)
        FAULT_UD();
      Opnd o = decodeRM8<true>(m, pc, ovr);
      wr8(o, sub == 0 ? opINC<8>(rd8(o)) : opDEC<8>(rd8(o)));
      break;
    }

    // INC, DEC, CALL, CALL far, JMP, JMP far, PUSH  r/m16
    case 0xff:
    {
      uint8_t m = *pc++;
      switch ((m >> 3) & 7) {
        case 0: // INC
        {
          Opnd o = decodeRM16<true>(m, pc, ovr);
          wr16(o, opINC<16>(rd16(o)));
          break;
        }
        case 1: // DEC
        {
          Opnd o = decodeRM16<true>(m, pc, ovr);
          wr16(o, opDEC<16>(rd16(o)));
          break;
        }
        case 2: // CALL near
        {
          Opnd o = decodeRM16<false>(m, pc, ovr);
          uint16_t newIP = rd16(o);
          if (newIP > g.s[CSi].limit)
            FAULT_GP(0);
          push16(NEXTIP);
          g.ip = newIP;
          return false;
        }
        case 3: // CALL far
        {
          if (m >= 0xc0)
            FAULT_UD();
          Opnd o = decodeMem<4, false>(m, pc, ovr);
          uint16_t newIP = rd16(o);
          uint16_t newCS = rd16hi(o);
          callFar(newCS, newIP, NEXTIP);
          return false;
        }
        case 4: // JMP near
        {
          Opnd o = decodeRM16<false>(m, pc, ovr);
          uint16_t newIP = rd16(o);
          if (newIP > g.s[CSi].limit)
            FAULT_GP(0);
          g.ip = newIP;
          return false;
        }
        case 5: // JMP far
        {
          if (m >= 0xc0)
            FAULT_UD();
          Opnd o = decodeMem<4, false>(m, pc, ovr);
          uint16_t newIP = rd16(o);
          uint16_t newCS = rd16hi(o);
          jmpFar(newCS, newIP, NEXTIP);
          return false;
        }
        case 6: // PUSH
        {
          Opnd o = decodeRM16<false>(m, pc, ovr);
          push16(rd16(o));
          break;
        }
        default:
          FAULT_UD();
      }
      break;
    }

    // 0x64..0x67, 0xf1: invalid on 80286
    default:
      FAULT_UD();

  }

  goto done;

aluExec:
  if (aluW) {
    uint32_t r = alu<16>(aluOp, aluA, aluB);
    if (aluOp != 7)
      wr16(aluDst, r);
  } else {
    uint32_t r = alu<8>(aluOp, aluA, aluB);
    if (aluOp != 7)
      wr8(aluDst, r);
  }

done:
  g.ip = NEXTIP;
  return reloop;

  #undef NEXTIP
}


void i80286::run(Tick tick)
{
  g.tick = tick;
  if (g.tickInterval < 1)
    g.tickInterval = 1;

  // Faults return here. The tick callback runs after each exception: an exception handler that faults again
  // (e.g. its first instruction is invalid) would otherwise loop forever without serving the peripherals
  if (setjmp(g.jb)) {
    handleFault();
    g.inhibitIRQ = false;
    if (!g.tick(g.context))
      return;
  }

  while (true) {

    if (I286_UNLIKELY(g.shutdown)) {
      if (!g.tick(g.context))
        return;
      continue;
    }

    // hardware interrupts
    if (g.pendingIRQ && g.IF && !g.inhibitIRQ) {
      g.pendingIRQ = false;
      g.ip0 = g.ip;
      g.sp0 = vSP;
      interrupt(g.pendingIRQIndex, g.ip, -1, false, 1);
      if (g.single)
        return;
    }

    if (!g.halted) {
      // Runs up to tickInterval instructions, less when an instruction enables the interrupts (an interrupt request
      // waiting in the interrupt controller must be delivered now: a short STI..CLI window could otherwise always
      // fall between two ticks) or halts the CPU.
      g.breakRun = false;
      int count = g.tickInterval;
      bool again;
      do {
        // Following instructions inhibits interrupts for the next instruction:
        //    MOV SS, xxx  /  POP SS  /  STI (when IF was 0)
        // They are handled by execInstruction() returning true, so the next instruction is executed immediately
        // (step(): by the next call).
        do {
          PSRAM_WORKAROUND2
          bool trap = g.TF;
          if (I286_UNLIKELY(trap))
            g.noTrap = false;
          g.ip0 = g.ip;
          g.sp0 = vSP;
          again = execInstruction();
          // single step trap after the instruction, delayed by one instruction after MOV SS and POP SS.
          // INT n handlers are not traced.
          if (I286_UNLIKELY(trap) && !g.noTrap) {
            g.ip0 = g.ip;
            g.sp0 = vSP;
            interrupt(EXC_DB, g.ip, -1, false, 1);
          }
        } while (again && !g.single);
      } while (--count && !g.breakRun);
      g.inhibitIRQ = again;   // always false when not single
    }

    if (!g.tick(g.context))
      return;

  }
}


void i80286::setTickInterval(int instructions)
{
  g.tickInterval = instructions;
}


static bool stepTick(void * context)
{
  return false;
}


void i80286::step()
{
  int interval = g.tickInterval;
  g.tickInterval = 1;
  g.single = true;
  run(stepTick);
  g.single = false;
  g.tickInterval = interval;
}



}   // namespace fabgl
