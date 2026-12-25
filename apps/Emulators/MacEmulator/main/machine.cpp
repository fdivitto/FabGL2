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


Machine::Machine()
  : m_romSize(0),
    m_ram(nullptr),
    m_ramSize(0),
    m_ramProvided(0),
    m_time(0),
    m_CPUStart(0),
    m_frameStart(0),
    m_ORA(0), m_ORB(0), m_DDRA(0), m_DDRB(0),
    m_ACR(0),
    m_T1Output(true),
    m_volume(0),
    m_soundEnabled(false),
    m_soundRead(SOUND_SAMPLES),
    m_soundPos(CYCLES_PER_FRAME),
    m_soundAcc(0),
    m_soundContext(nullptr),
    m_soundCallback(nullptr),
    m_interruptSwitch(false)
{
  m_rom[0] = m_rom[1] = nullptr;
  m_CPU.setCallbacks(this, readByte, readWord, writeByte, writeWord, resetInstruction);
  m_CPU.setExceptionCallback(exceptionCallback);
}


Machine::~Machine()
{
}


void Machine::setROM(uint8_t * romPage0, uint8_t * romPage1, int size)
{
  m_rom[0]  = romPage0;
  m_rom[1]  = romPage1 ? romPage1 : romPage0;
  m_romSize = size;
  updateRAMSize();
  // 128 KB ROM: disks through the replacement of the ".Sony" driver (any size)
  if (size >= 0x20000)
    m_disk.install(m_rom[0], m_rom[1]);
}


bool Machine::insertDisk(int drive, char const * filename, bool writeProtected)
{
  if (m_disk.installed())
    return m_disk.insertDisk(drive, filename, writeProtected);
  return m_IWM.insertDisk(drive, filename, writeProtected);
}


bool Machine::diskImageSupported(char const * filename, int ROMSize)
{
  if (ROMSize >= 0x20000)
    return diskImageSize(filename) > 0;
  return fabgl::MacIWM::diskImageSize(filename) == 409600;
}


// line F instructions of the disk driver
bool Machine::exceptionCallback(void * context, int vector)
{
  auto m = (Machine *) context;
  return vector == 11 && m->m_disk.handleTrap(&m->m_CPU);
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
  m_soundPos   = CYCLES_PER_FRAME;    // no sound until the next frame
  m_soundRead  = SOUND_SAMPLES;
  m_time       = 0;
  m_CPUStart   = m_CPU.cycles();
  m_frameStart = 0;
  m_nextVBL    = VISIBLE_LINES * CYCLES_PER_LINE;
  m_nextSecond = CPU_CLOCK;

  m_mouseDX = m_mouseDY = 0;
  m_mouseButton   = false;
  m_mouseX2 = m_mouseY2 = false;
  m_nextMouseStep = 0;

  m_keyboard.reset();
  m_RTC.reset();

  m_SCSIODR = m_SCSIICR = m_SCSIMR = m_SCSITCR = 0;

  m_lastPA = m_lastPB = 0;
  m_overlay = true;
  m_IWM.setDoubleSidedDrives(isPlus());
  m_IWM.reset();
  m_disk.reset();
  m_SCC.reset();
  VIAReset();

  updateMemoryMap();
  m_CPU.reset();
  updateIPL();
}


void Machine::resetInstruction(void * context)
{
  auto m = (Machine *) context;
  m->VIAReset();
  m->m_SCC.reset();
  m->m_IWM.resetController();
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
  if (m_SCC.interrupt())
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
  if (m_soundRead < SOUND_SAMPLES && m_frameStart + m_soundRead * CYCLES_PER_LINE < n)
    n = m_frameStart + m_soundRead * CYCLES_PER_LINE;
  if (m_T2Next < n)
    n = m_T2Next;
  uint64_t k = m_keyboard.nextEvent();
  if (k < n)
    n = k;
  if ((m_mouseDX || m_mouseDY) && m_nextMouseStep < n)
    n = m_nextMouseStep;
  return n;
}


