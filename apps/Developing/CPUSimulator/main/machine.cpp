/*
 * CPU Simulator: the simulated computer
 */


#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

#include "machine.h"


using fabgl::i8086;
using fabgl::i80286;
using fabgl::MC68000;
using fabgl::MOS65C02;
using fabgl::Z80;


constexpr int TicksPerSecond = 50;
constexpr int ConsoleSize    = 4096;

constexpr int TimerVector86  = 8;     // like IRQ 0 of a PC
constexpr int TimerLevel68   = 1;     // autovector 25, address 64h


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// registers and flags of the CPUs


#define REG(name, bits)  { name, bits, RegisterKind::General, false }
#define PCR(name, bits)  { name, bits, RegisterKind::PC, false }
#define SPR(name, bits)  { name, bits, RegisterKind::SP, false }
#define FLG(name, bits)  { name, bits, RegisterKind::Flags, false }
#define SEG(name)        { name, 16, RegisterKind::Segment, false }
#define OTH(name, bits)  { name, bits, RegisterKind::Other, false }

static RegisterInfo const Registers6502[] = { REG("A", 8), REG("X", 8), REG("Y", 8), SPR("S", 8), PCR("PC", 16), FLG("P", 8) };

static RegisterInfo const Registers8080[] = { REG("A", 8), REG("BC", 16), REG("DE", 16), REG("HL", 16), SPR("SP", 16), PCR("PC", 16), FLG("F", 8), OTH("IE", 1) };

static RegisterInfo const RegistersZ80[] = {
  REG("A", 8), REG("BC", 16), REG("DE", 16), REG("HL", 16), REG("IX", 16), REG("IY", 16), SPR("SP", 16), PCR("PC", 16), FLG("F", 8),
  OTH("AF'", 16), OTH("BC'", 16), OTH("DE'", 16), OTH("HL'", 16), OTH("I", 8), OTH("R", 8), OTH("IM", 2), OTH("IFF", 1)
};

static RegisterInfo const Registers86[] = {
  REG("AX", 16), REG("BX", 16), REG("CX", 16), REG("DX", 16), REG("SI", 16), REG("DI", 16), REG("BP", 16), SPR("SP", 16),
  SEG("CS"), SEG("DS"), SEG("ES"), SEG("SS"), PCR("IP", 16), FLG("FLAGS", 16),
  { "MSW", 16, RegisterKind::Other, true }                                                           // only 80286
};

static RegisterInfo const Registers68[] = {
  REG("D0", 32), REG("D1", 32), REG("D2", 32), REG("D3", 32), REG("D4", 32), REG("D5", 32), REG("D6", 32), REG("D7", 32),
  REG("A0", 32), REG("A1", 32), REG("A2", 32), REG("A3", 32), REG("A4", 32), REG("A5", 32), REG("A6", 32), SPR("A7", 32),
  PCR("PC", 32), FLG("SR", 16), OTH("USP", 32), OTH("SSP", 32)
};

static FlagInfo const Flags6502[] = {
  { 'N', 7, "Negative" }, { 'V', 6, "Overflow" }, { 'B', 4, "Break (only in the copy on the stack)" }, { 'D', 3, "Decimal mode" },
  { 'I', 2, "Interrupts disabled" }, { 'Z', 1, "Zero" }, { 'C', 0, "Carry" }
};
static FlagInfo const Flags8080[] = {
  { 'S', 7, "Sign (negative)" }, { 'Z', 6, "Zero" }, { 'A', 4, "Auxiliary carry (from bit 3)" }, { 'P', 2, "Parity even" }, { 'C', 0, "Carry" }
};
static FlagInfo const FlagsZ80[] = {
  { 'S', 7, "Sign (negative)" }, { 'Z', 6, "Zero" }, { 'H', 4, "Half carry (from bit 3)" }, { 'P', 2, "Parity even, or overflow" },
  { 'N', 1, "The last operation was a subtraction" }, { 'C', 0, "Carry" }
};
static FlagInfo const Flags86[] = {
  { 'O', 11, "Overflow" }, { 'D', 10, "Direction (1 = downwards)" }, { 'I', 9, "Interrupts enabled" }, { 'T', 8, "Trap (single step)" },
  { 'S', 7, "Sign (negative)" }, { 'Z', 6, "Zero" }, { 'A', 4, "Auxiliary carry (from bit 3)" }, { 'P', 2, "Parity even" }, { 'C', 0, "Carry" }
};
static FlagInfo const Flags68[] = {
  { 'T', 15, "Trace" }, { 'S', 13, "Supervisor mode" }, { '2', 10, "Interrupt mask, bit 2" }, { '1', 9, "Interrupt mask, bit 1" },
  { '0', 8, "Interrupt mask, bit 0" }, { 'X', 4, "Extend (carry for ADDX, SUBX, ROXL...)" }, { 'N', 3, "Negative" }, { 'Z', 2, "Zero" },
  { 'V', 1, "Overflow" }, { 'C', 0, "Carry" }
};

template <typename T> struct Table { T const * items; int count; };
#define TABLE(a) { a, (int) (sizeof(a) / sizeof(a[0])) }

