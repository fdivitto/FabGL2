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

#include "machine.h"


namespace st {


static const uint8_t DIVIDERS[8] = { 0, 4, 10, 16, 50, 64, 100, 200 };

constexpr int CAPTURE_LINES   = 10;       // lines of the picture copied at a time
constexpr int ACIA_BYTE_TIME  = CPU_CLOCK / 781;    // 7812.5 baud, 10 bits
constexpr int IKBD_RESET_TIME = CPU_CLOCK / 20;
constexpr int FDC_SEEK_TIME   = CPU_CLOCK / 333;    // 3 ms
constexpr int FDC_SECTOR_TIME = CPU_CLOCK / 500;    // 2 ms (about 20 on a real drive)
constexpr int FDC_MOTOR_TIME  = CPU_CLOCK * 2;

// WD1772 status
constexpr uint8_t FDC_MOTOR = 0x80, FDC_WPROT = 0x40, FDC_SPINUP = 0x20, FDC_RNF = 0x10, FDC_TRACK0 = 0x04, FDC_BUSY = 0x01;


static void put32(uint8_t * p, uint32_t v)   { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }



Machine::Machine()
  : m_rom(nullptr),
    m_romSize(0),
    m_ram(nullptr),
    m_ramSize(0),
    m_mono(false),
    m_running(false),
    m_speed(NORMAL_SPEED),
    m_remainder(0),
    m_idle(false),
    m_frame(nullptr),
    m_MIDIContext(nullptr),
    m_MIDICallback(nullptr),
    m_soundCallback(nullptr),
    m_soundContext(nullptr)
{
  memset(m_drive, 0, sizeof(m_drive));
  memset(m_clock, 0, sizeof(m_clock));
  m_clock[0] = 26; m_clock[1] = 1; m_clock[2] = 1;
  m_CPU.setCallbacks(this, readByte, readWord, writeByte, writeWord, resetInstruction);
  m_CPU.setExceptionCallback(exceptionCallback);
}


Machine::~Machine()
{
  for (int i = 0; i < DRIVES; ++i)
    ejectDisk(i);
}


// header of the operating system: branch, version, address of the reset code, address of the ROM
Machine::ROMCheck Machine::checkROM(uint8_t const * header, int size, int * version)
{
  uint32_t base = header[8] << 24 | header[9] << 16 | header[10] << 8 | header[11];
  *version      = header[2] << 8 | header[3];
  if (header[0] != 0x60)
    return ROMCheck::NotValid;
  // TOS 1.06, 1.62 and 2.05 are the ones of the STE, 3.x of the TT, 4.x of the Falcon
  if (*version == 0x0106 || *version == 0x0162 || *version == 0x0205 || *version >= 0x0300)
    return ROMCheck::NotForST;
  if ((size == 192 * 1024 && base == 0xfc0000) || (size == 256 * 1024 && base == 0xe00000))
    return ROMCheck::OK;
  return ROMCheck::NotValid;
}


void Machine::reset()
{
  for (int i = 0; i < 256; ++i)
    m_CPU.setPage(i, nullptr, nullptr);
  for (int i = 0; i < m_ramSize >> 16; ++i)
    m_CPU.setPage(i, m_ram + (i << 16), m_ram + (i << 16));
  for (int i = 0; i < m_romSize >> 16; ++i)
    m_CPU.setPage((m_romSize == 256 * 1024 ? 0xe0 : 0xfc) + i, (uint8_t *) m_rom + (i << 16), nullptr);

  memset(m_ram, 0, m_ramSize);
  // the first 8 bytes of the address space are the ones of the ROM
  memcpy(m_ram, m_rom, 8);
  // memory size already found, as after a reset: the operating system skips its test, which needs the emulation of
  // the bank configurations of the MMU
  uint8_t memctrl = m_ramSize > 0x200000 ? 0x0a : (m_ramSize > 0x100000 ? 0x08 : (m_ramSize > 0x80000 ? 0x05 : 0x04));
  put32(m_ram + 0x420, 0x752019f3);
  put32(m_ram + 0x43a, 0x237698aa);
  put32(m_ram + 0x51a, 0x5555aaaa);
  put32(m_ram + 0x42e, m_ramSize);
  put32(m_ram + 0x436, m_ramSize - 0x8000);    // end of the memory of the programs, screen
  put32(m_ram + 0x44e, m_ramSize - 0x8000);
  // time since power on, more than 80 seconds (200 Hz): TOS 2.06 shows its logo and waits for the hard disk before
  put32(m_ram + 0x4ba, 0x4000);
  m_ram[0x424] = memctrl;
  m_memConf    = memctrl;

  m_time       = 0;
  m_remainder  = 0;
  m_frames     = 0;
  m_busErrors  = 0;
  m_slices     = 0;
  m_videoBase  = 0;
  m_resolution = m_mono ? 2 : 0;
  m_sync       = 0;
  m_VBLPending = m_HBLPending = false;
  memset(m_palette, 0, sizeof(m_palette));

  m_CPUStart = m_CPU.cycles();
  m_YM.setModel(fabgl::AY38910::Model::YM2149);
  m_YM.setClock(CPU_CLOCK / 4, SAMPLE_RATE);
  m_soundStart    = 0;
  m_soundFraction = 0;
  m_sampleCount   = 0;
  m_DCIn = m_DCOut = 0;
  resetDevices();
  // EmuTOS has a driver of the hard disks, the original TOS hasn't
  bool emuTOS = memcmp(m_rom + 0x2c, "ETOS", 4) == 0;
  m_hardDisks.reset(m_ram, m_ramSize, !emuTOS);
  if (emuTOS && m_hardDisks.present(0))
    m_ram[0x447] = 2;           // boot from C: (as after a reset, EmuTOS keeps the drive of the previous boot)
  startFrame();
  m_CPU.setIPL(0);
  m_CPU.reset();
}


// RESET instruction and power on
void Machine::resetDevices()
{
  // MFP. GPIP inputs: bit 7 = 0 with a monochrome monitor, 5 = FDC interrupt, 4 = ACIA interrupt (active low)
  m_GPIP = m_mono ? 0x7f : 0xff;
  m_AER  = m_DDR = m_VR = 0;
  m_IER  = m_IPR = m_ISR = m_IMR = 0;
  for (auto & t : m_timer) {
    memset(&t, 0, sizeof(t));
    t.next = NEVER;
  }
  memset(m_MFPOther, 0, sizeof(m_MFPOther));

  m_ACIAControl = 0;
  m_ACIAData    = 0;
  m_ACIAFull    = false;
  m_ACIANext    = NEVER;
  m_MIDIControl = 0;
  m_MIDIData    = 0;
  m_MIDIFull    = false;
  m_MIDINext    = NEVER;
  m_MIDILast    = 0;
  m_MIDITxFull  = false;
  m_MIDITxEnd   = 0;
  m_MIDIHead    = m_MIDITail = 0;
  m_queueHead   = m_queueTail = 0;
  m_commandLen  = 0;
  m_mouseEnabled = true;
  m_mouseYUp    = false;
  m_mouseDX     = m_mouseDY = 0;
  m_mouseButtons = m_mouseSent = 0;
  m_joystickMode = Joystick::Events;
  m_joystickSent[0] = m_joystickSent[1] = 0;
  m_monitorFrames = 1;

  renderSound(now());
  m_YM.reset();
  memset(m_PSGReg, 0, sizeof(m_PSGReg));
  m_PSGReg[14]  = 7;
  m_PSGSelected = 0;

  m_DMAMode     = 0;
  m_DMAAddress  = 0;
  m_DMACount    = 0;
  m_FDCTrack    = m_FDCSector = m_FDCData = 0;
  m_FDCState    = m_FDCNextState = 0;
  m_FDCTypeI    = true;
  m_FDCBusy     = false;
  m_FDCStep     = 1;
  m_FDCNext     = NEVER;
  m_FDCMotorOff = 0;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// timing


int Machine::runFrame()
{
  uint64_t start = m_time;
  uint32_t frame = m_frames;
  m_idle = false;
  while (m_frames == frame) {
    int64_t cycles = nextEvent() - m_time;
    if (cycles > 0) {
      m_CPUStart = m_CPU.cycles();
      m_running  = true;
      m_CPU.run((int)((cycles * m_speed - m_remainder + NORMAL_SPEED - 1) / NORMAL_SPEED));
      m_running  = false;
      m_idle    |= m_CPU.stopped();
      uint32_t time = elapsed();
      m_time     += time / m_speed;
      m_remainder = time % m_speed;
      m_CPUStart  = m_CPU.cycles();
      ++m_slices;
    }
    processEvents();
  }

  sendInput();
  return (int)(m_time - start);
}


uint64_t Machine::nextEvent()
{
  uint64_t t = m_frameEnd;

  // only the timers that can interrupt: the others (ie timer D, baud rate of the serial port) are updated when read
  static const uint8_t CHANNEL[4] = { MFP_TIMERA, MFP_TIMERB, MFP_TIMERC, MFP_TIMERD };
  for (int i = 0; i < 4; ++i)
    if (m_timer[i].next != NEVER && (m_IER & m_IMR & (1 << CHANNEL[i]))) {
      uint64_t tt = (m_timer[i].next + 255) >> 8;
      if (tt < t)
        t = tt;
    }
  if (m_ACIANext < t)
    t = m_ACIANext;
  if (m_MIDINext < t)
    t = m_MIDINext;
  if (m_MIDITxFull && m_MIDITxEnd < t)
    t = m_MIDITxEnd;
  if (m_FDCNext < t)
    t = m_FDCNext;

  // picture
  if (m_captured < m_displayLines) {
    int line = m_captured + CAPTURE_LINES;
    if (line > m_displayLines)
      line = m_displayLines;
    uint64_t tt = m_frameStart + (m_firstLine + line - 1) * m_cyclesPerLine + m_displayEnd;
    if (tt < t)
      t = tt;
  }

  // timer B counts the lines of the picture
  if (m_timer[1].control == 8 && m_nextTimerBLine < m_displayLines) {
    uint64_t tt = m_frameStart + (m_firstLine + m_nextTimerBLine) * m_cyclesPerLine + m_displayEnd;
    if (tt < t)
      t = tt;
  }

  // the horizontal blank interrupt is normally masked: the lines count only for the programs that enable it
  if (((m_CPU.SR() >> 8) & 7) < 2) {
    uint64_t tt = m_frameStart + (m_lastLine + 1) * m_cyclesPerLine;
    if (tt < t)
      t = tt;
  }
  return t;
}


void Machine::processEvents()
{
  uint64_t time = m_time;

  updateTimers(time);

  if (time >= m_ACIANext) {
    m_ACIANext = NEVER;
    if (!m_ACIAFull && m_queueTail != m_queueHead) {
      m_ACIAData  = m_queue[m_queueTail];
      m_queueTail = (m_queueTail + 1) & 127;
      m_ACIAFull  = true;
      updateACIA();
    }
  }

  if (m_MIDITxFull && time >= m_MIDITxEnd) {
    m_MIDITxFull = false;
    MIDISend(m_MIDITxData, m_MIDITxEnd);
    updateMIDI();
  }

  if (time >= m_MIDINext) {
    m_MIDINext = NEVER;
    if (!m_MIDIFull && m_MIDITail != m_MIDIHead) {
      m_MIDIData = m_MIDIQueue[m_MIDITail].value;
      m_MIDITail = (m_MIDITail + 1) & 127;
      m_MIDIFull = true;
      m_MIDILast = time;
    }
    updateMIDI();
  }

  if (time >= m_FDCNext) {
    m_FDCNext  = NEVER;
    m_FDCBusy  = false;
    m_FDCState = m_FDCNextState;
    setGPIP(5, false);
  }

  int offset = (int)(time - m_frameStart);

  // lines of the picture that are finished
  int ended = offset < m_displayEnd ? 0 : (offset - m_displayEnd) / m_cyclesPerLine + 1 - m_firstLine;
  if (ended > m_displayLines)
    ended = m_displayLines;
  if (ended >= m_captured + CAPTURE_LINES || ended == m_displayLines)
    capture(ended);
  for (; m_nextTimerBLine < ended; ++m_nextTimerBLine)
    if (m_timer[1].control == 8)
      timerEvent(m_timer[1], MFP_TIMERB);

  int line = offset / m_cyclesPerLine;
  if (line > m_lastLine) {
    m_lastLine   = line;
    m_HBLPending = true;
  }

  if (time >= m_frameEnd) {
    flushSound();
    m_VBLPending = true;
    ++m_frames;
    startFrame();
  }

  updateIPL();
}


void Machine::updateIPL()
{
  m_CPU.setIPL(MFPPending() >= 0 ? 6 : (m_VBLPending ? 4 : (m_HBLPending ? 2 : 0)));
}


bool Machine::exceptionCallback(void * context, int vector)
{
  auto m = (Machine *) context;
  switch (vector) {
    case 11:
      return m->m_hardDisks.handleTrap(&m->m_CPU);
    case 24 + 6:
    {
      int channel = m->MFPPending();
      if (channel < 0) {
        m->m_CPU.interrupt(6, 24);     // spurious interrupt
        return true;
      }
      m->m_IPR &= ~(1 << channel);
      if (m->m_VR & 8)
        m->m_ISR |= 1 << channel;
      m->updateIPL();
      m->m_CPU.interrupt(6, (m->m_VR & 0xf0) | channel);
      return true;
    }
    case 24 + 4:
      m->m_VBLPending = false;
      m->updateIPL();
      break;
    case 24 + 2:
      m->m_HBLPending = false;
      m->updateIPL();
      break;
  }
  return false;
}


void Machine::resetInstruction(void * context)
{
  auto m = (Machine *) context;
  m->resetDevices();
  m->updateIPL();
  m->m_CPU.endRun();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// video


void Machine::startFrame()
{
  m_frameStart = m_frames ? m_frameEnd : m_time;
  int lines;
  if (m_mono) {
    m_cyclesPerLine = 224;
    lines           = 501;
    m_firstLine     = 34;
    m_displayLines  = 400;
    m_displayStart  = 4;
    m_displayEnd    = 164;
  } else {
    bool PAL        = m_sync & 2;
    m_cyclesPerLine = PAL ? 512 : 508;
    lines           = PAL ? 313 : 263;
    m_firstLine     = PAL ? 63 : 34;
    m_displayLines  = 200;
    m_displayStart  = PAL ? 56 : 52;
    m_displayEnd    = PAL ? 376 : 372;
  }
  m_frameEnd       = m_frameStart + m_cyclesPerLine * lines;
  m_frameBase      = m_videoBase;
  m_captured       = 0;
  m_lastLine       = 0;
  m_nextTimerBLine = 0;
}


// copies the lines of the picture before endLine
void Machine::capture(int endLine)
{
  if (endLine > m_displayLines)
    endLine = m_displayLines;
  if (endLine <= m_captured)
    return;
  if (m_frame) {
    int size    = m_mono ? 80 : 160;
    int dest    = m_captured * size;
    int bytes   = (endLine - m_captured) * size;
    uint32_t src = m_frameBase + dest;
    if (src + bytes <= (uint32_t) m_ramSize)
      memcpy(m_frame->data + dest, m_ram + src, bytes);
    for (int i = m_captured; i < endLine; ++i) {
      int row = m_mono ? i / 2 : i;
      memcpy(m_frame->palette[row], m_palette, sizeof(m_palette));
      m_frame->resolution[row] = m_mono ? 2 : (m_resolution & 1);
    }
  }
  m_captured = endLine;
}


// before a change of the palette or of the resolution: the lines already started keep the old values
void Machine::captureNow()
{
  int offset = (int)(now() - m_frameStart) - m_displayStart;
  if (offset >= 0)
    capture(offset / m_cyclesPerLine + 1 - m_firstLine);
}


uint32_t Machine::videoCounter()
{
  int offset = (int)(now() - m_frameStart);
  int line   = offset / m_cyclesPerLine - m_firstLine;
  int bytes  = m_mono ? 80 : 160;
  if (line < 0)
    return m_frameBase;
  if (line >= m_displayLines)
    return m_frameBase + 32000;
  int x = (offset % m_cyclesPerLine - m_displayStart) / 2;
  if (x < 0)
    x = 0;
  if (x > bytes)
    x = bytes;
  return m_frameBase + line * bytes + (x & ~1);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// MFP 68901


void Machine::MFPRaise(int channel)
{
  if (m_IER & (1 << channel))
    m_IPR |= 1 << channel;
}


// channel that interrupts the CPU, -1 = none
int Machine::MFPPending()
{
  uint32_t pending = m_IPR & m_IMR;
  if (!pending)
    return -1;
  int channel = 31 - __builtin_clz(pending);
  if (m_ISR >> channel)
    return -1;    // the same or a higher channel is in service
  return channel;
}


void Machine::setGPIP(int bit, bool value)
{
  static const uint8_t CHANNEL[8] = { 0, 1, 2, 3, MFP_ACIA, MFP_FDC, 14, MFP_MONO };
  bool old = (m_GPIP >> bit) & 1;
  if (old == value)
    return;
  m_GPIP ^= 1 << bit;
  if (value == (bool)((m_AER >> bit) & 1))
    MFPRaise(CHANNEL[bit]);
}


void Machine::timerStart(Timer & timer, uint8_t control)
{
  if (control > 8)
    control &= 7;     // pulse width mode: like the delay mode
  if (control == timer.control)
    return;
  uint8_t count = timerRead(timer);
  timer.control = control;
  timer.count   = count;
  timer.next    = NEVER;
  if (control > 0 && control < 8) {
    uint64_t tick = (uint64_t) DIVIDERS[control] * CPU_CLOCK * 256;
    timer.period  = tick * (timer.data ? timer.data : 256) / MFP_CLOCK;
    timer.next    = (now() << 8) + tick * (count ? count : 256) / MFP_CLOCK;
  }
}


uint8_t Machine::timerRead(Timer & timer)
{
  if (timer.next == NEVER)
    return timer.count;
  updateTimers(now());
  uint64_t time = now() << 8;
  uint32_t left = (uint32_t)(timer.next - time);
  uint32_t tick = (uint32_t)((uint64_t) DIVIDERS[timer.control] * CPU_CLOCK * 256 / MFP_CLOCK);
  return left / tick + 1;
}


void Machine::timerWrite(Timer & timer, uint8_t value)
{
  timer.data = value;
  if (timer.control == 0)
    timer.count = value;
  else if (timer.control < 8)
    timer.period = (uint64_t) DIVIDERS[timer.control] * CPU_CLOCK * 256 * (value ? value : 256) / MFP_CLOCK;   // from the next timeout
}


void Machine::timerCheck(Timer & timer, int channel, uint64_t time)
{
  if (timer.next == NEVER || (time << 8) < timer.next)
    return;
  MFPRaise(channel);
  timer.next += timer.period;
  if ((time << 8) >= timer.next)
    timer.next += (((time << 8) - timer.next) / timer.period + 1) * timer.period;
}


void Machine::updateTimers(uint64_t time)
{
  timerCheck(m_timer[0], MFP_TIMERA, time);
  timerCheck(m_timer[1], MFP_TIMERB, time);
  timerCheck(m_timer[2], MFP_TIMERC, time);
  timerCheck(m_timer[3], MFP_TIMERD, time);
}


void Machine::timerEvent(Timer & timer, int channel)
{
  if (--timer.count == 0) {
    timer.count = timer.data;
    MFPRaise(channel);
  }
}


uint8_t Machine::MFPRead(int reg)
{
  if (reg == 5 || reg == 6)
    updateTimers(now());
  switch (reg) {
    case 0:  return m_GPIP;
    case 1:  return m_AER;
    case 2:  return m_DDR;
    case 3:  return m_IER >> 8;
    case 4:  return m_IER;
    case 5:  return m_IPR >> 8;
    case 6:  return m_IPR;
    case 7:  return m_ISR >> 8;
    case 8:  return m_ISR;
    case 9:  return m_IMR >> 8;
    case 10: return m_IMR;
    case 11: return m_VR;
    case 12: return m_timer[0].control;
    case 13: return m_timer[1].control;
    case 14: return (m_timer[2].control << 4) | m_timer[3].control;
    case 15: case 16: case 17: case 18:
      return timerRead(m_timer[reg - 15]);
    case 22: return 0x80;     // TSR: transmitter buffer empty
    default: return reg < 24 ? m_MFPOther[reg - 16] : 0xff;
  }
}


void Machine::MFPWrite(int reg, uint8_t value)
{
  updateTimers(now());
  switch (reg) {
    case 0:  break;
    case 1:  m_AER = value; break;
    case 2:  m_DDR = value; break;
    case 3:  m_IER = (m_IER & 0x00ff) | (value << 8); m_IPR &= m_IER; break;
    case 4:  m_IER = (m_IER & 0xff00) | value;        m_IPR &= m_IER; break;
    case 5:  m_IPR &= (value << 8) | 0xff; break;
    case 6:  m_IPR &= value | 0xff00; break;
    case 7:  m_ISR &= (value << 8) | 0xff; break;
    case 8:  m_ISR &= value | 0xff00; break;
    case 9:  m_IMR = (m_IMR & 0x00ff) | (value << 8); break;
    case 10: m_IMR = (m_IMR & 0xff00) | value; break;
    case 11: m_VR  = value; if (!(value & 8)) m_ISR = 0; break;
    case 12: timerStart(m_timer[0], value & 15); break;
    case 13: timerStart(m_timer[1], value & 15); break;
    case 14: timerStart(m_timer[2], (value >> 4) & 7); timerStart(m_timer[3], value & 7); break;
    case 15: case 16: case 17: case 18:
      timerWrite(m_timer[reg - 15], value);
      break;
    default:
      if (reg < 24)
        m_MFPOther[reg - 16] = value;
      break;
  }
  updateIPL();
  m_CPU.endRun();     // the next event may have changed
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// keyboard: ACIA and IKBD


// keyboard and MIDI share the interrupt
void Machine::updateACIAInterrupt()
{
  setGPIP(4, !((m_ACIAFull && (m_ACIAControl & 0x80)) || MIDIInterrupt()));
}


void Machine::updateACIA()
{
  updateACIAInterrupt();
  if (!m_ACIAFull && m_queueTail != m_queueHead && m_ACIANext == NEVER)
    m_ACIANext = now() + ACIA_BYTE_TIME;
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// MIDI: the second ACIA, 31250 baud


// duration of a byte: 10 bits, clock 500 kHz divided by 1, 16 or 64
int Machine::MIDIByteTime()
{
  constexpr int TIME = CPU_CLOCK / 50000;
  switch (m_MIDIControl & 3) {
    case 0:  return TIME;
    case 2:  return TIME * 64;
    default: return TIME * 16;
  }
}


bool Machine::MIDIInterrupt()
{
  return (m_MIDIFull && (m_MIDIControl & 0x80)) || (!m_MIDITxFull && (m_MIDIControl & 0x60) == 0x20);
}


void Machine::updateMIDI()
{
  updateACIAInterrupt();
  if (!m_MIDIFull && m_MIDITail != m_MIDIHead && m_MIDINext == NEVER) {
    m_MIDINext = m_MIDIQueue[m_MIDITail].time;
    if (m_MIDINext < m_MIDILast + MIDIByteTime())
      m_MIDINext = m_MIDILast + MIDIByteTime();
  }
}


bool Machine::MIDIReceive(uint8_t value, uint32_t delay)
{
  int next = (m_MIDIHead + 1) & 127;
  if (next == m_MIDITail)
    return false;
  m_MIDIQueue[m_MIDIHead].value = value;
  m_MIDIQueue[m_MIDIHead].time  = now() + delay;
  m_MIDIHead = next;
  updateMIDI();
  return true;
}


// a byte starts on the line
void Machine::MIDISend(uint8_t value, uint64_t time)
{
  m_MIDITxEnd = time + MIDIByteTime();
  if (m_MIDICallback)
    m_MIDICallback(m_MIDIContext, value, time);
}


void Machine::MIDIWrite(uint8_t value)
{
  uint64_t time = now();
  if (!m_MIDITxFull && time >= m_MIDITxEnd)
    MIDISend(value, time);
  else {
    m_MIDITxData = value;
    m_MIDITxFull = true;
  }
  updateMIDI();
}


void Machine::IKBDSend(uint8_t value)
{
  int next = (m_queueHead + 1) & 127;
  if (next == m_queueTail)
    return;
  m_queue[m_queueHead] = value;
  m_queueHead = next;
  updateACIA();
}


void Machine::keyEvent(uint8_t scancode, bool down)
{
  IKBDSend(scancode | (down ? 0 : 0x80));
}


void Machine::mouseEvent(int dx, int dy, int buttons)
{
  m_mouseDX     += dx;
  m_mouseDY     += dy;
  m_mouseButtons = buttons;
}


// joysticks and mouse share the buttons: with the mouse on, the fire button of the port 1 is the right button of the
// mouse; with the mouse off the buttons of the mouse are the fire buttons
void Machine::joystickState(uint8_t * port0, uint8_t * port1, uint8_t * mouseButtons)
{
  *port0        = m_joystick[0];
  *port1        = m_joystick[1];
  *mouseButtons = m_mouseButtons;
  if (m_mouseEnabled) {
    if (*port1 & JOY_FIRE)
      *mouseButtons |= 2;
    *port1 &= ~JOY_FIRE;
    *port0  = 0;            // the mouse is there
  } else {
    if (*mouseButtons & 1)
      *port0 |= JOY_FIRE;
    if (*mouseButtons & 2)
      *port1 |= JOY_FIRE;
  }
}


// mouse and joysticks: called once per frame
void Machine::sendInput()
{
  if (((m_queueHead - m_queueTail) & 127) >= 6)
    return;
  uint8_t port[2], buttons;
  joystickState(&port[0], &port[1], &buttons);

  if (!m_mouseEnabled)
    m_mouseDX = m_mouseDY = 0;
  else if (m_mouseDX || m_mouseDY || buttons != m_mouseSent) {
    int dx = m_mouseDX < -127 ? -127 : (m_mouseDX > 127 ? 127 : m_mouseDX);
    int dy = m_mouseDY < -127 ? -127 : (m_mouseDY > 127 ? 127 : m_mouseDY);
    m_mouseDX  -= dx;
    m_mouseDY  -= dy;
    m_mouseSent = buttons;
    IKBDSend(0xf8 | ((buttons & 1) << 1) | ((buttons >> 1) & 1));
    IKBDSend(dx);
    IKBDSend(m_mouseYUp ? -dy : dy);
  }

  if (m_joystickMode == Joystick::Events) {
    for (int i = 0; i < 2; ++i)
      if (port[i] != m_joystickSent[i]) {
        m_joystickSent[i] = port[i];
        IKBDSend(0xfe + i);
        IKBDSend(port[i]);
      }
  } else if (m_joystickMode == Joystick::Monitor && m_frames % m_monitorFrames == 0) {
    IKBDSend((port[0] & JOY_FIRE ? 2 : 0) | (port[1] & JOY_FIRE ? 1 : 0));
    IKBDSend((port[0] & 15) << 4 | (port[1] & 15));
  }
}


void Machine::setClock(uint8_t const * values)
{
  memcpy(m_clock, values, 6);
}


void Machine::IKBDCommand(uint8_t value)
{
  if (m_commandLen < (int) sizeof(m_command))
    m_command[m_commandLen] = value;
  ++m_commandLen;

  int size = 1;
  switch (m_command[0]) {
    case 0x80: case 0x07: case 0x17: size = 2; break;
    case 0x0a: case 0x0b: case 0x0c: case 0x21: case 0x22: size = 3; break;
    case 0x09: size = 5; break;
    case 0x0e: size = 6; break;
    case 0x19: case 0x1b: size = 7; break;
    case 0x20: size = m_commandLen < 4 ? 4 : 4 + m_command[3]; break;
  }
  if (m_commandLen < size)
    return;
  m_commandLen = 0;

  switch (m_command[0]) {
    case 0x80:    // reset
      if (m_command[1] == 1) {
        m_queueHead    = m_queueTail = 0;
        m_mouseEnabled = true;
        m_mouseYUp     = false;
        m_joystickMode = Joystick::Events;
        IKBDSend(0xf1);
        m_ACIANext     = now() + IKBD_RESET_TIME;
      }
      break;
    case 0x08:    // relative mouse
      m_mouseEnabled = true;
      break;
    case 0x0f:
      m_mouseYUp = true;
      break;
    case 0x10:
      m_mouseYUp = false;
      break;
    case 0x12:    // mouse off
      m_mouseEnabled = false;
      break;
    case 0x14:    // joysticks: a packet when they change
      m_joystickMode = Joystick::Events;
      m_mouseEnabled = false;
      m_joystickSent[0] = m_joystickSent[1] = 0;
      break;
    case 0x15:    // joysticks: only when asked
    case 0x1a:    // joysticks off
      m_joystickMode = Joystick::Off;
      break;
    case 0x16:    // asks the state of the joysticks
    {
      uint8_t port0, port1, buttons;
      joystickState(&port0, &port1, &buttons);
      IKBDSend(0xfd);
      IKBDSend(port0);
      IKBDSend(port1);
      break;
    }
    case 0x17:    // joysticks: sent continuously, rate in 1/100 s
      m_joystickMode  = Joystick::Monitor;
      m_mouseEnabled  = false;
      m_monitorFrames = m_command[1] > 2 ? m_command[1] / 2 : 1;
      break;
    case 0x1b:    // clock (BCD)
      for (int i = 0; i < 6; ++i)
        m_clock[i] = (m_command[i + 1] >> 4) * 10 + (m_command[i + 1] & 15);
      break;
    case 0x1c:
      IKBDSend(0xfc);
      for (int i = 0; i < 6; ++i)
        IKBDSend(((m_clock[i] / 10) << 4) | (m_clock[i] % 10));
      break;
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// sound: rendered up to the time of each write to the registers, so the sampled sounds (volume changed by a timer) work


void Machine::renderSound(uint64_t time)
{
  constexpr uint32_t SAMPLES_PER_CYCLE = ((uint64_t) SAMPLE_RATE << 24) / CPU_CLOCK;
  int count = (((uint64_t)(uint32_t)(time - m_soundStart) * SAMPLES_PER_CYCLE + m_soundFraction) >> 24) - m_sampleCount;
  if (count > MAX_FRAME_SAMPLES - m_sampleCount)
    count = MAX_FRAME_SAMPLES - m_sampleCount;
  if (count > 0) {
    m_YM.render(m_samples + m_sampleCount, count);
    m_sampleCount += count;
  }
}


// end of a frame
void Machine::flushSound()
{
  renderSound(m_time);

  // DC blocker: the output of the chip is always positive
  for (int i = 0; i < m_sampleCount; ++i) {
    int32_t x = m_samples[i];
    m_DCOut = x - m_DCIn + ((m_DCOut * 32604) >> 15);
    m_DCIn  = x;
    m_samples[i] = m_DCOut > 32767 ? 32767 : (m_DCOut < -32767 ? -32767 : m_DCOut);
  }
  if (m_soundCallback)
    m_soundCallback(m_soundContext, m_samples, m_sampleCount);

  constexpr uint32_t SAMPLES_PER_CYCLE = ((uint64_t) SAMPLE_RATE << 24) / CPU_CLOCK;
  m_soundFraction = ((uint64_t)(uint32_t)(m_time - m_soundStart) * SAMPLES_PER_CYCLE + m_soundFraction) & 0xffffff;
  m_soundStart    = m_time;
  m_sampleCount   = 0;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// floppy disks: WD1772 and DMA. A sector is transferred at once, the interrupt comes later


bool Machine::insertDisk(int drive, char const * filename, bool writeProtected)
{
  ejectDisk(drive);
  auto & d = m_drive[drive];
  FILE * f = nullptr;
  if (!writeProtected)
    f = fopen(filename, "r+b");
  if (!f) {
    writeProtected = true;
    f = fopen(filename, "rb");
  }
  if (!f)
    return false;
  if (auto msa = MSAImage::open(f)) {
    d.file    = f;
    d.msa     = msa;
    d.sides   = msa->sides();
    d.sectors = msa->sectors();
    d.tracks  = msa->tracks();
    d.writeProtected = true;
    return true;
  }
  fseek(f, 0, SEEK_SET);
  uint8_t boot[512];
  bool ok = fread(boot, 1, 512, f) == 512;
  fseek(f, 0, SEEK_END);
  int total = ftell(f) / 512;
  // geometry from the boot sector, otherwise from the size
  int sectors = boot[0x18] | (boot[0x19] << 8);
  int sides   = boot[0x1a] | (boot[0x1b] << 8);
  if (sectors < 8 || sectors > 21 || sides < 1 || sides > 2 || total % (sectors * sides)) {
    sides   = total > 90 * 10 ? 2 : 1;
    sectors = 0;
    for (int s = 9; s <= 12 && !sectors; ++s)
      if (total % (s * sides) == 0 && total / (s * sides) >= 78 && total / (s * sides) <= 86)
        sectors = s;
  }
  if (!ok || !sectors) {
    fclose(f);
    return false;
  }
  d.file    = f;
  d.sides   = sides;
  d.sectors = sectors;
  d.tracks  = total / (sectors * sides);
  d.writeProtected = writeProtected;
  return true;
}


void Machine::ejectDisk(int drive)
{
  auto & d = m_drive[drive];
  if (d.file)
    fclose(d.file);
  d.file = nullptr;
  delete d.msa;
  d.msa  = nullptr;
}


// drive selected by the port A of the PSG. The second drive exists only with a disk
Machine::Drive * Machine::selectedDrive()
{
  if (!(m_PSGReg[14] & 2))
    return &m_drive[0];
  if (!(m_PSGReg[14] & 4) && m_drive[1].file)
    return &m_drive[1];
  return nullptr;
}


bool Machine::transferSectors(bool write)
{
  auto drive = selectedDrive();
  int  side  = (m_PSGReg[14] & 1) ? 0 : 1;
  if (!drive || !drive->file || side >= drive->sides || drive->track >= drive->tracks || drive->track != m_FDCTrack ||
      m_FDCSector < 1 || m_FDCSector > drive->sectors || !m_DMACount)
    return false;
  if (m_DMAAddress + 512 > (uint32_t) m_ramSize)
    return false;
  if (drive->msa) {
    if (write || !drive->msa->read(drive->track, side, m_FDCSector, m_ram + m_DMAAddress))
      return false;
    m_DMAAddress += 512;
    --m_DMACount;
    return true;
  }
  long pos = ((drive->track * drive->sides + side) * drive->sectors + m_FDCSector - 1) * 512L;
  if (fseek(drive->file, pos, SEEK_SET))
    return false;
  bool ok = write ? fwrite(m_ram + m_DMAAddress, 1, 512, drive->file) == 512
                  : fread(m_ram + m_DMAAddress, 1, 512, drive->file) == 512;
  if (write)
    fflush(drive->file);
  m_DMAAddress += 512;
  --m_DMACount;
  return ok;
}


uint8_t Machine::FDCStatus()
{
  uint8_t r = m_FDCState | (m_FDCBusy ? FDC_BUSY : 0);
  if (now() < m_FDCMotorOff)
    r |= FDC_MOTOR;
  if (m_FDCTypeI) {
    auto drive = selectedDrive();
    r |= FDC_SPINUP;
    if (drive) {
      if (drive->track == 0)
        r |= FDC_TRACK0;
      if (!drive->file || drive->writeProtected)
        r |= FDC_WPROT;
    }
  }
  return r;
}


void Machine::FDCCommand(uint8_t value)
{
  setGPIP(5, true);
  if ((value & 0xf0) == 0xd0) {     // force interrupt
    m_FDCBusy = false;
    m_FDCNext = NEVER;
    m_FDCTypeI = true;
    m_FDCState = 0;
    if (value & 8)
      setGPIP(5, false);
    return;
  }

  auto drive     = selectedDrive();
  int  delay     = FDC_SEEK_TIME;
  m_FDCBusy      = true;
  m_FDCState     = 0;
  m_FDCNextState = 0;
  m_FDCMotorOff  = now() + FDC_MOTOR_TIME;

  if (value < 0x80) {
    // restore, seek, step
    m_FDCTypeI = true;
    int steps = 0;
    switch (value >> 5) {
      case 0:
        if (value & 0x10) {
          steps      = m_FDCData - m_FDCTrack;
          m_FDCTrack = m_FDCData;
        } else {
          steps      = -100;
          m_FDCTrack = 0;
        }
        break;
      case 2:
        m_FDCStep = 1;
        steps     = 1;
        break;
      case 3:
        m_FDCStep = -1;
        steps     = -1;
        break;
      default:
        steps = m_FDCStep;
        break;
    }
    if ((value >> 5) && (value & 0x10))
      m_FDCTrack += steps;
    if (drive) {
      drive->track += steps;
      if (drive->track < 0)
        drive->track = 0;
      if (drive->track > 85)
        drive->track = 85;
    }
    if ((value & 4) && (!drive || !drive->file))
      m_FDCNextState = FDC_RNF;
  } else {
    m_FDCTypeI = false;
    bool write = false;
    switch (value >> 4) {
      case 0xa:
      case 0xb:
        write = true;
        [[fallthrough]];
      case 0x8:
      case 0x9:
        if (write && drive && drive->writeProtected) {
          m_FDCNextState = FDC_WPROT;
          break;
        }
        delay = 0;
        do {
          delay += FDC_SECTOR_TIME;
          if (!transferSectors(write)) {
            m_FDCNextState = FDC_RNF;
            break;
          }
          if (value & 0x10)
            ++m_FDCSector;
        } while ((value & 0x10) && m_DMACount);
        break;
      default:
        // read address, read track, write track: not emulated
        m_FDCNextState = FDC_RNF;
        break;
    }
  }
  m_FDCNext = now() + delay;
  m_CPU.endRun();
}


uint16_t Machine::FDCRead()
{
  if (m_DMAMode & 0x10)
    return m_DMACount;
  if (m_DMAMode & 0x08) {
    setGPIP(5, true);
    return m_hardDisks.status();
  }
  switch ((m_DMAMode >> 1) & 3) {
    case 0:
      setGPIP(5, true);
      return FDCStatus();
    case 1:  return m_FDCTrack;
    case 2:  return m_FDCSector;
    default: return m_FDCData;
  }
}


void Machine::FDCWrite(uint16_t value)
{
  if (m_DMAMode & 0x10) {
    m_DMACount = value;
    return;
  }
  if (m_DMAMode & 0x08) {
    // hard disks: every byte is confirmed by the interrupt, a disk that doesn't exist doesn't answer
    setGPIP(5, true);
    if (m_hardDisks.command(value, !(m_DMAMode & 2), &m_DMAAddress, &m_DMACount)) {
      setGPIP(5, false);
      m_CPU.endRun();
    }
    return;
  }
  switch ((m_DMAMode >> 1) & 3) {
    case 0: FDCCommand(value); break;
    case 1: m_FDCTrack  = value; break;
    case 2: m_FDCSector = value; break;
    case 3: m_FDCData   = value; break;
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// memory callbacks: I/O and addresses without memory


void Machine::busError(uint32_t address, bool read)
{
  ++m_busErrors;
  if (m_running)
    m_CPU.busError(address, read);
}


uint8_t Machine::readByte(void * context, uint32_t address)
{
  auto m = (Machine *) context;
  if (address >= 0xff8000)
    return m->readIO(address);
  // empty RAM banks and cartridge port
  if (address < 0x400000 || (address >= 0xfa0000 && address < 0xfc0000))
    return 0xff;
  m->busError(address, true);
  return 0xff;
}


uint16_t Machine::readWord(void * context, uint32_t address)
{
  auto m = (Machine *) context;
  if ((address & 0xfffffc) == 0xff8604) {
    if (address == 0xff8604)
      return m->FDCRead();
    return 1 | (m->m_DMACount ? 2 : 0);
  }
  uint8_t h = readByte(context, address);
  return (h << 8) | readByte(context, address + 1);
}


void Machine::writeByte(void * context, uint32_t address, uint8_t value)
{
  auto m = (Machine *) context;
  if (address >= 0xff8000)
    m->writeIO(address, value);
  else if (address >= 0x400000)
    m->busError(address, false);
}


void Machine::writeWord(void * context, uint32_t address, uint16_t value)
{
  auto m = (Machine *) context;
  if (address == 0xff8604)
    m->FDCWrite(value);
  else if (address == 0xff8606) {
    if ((value ^ m->m_DMAMode) & 0x100)
      m->m_DMACount = 0;
    m->m_DMAMode = value;
  } else if (address >= 0xff8240 && address < 0xff8260) {
    m->captureNow();
    m->m_palette[(address >> 1) & 15] = value & 0x777;
  } else {
    writeByte(context, address, value >> 8);
    writeByte(context, address + 1, value);
  }
}


uint8_t Machine::readIO(uint32_t address)
{
  int reg = address & 0xffff;
  switch (reg >> 8) {
    case 0x80:
      return reg == 0x8001 ? m_memConf : 0xff;
    case 0x82:
      if (reg >= 0x8240 && reg < 0x8260) {
        uint16_t v = m_palette[(reg >> 1) & 15];
        return reg & 1 ? v : v >> 8;
      }
      switch (reg) {
        case 0x8201: return m_videoBase >> 16;
        case 0x8203: return m_videoBase >> 8;
        case 0x8205: return videoCounter() >> 16;
        case 0x8207: return videoCounter() >> 8;
        case 0x8209: return videoCounter();
        case 0x820a: return m_sync;
        case 0x8260: return m_resolution;
      }
      if (reg < 0x8280)
        return 0xff;
      break;
    case 0x86:
      switch (reg) {
        case 0x8604: return 0xff;
        case 0x8605: return FDCRead();
        case 0x8606: return 0;
        case 0x8607: return 1 | (m_DMACount ? 2 : 0);
        case 0x8609: return m_DMAAddress >> 16;
        case 0x860b: return m_DMAAddress >> 8;
        case 0x860d: return m_DMAAddress;
      }
      if (reg < 0x8610)
        return 0xff;
      break;
    case 0x88:
      return (reg & 3) == 0 ? m_PSGReg[m_PSGSelected] : 0xff;
    case 0xfa:
      if (reg < 0xfa40)
        return reg & 1 ? MFPRead((reg - 0xfa01) >> 1) : 0xff;
      break;
    case 0xfc:
      switch (reg) {
        case 0xfc00:
          return 0x02 | (m_ACIAFull ? 1 : 0) | (m_ACIAFull && (m_ACIAControl & 0x80) ? 0x80 : 0);
        case 0xfc02:
        {
          uint8_t v = m_ACIAData;
          if (m_ACIAFull) {
            m_ACIAFull = false;
            updateACIA();
            updateIPL();
            m_CPU.endRun();
          }
          return v;
        }
        case 0xfc04:
          return (m_MIDIFull ? 0x01 : 0) | (m_MIDITxFull ? 0 : 0x02) | (MIDIInterrupt() ? 0x80 : 0);
        case 0xfc06:
        {
          uint8_t v = m_MIDIData;
          if (m_MIDIFull) {
            m_MIDIFull = false;
            updateMIDI();
            updateIPL();
            m_CPU.endRun();
          }
          return v;
        }
      }
      return 0xff;
  }
  busError(address, true);
  return 0xff;
}


void Machine::writeIO(uint32_t address, uint8_t value)
{
  int reg = address & 0xffff;
  switch (reg >> 8) {
    case 0x80:
      if (reg == 0x8001)
        m_memConf = value;
      return;
    case 0x82:
      if (reg >= 0x8240 && reg < 0x8260) {
        captureNow();
        // a byte write puts the value on both halves of the bus
        m_palette[(reg >> 1) & 15] = ((value << 8) | value) & 0x777;
        return;
      }
      switch (reg) {
        case 0x8201: m_videoBase = (m_videoBase & 0x00ff00) | ((value & 0x3f) << 16); break;
        case 0x8203: m_videoBase = (m_videoBase & 0xff0000) | (value << 8); break;
        case 0x820a: m_sync = value; break;
        case 0x8260:
          captureNow();
          m_resolution = value & 3;
          break;
      }
      if (reg < 0x8280)
        return;
      break;
    case 0x86:
      switch (reg) {
        case 0x8605: FDCWrite(value); break;
        case 0x8609: m_DMAAddress = (m_DMAAddress & 0x00ffff) | ((value & 0x3f) << 16); break;
        case 0x860b: m_DMAAddress = (m_DMAAddress & 0xff00ff) | (value << 8); break;
        case 0x860d: m_DMAAddress = (m_DMAAddress & 0xffff00) | (value & 0xfe); break;
      }
      if (reg < 0x8610)
        return;
      break;
    case 0x88:
      switch (reg & 3) {
        case 0: m_PSGSelected = value & 15; break;
        case 2:
          m_PSGReg[m_PSGSelected] = value;
          if (m_PSGSelected < 14) {
            renderSound(now());
            m_YM.write(m_PSGSelected, value);
          }
          break;
      }
      return;
    case 0xfa:
      if (reg < 0xfa40) {
        if (reg & 1)
          MFPWrite((reg - 0xfa01) >> 1, value);
        return;
      }
      break;
    case 0xfc:
      switch (reg) {
        case 0xfc00:
          if ((value & 3) == 3) {
            m_ACIAFull = false;
            value = 0;
          }
          m_ACIAControl = value;
          updateACIA();
          updateIPL();
          m_CPU.endRun();
          break;
        case 0xfc02:
          IKBDCommand(value);
          updateIPL();
          m_CPU.endRun();
          break;
        case 0xfc04:
          if ((value & 3) == 3) {
            m_MIDIFull   = false;
            m_MIDITxFull = false;
            value = 0;
          }
          m_MIDIControl = value;
          updateMIDI();
          updateIPL();
          m_CPU.endRun();
          break;
        case 0xfc06:
          MIDIWrite(value);
          updateIPL();
          m_CPU.endRun();
          break;
      }
      return;
  }
  busError(address, false);
}


} // namespace st