void Machine::runFrame()
{
  uint64_t frameEnd = m_frameStart + CYCLES_PER_FRAME;
  m_soundPos  = 0;
  m_soundAcc  = 0;
  m_soundRead = 0;
  readSoundBuffer();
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
  // 64 KB ROM: the lower bytes of the sound buffer set the speed of the 400K drives
  if (!isPlus())
    m_IWM.setSpeedBuffer(m_ram + m_ramSize - (m_mainSound ? 0x300 : 0x5f00), SOUND_SAMPLES);
  updateSound(frameEnd);
  if (m_soundCallback)
    m_soundCallback(m_soundContext, (int8_t const *) m_soundBuf, SOUND_SAMPLES);
  m_frameStart = frameEnd;
}


void Machine::processEvents()
{
  uint64_t t = m_time;

  if (m_soundRead < SOUND_SAMPLES && t >= m_frameStart + m_soundRead * CYCLES_PER_LINE)
    readSoundBuffer();

  if (t >= m_nextVBL) {
    m_nextVBL += CYCLES_PER_FRAME;
    VIASetIFR(IFR_CA1);
  }

  if (t >= m_nextSecond) {
    m_nextSecond += CPU_CLOCK;
    m_RTC.tickSecond();
    VIASetIFR(IFR_CA2);
  }

  if (t >= m_T1Next) {
    VIASetIFR(IFR_T1);
    if (m_ACR & 0x40) {
      uint64_t period = ((uint64_t) m_T1Latch + 2) * 10;
      while (m_T1Next <= t) {
        setT1Output(!m_T1Output, m_T1Next);
        m_T1Next += period;
      }
    } else {
      setT1Output(true, m_T1Next);
      m_T1Next = NEVER;
    }
  }

  if (t >= m_T2Next) {
    m_T2Next = NEVER;
    VIASetIFR(IFR_T2);
  }

  // keyboard: command shifted out, response shifted in
  if (m_keyboard.commandDone(t))
    VIASetIFR(IFR_SR);
  int response = m_keyboard.response(t, ((m_ACR >> 2) & 7) == 3);
  if (response >= 0) {
    m_SR = response;
    VIASetIFR(IFR_SR);
  }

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
    return m_IWM.access(address >> 9, false, 0, now());
  if (address >= 0x800000 && address < 0xa00000)
    return m_SCC.read((address & 2) ? 0 : 1, address & 4);
  if (address >= 0x580000 && address < 0x600000 && isPlus())
    return SCSIRead((address >> 4) & 7);
  return 0;
}


void Machine::writeIO(uint32_t address, uint8_t value)
{
  if (address >= 0xe80000 && address < 0xf00000)
    VIAWrite((address >> 9) & 15, value);
  else if (address >= 0xc00000 && address < 0xe00000)
    m_IWM.access(address >> 9, true, value, now());
  else if (address >= 0xa00000 && address < 0xc00000) {
    m_SCC.write((address & 2) ? 0 : 1, address & 4, value);
    updateIPL();
  }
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
  updateSound(now());
  m_T1Output = true;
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
  in = (in & ~1) | (m_RTC.dataOut() & 1);
  return (m_ORB & m_DDRB) | (in & ~m_DDRB);
}