static Table<RegisterInfo> registers(CPUType cpu)
{
  switch (cpu) {
    case CPUType::I8080:   return TABLE(Registers8080);
    case CPUType::Z80:     return TABLE(RegistersZ80);
    case CPUType::I8086:   return { Registers86, (int) (sizeof(Registers86) / sizeof(Registers86[0])) - 1 };
    case CPUType::I80286:  return TABLE(Registers86);
    case CPUType::MC68000: return TABLE(Registers68);
    default:               return TABLE(Registers6502);
  }
}

static Table<FlagInfo> flags(CPUType cpu)
{
  switch (cpu) {
    case CPUType::I8080:   return TABLE(Flags8080);
    case CPUType::Z80:     return TABLE(FlagsZ80);
    case CPUType::I8086:
    case CPUType::I80286:  return TABLE(Flags86);
    case CPUType::MC68000: return TABLE(Flags68);
    default:               return TABLE(Flags6502);
  }
}

int Machine::registersCount(CPUType cpu)                              { return registers(cpu).count; }
RegisterInfo const & Machine::registerInfo(CPUType cpu, int index)    { return registers(cpu).items[index]; }
int Machine::flagsCount(CPUType cpu)                                  { return flags(cpu).count; }
FlagInfo const & Machine::flagInfo(CPUType cpu, int index)            { return flags(cpu).items[index]; }

