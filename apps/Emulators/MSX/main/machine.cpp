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
#include <stdio.h>

#include "esp_heap_caps.h"

#include "fabglconf.h"

#include "machine.h"


using fabgl::Z80;


namespace msx {


// key click output level (the PSG channels reach fabgl::AY38910::ChannelMax each)
static constexpr int CLICK_LEVEL = 6000;

// BIOS entries of the cassette routines (trapped when a .CAS file is inserted)
static constexpr int BIOS_TAPION = 0x00e1;
static constexpr int BIOS_TAPIN  = 0x00e4;
static constexpr int BIOS_TAPIOF = 0x00e7;

// header that starts each block of a .CAS file (at a position multiple of 8)
static const uint8_t CASHeader[8] = { 0x1f, 0xa6, 0xde, 0xba, 0xcc, 0x13, 0x7d, 0x74 };


// an 8 KB page of unconnected memory (reads 0xff), in flash
struct EmptyPageData {
  uint8_t data[8192];
  constexpr EmptyPageData() : data() {
    for (auto & b : data)
      b = 0xff;
  }
};
static constexpr EmptyPageData EmptyPageStorage;
static uint8_t const * const EmptyPage = EmptyPageStorage.data;


char const * mapperName(Mapper mapper)
{
  static char const * names[] = { "Plain", "ASCII 8", "ASCII 16", "Konami", "Konami SCC" };
  return (int) mapper < (int) Mapper::COUNT ? names[(int) mapper] : "?";
}


Machine::Machine()
  : m_region(Region::Hz60),
    m_frameT(LINE_T * LINES_60HZ),
    m_halted(false),
    m_BIOS(nullptr),
    m_logo(nullptr),
    m_RAM(nullptr),
    m_cart(),
    m_slotSelect(0),
    m_portC(0),
    m_joy(),
    m_soundContext(nullptr),
    m_soundCallback(nullptr),
    m_tape(nullptr),
    m_tapePos(0),
    m_tapeSize(0)
{
  m_Z80.setCallbacks(this, readByte, writeByte, readWord, writeWord, readIO, writeIO);
  m_AY.setClock(CPU_CLOCK / 2, SAMPLE_RATE);
  m_samplePeriod = (uint32_t) (((uint64_t) CPU_CLOCK << 8) / SAMPLE_RATE);
}


Machine::~Machine()
{
  ejectTape();
  for (int i = 0; i < CARTRIDGE_SLOTS; ++i)
    ejectCartridge(i);
  freeMemory();
}


void Machine::freeMemory()
{
  heap_caps_free(m_RAM);
  m_RAM = nullptr;
  m_VDP.end();
}


bool Machine::begin(uint8_t const * bios, uint8_t const * logo, Region region)
{
  freeMemory();
  // the video RAM is read by the video interrupt: internal RAM. The main RAM: internal RAM when there is enough
  if (!m_VDP.begin())
    return false;
  constexpr uint32_t internal = MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL;
#if FABGL_HAS_VGA
  // ESP32: internal RAM only (the PSRAM of ESP32 < rev.3 needs the cache workaround for stores, disabled here)
  m_RAM = (uint8_t *) heap_caps_malloc(65536, internal);
#else
  // ESP32-S3: Bluetooth needs internal RAM
  if (heap_caps_get_largest_free_block(internal) > 65536 + 60000)
    m_RAM = (uint8_t *) heap_caps_malloc(65536, internal);
  if (!m_RAM)
    m_RAM = (uint8_t *) heap_caps_malloc(65536, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  if (!m_RAM)
    m_RAM = (uint8_t *) heap_caps_malloc(65536, internal);
#endif
  if (!m_RAM) {
    freeMemory();
    return false;
  }
  setBIOS(bios, logo, region);
  return true;
}


void Machine::setBIOS(uint8_t const * bios, uint8_t const * logo, Region region)
{
  m_BIOS   = bios;
  m_logo   = logo;
  m_region = region;
  m_frameT = LINE_T * (region == Region::Hz50 ? LINES_50HZ : LINES_60HZ);
  reset();
}


void Machine::reset()
{
  // RAM is not cleared on a real MSX: C-BIOS doesn't need it, a pattern helps programs that read it uninitialized
  if (m_RAM)
    memset(m_RAM, 0xff, 65536);
  m_VDP.reset();
  m_Z80.reset();
  m_AY.reset();

  m_t          = 0;
  m_frameCount = 0;
  m_halted     = false;
  m_slotSelect = 0;
  m_portC      = 0;
  for (int i = 0; i < CARTRIDGE_SLOTS; ++i) {
    auto & c = m_cart[i];
    switch (c.mapper) {
      case Mapper::ASCII16:
        c.bank[0] = 0; c.bank[1] = 1; c.bank[2] = 0; c.bank[3] = 1;
        break;
      case Mapper::ASCII8:
        c.bank[0] = c.bank[1] = c.bank[2] = c.bank[3] = 0;
        break;
      default:
        c.bank[0] = 0; c.bank[1] = 1; c.bank[2] = 2; c.bank[3] = 3;
        break;
    }
  }
  updatePages();
  releaseAllKeys();

  m_sampleCount = 0;
  m_AYRendered  = 0;
  m_sampleEnd   = m_samplePeriod;
  m_soundT      = 0;
  m_clickAcc    = 0;
  m_clickLevel  = 0;
  m_dcIn        = 0;
  m_dcOut       = 0;

  rewindTape();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// memory: slot 0 = BIOS (and the C-BIOS logo ROM), slots 1 and 2 = cartridges, slot 3 = 64 KB of RAM


void Machine::updatePages()
{
  for (int page = 0; page < 8; ++page) {
    int slot = (m_slotSelect >> ((page >> 1) * 2)) & 3;
    m_pageSlot[page] = slot;
    m_write[page] = nullptr;
    switch (slot) {
      case 0:
        if (page < 4 && m_BIOS)
          m_read[page] = m_BIOS + page * 8192;
        else if (page >= 4 && page < 6 && m_logo)
          m_read[page] = m_logo + (page - 4) * 8192;
        else
          m_read[page] = EmptyPage;
        break;
      case 1:
      case 2:
        cartridgePages(slot - 1, page, &m_read[page]);
        break;
      case 3:
        m_read[page]  = m_RAM + page * 8192;
        m_write[page] = m_RAM + page * 8192;
        break;
    }
  }
}


void Machine::cartridgePages(int slot, int page, uint8_t const * * read)
{
  auto const & c = m_cart[slot];
  *read = EmptyPage;
  if (c.size == 0)
    return;
  if (c.mapper == Mapper::Plain) {
    int offset = page * 8192 - c.base;
    if (offset >= 0 && offset < c.size)
      *read = c.ROM + offset;
  } else if (page >= 2 && page < 6) {
    int offset = (c.bank[page - 2] & c.bankMask) * 8192;
    if (offset < c.size)
      *read = c.ROM + offset;
  }
}


void Machine::cartridgeWrite(int slot, int addr, int value)
{
  auto & c = m_cart[slot];
  int bank = -1;
  switch (c.mapper) {
    case Mapper::Konami:
      if (addr >= 0x6000 && addr < 0xc000)
        bank = (addr - 0x4000) >> 13;
      break;
    case Mapper::KonamiSCC:
      if (addr >= 0x5000 && addr < 0xc000 && (addr & 0x1800) == 0x1000)
        bank = (addr - 0x4000) >> 13;
      break;
    case Mapper::ASCII8:
      if (addr >= 0x6000 && addr < 0x8000)
        bank = (addr >> 11) & 3;
      break;
    case Mapper::ASCII16:
      if (addr >= 0x6000 && addr < 0x6800) {
        c.bank[0] = value * 2;
        c.bank[1] = value * 2 + 1;
        updatePages();
      } else if (addr >= 0x7000 && addr < 0x7800) {
        c.bank[2] = value * 2;
        c.bank[3] = value * 2 + 1;
        updatePages();
      }
      return;
    default:
      return;
  }
  if (bank >= 0 && c.bank[bank] != value) {
    c.bank[bank] = value;
    updatePages();
  }
}


Mapper Machine::guessMapper(uint8_t const * ROM, int size)
{
  if (size <= 65536)
    return Mapper::Plain;
  // votes from the "LD (nnnn),A" instructions that write to the bank registers. Only the addresses that belong to one
  // mapper count (6000h and 7000h are used by several of them)
  int votes[(int) Mapper::COUNT] = { };
  for (int i = 0; i < size - 2; ++i) {
    if (ROM[i] != 0x32)
      continue;
    int addr = ROM[i + 1] | (ROM[i + 2] << 8);
    switch (addr) {
      case 0x5000: case 0x9000: case 0xb000:
        ++votes[(int) Mapper::KonamiSCC];
        break;
      case 0x4000: case 0x8000: case 0xa000:
        ++votes[(int) Mapper::Konami];
        break;
      case 0x6800: case 0x7800:
        ++votes[(int) Mapper::ASCII8];
        break;
      case 0x77ff:
        ++votes[(int) Mapper::ASCII16];
        break;
    }
  }
  // no vote: writes only to 6000h/7000h, the ASCII 16 registers
  Mapper best = Mapper::ASCII16;
  static const Mapper order[] = { Mapper::Konami, Mapper::KonamiSCC, Mapper::ASCII8, Mapper::ASCII16 };
  for (auto m : order)
    if (votes[(int) m] > votes[(int) best])
      best = m;
  return best;
}


bool Machine::insertCartridge(int slot, uint8_t const * ROM, int size, Mapper mapper, bool owned)
{
  ejectCartridge(slot);
  if (!ROM || size <= 0)
    return false;
  auto & c = m_cart[slot];
  c.ROM    = ROM;
  c.owned  = owned;
  c.size   = size;
  c.mapper = mapper;
  int banks = 1;
  while (banks * 8192 < size)
    banks <<= 1;
  c.bankMask = banks - 1;

  if (mapper == Mapper::Plain) {
    // where the ROM starts: the "AB" header and its INIT address tell the page (BASIC cartridges at 8000h)
    bool header0 = size >= 4 && ROM[0] == 'A' && ROM[1] == 'B';
    int  init0   = header0 ? (ROM[2] | (ROM[3] << 8)) : 0;
    if (size <= 16384)
      c.base = (header0 && init0 >= 0x8000 && init0 < 0xc000) || (header0 && init0 == 0 && (ROM[8] | (ROM[9] << 8)) >= 0x8000) ? 0x8000 : 0x4000;
    else if (size <= 32768)
      c.base = (header0 && init0 < 0x4000 && init0 != 0) ? 0x0000 : 0x4000;
    else if (size <= 49152)
      c.base = (header0 && init0 >= 0x4000 && init0 < 0x8000) ? 0x4000 : 0x0000;
    else
      c.base = 0x0000;
  } else
    c.base = 0x4000;

  reset();
  return true;
}


void Machine::ejectCartridge(int slot)
{
  auto & c = m_cart[slot];
  if (c.owned)
    heap_caps_free((void *) c.ROM);
  c = Cartridge();
  updatePages();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// keyboard


void Machine::setKey(int key, bool down)
{
  if (key < 0 || key >= KEY_COUNT)
    return;
  int row = key >> 3;
  int bit = 1 << (key & 7);
  if (down)
    m_keyRow[row] &= ~bit;
  else
    m_keyRow[row] |= bit;
}


void Machine::releaseAllKeys()
{
  memset(m_keyRow, 0xff, sizeof(m_keyRow));
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// CPU callbacks


int Machine::readByte(void * context, int addr)
{
  auto m = (Machine *) context;
  return m->m_read[addr >> 13][addr & 0x1fff];
}


void Machine::writeByte(void * context, int addr, int value)
{
  auto m = (Machine *) context;
  int page = addr >> 13;
  if (m->m_write[page])
    m->m_write[page][addr & 0x1fff] = value;
  else {
    int slot = m->m_pageSlot[page];
    if (slot == 1 || slot == 2)
      m->cartridgeWrite(slot - 1, addr, value);
  }
}


int Machine::readWord(void * context, int addr)
{
  return readByte(context, addr & 0xffff) | (readByte(context, (addr + 1) & 0xffff) << 8);
}


void Machine::writeWord(void * context, int addr, int value)
{
  writeByte(context, addr & 0xffff, value & 0xff);
  writeByte(context, (addr + 1) & 0xffff, (value >> 8) & 0xff);
}


int Machine::readIO(void * context, int addr)
{
  auto m = (Machine *) context;
  switch (addr & 0xff) {

    // VDP
    case 0x98:
      return m->m_VDP.readData();
    case 0x99:
      return m->m_VDP.readStatus();

    // PSG
    case 0xa2:
      if (m->m_AY.selectedRegister() == 14) {
        // joystick port selected by register 15 bit 6 (active low), bit 6 = keyboard layout (1 = international),
        // bit 7 = cassette input
        int port = (m->m_AY.read(15) >> 6) & 1;
        return (~m->m_joy[port] & 0x3f) | 0x40;
      }
      return m->m_AY.readData();

    // PPI
    case 0xa8:
      return m->m_slotSelect;
    case 0xa9:
    {
      int row = m->m_portC & 15;
      return row < KEY_ROWS ? m->m_keyRow[row] : 0xff;
    }
    case 0xaa:
      return m->m_portC;

    default:
      return 0xff;
  }
}


// PPI port C: bits 0-3 keyboard row, 4 cassette motor (0 = on), 5 cassette output, 6 CAPS led, 7 key click
void Machine::writePPIC(uint8_t value)
{
  if ((value ^ m_portC) & 0x80) {
    soundUpdate(m_t);
    m_clickLevel = (value & 0x80) ? CLICK_LEVEL : 0;
  }
  m_portC = value;
}


void Machine::writeIO(void * context, int addr, int value)
{
  auto m = (Machine *) context;
  switch (addr & 0xff) {

    // VDP
    case 0x98:
      m->m_VDP.writeData(value);
      break;
    case 0x99:
      m->m_VDP.writeControl(value);
      break;

    // PSG
    case 0xa0:
      m->m_AY.selectRegister(value & 0x0f);
      break;
    case 0xa1:
      // the PSG renders up to now with the old registers
      m->soundUpdate(m->m_t);
      m->m_AY.render(m->m_samples + m->m_AYRendered, m->m_sampleCount - m->m_AYRendered, true);
      m->m_AYRendered = m->m_sampleCount;
      m->m_AY.writeData(value);
      break;

    // PPI
    case 0xa8:
      m->m_slotSelect = value;
      m->updatePages();
      break;
    case 0xaa:
      m->writePPIC(value);
      break;
    case 0xab:
      // bit set/reset of port C
      if ((value & 0x80) == 0) {
        int bit = (value >> 1) & 7;
        m->writePPIC((value & 1) ? (m->m_portC | (1 << bit)) : (m->m_portC & ~(1 << bit)));
      }
      break;
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// sound


// key click samples up to the T-state t of the frame (each sample = average level over its period)
void Machine::soundUpdate(int t)
{
  uint32_t tt = (uint32_t) t << 8;
  while (m_sampleEnd <= tt && m_sampleCount < MAX_FRAME_SAMPLES) {
    m_clickAcc += m_clickLevel * (int32_t) (m_sampleEnd - m_soundT);
    m_soundT = m_sampleEnd;
    m_samples[m_sampleCount++] = m_clickAcc / (int32_t) m_samplePeriod;
    m_clickAcc = 0;
    m_sampleEnd += m_samplePeriod;
  }
  if (tt > m_soundT) {
    m_clickAcc += m_clickLevel * (int32_t) (tt - m_soundT);
    m_soundT = tt;
  }
}


void Machine::flushSound()
{
  soundUpdate(m_frameT);
  m_AY.render(m_samples + m_AYRendered, m_sampleCount - m_AYRendered, true);

  // DC blocker (the click and the PSG channels are unipolar)
  for (int i = 0; i < m_sampleCount; ++i) {
    int32_t x = m_samples[i];
    m_dcOut = x - m_dcIn + ((m_dcOut * 32604) >> 15);
    m_dcIn  = x;
    int32_t y = m_dcOut;
    m_samples[i] = y > 32767 ? 32767 : (y < -32767 ? -32767 : y);
  }

  if (m_soundCallback)
    m_soundCallback(m_soundContext, m_samples, m_sampleCount);

  uint32_t frame = (uint32_t) m_frameT << 8;
  m_sampleEnd  -= frame;
  m_soundT     -= frame;
  m_sampleCount = 0;
  m_AYRendered  = 0;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// frame


void Machine::runFrame()
{
  const int vblankT = fabgl::TMS9918::Height * LINE_T;
  bool vblank = false;

  while (m_t < m_frameT) {

    if (!vblank && m_t >= vblankT) {
      m_VDP.endOfActiveDisplay();
      vblank = true;
    }

    // the VDP interrupt line stays active until the status register is read
    if (m_VDP.interrupt() && m_Z80.getIFF1()) {
      m_halted = false;
      m_t += m_Z80.IRQ(0xff);
      continue;
    }

    if (m_halted) {
      // nothing happens until the next interrupt: skip to the next event
      m_t = vblank ? m_frameT : vblankT;
      continue;
    }

    if (m_tape && m_pageSlot[0] == 0 && tapeTrap(m_Z80.getPC()))
      continue;

    m_t += m_Z80.step();

    // HALT: the PC is already after it, the CPU waits for an interrupt
    if (m_Z80.getStatus() == fabgl::Z80_STATUS_HALT)
      m_halted = true;
  }

  flushSound();
  m_t -= m_frameT;
  ++m_frameCount;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// cassette (.CAS): blocks of data, each one after a header at a position multiple of 8


bool Machine::insertTape(char const * path)
{
  ejectTape();
  m_tape = fopen(path, "rb");
  if (!m_tape)
    return false;
  fseek(m_tape, 0, SEEK_END);
  m_tapeSize = ftell(m_tape);
  rewindTape();
  return true;
}


void Machine::ejectTape()
{
  if (m_tape)
    fclose(m_tape);
  m_tape     = nullptr;
  m_tapeSize = 0;
  m_tapePos  = 0;
}


void Machine::rewindTape()
{
  m_tapePos = 0;
  if (m_tape)
    fseek(m_tape, 0, SEEK_SET);
}


// RET emulation (PC from the stack)
void Machine::popPC()
{
  int sp = m_Z80.readRegWord(Z80_SP);
  m_Z80.setPC(peek(sp) | (peek(sp + 1) << 8));
  m_Z80.writeRegWord(Z80_SP, sp + 2);
}


// returns true when a BIOS cassette routine has been executed here (the CPU continues after its RET)
bool Machine::tapeTrap(int pc)
{
  if (pc != BIOS_TAPION && pc != BIOS_TAPIN && pc != BIOS_TAPIOF)
    return false;

  uint8_t f = m_Z80.readRegByte(Z80_F) & ~Z80_C_FLAG;

  if (pc == BIOS_TAPION) {
    // the next header (motor on, synchronization)
    bool found = false;
    int pos = (m_tapePos + 7) & ~7;
    uint8_t buf[8];
    while (pos + 8 <= m_tapeSize) {
      fseek(m_tape, pos, SEEK_SET);
      if (fread(buf, 1, 8, m_tape) == 8 && memcmp(buf, CASHeader, 8) == 0) {
        found = true;
        pos += 8;
        break;
      }
      pos += 8;
    }
    m_tapePos = found ? pos : m_tapeSize;
    if (!found)
      f |= Z80_C_FLAG;
  } else if (pc == BIOS_TAPIN) {
    // next byte in A
    int value = EOF;
    if (m_tapePos < m_tapeSize) {
      fseek(m_tape, m_tapePos, SEEK_SET);
      value = fgetc(m_tape);
    }
    if (value == EOF)
      f |= Z80_C_FLAG;
    else {
      m_Z80.writeRegByte(Z80_A, value);
      ++m_tapePos;
    }
  }
  // TAPIOF: motor off, nothing to do

  m_Z80.writeRegByte(Z80_F, f);
  popPC();
  m_t += 100;
  return true;
}


}   // namespace msx
