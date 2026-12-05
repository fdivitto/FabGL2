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


#include <string.h>
#include <stdlib.h>

#include "machine.h"


#pragma GCC optimize ("O2")


namespace mac {


static constexpr uint64_t NEVER = ~(uint64_t)0;


// VIA interrupt flags
enum {
  IFR_CA2 = 0x01,   // one second (RTC)
  IFR_CA1 = 0x02,   // vertical blanking
  IFR_SR  = 0x04,   // keyboard
  IFR_CB2 = 0x08,
  IFR_CB1 = 0x10,
  IFR_T2  = 0x20,
  IFR_T1  = 0x40,
};


// keyboard protocol
enum {
  KBD_INQUIRY  = 0x10,
  KBD_INSTANT  = 0x14,
  KBD_MODEL    = 0x16,
  KBD_TEST     = 0x36,
  KBD_NULL     = 0x7b,
  KBD_ACK      = 0x7d,
  KBD_KEYPAD   = 0x79,
  KBD_MODELNUM = 0x0b,    // M0110A (Macintosh Plus keyboard)
  KBD_BYTE_CYCLES = 2400, // a byte clocked by the keyboard (~0.3 ms, shortened)
};


// GCR 6-and-2 encoding (6 bit values to disk bytes)
static const uint8_t GCR6[64] = {
  0x96, 0x97, 0x9a, 0x9b, 0x9d, 0x9e, 0x9f, 0xa6, 0xa7, 0xab, 0xac, 0xad, 0xae, 0xaf, 0xb2, 0xb3,
  0xb4, 0xb5, 0xb6, 0xb7, 0xb9, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf, 0xcb, 0xcd, 0xce, 0xcf, 0xd3,
  0xd6, 0xd7, 0xd9, 0xda, 0xdb, 0xdc, 0xdd, 0xde, 0xdf, 0xe5, 0xe6, 0xe7, 0xe9, 0xea, 0xeb, 0xec,
  0xed, 0xee, 0xef, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf9, 0xfa, 0xfb, 0xfc, 0xfd, 0xfe, 0xff,
};

static uint8_t GCR6Inv[256];   // 0xff = invalid

static constexpr int SECTORBYTES  = 524;     // 12 tag bytes + 512 data bytes


static int sectorsPerTrack(int cylinder)
{
  return 12 - cylinder / 16;
}


static int zoneRPM(int cylinder)
{
  static const int16_t rpm[5] = { 394, 429, 472, 525, 590 };
  return rpm[cylinder / 16];
}


static uint8_t rotl8(uint8_t v)
{
  return (v << 1) | (v >> 7);
}


// 524 bytes -> 699 nibbles + 4 checksum nibbles (6 bit values)
static void nibblize(uint8_t const * data, uint8_t * nib)
{
  uint8_t ca = 0, cb = 0, cc = 0;
  int n = 0;
  for (int i = 0; i < SECTORBYTES; i += 3) {
    int left = SECTORBYTES - i;
    uint8_t va = data[i];
    uint8_t vb = data[i + 1];
    uint8_t vc = left > 2 ? data[i + 2] : 0;
    cc = rotl8(cc);
    int suma = ca + va + (cc & 1);
    ca = suma;
    va ^= cc;
    int sumb = cb + vb + (suma >> 8);
    cb = sumb;
    vb ^= ca;
    // the last group has two bytes: the third checksum is not updated (as the ROM decoder does)
    if (left > 2)
      cc = cc + vc + (sumb >> 8);
    vc ^= cb;
    nib[n++] = ((va >> 2) & 0x30) | ((vb >> 4) & 0x0c) | ((vc >> 6) & 0x03);
    nib[n++] = va & 0x3f;
    nib[n++] = vb & 0x3f;
    if (left > 2)
      nib[n++] = vc & 0x3f;
  }
  nib[n++] = ((ca >> 2) & 0x30) | ((cb >> 4) & 0x0c) | ((cc >> 6) & 0x03);
  nib[n++] = ca & 0x3f;
  nib[n++] = cb & 0x3f;
  nib[n++] = cc & 0x3f;
}


// disk bytes (699 + 4) -> 524 bytes. Returns false on invalid bytes or checksum
static bool denibblize(uint8_t const * src, uint8_t * data)
{
  uint8_t ca = 0, cb = 0, cc = 0;
  int n = 0;
  for (int i = 0; i < SECTORBYTES; i += 3) {
    int left = SECTORBYTES - i;
    int cnt = left > 2 ? 4 : 3;
    uint8_t e[4] = { 0, 0, 0, 0 };
    for (int j = 0; j < cnt; ++j) {
      e[j] = GCR6Inv[src[n++]];
      if (e[j] == 0xff)
        return false;
    }
    uint8_t va = ((e[0] << 2) & 0xc0) | e[1];
    uint8_t vb = ((e[0] << 4) & 0xc0) | e[2];
    uint8_t vc = ((e[0] << 6) & 0xc0) | e[3];
    cc = rotl8(cc);
    va ^= cc;
    int suma = ca + va + (cc & 1);
    ca = suma;
    vb ^= ca;
    int sumb = cb + vb + (suma >> 8);
    cb = sumb;
    if (left > 2) {
      vc ^= cb;
      cc = cc + vc + (sumb >> 8);
    }
    data[i]     = va;
    data[i + 1] = vb;
    if (left > 2)
      data[i + 2] = vc;
  }
  uint8_t e[4];
  for (int j = 0; j < 4; ++j) {
    e[j] = GCR6Inv[src[n++]];
    if (e[j] == 0xff)
      return false;
  }
  uint8_t xa = ((e[0] << 2) & 0xc0) | e[1];
  uint8_t xb = ((e[0] << 4) & 0xc0) | e[2];
  uint8_t xc = ((e[0] << 6) & 0xc0) | e[3];
  return xa == ca && xb == cb && xc == cc;
}



Machine::Machine()
  : m_romSize(0),
    m_ram(nullptr),
    m_ramSize(0),
    m_ramProvided(0),
    m_soundContext(nullptr),
    m_soundCallback(nullptr),
    m_ejectContext(nullptr),
    m_ejectCallback(nullptr),
    m_interruptSwitch(false)
{
  m_rom[0] = m_rom[1] = nullptr;
  memset(GCR6Inv, 0xff, sizeof(GCR6Inv));
  for (int i = 0; i < 64; ++i)
    GCR6Inv[GCR6[i]] = i;

  m_CPU.setCallbacks(this, readByte, readWord, writeByte, writeWord, resetInstruction);

  memset(m_drive, 0, sizeof(m_drive));
  for (int i = 0; i < DRIVES; ++i)
    m_drive[i].trackCylinder[0] = m_drive[i].trackCylinder[1] = -1;
  m_allocContext = nullptr;
  m_allocator    = nullptr;
  m_buffersAllocated = false;

  memset(m_PRAM, 0, sizeof(m_PRAM));
  m_PRAMChanged = false;
  m_RTCSeconds  = 0;
  memset(&m_kbd, 0, sizeof(m_kbd));
}


Machine::~Machine()
{
  for (int i = 0; i < DRIVES; ++i)
    ejectDisk(i);
  if (m_buffersAllocated && !m_allocator) {
    for (int i = 0; i < DRIVES; ++i)
      free(m_drive[i].track[0]);
    free(m_writeBuf);
    free(m_readBuf);
  }
}


// separate blocks: they fit in the internal RAM left by the ROM pages
void Machine::allocateBuffers()
{
  auto alloc = [&](size_t size) { return (uint8_t *) (m_allocator ? m_allocator(m_allocContext, size) : malloc(size)); };
  for (int i = 0; i < DRIVES; ++i) {
    m_drive[i].track[0]         = alloc(2 * TRACKBUFSIZE);
    m_drive[i].track[1]         = m_drive[i].track[0] + TRACKBUFSIZE;
    m_drive[i].trackCylinder[0] = m_drive[i].trackCylinder[1] = -1;
  }
  m_writeBuf = alloc(WRITEBUFSIZE);
  m_readBuf  = alloc(READBUFSIZE);
  m_buffersAllocated = true;
}


void Machine::setROM(uint8_t * romPage0, uint8_t * romPage1, int size)
{
  m_rom[0]  = romPage0;
  m_rom[1]  = romPage1 ? romPage1 : romPage0;
  m_romSize = size;
  updateRAMSize();
}


void Machine::relocateROM(uint8_t * romPage0, uint8_t * romPage1)
{
  m_rom[0] = romPage0;
  m_rom[1] = romPage1 ? romPage1 : romPage0;
  updateMemoryMap();
}


void Machine::setRAM(uint8_t * ram, int size)
{
  m_ram         = ram;
  m_ramProvided = size;
  updateRAMSize();
}


// Macintosh 128K/512K (64 KB ROM) can't address more than 512 KB: the ROM puts the screen at the top of 512 KB
void Machine::updateRAMSize()
{
  m_ramSize = (m_romSize > 0 && m_romSize < 0x20000 && m_ramProvided > 0x80000) ? 0x80000 : m_ramProvided;
}


void Machine::reset()
{
  if (!m_buffersAllocated)
    allocateBuffers();
  m_time       = 0;
  m_CPUStart   = m_CPU.cycles();
  m_frameStart = 0;
  m_nextVBL    = VISIBLE_LINES * CYCLES_PER_LINE;
  m_nextSecond = CPU_CLOCK;

  m_mouseDX = m_mouseDY = 0;
  m_mouseButton   = false;
  m_mouseX2 = m_mouseY2 = false;
  m_nextMouseStep = 0;

  memset(&m_kbd, 0, sizeof(m_kbd));

  m_RTCWriteProtect = 0x80;
  m_RTCLastLines    = 0xff;
  m_RTCShift = m_RTCBits = m_RTCState = 0;
  m_RTCOut   = 1;

  m_SCSIODR = m_SCSIICR = m_SCSIMR = m_SCSITCR = 0;

  m_lastPA = m_lastPB = 0;
  m_overlay = true;
  VIAReset();
  SCCReset();
  IWMReset();
  for (int i = 0; i < DRIVES; ++i) {
    m_drive[i].motorOn  = false;
    m_drive[i].cylinder = 0;
    m_drive[i].stepDirPrev = false;
  }

  updateMemoryMap();
  m_CPU.reset();
  updateIPL();
}


void Machine::resetInstruction(void * context)
{
  auto m = (Machine *) context;
  m->VIAReset();
  m->SCCReset();
  m->IWMReset();
  m->updateIPL();
}


void Machine::updateMemoryMap()
{
  int ramMask = m_ramSize - 1;
  int romPages = m_romSize >= 0x20000 ? 2 : 1;
  for (int p = 0; p < 256; ++p) {
    uint8_t * rd = nullptr;
    uint8_t * wr = nullptr;
    if (p < 0x40) {
      if (m_overlay)
        rd = m_rom[p & (romPages - 1)];
      else
        rd = wr = m_ram + ((p << 16) & ramMask);
    } else if (p < 0x58 || (p < 0x60 && !isPlus())) {
      rd = m_rom[p & (romPages - 1)];
    } else if (p >= 0x60 && p < 0x80 && m_overlay) {
      rd = wr = m_ram + ((p << 16) & ramMask);
    }
    m_CPU.setPage(p, rd, wr);
  }
}


void Machine::updateIPL()
{
  // SCC has priority over the VIA: the level 3 vector is never used (it is only an RTE in ROM)
  int level = 0;
  if (SCCInterrupt())
    level = 2;
  else if (m_IFR & m_IER & 0x7f)
    level = 1;
  if (m_interruptSwitch)
    level = 4;
  m_CPU.setIPL(level);
}


uint64_t Machine::nextEvent()
{
  uint64_t n = m_nextVBL;
  if (m_nextSecond < n)
    n = m_nextSecond;
  if (m_T1Next < n)
    n = m_T1Next;
  if (m_T2Next < n)
    n = m_T2Next;
  if (m_kbd.commandEnd && m_kbd.commandEnd < n)
    n = m_kbd.commandEnd;
  if (m_kbd.responsePending) {
    uint64_t r = m_kbd.responseTime > m_kbd.inputModeTime ? m_kbd.responseTime : m_kbd.inputModeTime;
    if (r < n)
      n = r;
  }
  if (m_kbd.inquiry && m_kbd.inquiryEnd < n)
    n = m_kbd.inquiryEnd;
  if ((m_mouseDX || m_mouseDY) && m_nextMouseStep < n)
    n = m_nextMouseStep;
  return n;
}


void Machine::runFrame()
{
  uint64_t frameEnd = m_frameStart + CYCLES_PER_FRAME;
  while (m_time < frameEnd) {
    uint64_t next = nextEvent();
    if (next > frameEnd)
      next = frameEnd;
    int64_t slice = (int64_t)(next - m_time);
    if (slice < 4)
      slice = 4;
    else if (slice > 8192)
      slice = 8192;
    m_CPUStart = m_CPU.cycles();
    int done = m_CPU.run(slice);
    m_time += done;
    m_CPUStart = m_CPU.cycles();
    processEvents();
  }
  captureSound();
  m_frameStart = frameEnd;
}


void Machine::processEvents()
{
  uint64_t t = m_time;

  if (t >= m_nextVBL) {
    m_nextVBL += CYCLES_PER_FRAME;
    VIASetIFR(IFR_CA1);
  }

  if (t >= m_nextSecond) {
    m_nextSecond += CPU_CLOCK;
    ++m_RTCSeconds;
    VIASetIFR(IFR_CA2);
  }

  if (t >= m_T1Next) {
    VIASetIFR(IFR_T1);
    if (m_ACR & 0x40) {
      uint64_t period = ((uint64_t) m_T1Latch + 2) * 10;
      while (m_T1Next <= t)
        m_T1Next += period;
    } else
      m_T1Next = NEVER;
  }

  if (t >= m_T2Next) {
    m_T2Next = NEVER;
    VIASetIFR(IFR_T2);
  }

  if (m_kbd.commandEnd && t >= m_kbd.commandEnd) {
    m_kbd.commandEnd = 0;
    VIASetIFR(IFR_SR);
    keyboardCommand(m_kbd.command);
  }
  keyboardDeliver();

  if ((m_mouseDX || m_mouseDY) && t >= m_nextMouseStep)
    mouseStep();

  updateIPL();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// memory and I/O


uint8_t Machine::readByte(void * context, uint32_t address)
{
  return ((Machine *) context)->readIO(address);
}


uint16_t Machine::readWord(void * context, uint32_t address)
{
  uint8_t v = ((Machine *) context)->readIO(address);
  return (v << 8) | v;
}


void Machine::writeByte(void * context, uint32_t address, uint8_t value)
{
  ((Machine *) context)->writeIO(address, value);
}


void Machine::writeWord(void * context, uint32_t address, uint16_t value)
{
  auto m = (Machine *) context;
  // VIA and SCSI read the upper byte (even address), SCC and IWM the lower byte
  if (address >= 0xe80000 || (address >= 0x580000 && address < 0x600000))
    m->writeIO(address, value >> 8);
  else
    m->writeIO(address, value);
}


uint8_t Machine::readIO(uint32_t address)
{
  if (address >= 0xe80000 && address < 0xf00000)
    return VIARead((address >> 9) & 15);
  if (address >= 0xc00000 && address < 0xe00000)
    return IWMAccess(address, false, 0);
  if (address >= 0x800000 && address < 0xa00000)
    return SCCRead((address & 2) ? 0 : 1, address & 4);
  if (address >= 0x580000 && address < 0x600000 && isPlus())
    return SCSIRead((address >> 4) & 7);
  return 0;
}


void Machine::writeIO(uint32_t address, uint8_t value)
{
  if (address >= 0xe80000 && address < 0xf00000)
    VIAWrite((address >> 9) & 15, value);
  else if (address >= 0xc00000 && address < 0xe00000)
    IWMAccess(address, true, value);
  else if (address >= 0xa00000 && address < 0xc00000)
    SCCWrite((address & 2) ? 0 : 1, address & 4, value);
  else if (address >= 0x580000 && address < 0x600000 && isPlus())
    SCSIWrite((address >> 4) & 7, value);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// VIA (6522)
//
//   PA7 in  SCC wait/request          PB7 out sound enable (0 = on)
//   PA6 out screen buffer (1 = main)  PB6 in  horizontal blanking
//   PA5 out disk head select          PB5 in  mouse Y2
//   PA4 out ROM overlay               PB4 in  mouse X2
//   PA3 out sound buffer (1 = main)   PB3 in  mouse button (0 = down)
//   PA2-0 out sound volume            PB2 out RTC enable (0 = on), PB1 out RTC clock, PB0 in/out RTC data
//   CA1 vertical blanking, CA2 one second, SR + CB1/CB2 keyboard, timer 1 sound/Time Manager, timer 2 disk/timing


void Machine::VIAReset()
{
  m_ORA = m_ORB = 0;
  m_DDRA = m_DDRB = 0;
  m_ACR = m_PCR = 0;
  m_IFR = m_IER = 0;
  m_SR = 0;
  m_T1Latch   = 0xffff;
  m_T2LatchLo = 0xff;
  m_T1Base    = now();
  m_T1Next    = NEVER;
  m_T2Base    = now();
  m_T2Start   = 0xffff;
  m_T2Next    = NEVER;
  VIAPortsChanged();
}


void Machine::VIASetIFR(uint8_t bits)
{
  m_IFR |= bits;
}


uint8_t Machine::VIAPortA()
{
  uint8_t in = 0xff;   // PA7 = SCC wait/request (inactive), outputs pulled up while inputs
  return (m_ORA & m_DDRA) | (in & ~m_DDRA);
}


uint8_t Machine::VIAPortB()
{
  uint8_t in = 0x87;   // PB7 pulled up, PB2-1 pulled up
  uint32_t pos = (uint32_t)((now() - m_frameStart) % CYCLES_PER_LINE);
  if (pos >= 256)
    in |= 0x40;        // horizontal blanking
  if (m_mouseY2)
    in |= 0x20;
  if (m_mouseX2)
    in |= 0x10;
  if (!m_mouseButton)
    in |= 0x08;
  in = (in & ~1) | (m_RTCOut & 1);
  return (m_ORB & m_DDRB) | (in & ~m_DDRB);
}


void Machine::VIAPortsChanged()
{
  uint8_t pa = (m_ORA & m_DDRA) | (~m_DDRA);
  uint8_t pb = (m_ORB & m_DDRB) | (~m_DDRB);

  bool overlay = pa & 0x10;
  m_mainScreen   = pa & 0x40;
  m_mainSound    = pa & 0x08;
  m_volume       = pa & 7;
  m_headSel      = pa & 0x20;
  m_soundEnabled = !(pb & 0x80);

  if (overlay != m_overlay) {
    m_overlay = overlay;
    updateMemoryMap();
  }

  RTCLines(pb, m_DDRB);
}


uint16_t Machine::VIATimer1()
{
  uint64_t e = (now() - m_T1Base) / 10;
  if (m_ACR & 0x40)
    e %= (uint64_t) m_T1Latch + 2;
  return (uint16_t)(m_T1Latch - e);
}


uint16_t Machine::VIATimer2()
{
  uint64_t e = (now() - m_T2Base) / 10;
  return (uint16_t)(m_T2Start - e);
}


void Machine::VIAUpdateTimer1Event()
{
  // first interrupt after latch + 1.5 ticks
  m_T1Next = m_T1Base + (uint64_t) m_T1Latch * 10 + 15;
}


uint8_t Machine::VIARead(int reg)
{
  switch (reg) {
    case 0x0:
      m_IFR &= ~(IFR_CB1 | IFR_CB2);
      updateIPL();
      return VIAPortB();
    case 0x1:
      m_IFR &= ~(IFR_CA1 | IFR_CA2);
      updateIPL();
      return VIAPortA();
    case 0x2:
      return m_DDRB;
    case 0x3:
      return m_DDRA;
    case 0x4:
      m_IFR &= ~IFR_T1;
      updateIPL();
      return VIATimer1() & 0xff;
    case 0x5:
      return VIATimer1() >> 8;
    case 0x6:
      return m_T1Latch & 0xff;
    case 0x7:
      return m_T1Latch >> 8;
    case 0x8:
      m_IFR &= ~IFR_T2;
      updateIPL();
      return VIATimer2() & 0xff;
    case 0x9:
      return VIATimer2() >> 8;
    case 0xa:
      m_IFR &= ~IFR_SR;
      updateIPL();
      return m_SR;
    case 0xb:
      return m_ACR;
    case 0xc:
      return m_PCR;
    case 0xd:
      return m_IFR | ((m_IFR & m_IER & 0x7f) ? 0x80 : 0);
    case 0xe:
      return m_IER | 0x80;
    default:
      return VIAPortA();
  }
}


void Machine::VIAWrite(int reg, uint8_t value)
{
  switch (reg) {
    case 0x0:
      m_IFR &= ~(IFR_CB1 | IFR_CB2);
      m_ORB = value;
      VIAPortsChanged();
      break;
    case 0x1:
      m_IFR &= ~(IFR_CA1 | IFR_CA2);
      // fall through
    case 0xf:
      m_ORA = value;
      VIAPortsChanged();
      break;
    case 0x2:
      m_DDRB = value;
      VIAPortsChanged();
      break;
    case 0x3:
      m_DDRA = value;
      VIAPortsChanged();
      break;
    case 0x4:
    case 0x6:
      m_T1Latch = (m_T1Latch & 0xff00) | value;
      break;
    case 0x5:
      m_T1Latch = (m_T1Latch & 0x00ff) | (value << 8);
      m_IFR &= ~IFR_T1;
      m_T1Base = now();
      VIAUpdateTimer1Event();
      break;
    case 0x7:
      m_T1Latch = (m_T1Latch & 0x00ff) | (value << 8);
      m_IFR &= ~IFR_T1;
      break;
    case 0x8:
      m_T2LatchLo = value;
      break;
    case 0x9:
      m_T2Start = (value << 8) | m_T2LatchLo;
      m_T2Base  = now();
      m_IFR    &= ~IFR_T2;
      m_T2Next  = m_T2Base + (uint64_t) m_T2Start * 10 + 15;
      break;
    case 0xa:
      m_IFR &= ~IFR_SR;
      m_SR = value;
      if (((m_ACR >> 2) & 7) == 7) {
        // shift out under external clock: command to the keyboard
        m_kbd.command    = value;
        m_kbd.commandEnd = now() + 1600;
      }
      break;
    case 0xb:
      // the keyboard clocks a byte in only after the shift register has been in input mode for a while (the ROM
      // switches to input mode and then reads SR to clear it)
      if (((value >> 2) & 7) == 3 && ((m_ACR >> 2) & 7) != 3)
        m_kbd.inputModeTime = now() + KBD_BYTE_CYCLES;
      m_ACR = value;
      break;
    case 0xc:
      m_PCR = value;
      break;
    case 0xd:
      m_IFR &= ~(value & 0x7f);
      break;
    case 0xe:
      if (value & 0x80)
        m_IER |= value & 0x7f;
      else
        m_IER &= ~(value & 0x7f);
      break;
  }
  updateIPL();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// RTC and parameter RAM
//
// Serial protocol through PB0 (data), PB1 (clock), PB2 (enable, active low). Bits are sent MSB first and sampled on
// the rising edge of the clock; when the clock reads, the RTC puts the next bit on PB0 at the falling edge.
//   z0000001..z0001101 seconds registers 0-3 (z = 1 read, 0 write)
//   00110001 test register, 00110101 write protect register
//   z010aa01 parameter RAM 8..11, z1aaaa01 parameter RAM 16..31
//   z0111aaa 0aaaaa00 extended parameter RAM (256 bytes, Macintosh Plus)


void Machine::RTCLines(uint8_t pb, uint8_t ddrb)
{
  uint8_t last = m_RTCLastLines;
  m_RTCLastLines = pb;

  if (pb & 4) {
    // disabled
    m_RTCState = 0;
    m_RTCBits  = 0;
    return;
  }
  if (last & 4) {
    // just enabled
    m_RTCState = 0;
    m_RTCBits  = 0;
  }

  bool clk  = pb & 2;
  bool lclk = last & 2;

  if (m_RTCState == 3) {
    // sending data to the VIA
    if (!clk && lclk) {
      m_RTCOut = (m_RTCShift >> 7) & 1;
      m_RTCShift <<= 1;
      if (++m_RTCBits == 8) {
        m_RTCBits  = 0;
        m_RTCState = 4;   // done
      }
    }
  } else if (m_RTCState != 4 && clk && !lclk && (ddrb & 1)) {
    m_RTCShift = (m_RTCShift << 1) | (pb & 1);
    if (++m_RTCBits == 8) {
      m_RTCBits = 0;
      RTCByteReceived(m_RTCShift);
    }
  }
}


void Machine::RTCByteReceived(uint8_t value)
{
  switch (m_RTCState) {

    // command
    case 0:
    {
      m_RTCCmd = value;
      if ((value & 0x78) == 0x38) {
        m_RTCState = 1;   // extended command, address follows
        return;
      }
      if (value & 0x80) {
        // read
        int r = (value >> 2) & 0x1f;
        uint8_t v = 0;
        if (r < 8)
          v = m_RTCSeconds >> ((r & 3) * 8);
        else if (r < 12)
          v = m_PRAM[0x08 + (r & 3)];
        else if (r >= 16)
          v = m_PRAM[0x10 + (r & 15)];
        m_RTCShift = v;
        m_RTCBits  = 0;
        m_RTCState = 3;
      } else
        m_RTCState = 2;
      break;
    }

    // extended address
    case 1:
      m_RTCAddr = ((m_RTCCmd & 7) << 5) | ((value >> 2) & 0x1f);
      if (m_RTCCmd & 0x80) {
        m_RTCShift = m_PRAM[m_RTCAddr];
        m_RTCBits  = 0;
        m_RTCState = 3;
      } else
        m_RTCState = 2;
      break;

    // data to write
    case 2:
    {
      m_RTCState = 4;
      if ((m_RTCCmd & 0x78) == 0x38) {
        if (!(m_RTCWriteProtect & 0x80) && m_PRAM[m_RTCAddr] != value) {
          m_PRAM[m_RTCAddr] = value;
          m_PRAMChanged = true;
        }
        break;
      }
      int r = (m_RTCCmd >> 2) & 0x1f;
      if (r == 13) {
        m_RTCWriteProtect = value;
        break;
      }
      if (m_RTCWriteProtect & 0x80)
        break;
      if (r < 8) {
        int shift = (r & 3) * 8;
        m_RTCSeconds = (m_RTCSeconds & ~(0xffu << shift)) | ((uint32_t) value << shift);
      } else if (r < 12 || r >= 16) {
        int addr = r < 12 ? 0x08 + (r & 3) : 0x10 + (r & 15);
        if (m_PRAM[addr] != value) {
          m_PRAM[addr] = value;
          m_PRAMChanged = true;
        }
      }
      break;
    }
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Keyboard (M0110 / M0110A protocol through the VIA shift register)


void Machine::keyEvent(uint8_t keyCode, bool down)
{
  auto push = [&](uint8_t b) {
    if (m_kbd.count < sizeof(m_kbd.queue)) {
      m_kbd.queue[(m_kbd.head + m_kbd.count) % sizeof(m_kbd.queue)] = b;
      ++m_kbd.count;
    }
  };
  if (m_kbd.count > sizeof(m_kbd.queue) - 2)
    return;
  if (keyCode >= 0x40) {
    // keypad and arrows: prefix
    push(KBD_KEYPAD);
    push((((keyCode & 0x3f) << 1) | 1) | (down ? 0 : 0x80));
  } else
    push(((keyCode << 1) | 1) | (down ? 0 : 0x80));
}


void Machine::keyboardCommand(uint8_t cmd)
{
  uint64_t t = m_time;
  switch (cmd) {
    case KBD_INQUIRY:
      m_kbd.inquiry    = true;
      m_kbd.inquiryEnd = t + CPU_CLOCK / 4;
      break;
    case KBD_INSTANT:
      if (m_kbd.count) {
        m_kbd.response = m_kbd.queue[m_kbd.head];
        m_kbd.head     = (m_kbd.head + 1) % sizeof(m_kbd.queue);
        --m_kbd.count;
      } else
        m_kbd.response = KBD_NULL;
      m_kbd.responsePending = true;
      m_kbd.responseTime    = t + 800;
      break;
    case KBD_MODEL:
      m_kbd.count           = 0;
      m_kbd.inquiry         = false;
      m_kbd.response        = KBD_MODELNUM;
      m_kbd.responsePending = true;
      m_kbd.responseTime    = t + 2000;
      break;
    case KBD_TEST:
      m_kbd.response        = KBD_ACK;
      m_kbd.responsePending = true;
      m_kbd.responseTime    = t + 800;
      break;
    default:
      break;
  }
}


void Machine::keyboardDeliver()
{
  uint64_t t = m_time;
  if (m_kbd.inquiry) {
    if (m_kbd.count) {
      m_kbd.response = m_kbd.queue[m_kbd.head];
      m_kbd.head     = (m_kbd.head + 1) % sizeof(m_kbd.queue);
      --m_kbd.count;
      m_kbd.inquiry         = false;
      m_kbd.responsePending = true;
      m_kbd.responseTime    = t + 800;
    } else if (t >= m_kbd.inquiryEnd) {
      m_kbd.inquiry         = false;
      m_kbd.response        = KBD_NULL;
      m_kbd.responsePending = true;
      m_kbd.responseTime    = t;
    }
  }
  if (m_kbd.responsePending && t >= m_kbd.responseTime && t >= m_kbd.inputModeTime && ((m_ACR >> 2) & 7) == 3) {
    m_kbd.responsePending = false;
    m_SR = m_kbd.response;
    VIASetIFR(IFR_SR);
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SCC (8530). The mouse X1 and Y1 lines are DCD of channel A and B, X2 and Y2 are read from the VIA.
// Serial data is not emulated (the ports appear without devices).


void Machine::SCCReset()
{
  memset(m_SCC, 0, sizeof(m_SCC));
  m_SCCWR9 = 0;
  m_SCCWR2 = 0;
}


bool Machine::SCCInterrupt()
{
  if (!(m_SCCWR9 & 0x08))
    return false;
  for (int c = 0; c < 2; ++c)
    if (m_SCC[c].extIP && (m_SCC[c].WR[1] & 1))
      return true;
  return false;
}


// RR2 of channel B: vector modified by the highest pending interrupt
uint8_t Machine::SCCVector()
{
  int status = 3;   // no interrupt
  if (m_SCC[0].extIP && (m_SCC[0].WR[1] & 1))
    status = 5;     // channel A external/status
  else if (m_SCC[1].extIP && (m_SCC[1].WR[1] & 1))
    status = 1;     // channel B external/status
  if (m_SCCWR9 & 0x10) {
    // status high: V4-V6 (reversed)
    int rev = ((status & 1) << 2) | (status & 2) | ((status >> 2) & 1);
    return (m_SCCWR2 & 0x8f) | (rev << 4);
  }
  return (m_SCCWR2 & 0xf1) | (status << 1);
}


void Machine::SCCSetDCD(int channel, bool value)
{
  auto & ch = m_SCC[channel];
  if (ch.DCD != value) {
    ch.DCD = value;
    if ((ch.WR[15] & 0x08) && (ch.WR[1] & 1))
      ch.extIP = true;
    updateIPL();
  }
}


uint8_t Machine::SCCRead(int channel, bool data)
{
  auto & ch = m_SCC[channel];
  if (data)
    return 0;
  int reg = ch.ptr;
  ch.ptr = 0;
  switch (reg) {
    case 0:
      // Tx buffer empty, DCD, CTS
      return 0x04 | (ch.DCD ? 0x08 : 0) | 0x20;
    case 1:
      return 0x07;
    case 2:
      return channel == 1 ? SCCVector() : m_SCCWR2;
    case 3:
      if (channel == 0)
        return (m_SCC[1].extIP ? 0x01 : 0) | (m_SCC[0].extIP ? 0x08 : 0);
      return 0;
    case 8:
      return 0;
    case 10:
      return 0;
    case 12:
      return ch.WR[12];
    case 13:
      return ch.WR[13];
    case 15:
      return ch.WR[15] & 0xfa;
    default:
      return 0;
  }
}


void Machine::SCCWrite(int channel, bool data, uint8_t value)
{
  auto & ch = m_SCC[channel];
  if (data)
    return;   // transmitted data: no device
  int reg = ch.ptr;
  ch.ptr = 0;
  switch (reg) {
    case 0:
      ch.ptr = value & 7;
      switch ((value >> 3) & 7) {
        case 1:   // point high
          ch.ptr |= 8;
          break;
        case 2:   // reset external/status interrupts
          ch.extIP = false;
          break;
      }
      break;
    case 2:
      m_SCCWR2 = value;
      break;
    case 9:
      switch (value >> 6) {
        case 1:
          memset(m_SCC[1].WR, 0, sizeof(m_SCC[1].WR));
          m_SCC[1].extIP = false;
          break;
        case 2:
          memset(m_SCC[0].WR, 0, sizeof(m_SCC[0].WR));
          m_SCC[0].extIP = false;
          break;
        case 3:
          for (int c = 0; c < 2; ++c) {
            memset(m_SCC[c].WR, 0, sizeof(m_SCC[c].WR));
            m_SCC[c].extIP = false;
          }
          break;
      }
      m_SCCWR9 = value & 0x3f;
      break;
    default:
      ch.WR[reg] = value;
      break;
  }
  updateIPL();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// mouse


void Machine::mouseMove(int dx, int dy)
{
  constexpr int MAXPENDING = 128;
  m_mouseDX += dx;
  m_mouseDY += dy;
  if (m_mouseDX > MAXPENDING)  m_mouseDX = MAXPENDING;
  if (m_mouseDX < -MAXPENDING) m_mouseDX = -MAXPENDING;
  if (m_mouseDY > MAXPENDING)  m_mouseDY = MAXPENDING;
  if (m_mouseDY < -MAXPENDING) m_mouseDY = -MAXPENDING;
}


void Machine::mouseButton(bool down)
{
  m_mouseButton = down;
}


void Machine::interruptSwitch(bool down)
{
  m_interruptSwitch = down;
  updateIPL();
}


// one quadrature step for each axis whose previous interrupt has been served
void Machine::mouseStep()
{
  if (m_mouseDX && !m_SCC[0].extIP) {
    int dir = m_mouseDX > 0 ? 1 : -1;
    bool x1 = !m_SCC[0].DCD;
    m_mouseX2 = (dir > 0) ? !x1 : x1;
    m_mouseDX -= dir;
    SCCSetDCD(0, x1);
  }
  if (m_mouseDY && !m_SCC[1].extIP) {
    int dir = m_mouseDY > 0 ? 1 : -1;
    bool y1 = !m_SCC[1].DCD;
    m_mouseY2 = (dir > 0) ? y1 : !y1;
    m_mouseDY -= dir;
    SCCSetDCD(1, y1);
  }
  m_nextMouseStep = m_time + 400;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// IWM and Sony drives
//
// IWM registers: address bits 9-12. Bit 9 = level, bits 10-12 = line: 0-3 phases (CA0, CA1, CA2, LSTRB),
// 4 enable, 5 drive select (0 = internal, 1 = external), 6 Q6, 7 Q7.
// Drive registers (sense and commands) are selected by CA0, CA1, CA2 and the head select (VIA PA5) as bit 3.


void Machine::IWMReset()
{
  m_IWMLines  = 0;
  m_IWMMode   = 0;
  m_writing   = false;
  m_writeLen  = 0;
  m_lastWrite = 0;
}


FloppyDrive * Machine::IWMDrive()
{
  return &m_drive[(m_IWMLines & 0x20) ? 1 : 0];
}


void Machine::IWMSetLine(int line, bool level)
{
  uint8_t old = m_IWMLines;
  uint8_t bit = 1 << line;
  if (level)
    m_IWMLines |= bit;
  else
    m_IWMLines &= ~bit;
  if (old == m_IWMLines)
    return;

  // LSTRB rising edge: command to the drive
  if (line == 3 && level)
    driveCommand(IWMDrive());

  // end of write mode
  if (line == 7 && !level && m_writing)
    IWMFlushWrite();
}


uint8_t Machine::IWMAccess(uint32_t address, bool write, uint8_t value)
{
  int n = (address >> 9) & 15;
  IWMSetLine(n >> 1, n & 1);

  bool q6 = m_IWMLines & 0x40;
  bool q7 = m_IWMLines & 0x80;
  bool enable = m_IWMLines & 0x10;

  if (write) {
    if (q6 && q7 && (n & 1)) {
      if (enable)
        IWMWriteData(value);
      else
        m_IWMMode = value;
    }
    return 0;
  }

  if (!q7 && !q6) {
    // data register
    return enable ? driveReadByte(IWMDrive()) : 0xff;
  } else if (!q7 && q6) {
    // status register
    return (driveSense(IWMDrive()) ? 0x80 : 0) | (enable ? 0x20 : 0) | (m_IWMMode & 0x1f);
  } else if (q7 && !q6) {
    // handshake register: bit 7 = ready for data, bit 6 = 0 on underrun
    if (m_writing && now() - m_lastWrite > 300)
      return 0x80 | 0x3f;
    return 0xff;
  }
  return 0xff;
}


bool Machine::driveSense(FloppyDrive * d)
{
  int reg = (m_IWMLines & 7) | (m_headSel ? 8 : 0);
  bool doubleSided = isPlus();
  bool disk = d->file != nullptr;
  switch (reg) {
    case 0x0:   // step direction
      return d->stepDirPrev;
    case 0x1:   // step completed
      return true;
    case 0x2:   // motor (0 = on)
      return !d->motorOn;
    case 0x3:   // disk switched
      return false;
    case 0x6:   // double sided drive
      return doubleSided;
    case 0x7:   // drive installed (0 = yes)
      return false;
    case 0x8:   // disk in place (0 = yes)
      return !disk;
    case 0x9:   // write protect (0 = protected)
      return !(disk && d->writeProtected);
    case 0xa:   // track 0 (0 = at track 0)
      return d->cylinder != 0;
    case 0xb:   // tachometer: 60 pulses per revolution
      if (disk && d->motorOn) {
        uint64_t halfPeriods = now() * 2 * zoneRPM(d->cylinder) / CPU_CLOCK;
        return !(halfPeriods & 1);
      }
      return false;
    case 0xe:   // ready (0 = ready)
      return !disk;
    case 0xf:   // 800K drive
      return doubleSided;
    default:
      return false;
  }
}


void Machine::driveCommand(FloppyDrive * d)
{
  int reg = (m_IWMLines & 7) | (m_headSel ? 8 : 0);
  switch (reg) {
    case 0x0:   // direction: next track
      d->stepDirPrev = false;
      break;
    case 0x4:   // direction: previous track
      d->stepDirPrev = true;
      break;
    case 0x1:   // step
      if (d->stepDirPrev) {
        if (d->cylinder > 0)
          --d->cylinder;
      } else if (d->cylinder < 79)
        ++d->cylinder;
      break;
    case 0x2:   // motor on
      d->motorOn = true;
      break;
    case 0x6:   // motor off
      d->motorOn = false;
      break;
    case 0x7:   // eject
      if (d->file) {
        int index = d - m_drive;
        ejectDisk(index);
        if (m_ejectCallback)
          m_ejectCallback(m_ejectContext, index);
      }
      break;
    case 0xc:   // clear disk switched
      d->diskSwitched = false;
      break;
  }
}


long Machine::sectorOffset(FloppyDrive * d, int cylinder, int side, int sector)
{
  long lba = 0;
  for (int c = 0; c < cylinder; ++c)
    lba += sectorsPerTrack(c) * d->sides;
  lba += side * sectorsPerTrack(cylinder) + sector;
  return lba;
}


void Machine::driveBuildTrack(FloppyDrive * d, int cylinder, int side)
{
  uint8_t * t = d->track[side];
  int len = 0;
  auto put = [&](uint8_t b) { if (len < TRACKBUFSIZE) t[len++] = b; };

  d->trackCylinder[side] = cylinder;

  for (int i = 0; i < 24; ++i)
    put(0xff);

  if (side < d->sides) {
    int spt = sectorsPerTrack(cylinder);
    // 2:1 interleave
    uint8_t order[12];
    int si = 0;
    for (int i = 0; i < spt; ++i) {
      order[si] = i;
      si = (si + 2) % spt;
      if (si == 0)
        si = 1;
    }
    uint8_t format = d->sides == 2 ? 0x22 : 0x02;
    uint8_t sideByte = ((cylinder >> 6) & 1) | (side ? 0x20 : 0);
    // the sectors of a side are contiguous in the image: one read (multi-sector on the SD card) is much faster
    // than a read per sector (about 1.6 ms each)
    long firstLBA = sectorOffset(d, cylinder, side, 0);
    uint8_t * data = m_readBuf;
    uint8_t * tags = m_readBuf + spt * 512;
    fseek(d->file, d->dataOffset + firstLBA * 512, SEEK_SET);
    size_t got = fread(data, 512, spt, d->file);
    if (got < (size_t) spt)
      memset(data + got * 512, 0, (spt - got) * 512);
    memset(tags, 0, spt * 12);
    if (d->tagOffset >= 0) {
      fseek(d->file, d->tagOffset + firstLBA * 12, SEEK_SET);
      fread(tags, 12, spt, d->file);
    }
    uint8_t buf[SECTORBYTES];
    uint8_t nib[703];
    for (int i = 0; i < spt; ++i) {
      int sector = order[i];
      memcpy(buf, tags + sector * 12, 12);
      memcpy(buf + 12, data + sector * 512, 512);
      nibblize(buf, nib);

      // address field
      for (int j = 0; j < 6; ++j)
        put(0xff);
      put(0xd5); put(0xaa); put(0x96);
      put(GCR6[cylinder & 0x3f]);
      put(GCR6[sector]);
      put(GCR6[sideByte]);
      put(GCR6[format]);
      put(GCR6[((cylinder & 0x3f) ^ sector ^ sideByte ^ format) & 0x3f]);
      put(0xde); put(0xaa); put(0xff);

      // data field
      for (int j = 0; j < 6; ++j)
        put(0xff);
      put(0xd5); put(0xaa); put(0xad);
      put(GCR6[sector]);
      for (int j = 0; j < 703; ++j)
        put(GCR6[nib[j]]);
      put(0xde); put(0xaa); put(0xff);
    }
  }

  for (int i = 0; i < 16; ++i)
    put(0xff);

  d->trackLength[side] = len;
}


uint8_t Machine::driveReadByte(FloppyDrive * d)
{
  if (!d->file || !d->motorOn)
    return 0x00;
  int side = m_headSel ? 1 : 0;
  if (d->trackCylinder[side] != d->cylinder)
    driveBuildTrack(d, d->cylinder, side);
  if (d->pos >= d->trackLength[side])
    d->pos = 0;
  return d->track[side][d->pos++];
}


void Machine::IWMWriteData(uint8_t value)
{
  if (!m_writing) {
    m_writing  = true;
    m_writeLen = 0;
  }
  if (m_writeLen < WRITEBUFSIZE)
    m_writeBuf[m_writeLen++] = value;
  m_lastWrite = now();
}


// decodes the data fields written to the disk and stores them into the image
void Machine::IWMFlushWrite()
{
  m_writing = false;
  auto d = IWMDrive();
  if (!d->file || d->writeProtected) {
    m_writeLen = 0;
    return;
  }
  int side = m_headSel ? 1 : 0;
  if (side >= d->sides) {
    m_writeLen = 0;
    return;
  }
  int spt = sectorsPerTrack(d->cylinder);
  uint8_t buf[SECTORBYTES];
  bool written = false;
  for (int i = 0; i + 3 + 1 + 703 <= m_writeLen; ++i) {
    if (m_writeBuf[i] == 0xd5 && m_writeBuf[i + 1] == 0xaa && m_writeBuf[i + 2] == 0xad) {
      int sector = GCR6Inv[m_writeBuf[i + 3]];
      if (sector < spt && denibblize(m_writeBuf + i + 4, buf)) {
        long lba = sectorOffset(d, d->cylinder, side, sector);
        if (d->tagOffset >= 0) {
          fseek(d->file, d->tagOffset + lba * 12, SEEK_SET);
          fwrite(buf, 1, 12, d->file);
        }
        fseek(d->file, d->dataOffset + lba * 512, SEEK_SET);
        fwrite(buf + 12, 1, 512, d->file);
        written = true;
      }
      i += 3 + 703;
    }
  }
  if (written) {
    fflush(d->file);
    d->trackCylinder[side] = -1;   // rebuild the track
  }
  // the disk rotated while writing
  d->pos += m_writeLen;
  if (d->trackLength[side])
    d->pos %= d->trackLength[side];
  m_writeLen = 0;
}


// recognizes a disk image: returns the data size (409600 or 819200, 0 = not valid), offsets of the data and of the tags
static uint32_t parseDiskImage(FILE * f, uint32_t * dataOffset, int32_t * tagOffset)
{
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  *dataOffset = 0;
  *tagOffset  = -1;
  if (size == 409600 || size == 819200)
    return size;
  if (size > 84) {
    // Disk Copy 4.2
    uint8_t h[84];
    fseek(f, 0, SEEK_SET);
    if (fread(h, 1, 84, f) == 84 && h[0x52] == 0x01 && h[0x53] == 0x00) {
      uint32_t ds = (h[0x40] << 24) | (h[0x41] << 16) | (h[0x42] << 8) | h[0x43];
      uint32_t ts = (h[0x44] << 24) | (h[0x45] << 16) | (h[0x46] << 8) | h[0x47];
      if ((ds == 409600 || ds == 819200) && 84 + ds + ts <= (uint32_t) size) {
        *dataOffset = 84;
        if (ts >= ds / 512 * 12)
          *tagOffset = 84 + ds;
        return ds;
      }
    }
  }
  return 0;
}


int Machine::diskImageSize(char const * filename)
{
  auto f = fopen(filename, "rb");
  if (!f)
    return 0;
  uint32_t dataOffset;
  int32_t  tagOffset;
  uint32_t r = parseDiskImage(f, &dataOffset, &tagOffset);
  fclose(f);
  return r;
}


bool Machine::insertDisk(int drive, char const * filename, bool writeProtected)
{
  ejectDisk(drive);
  auto d = &m_drive[drive];

  FILE * f = nullptr;
  if (!writeProtected)
    f = fopen(filename, "r+b");
  if (!f) {
    f = fopen(filename, "rb");
    writeProtected = true;
  }
  if (!f)
    return false;
  // unbuffered: track reads go straight from the SD card to the read buffer
  setvbuf(f, nullptr, _IONBF, 0);

  uint32_t dataOffset;
  int32_t  tagOffset;
  uint32_t dataSize = parseDiskImage(f, &dataOffset, &tagOffset);

  // 800K disks need the double sided drives of the 128 KB ROM machines
  if (dataSize == 0 || (dataSize == 819200 && !isPlus())) {
    fclose(f);
    return false;
  }

  d->file           = f;
  d->filename       = strdup(filename);
  d->dataOffset     = dataOffset;
  d->tagOffset      = tagOffset;
  d->sides          = dataSize == 819200 ? 2 : 1;
  d->writeProtected = writeProtected;
  d->diskSwitched   = true;
  d->trackCylinder[0] = d->trackCylinder[1] = -1;
  d->pos            = 0;
  return true;
}


void Machine::ejectDisk(int drive)
{
  auto d = &m_drive[drive];
  if (d->file) {
    fclose(d->file);
    d->file = nullptr;
  }
  free(d->filename);
  d->filename      = nullptr;
  d->trackCylinder[0] = d->trackCylinder[1] = -1;
  d->motorOn       = false;
  d->diskSwitched  = true;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SCSI (NCR 5380): the Plus ROM looks for devices at boot; none answers the selection


uint8_t Machine::SCSIRead(int reg)
{
  bool arbitrating = m_SCSIMR & 1;
  switch (reg) {
    case 0:   // current SCSI data
      return (arbitrating || (m_SCSIICR & 1)) ? m_SCSIODR : 0;
    case 1:   // initiator command (AIP when arbitrating, never lost arbitration)
      return (m_SCSIICR & 0x9f) | (arbitrating ? 0x40 : 0);
    case 2:
      return m_SCSIMR;
    case 3:
      return m_SCSITCR;
    case 4:   // current bus status: our BSY, SEL, RST
      return ((m_SCSIICR & 0x08) || arbitrating ? 0x40 : 0) | ((m_SCSIICR & 0x04) ? 0x02 : 0) | ((m_SCSIICR & 0x80) ? 0x80 : 0);
    case 5:   // bus and status: phase match
      return 0x08;
    default:
      return 0;
  }
}


void Machine::SCSIWrite(int reg, uint8_t value)
{
  switch (reg) {
    case 0:
      m_SCSIODR = value;
      break;
    case 1:
      m_SCSIICR = value;
      break;
    case 2:
      m_SCSIMR = value;
      break;
    case 3:
      m_SCSITCR = value;
      break;
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// sound: one byte (the upper byte of each word) of the sound buffer for each scan line


void Machine::captureSound()
{
  int base = m_ramSize - (m_mainSound ? 0x300 : 0x5f00);
  for (int i = 0; i < SOUND_SAMPLES; ++i)
    m_soundBuf[i] = m_ram[base + i * 2];
  if (m_soundCallback)
    m_soundCallback(m_soundContext, m_soundBuf, SOUND_SAMPLES, m_volume, m_soundEnabled);
}



void Machine::dumpState()
{
  printf("VIA IFR=%02X IER=%02X ACR=%02X PCR=%02X ORA=%02X DDRA=%02X ORB=%02X DDRB=%02X\n", m_IFR, m_IER, m_ACR, m_PCR, m_ORA, m_DDRA, m_ORB, m_DDRB);
  for (int c = 0; c < 2; ++c)
    printf("SCC %c: extIP=%d DCD=%d WR1=%02X WR15=%02X ptr=%d\n", 'A' + c, m_SCC[c].extIP, m_SCC[c].DCD, m_SCC[c].WR[1], m_SCC[c].WR[15], m_SCC[c].ptr);
  printf("SCC WR9=%02X WR2=%02X int=%d vector=%02X mouse dx=%d dy=%d\n", m_SCCWR9, m_SCCWR2, SCCInterrupt(), SCCVector(), m_mouseDX, m_mouseDY);
}


} // namespace mac