int Machine::registerIndex(CPUType cpu, RegisterKind kind)
{
  auto t = registers(cpu);
  for (int i = 0; i < t.count; ++i)
    if (t.items[i].kind == kind)
      return i;
  return 0;
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////


Machine::Machine()
  : m_cpu(CPUType::MOS6502),
    m_mem(nullptr),
    m_mem86(nullptr),
    m_mem64(nullptr),
    m_shadow(nullptr),
    m_shadowSize(0),
    m_image(nullptr),
    m_imageStart(0),
    m_imageEnd(0),
    m_covered(nullptr),
    m_breakpoints(nullptr),
    m_6502(nullptr),
    m_8080(nullptr),
    m_Z80(nullptr),
    m_68000(nullptr),
    m_instructions(0),
    m_cycles(0),
    m_ticks(0),
    m_nextTick(0),
    m_timer(0),
    m_irq(false),
    m_halted(false),
    m_enableDelay(false),
    m_random(0x1234567),
    m_until(-1),
    m_untilSP(0),
    m_stepOut(false),
    m_stepOutSP(0),
    m_message(""),
    m_faulted(false),
    m_keysCount(0),
    m_lastChar(0),
    m_consoleVersion(0),
    m_traceCount(0)
{
  memset(m_previous, 0, sizeof(m_previous));
}


Machine::~Machine()
{
  delete m_6502;
  delete m_8080;
  delete m_Z80;
  delete m_68000;
  free(m_mem86);
  free(m_mem64);
  free(m_shadow);
  free(m_image);
  free(m_covered);
  free(m_breakpoints);
}


bool Machine::begin()
{
  constexpr int MB = 1024 * 1024;
  m_mem86       = (uint8_t *) bigAlloc(MB);
  m_mem64       = (uint8_t *) fastAlloc(65536);
  m_mem         = m_mem64;
  m_image       = (uint8_t *) bigAlloc(65536);
  m_covered     = (uint8_t *) fastAlloc(8192);
  m_breakpoints = (uint8_t *) fastAlloc(8192);
  // the changes of the x86 CPUs above 64 KB are found only when there is room for a full copy
  m_shadowSize  = MB;
  m_shadow      = (uint8_t *) bigAlloc(m_shadowSize);
  if (!m_shadow) {
    m_shadowSize = 65536;
    m_shadow     = (uint8_t *) bigAlloc(m_shadowSize);
  }
  if (!m_mem86 || !m_mem64 || !m_image || !m_covered || !m_breakpoints || !m_shadow)
    return false;

  m_6502  = new MOS65C02;
  m_8080  = new fabgl::i8080;
  m_Z80   = new Z80;
  m_68000 = new MC68000;

  for (int i = 0; i < 256; ++i) {
    m_6502->setReadPage(i, m_mem + i * 256);
    m_6502->setWritePage(i, m_mem + i * 256);
  }

  m_8080->setCallbacks(this, readByte, writeByte, readWord, writeWord, readIO, writeIO);
  m_Z80->setCallbacks(this, readByte, writeByte, readWord, writeWord, readIO, writeIO);

  m_68000->setCallbacks(this, read8out, read16out, write8out, write16out, nullptr);
  m_68000->setExceptionCallback(exception68);
  m_68000->setPage(0, m_mem, m_mem);

  setCPU(m_cpu);
  return true;
}


void Machine::setCPU(CPUType value)
{
  m_cpu = value;
  m_mem = isX86() ? m_mem86 : m_mem64;
  if (m_cpu == CPUType::I8086) {
    i8086::setMemory(m_mem);
    i8086::setCallbacks(this, readPort, writePort, write8x86, write16x86, read8x86, read16x86, interrupt86);
  } else if (m_cpu == CPUType::I80286) {
    i80286::setMemory(m_mem);
    i80286::setCallbacks(this, readPort, writePort, write8x86, write16x86, read8x86, read16x86, interrupt86);
  }
  m_6502->setModel(m_cpu == CPUType::MOS65C02 ? MOS65C02::Model::CMOS : MOS65C02::Model::NMOS);
  resetCPU();
}


uint32_t Machine::clock() const
{
  switch (m_cpu) {
    case CPUType::I8080:   return 2000000;
    case CPUType::Z80:     return 3500000;
    case CPUType::I8086:   return 4772727;
    case CPUType::I80286:  return 8000000;
    case CPUType::MC68000: return 7833600;
    default:               return 1000000;
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// memory and I/O callbacks


int Machine::readByte(void * context, int address)
{
  return ((Machine *) context)->m_mem[address & 0xFFFF];
}

void Machine::writeByte(void * context, int address, int value)
{
  ((Machine *) context)->m_mem[address & 0xFFFF] = value;
}

int Machine::readWord(void * context, int address)
{
  return ((Machine *) context)->wordAt(address);
}

void Machine::writeWord(void * context, int address, int value)
{
  auto mem = ((Machine *) context)->m_mem;
  mem[address & 0xFFFF]       = value;
  mem[(address + 1) & 0xFFFF] = value >> 8;
}

// the ports are the devices at F000h: only the low byte of the port number is used
int Machine::readIO(void * context, int address)
{
  return ((Machine *) context)->m_mem[DeviceCONOUT | (address & 0xFF)];
}

void Machine::writeIO(void * context, int address, int value)
{
  ((Machine *) context)->m_mem[DeviceCONOUT | (address & 0xFF)] = value;
}

uint8_t Machine::readPort(void * context, int address)                { return readIO(context, address); }
void Machine::writePort(void * context, int address, uint8_t value)   { writeIO(context, address, value); }

// A0000h..BFFFFh is normal memory here
uint8_t Machine::read8x86(void * context, int address)
{
  return ((Machine *) context)->m_mem[address & 0xFFFFF];
}

uint16_t Machine::read16x86(void * context, int address)
{
  auto mem = ((Machine *) context)->m_mem;
  return mem[address & 0xFFFFF] | mem[(address + 1) & 0xFFFFF] << 8;
}

void Machine::write8x86(void * context, int address, uint8_t value)
{
  ((Machine *) context)->m_mem[address & 0xFFFFF] = value;
}

void Machine::write16x86(void * context, int address, uint16_t value)
{
  auto mem = ((Machine *) context)->m_mem;
  mem[address & 0xFFFFF]       = value;
  mem[(address + 1) & 0xFFFFF] = value >> 8;
}


// true = handled here
bool Machine::interrupt86(void * context, int number)
{
  auto m = (Machine *) context;
  if (m->m_cpu == CPUType::I80286 && i80286::protectedMode())
    return false;
  uint8_t const * vector = m->m_mem + number * 4;
  if (vector[0] | vector[1] | vector[2] | vector[3])
    return false;
  char const * cause = "";
  switch (number) {
    case 0:  cause = " (division error)"; break;
    case 1:  cause = " (single step)"; break;
    case 4:  cause = " (overflow)"; break;
    case 5:  cause = " (BOUND)"; break;
    case 6:  cause = " (invalid instruction)"; break;
    case 7:  cause = " (no coprocessor)"; break;
    case TimerVector86: cause = " (timer)"; break;
    case 13: cause = " (protection error)"; break;
  }
  m->fault("Interrupt %d%s: there is no routine, the vector at %04Xh is 0", number, cause, number * 4);
  return true;
}


uint8_t Machine::read8out(void * context, uint32_t address)
{
  ((Machine *) context)->fault("Read at $%06X, outside the 64 KB of memory", (unsigned) (address & 0xFFFFFF));
  return 0xFF;
}

uint16_t Machine::read16out(void * context, uint32_t address)
{
  read8out(context, address);
  return 0xFFFF;
}

void Machine::write8out(void * context, uint32_t address, uint8_t value)
{
  ((Machine *) context)->fault("Write at $%06X, outside the 64 KB of memory", (unsigned) (address & 0xFFFFFF));
}

void Machine::write16out(void * context, uint32_t address, uint16_t value)
{
  write8out(context, address, value);
}


// true = handled here
bool Machine::exception68(void * context, int vector)
{
  auto m = (Machine *) context;
  uint8_t const * v = m->m_mem + vector * 4;
  if (v[0] | v[1] | v[2] | v[3])
    return false;
  char const * cause = "";
  switch (vector) {
    case 4:  cause = " (invalid instruction)"; break;
    case 5:  cause = " (division by zero)"; break;
    case 6:  cause = " (CHK)"; break;
    case 7:  cause = " (TRAPV)"; break;
    case 8:  cause = " (privileged instruction)"; break;
    case 9:  cause = " (trace)"; break;
    case 24 + TimerLevel68: cause = " (timer)"; break;
    default:
      if (vector >= 32 && vector < 48)
        cause = " (TRAP)";
      break;
  }
  m->fault("Exception %d%s: there is no routine, the vector at $%X is 0", vector, cause, vector * 4);
  return true;
}


StopReason Machine::fault(char const * format, ...)
{
  if (!m_faulted) {
    va_list ap;
    va_start(ap, format);
    vsnprintf(m_message, sizeof(m_message), format, ap);
    va_end(ap);
    m_faulted = true;
  }
  return StopReason::Fault;
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// registers


void Machine::getRegisters(uint32_t * v)
{
  memset(v, 0, MaxRegisters * sizeof(uint32_t));
  switch (m_cpu) {

    case CPUType::MOS6502:
    case CPUType::MOS65C02:
      *v++ = m_6502->A();
      *v++ = m_6502->X();
      *v++ = m_6502->Y();
      *v++ = m_6502->S();
      *v++ = m_6502->PC();
      *v++ = m_6502->P();
      break;

    case CPUType::I8080:
      *v++ = m_8080->regs_a();
      *v++ = m_8080->regs_bc();
      *v++ = m_8080->regs_de();
      *v++ = m_8080->regs_hl();
      *v++ = m_8080->regs_sp();
      *v++ = m_8080->getPC();
      *v++ = m_8080->regs_f();
      *v++ = m_8080->getIFF();
      break;

    case CPUType::Z80:
      *v++ = m_Z80->readRegByte(Z80_A);
      *v++ = m_Z80->readRegWord(Z80_BC);
      *v++ = m_Z80->readRegWord(Z80_DE);
      *v++ = m_Z80->readRegWord(Z80_HL);
      *v++ = m_Z80->readRegWord(Z80_IX);
      *v++ = m_Z80->readRegWord(Z80_IY);
      *v++ = m_Z80->readRegWord(Z80_SP);
      *v++ = m_Z80->getPC();
      *v++ = m_Z80->readRegByte(Z80_F);
      *v++ = m_Z80->readAltRegWord(Z80_AF);
      *v++ = m_Z80->readAltRegWord(Z80_BC);
      *v++ = m_Z80->readAltRegWord(Z80_DE);
      *v++ = m_Z80->readAltRegWord(Z80_HL);
      *v++ = m_Z80->getI();
      *v++ = m_Z80->getR();
      *v++ = m_Z80->getIM();
      *v++ = m_Z80->getIFF1() != 0;
      break;

    #define GET86(T)                                                                                               \
      *v++ = T::AX(); *v++ = T::BX(); *v++ = T::CX(); *v++ = T::DX();                                              \
      *v++ = T::SI(); *v++ = T::DI(); *v++ = T::BP(); *v++ = T::SP();                                              \
      *v++ = T::CS(); *v++ = T::DS(); *v++ = T::ES(); *v++ = T::SS();                                              \
      *v++ = T::IP(); *v++ = T::flags();

    case CPUType::I8086:
      GET86(i8086)
      break;

    case CPUType::I80286:
      GET86(i80286)
      *v++ = i80286::MSW();
      break;

    case CPUType::MC68000:
      for (int i = 0; i < 8; ++i)
        *v++ = m_68000->D(i);
      for (int i = 0; i < 8; ++i)
        *v++ = m_68000->A(i);
      *v++ = m_68000->PC();
      *v++ = m_68000->SR();
      *v++ = m_68000->USP();
      *v++ = m_68000->SSP();
      break;
  }
}


void Machine::setRegisters(uint32_t const * v)
{
  switch (m_cpu) {

    case CPUType::MOS6502:
    case CPUType::MOS65C02:
      m_6502->setA(v[0]);
      m_6502->setX(v[1]);
      m_6502->setY(v[2]);
      m_6502->setS(v[3]);
      m_6502->setPC(v[4]);
      m_6502->setP(v[5]);
      break;

    case CPUType::I8080:
      m_8080->setA(v[0]);
      m_8080->setBC(v[1]);
      m_8080->setDE(v[2]);
      m_8080->setHL(v[3]);
      m_8080->setSP(v[4]);
      m_8080->setPC(v[5]);
      m_8080->setF(v[6]);
      m_8080->setIFF(v[7]);
      break;

    case CPUType::Z80:
      m_Z80->writeRegByte(Z80_A, v[0]);
      m_Z80->writeRegWord(Z80_BC, v[1]);
      m_Z80->writeRegWord(Z80_DE, v[2]);
      m_Z80->writeRegWord(Z80_HL, v[3]);
      m_Z80->writeRegWord(Z80_IX, v[4]);
      m_Z80->writeRegWord(Z80_IY, v[5]);
      m_Z80->writeRegWord(Z80_SP, v[6]);
      m_Z80->setPC(v[7]);
      m_Z80->writeRegByte(Z80_F, v[8]);
      m_Z80->writeAltRegWord(Z80_AF, v[9]);
      m_Z80->writeAltRegWord(Z80_BC, v[10]);
      m_Z80->writeAltRegWord(Z80_DE, v[11]);
      m_Z80->writeAltRegWord(Z80_HL, v[12]);
      m_Z80->setI(v[13]);
      m_Z80->setR(v[14]);
      m_Z80->setIM(v[15] > 2 ? 2 : v[15]);
      m_Z80->setIFF1(v[16] & 1);
      m_Z80->setIFF2(v[16] & 1);
      break;

    #define SET86(T)                                                                                               \
      T::setAX(v[0]); T::setBX(v[1]); T::setCX(v[2]); T::setDX(v[3]);                                              \
      T::setSI(v[4]); T::setDI(v[5]); T::setBP(v[6]); T::setSP(v[7]);                                              \
      T::setCS(v[8]); T::setDS(v[9]); T::setES(v[10]); T::setSS(v[11]);                                            \
      T::setIP(v[12]); T::setFlags(v[13]);

    case CPUType::I8086:
      SET86(i8086)
      break;

    case CPUType::I80286:
      SET86(i80286)
      break;

    case CPUType::MC68000:
    {
      for (int i = 0; i < 8; ++i)
        m_68000->setD(i, v[i]);
      for (int i = 0; i < 7; ++i)
        m_68000->setA(i, v[8 + i]);
      // the inactive stack pointer is reached only by changing mode
      uint16_t const sr = v[17];
      m_68000->setSR(sr ^ 0x2000);
      m_68000->setA(7, sr & 0x2000 ? v[18] : v[19]);
      m_68000->setSR(sr);
      m_68000->setA(7, v[15]);
      m_68000->setPC(v[16] & 0xFFFFFF);
      break;
    }
  }
}


void Machine::setRegister(int index, uint32_t value)
{
  uint32_t v[MaxRegisters];
  getRegisters(v);
  auto const & info = registerInfo(m_cpu, index);
  if (info.readOnly)
    return;
  v[index] = info.bits < 32 ? value & ((1u << info.bits) - 1) : value;
  if (m_cpu == CPUType::MC68000) {
    // A7 is one of the two stack pointers
    bool const supervisor = v[17] & 0x2000;
    if (index == 18 && !supervisor)
      v[15] = value;
    else if (index == 19 && supervisor)
      v[15] = value;
    else if (index == 17)
      v[15] = supervisor ? v[19] : v[18];
  }
  bool const halted = m_halted;
  if (halted && info.kind == RegisterKind::PC) {
    m_halted = false;
    resetCPU();         // it is no more on the halt instruction
  }
  setRegisters(v);
}


uint32_t Machine::programCounter()
{
  switch (m_cpu) {
    case CPUType::I8080:   return m_8080->getPC();
    case CPUType::Z80:     return m_Z80->getPC();
    case CPUType::I8086:   return (i8086::CS() * 16 + i8086::IP()) & 0xFFFFF;
    case CPUType::I80286:  return (i80286::CSBase() + i80286::IP()) & 0xFFFFF;
    case CPUType::MC68000: return m_68000->PC() & 0xFFFFFF;
    default:               return m_6502->PC();
  }
}


uint32_t Machine::stackPointer()
{
  switch (m_cpu) {
    case CPUType::I8080:   return m_8080->regs_sp();
    case CPUType::Z80:     return m_Z80->readRegWord(Z80_SP);
    case CPUType::I8086:   return (i8086::SS() * 16 + i8086::SP()) & 0xFFFFF;
    case CPUType::I80286:  return (i80286::SSBase() + i80286::SP()) & 0xFFFFF;
    case CPUType::MC68000: return m_68000->A(7) & 0xFFFFFF;
    default:               return 0x101 + m_6502->S();
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// reset, program


void Machine::resetCPU()
{
  m_irq = m_halted = m_enableDelay = m_faulted = false;
  switch (m_cpu) {
    case CPUType::I8080:   m_8080->reset(); break;
    case CPUType::Z80:     m_Z80->reset(); break;
    case CPUType::I8086:   i8086::reset(); break;
    case CPUType::I80286:  i80286::reset(); break;
    case CPUType::MC68000: m_68000->setIPL(0); m_68000->reset(); break;
    default:               m_6502->setIRQ(false); m_6502->reset(); break;
  }
}


void Machine::reset(Assembler const & program)
{
  // the program, then the address where its last RET goes
  memset(m_mem, 0, memorySize());
  memcpy(m_mem, program.image(), 65536);
  memcpy(m_image, program.image(), 65536);
  m_imageStart = program.imageStart();
  m_imageEnd   = program.imageEnd();
  memset(m_covered, 0, 8192);
  for (int i = 0; i < program.linesCount(); ++i) {
    auto const & line = program.line(i);
    for (int a = line.address; a < line.address + line.length && a < 65536; ++a)
      m_covered[a >> 3] |= 1 << (a & 7);
  }

  resetCPU();

  uint32_t v[MaxRegisters] = { };
  v[registerIndex(m_cpu, RegisterKind::PC)] = program.entry();
  int const sp = registerIndex(m_cpu, RegisterKind::SP);
  switch (m_cpu) {
    case CPUType::MOS6502:
    case CPUType::MOS65C02:
      m_mem[0x1FF] = (ExitAddress - 1) >> 8;
      m_mem[0x1FE] = (ExitAddress - 1) & 0xFF;
      v[sp] = 0xFD;
      v[registerIndex(m_cpu, RegisterKind::Flags)] = 0x24;
      break;
    case CPUType::MC68000:
      m_mem[StackTop - 2] = ExitAddress >> 8;
      m_mem[StackTop - 1] = ExitAddress & 0xFF;
      v[sp] = v[19] = StackTop - 4;
      v[18] = StackTop - 0x1000;                      // user stack
      v[17] = 0x2700;
      break;
    default:
      m_mem[StackTop - 2] = ExitAddress & 0xFF;
      m_mem[StackTop - 1] = ExitAddress >> 8;
      v[sp] = StackTop - 2;
      if (isX86())
        v[registerIndex(m_cpu, RegisterKind::Flags)] = m_cpu == CPUType::I8086 ? 0xF002 : 0x0002;
      break;
  }
  setRegisters(v);
  memcpy(m_shadow, m_mem, std::min(m_shadowSize, memorySize()));

  m_instructions = m_cycles = 0;
  m_ticks        = 0;
  m_nextTick     = clock() / TicksPerSecond;
  m_timer        = 0;
  m_keysCount    = 0;
  m_traceCount   = 0;
  m_message[0]   = 0;
  m_history.clear();
  m_changes.clear();
  getRegisters(m_previous);
  clearConditions();
  clearConsole();
}


void Machine::update(Assembler const & program)
{
  // called at every key typed: only the bytes of the two programs
  uint8_t const * image = program.image();
  for (int a = std::min(m_imageStart, program.imageStart()), end = std::max(m_imageEnd, program.imageEnd()); a < end; ++a)
    if (image[a] != m_image[a])
      m_image[a] = m_mem[a] = m_shadow[a] = image[a];
  m_imageStart = program.imageStart();
  m_imageEnd   = program.imageEnd();
  memset(m_covered, 0, 8192);
  for (int i = 0; i < program.linesCount(); ++i) {
    auto const & line = program.line(i);
    for (int a = line.address; a < line.address + line.length && a < 65536; ++a)
      m_covered[a >> 3] |= 1 << (a & 7);
  }
}


void Machine::poke(uint32_t address, uint8_t value)
{
  if (address >= memorySize())
    return;
  m_mem[address] = value;
  if (address < m_shadowSize)
    m_shadow[address] = value;
}


void Machine::setBreakpoint(uint32_t address, bool value)
{
  if (address > 65535)
    return;
  if (value)
    m_breakpoints[address >> 3] |= 1 << (address & 7);
  else
    m_breakpoints[address >> 3] &= ~(1 << (address & 7));
}


void Machine::clearBreakpoints()
{
  memset(m_breakpoints, 0, 8192);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// devices


void Machine::pressKey(uint8_t value)
{
  if (m_keysCount < (int) sizeof(m_keys))
    m_keys[m_keysCount++] = value;
}


void Machine::output(uint8_t c)
{
  if (c == 12)
    m_console.clear();
  else if (c == 8) {
    if (!m_console.empty() && m_console.back() != '\n')
      m_console.pop_back();
  } else if (c == 13)
    m_console += '\n';
  else if (c == 10) {
    // CR LF is one new line: nothing to do after a CR
    if (m_console.empty() || m_console.back() != '\n' || m_lastChar != 13)
      m_console += '\n';
  } else
    m_console += (char) c;
  m_lastChar = c;
  if (m_console.size() > ConsoleSize)
    m_console.erase(0, ConsoleSize / 4);
  ++m_consoleVersion;
}


// after every instruction
inline void Machine::devices()
{
  uint8_t * d = m_mem + DeviceCONOUT;
  if (d[0]) {
    output(d[0]);
    d[0] = 0;
  }
  if (m_keysCount && d[DeviceKEY - DeviceCONOUT] == 0) {
    d[DeviceKEY - DeviceCONOUT] = m_keys[0];
    memmove(m_keys, m_keys + 1, --m_keysCount);
  }
  m_random ^= m_random << 13;
  m_random ^= m_random >> 17;
  m_random ^= m_random << 5;
  d[DeviceRND - DeviceCONOUT] = m_random >> 16;

  // 50 times per second of simulated time
  if ((int32_t) ((uint32_t) m_cycles - m_nextTick) >= 0) {
    m_nextTick += clock() / TicksPerSecond;
    d[DeviceTICKS - DeviceCONOUT] = ++m_ticks;
    int const period = d[DeviceTIMER - DeviceCONOUT];
    if (period == 0)
      m_timer = 0;
    else if (++m_timer >= period) {
      m_timer = 0;
      m_irq   = true;
    }
  }
}


bool Machine::interruptsEnabled()
{
  switch (m_cpu) {
    case CPUType::I8080:   return m_8080->getIFF();
    case CPUType::Z80:     return m_Z80->getIFF1();
    case CPUType::I8086:   return i8086::flagIF();
    case CPUType::I80286:  return i80286::flagIF();
    case CPUType::MC68000: return ((m_68000->SR() >> 8) & 7) < TimerLevel68;
    default:               return (m_6502->P() & 4) == 0;
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// execution


// An instruction, or the start of an interrupt routine
inline StopReason Machine::execute()
{
  uint32_t const pc = programCounter();

  if (m_halted && !(m_irq && interruptsEnabled())) {
    // nothing to do until the next tick of the timer
    if (!interruptsEnabled() || m_mem[DeviceTIMER] == 0) {
      snprintf(m_message, sizeof(m_message), "%s", "CPU halted");
      return StopReason::Halted;
    }
    m_cycles += (uint32_t) (m_nextTick - (uint32_t) m_cycles);
    devices();
    return StopReason::None;
  }

  if (pc < 65536 && m_mem[pc] == 0 && m_mem[(pc + 1) & 0xFFFF] == 0 && !(m_covered[pc >> 3] & (1 << (pc & 7))))
    return fault(cpuInfo(m_cpu).hexPrefix[0] ? "There is no program at %s%04X" : "There is no program at %s%04Xh", cpuInfo(m_cpu).hexPrefix, (unsigned) pc);

  m_trace[m_traceCount++ & (TraceSize - 1)] = pc;
  bool const checkOut = m_stepOut && isReturn(pc);

  switch (m_cpu) {

    case CPUType::MOS6502:
    case CPUType::MOS65C02:
    {
      if (m_mem[pc] == 0 && m_mem[0xFFFE] == 0 && m_mem[0xFFFF] == 0) {
        snprintf(m_message, sizeof(m_message), "BRK: end of the program");
        return StopReason::Halted;
      }
      uint32_t const start = m_6502->cycles();
      if (m_irq && !(m_6502->P() & 4)) {
        m_6502->setIRQ(true);
        m_6502->step();
        m_6502->setIRQ(false);
        m_irq = !(m_6502->P() & 4);
      } else
        m_6502->step();
      m_cycles += m_6502->cycles() - start;
      if (m_6502->jammed())
        fault("The instruction $%02X stops the CPU", m_mem[pc]);
      break;
    }

    case CPUType::I8080:
      if (m_irq && !m_enableDelay && m_8080->getIFF()) {
        if (m_halted)
          m_8080->setPC(m_8080->getPC() + 1);
        m_halted = m_irq = false;
        m_cycles += m_8080->interruptRST(7);
      } else {
        m_enableDelay = m_mem[pc] == 0xFB;
        m_cycles += m_8080->step();
        m_halted = m_mem[pc] == 0x76 && m_8080->getPC() == (int) pc;
      }
      break;

    case CPUType::Z80:
      if (m_irq && !m_enableDelay && m_Z80->getIFF1()) {
        m_halted = m_irq = false;
        m_cycles += m_Z80->IRQ(0xFF);
      } else {
        m_cycles += m_Z80->step();
        int const status = m_Z80->getStatus();
        m_enableDelay = status == fabgl::Z80_STATUS_EI;
        m_halted      = status == fabgl::Z80_STATUS_HALT;
      }
      break;

    case CPUType::I8086:
      if (m_irq && i8086::flagIF() && i8086::IRQ(TimerVector86))
        m_irq = false;
      i8086::step();
      m_halted = i8086::halted();
      m_cycles += 10;                 // average: the emulator doesn't count them
      break;

    case CPUType::I80286:
      if (m_irq && i80286::flagIF() && i80286::IRQ(TimerVector86))
        m_irq = false;
      i80286::step();
      m_halted = i80286::halted();
      m_cycles += 4;
      break;

    case CPUType::MC68000:
    {
      bool const irq = m_irq && interruptsEnabled();
      if (irq) {
        m_68000->setIPL(TimerLevel68);
        m_irq = false;
      }
      m_cycles += m_68000->step();
      if (irq)
        m_68000->setIPL(0);
      m_halted = m_68000->stopped();
      // bus and address errors don't use the callback of the exceptions
      if (m_68000->PC() == 0 && !m_faulted)
        fault("Address error: word or long at an odd address");
      break;
    }
  }

  ++m_instructions;
  devices();

  if (m_faulted)
    return StopReason::Fault;

  uint32_t const next = programCounter();
  if (next == ExitAddress) {
    snprintf(m_message, sizeof(m_message), "End of the program");
    return StopReason::Finished;
  }
  if (m_until == next && stackPointer() >= m_untilSP)
    return StopReason::Reached;
  if (checkOut && stackPointer() > m_stepOutSP)
    return StopReason::Reached;
  if (breakpoint(next))
    return StopReason::Breakpoint;
  return StopReason::None;
}


StopReason Machine::run(int instructions, uint32_t cycles)
{
  m_faulted = false;
  uint64_t const end = m_cycles + cycles;
  while (instructions-- > 0 && m_cycles < end) {
    StopReason r = execute();
    if (r != StopReason::None) {
      clearConditions();
      return r;
    }
  }
  return StopReason::None;
}


bool Machine::isReturn(uint32_t a) const
{
  a &= 0xFFFFF;
  int const op = m_mem[a];
  switch (m_cpu) {
    case CPUType::I8080:
      return op == 0xC9 || (op & 0xC7) == 0xC0;
    case CPUType::Z80:
      return op == 0xC9 || (op & 0xC7) == 0xC0 || (op == 0xED && (m_mem[a + 1] & 0xC7) == 0x45);
    case CPUType::I8086:
    case CPUType::I80286:
      return op == 0xC2 || op == 0xC3 || op == 0xCA || op == 0xCB || op == 0xCF;
    case CPUType::MC68000:
      return op == 0x4E && (m_mem[a + 1] == 0x75 || m_mem[a + 1] == 0x73 || m_mem[a + 1] == 0x77);
    default:
      return op == 0x60 || op == 0x40;
  }
}


int Machine::callLength(uint32_t a) const
{
  a &= 0xFFFFF;
  int const op = m_mem[a];
  int const op2 = m_mem[(a + 1) & 0xFFFFF];
  switch (m_cpu) {
    case CPUType::I8080:
    case CPUType::Z80:
      if (op == 0xCD || (op & 0xC7) == 0xC4)
        return 3;
      return (op & 0xC7) == 0xC7 ? 1 : 0;
    case CPUType::I8086:
    case CPUType::I80286:
      if (op == 0xE8)
        return 3;
      if (op == 0x9A)
        return 5;
      if (op == 0xCD)
        return 2;
      if (op == 0xCC || op == 0xCE)
        return 1;
      if (op == 0xFF && ((op2 >> 3) & 7) >= 2 && ((op2 >> 3) & 7) <= 3) {
        int const mod = op2 >> 6;
        return 2 + (mod == 1 ? 1 : (mod == 2 || (mod == 0 && (op2 & 7) == 6) ? 2 : 0));
      }
      return 0;
    case CPUType::MC68000:
      if (op == 0x61)
        return op2 ? 2 : 4;
      if (op == 0x4E) {
        if ((op2 & 0xF0) == 0x40)
          return 2;                                           // TRAP
        if ((op2 & 0xC0) == 0x80) {
          int const mode = (op2 >> 3) & 7;                     // JSR
          return mode == 2 ? 2 : (mode == 7 && (op2 & 7) == 1 ? 6 : 4);
        }
      }
      return 0;
    default:
      return op == 0x20 ? 3 : 0;
  }
}


bool Machine::setStepOver()
{
  uint32_t const pc = programCounter();
  int const length = callLength(pc);
  if (!length)
    return false;
  m_until   = pc + length;
  m_untilSP = stackPointer();
  return true;
}


void Machine::setStepOut()
{
  m_stepOut   = true;
  m_stepOutSP = stackPointer();
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// history


// state before a step
void Machine::saveState()
{
  Undo u;
  getRegisters(u.registers);
  u.instructions  = m_instructions;
  u.cycles        = m_cycles;
  u.consoleLength = m_console.size();
  u.traceCount    = m_traceCount;
  u.nextTick      = m_nextTick;
  u.halted        = m_halted;
  memcpy(m_previous, u.registers, sizeof(m_previous));
  if (m_history.size() >= MaxHistory)
    m_history.pop_front();
  m_history.push_back(std::move(u));
}


void Machine::compare(uint32_t start, uint32_t size)
{
  constexpr uint32_t Block = 256;
  size = std::min(start + size, std::min(m_shadowSize, memorySize())) - start;
  for (uint32_t b = start; b < start + size; b += Block) {
    uint32_t const n = std::min(Block, start + size - b);
    if (memcmp(m_mem + b, m_shadow + b, n) == 0)
      continue;
    for (uint32_t a = b; a < b + n; ++a)
      if (m_mem[a] != m_shadow[a]) {
        m_changes.push_back({ a, m_shadow[a] });
        m_shadow[a] = m_mem[a];
      }
  }
}


// memory changed by a step
void Machine::findChanges()
{
  m_changes.clear();
  // not interesting
  for (int a : { DeviceRND, DeviceTICKS })
    m_shadow[a] = m_mem[a];
  compare(0, 65536);
}


StopReason Machine::step()
{
  saveState();
  auto r = run(1, UINT32_MAX);
  findChanges();
  if (isX86() && m_shadowSize > 65536) {
    // only the segments in use: comparing 1 MB takes too long
    uint32_t const bases[] = { m_cpu == CPUType::I8086 ? i8086::DS() * 16u : i80286::DSBase(),
                               m_cpu == CPUType::I8086 ? i8086::ES() * 16u : i80286::ESBase(),
                               m_cpu == CPUType::I8086 ? i8086::SS() * 16u : i80286::SSBase() };
    for (uint32_t base : bases) {
      uint32_t const start = std::max(base, (uint32_t) 65536);
      uint32_t const end   = std::min(base + 65536, memorySize());
      if (start < end)
        compare(start, end - start);
    }
  }
  m_history.back().changes = m_changes;
  return r;
}


void Machine::beginRun()
{
  saveState();
}


void Machine::endRun()
{
  findChanges();
  if (isX86() && m_shadowSize > 65536)
    compare(65536, memorySize() - 65536);
  if (!m_history.empty())
    m_history.back().changes = m_changes;
}


bool Machine::stepBack()
{
  if (m_history.empty())
    return false;
  Undo const & u = m_history.back();
  m_changes.clear();
  for (auto const & c : u.changes) {
    m_changes.push_back({ c.address, m_mem[c.address] });
    m_mem[c.address] = m_shadow[c.address] = c.oldValue;
  }
  getRegisters(m_previous);
  resetCPU();
  setRegisters(u.registers);
  m_instructions = u.instructions;
  m_cycles       = u.cycles;
  m_nextTick     = u.nextTick;
  m_traceCount   = u.traceCount;
  m_message[0]   = 0;
  if (m_console.size() > u.consoleLength) {
    m_console.resize(u.consoleLength);
    ++m_consoleVersion;
  }
  m_halted = u.halted;
  m_history.pop_back();
  return true;
}