void Machine::VIAPortsChanged()
{
  uint8_t pa = (m_ORA & m_DDRA) | (~m_DDRA);
  uint8_t pb = (m_ORB & m_DDRB) | (~m_DDRB);

  bool overlay = pa & 0x10;
  m_mainScreen   = pa & 0x40;
  m_mainSound    = pa & 0x08;
  m_IWM.setHeadSelect(pa & 0x20);
  uint8_t volume    = pa & 7;
  bool soundEnabled = !(pb & 0x80);
  if (volume != m_volume || soundEnabled != m_soundEnabled) {
    updateSound(now());
    m_volume       = volume;
    m_soundEnabled = soundEnabled;
  }

  if (overlay != m_overlay) {
    m_overlay = overlay;
    updateMemoryMap();
  }

  m_RTC.setLines(pb, m_DDRB);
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
      setT1Output(false, m_T1Base);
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
        m_keyboard.shiftOut(value, now());
      }
      break;
    case 0xb:
      // the keyboard clocks a byte in only after the shift register has been in input mode for a while (the ROM
      // switches to input mode and then reads SR to clear it)
      if (((value >> 2) & 7) == 3 && ((m_ACR >> 2) & 7) != 3)
        m_keyboard.inputMode(now());
      if ((value ^ m_ACR) & 0x80)
        updateSound(now());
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
  // X1 and Y1 are DCD of the SCC channels A and B, X2 and Y2 are read from the VIA
  if (m_mouseDX && !m_SCC.externalPending(0)) {
    int dir = m_mouseDX > 0 ? 1 : -1;
    bool x1 = !m_SCC.DCD(0);
    m_mouseX2 = (dir > 0) ? !x1 : x1;
    m_mouseDX -= dir;
    m_SCC.setDCD(0, x1);
  }
  if (m_mouseDY && !m_SCC.externalPending(1)) {
    int dir = m_mouseDY > 0 ? 1 : -1;
    bool y1 = !m_SCC.DCD(1);
    m_mouseY2 = (dir > 0) ? y1 : !y1;
    m_mouseDY -= dir;
    m_SCC.setDCD(1, y1);
  }
  updateIPL();
  m_nextMouseStep = m_time + 400;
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
// sound
//
// For each scan line the hardware reads one word of the sound buffer (word N at line N of the frame): its upper byte is
// the sample. The Sound Driver of the ROM rewrites the buffer behind the beam: from the vertical blanking it writes the
// words 70..369, then 0..69 of the next frame just after they were played (word 69 at line 72). So the buffer must be
// read along the frame, a few lines at a time.
//
// PB7 of the VIA switches the sound on and off. It can be driven by timer 1 (ACR bit 7), which toggles it at every
// timeout: this is the square wave generator, the buffer has a constant value (the amplitude).


// reads the next SOUND_LINES words, called at the first of their scan lines
void Machine::readSoundBuffer()
{
  int base = m_ramSize - (m_mainSound ? 0x300 : 0x5f00);
  for (int i = 0; i < SOUND_LINES; ++i, ++m_soundRead)
    m_soundBuf[m_soundRead] = m_ram[base + m_soundRead * 2];
}


// PB7 output of timer 1
void Machine::setT1Output(bool value, uint64_t time)
{
  if (value != m_T1Output) {
    if (m_ACR & 0x80)
      updateSound(time);
    m_T1Output = value;
  }
}


// generates the sound up to the specified time, with the current volume and state of PB7: to call before they change.
// The samples (signed) replace the values of the sound buffer in m_soundBuf
void Machine::updateSound(uint64_t time)
{
  if (time <= m_frameStart)
    return;
  int end = time - m_frameStart < CYCLES_PER_FRAME ? (int)(time - m_frameStart) : CYCLES_PER_FRAME;
  bool square = m_ACR & 0x80;
  int  level  = (square ? !m_T1Output : m_soundEnabled) ? m_volume : 0;
  while (m_soundPos < end) {
    int line    = m_soundPos / CYCLES_PER_LINE;
    int lineEnd = (line + 1) * CYCLES_PER_LINE;
    int pos     = lineEnd < end ? lineEnd : end;
    m_soundAcc += (pos - m_soundPos) * level;
    m_soundPos  = pos;
    if (pos == lineEnd) {
      while (line >= m_soundRead)
        readSoundBuffer();
      int value = m_soundBuf[line];
      if (square)
        value = value * m_soundAcc / (CYCLES_PER_LINE * 7) - value * m_volume / 14;   // centered around zero
      else
        value = (value - 128) * m_soundAcc / (CYCLES_PER_LINE * 7);
      m_soundBuf[line] = (uint8_t)(int8_t)(value > 127 ? 127 : value);
      m_soundAcc = 0;
    }
  }
}



void Machine::dumpState()
{
  printf("VIA IFR=%02X IER=%02X ACR=%02X PCR=%02X ORA=%02X DDRA=%02X ORB=%02X DDRB=%02X\n", m_IFR, m_IER, m_ACR, m_PCR, m_ORA, m_DDRA, m_ORB, m_DDRB);
  m_SCC.dumpState();
  printf("mouse dx=%d dy=%d\n", m_mouseDX, m_mouseDY);
}


} // namespace mac
