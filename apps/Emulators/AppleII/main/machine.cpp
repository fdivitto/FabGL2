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

#include <stdlib.h>
#include <string.h>

#include "machine.h"
#include "font.h"
#include "roms.h"


#pragma GCC optimize ("O2")


namespace a2 {


// m_textMap attributes
constexpr uint16_t GLYPH_MASK  = 0x0ff;
constexpr uint16_t INVERSE     = 0x100;
constexpr uint16_t FLASH       = 0x200;


Machine::Machine()
{
  memset(m_main, 0, sizeof(m_main));
  memset(m_aux, 0, sizeof(m_aux));
  memset(m_readPage, 0, sizeof(m_readPage));
  memset(m_keys, 0, sizeof(m_keys));
  memset(m_line, 0, sizeof(m_line));
  memset(m_videoFlags, 0, sizeof(m_videoFlags));
  m_config       = { };
  m_auxBanks     = 0;
  m_auxBank      = 0;
  m_80store      = m_ramRd = m_ramWrt = m_altZP = m_intCxROM = m_slotC3ROM = m_intC8ROM = m_diskC8ROM = false;
  m_lcRead       = false;
  m_lcWrite      = true;
  m_lcPreWrite   = false;
  m_lcBank2      = true;
  m_text         = true;
  m_mixed        = m_page2 = m_hires = m_80col = m_altChar = m_dhires = false;
  m_key          = 0;
  m_anyKeyDown   = false;
  m_keyHead      = 0;
  m_keyTail      = 0;
  m_keyWait      = 0;
  for (auto & b : m_button)
    b = false;
  for (auto & p : m_paddle)
    p = 127;
  m_paddleStart  = 0;
  m_video        = nullptr;
  m_frameStart   = 0;
  m_videoPos     = 0;
  m_lastDot      = 0;
  m_flash        = 0;
  m_samples      = nullptr;
  m_samplesCount = 0;
  m_speaker      = false;
  m_soundTime    = 0;
  m_soundPos     = 0;
  m_soundAcc     = 0;
  m_soundDC      = 0;
  for (int i = 0; i < 128; ++i) {
    m_double[i] = 0;
    for (int b = 0; b < 7; ++b)
      if (i & (1 << b))
        m_double[i] |= 3 << (b * 2);
  }
}


// the memory comes from the allocator (heap): free() works for every heap of ESP-IDF
Machine::~Machine()
{
  for (auto p : m_main)
    free(p);
  for (auto p : m_aux)
    free(p);
  free(m_video);
}


bool Machine::begin(Config const & config, Allocator allocator)
{
  m_config = config;
  if (!isIIe())
    m_config.auxKB = 0;

  m_video = (uint32_t *) allocator(VIDEO_LINES * VIDEO_WORDS * sizeof(uint32_t), true);
  if (!m_video || !m_disk.begin())
    return false;
  memset(m_video, 0, VIDEO_LINES * VIDEO_WORDS * sizeof(uint32_t));

  // the first 16 KB (zero page, stack, text, hires page 1) and the others in order of use
  for (int i = 0; i < 4; ++i) {
    if (i == 3 && !isIIe() && m_config.mainKB < 64)
      break;    // no language card
    if (!(m_main[i] = (uint8_t *) allocator(16384, true)))
      return false;
  }
  if (m_config.auxKB == AUX_80COL) {
    if (!(m_aux[0] = (uint8_t *) allocator(1024, true)))
      return false;
    m_auxBanks = 1;
  } else {
    for (m_auxBanks = 0; m_auxBanks < m_config.auxKB / 64; ++m_auxBanks)
      if (!(m_aux[m_auxBanks] = (uint8_t *) allocator(65536, false)))
        return false;
  }

  m_CPU.setModel(m_config.model == Model::AppleIIeEnh ? fabgl::MOS65C02::Model::CMOS : fabgl::MOS65C02::Model::NMOS);
  m_CPU.setCallbacks(this, ioRead, ioWrite);
  buildTextMap();
  reset(true);
  return true;
}


void Machine::reset(bool cold)
{
  videoUpdate();
  if (cold) {
    // typical content of the dynamic RAM at power on. The ROM finds a wrong "power up byte" and boots
    for (auto p : m_main)
      for (int i = 0; p && i < 16384; ++i)
        p[i] = i & 2 ? 0xff : 0x00;
    for (int b = 0; b < m_auxBanks; ++b)
      for (int i = 0, size = m_config.auxKB == AUX_80COL ? 1024 : 65536; i < size; ++i)
        m_aux[b][i] = i & 2 ? 0xff : 0x00;
    m_key     = 0;
    m_keyHead = 0;
    m_keyTail = 0;
  }
  int page = m_CPU.PC() >> 8;
  if (!cold && (page == 0xc6 || page == 0xc8) && !m_intCxROM && !m_intC8ROM) {
    // waiting for a disk: Reset goes to the cold start of BASIC. The original ROM does it, OpenII would find BASIC not
    // initialized
    auto p = m_main[0] + 0x3f2;
    p[0] = 0x00;
    p[1] = 0xe0;
    p[2] = 0xe0 ^ 0xa5;
  }
  if (cold || isIIe()) {
    // the custom chips of the Apple IIe have a reset line
    m_80store = m_ramRd = m_ramWrt = m_altZP = m_intCxROM = m_slotC3ROM = m_intC8ROM = false;
    m_80col   = m_altChar = m_dhires = false;
    m_lcRead  = false;
    m_lcWrite = true;
    m_lcPreWrite = false;
    m_lcBank2 = true;
    m_page2   = m_mixed = m_hires = false;
    m_text    = true;
    m_auxBank = 0;
  }
  m_diskC8ROM = false;
  m_disk.reset();
  mapAll();
  m_CPU.reset();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// memory map


void Machine::setReadPage(int page, uint8_t const * data)
{
  m_readPage[page] = data;
  m_CPU.setReadPage(page, data);
}


void Machine::setWritePage(int page, uint8_t * data)
{
  m_CPU.setWritePage(page, data);
}


// auxiliary memory. nullptr = no card
uint8_t * Machine::auxPage(int page) const
{
  if (m_auxBanks == 0)
    return nullptr;
  if (m_config.auxKB == AUX_80COL)
    return m_aux[0] + ((page & 3) << 8);
  return m_aux[m_auxBank] + (page << 8);
}


void Machine::mapLowMemory()
{
  for (int p = 0x00; p < 0xc0; ++p) {
    bool rd = p < 0x02 ? m_altZP : m_ramRd;
    bool wr = p < 0x02 ? m_altZP : m_ramWrt;
    if (m_80store && ((p >= 0x04 && p < 0x08) || (m_hires && p >= 0x20 && p < 0x40)))
      rd = wr = m_page2;
    setReadPage(p, rd ? auxPage(p) : mainPage(p));
    setWritePage(p, wr ? auxPage(p) : mainPage(p));
  }
}


void Machine::mapHighMemory()
{
  auto rom = m_config.ROM + m_config.ROMSize - 0x3000;
  bool card = m_main[3] != nullptr;
  for (int p = 0xd0; p < 0x100; ++p) {
    int ramPage = p < 0xe0 && !m_lcBank2 ? p - 0x10 : p;
    auto ram = !card ? nullptr : (m_altZP ? auxPage(ramPage) : mainPage(ramPage));
    setReadPage(p, m_lcRead && card ? ram : rom + ((p - 0xd0) << 8));
    setWritePage(p, m_lcWrite ? ram : nullptr);
  }
}


// $C100-$CFFF. The pages that change something when they are read go through ioRead()
void Machine::mapSlots()
{
  auto rom = isIIe() ? m_config.ROM + m_config.ROMSize - 0x4000 : nullptr;
  for (int p = 0xc1; p < 0xc8; ++p) {
    uint8_t const * data = nullptr;
    if (rom && p == 0xc3 && (m_intCxROM || !m_slotC3ROM)) {
      if (m_slotC3ROM || m_intC8ROM)
        data = rom + 0x300;
    } else if (rom && m_intCxROM)
      data = rom + ((p - 0xc0) << 8);
    else if (p == 0xc6 && m_diskC8ROM)
      data = DiskROM;
    setReadPage(p, data);
  }
  for (int p = 0xc8; p < 0xcf; ++p) {
    if (rom && (m_intCxROM || m_intC8ROM))
      setReadPage(p, rom + ((p - 0xc0) << 8));
    else if (m_diskC8ROM && ((p - 0xc8 + 2) << 8) <= (int) sizeof(DiskROM))
      setReadPage(p, DiskROM + ((p - 0xc8 + 1) << 8));
    else
      setReadPage(p, nullptr);
  }
  setReadPage(0xcf, nullptr);
  setReadPage(0xc0, nullptr);
  for (int p = 0xc0; p < 0xd0; ++p)
    setWritePage(p, nullptr);
}


void Machine::mapAll()
{
  mapLowMemory();
  mapHighMemory();
  mapSlots();
}


void Machine::languageCard(int reg, bool write)
{
  m_lcBank2 = !(reg & 8);
  m_lcRead  = (reg & 3) == 0 || (reg & 3) == 3;
  if (reg & 1) {
    // two reads in a row enable the writes
    if (write)
      m_lcPreWrite = false;
    else {
      if (m_lcPreWrite)
        m_lcWrite = true;
      m_lcPreWrite = true;
    }
  } else {
    m_lcWrite    = false;
    m_lcPreWrite = false;
  }
  mapHighMemory();
}


uint8_t Machine::slotROM(uint16_t addr, bool write)
{
  int  page = addr >> 8;
  auto rom  = isIIe() ? m_config.ROM + m_config.ROMSize - 0x4000 : nullptr;

  if (page < 0xc8) {
    if (rom && page == 0xc3 && !m_slotC3ROM && !m_intC8ROM) {
      m_intC8ROM = true;
      mapSlots();
      return rom[addr - 0xc000];
    }
    if (rom && (m_intCxROM || (page == 0xc3 && !m_slotC3ROM)))
      return rom[addr - 0xc000];
    if (page == 0xc6 && m_disk.format(0) != fabgl::DiskIIFormat::None) {
      // without a disk the card is hidden: the computer starts BASIC instead of waiting for a disk forever
      if (!m_diskC8ROM) {
        m_diskC8ROM = true;
        mapSlots();
      }
      return DiskROM[addr & 0xff];
    }
    return floatingBus();
  }

  // expansion ROM: $CFFF releases it
  uint8_t value;
  int     pos = addr - 0xc800 + 0x100;
  if (rom && (m_intCxROM || m_intC8ROM))
    value = rom[addr - 0xc000];
  else if (m_diskC8ROM && pos < (int) sizeof(DiskROM))
    value = DiskROM[pos];
  else
    value = floatingBus();
  if (addr == 0xcfff && (m_intC8ROM || m_diskC8ROM)) {
    m_intC8ROM = m_diskC8ROM = false;
    mapSlots();
  }
  return value;
}


uint8_t Machine::ioRead(void * context, uint16_t addr)
{
  auto m = (Machine *) context;
  if (addr >= 0xc000 && addr < 0xc100)
    return m->switchAccess(addr, false, 0);
  if (addr >= 0xc100 && addr < 0xd000)
    return m->slotROM(addr, false);
  return m->floatingBus();
}


void Machine::ioWrite(void * context, uint16_t addr, uint8_t value)
{
  auto m = (Machine *) context;
  if (addr >= 0xc000 && addr < 0xc100)
    m->switchAccess(addr, true, value);
  else if (addr >= 0xc100 && addr < 0xd000)
    m->slotROM(addr, true);
}


// $C000-$C0FF
uint8_t Machine::switchAccess(uint16_t addr, bool write, uint8_t value)
{
  int reg = addr & 0xff;

  // status in bit 7, the other bits come from another source
  auto bit7 = [](bool status, uint8_t others) -> uint8_t { return (status ? 0x80 : 0) | (others & 0x7f); };

  switch (reg >> 4) {

    case 0x0:
      if (!write)
        return m_key;
      if (!isIIe())
        return 0;
      {
        bool on = reg & 1;
        switch (reg >> 1) {
          case 0:
            videoUpdate();
            m_80store = on;
            mapLowMemory();
            break;
          case 1:
            m_ramRd = on;
            mapLowMemory();
            break;
          case 2:
            m_ramWrt = on;
            mapLowMemory();
            break;
          case 3:
            m_intCxROM = on;
            mapSlots();
            break;
          case 4:
            m_altZP = on;
            mapLowMemory();
            mapHighMemory();
            break;
          case 5:
            m_slotC3ROM = on;
            mapSlots();
            break;
          case 6:
            videoUpdate();
            m_80col = on;
            break;
          case 7:
            videoUpdate();
            m_altChar = on;
            break;
        }
      }
      return 0;

    case 0x1:
    {
      if (reg == 0x10 || write || !isIIe()) {
        m_key &= 0x7f;
        return isIIe() ? bit7(m_anyKeyDown, m_key) : floatingBus();
      }
      bool status = false;
      switch (reg) {
        case 0x11: status = m_lcBank2;   break;
        case 0x12: status = m_lcRead;    break;
        case 0x13: status = m_ramRd;     break;
        case 0x14: status = m_ramWrt;    break;
        case 0x15: status = m_intCxROM;  break;
        case 0x16: status = m_altZP;     break;
        case 0x17: status = m_slotC3ROM; break;
        case 0x18: status = m_80store;   break;
        case 0x19: status = (int) (m_CPU.cycles() - m_frameStart) < VIDEO_LINES * CYCLES_PER_LINE; break;   // 0 = vertical blanking
        case 0x1a: status = m_text;      break;
        case 0x1b: status = m_mixed;     break;
        case 0x1c: status = m_page2;     break;
        case 0x1d: status = m_hires;     break;
        case 0x1e: status = m_altChar;   break;
        case 0x1f: status = m_80col;     break;
      }
      return bit7(status, m_key);
    }

    case 0x3:
      soundUpdate(m_CPU.cycles());
      m_speaker = !m_speaker;
      return floatingBus();

    case 0x5:
    {
      bool on = reg & 1;
      if (reg < 0x58 || (reg >= 0x5e && isIIe())) {
        videoUpdate();
        switch (reg >> 1) {
          case 0x28: m_text  = on; break;
          case 0x29: m_mixed = on; break;
          case 0x2a: m_page2 = on; break;
          case 0x2b: m_hires = on; break;
          case 0x2f: m_dhires = !on; break;    // annunciator 3 off
        }
        if (m_80store && reg >= 0x54 && reg < 0x58)
          mapLowMemory();
      }
      return floatingBus();
    }

    case 0x6:
      switch (reg & 7) {
        case 1: case 2: case 3:
          return bit7(m_button[(reg & 7) - 1], floatingBus());
        case 4: case 5: case 6: case 7:
          // the ROM counts in steps of 11 cycles
          return bit7(m_CPU.cycles() - m_paddleStart < m_paddle[reg & 3] * 11u, floatingBus());
      }
      return floatingBus() & 0x7f;

    case 0x7:
      if (write && (reg & 0x09) == 0x01 && m_auxBanks > 1) {
        // RamWorks bank register
        if (value < m_auxBanks) {
          m_auxBank = value;
          mapLowMemory();
          mapHighMemory();
        }
      }
      if (reg == 0x7f && !write && m_config.model == Model::AppleIIeEnh)
        return bit7(m_dhires, floatingBus());
      if (m_CPU.cycles() - m_paddleStart >= 256 * 11)
        m_paddleStart = m_CPU.cycles();    // a running timer is not restarted
      return floatingBus();

    case 0x8:
      if (m_main[3])
        languageCard(reg & 15, write);
      return floatingBus();

    case 0xe:
    {
      uint8_t v = m_disk.access(reg & 15, write, value, m_CPU.cycles());
      return reg & 1 ? floatingBus() : v;
    }
  }

  return floatingBus();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// video


// The video scanner reads the memory at every cycle, also when the picture is blanked: the CPU finds that byte on the
// data bus where nothing answers
uint8_t Machine::floatingBus()
{
  int pos  = (int) (m_CPU.cycles() - 1 - m_frameStart);
  if (pos < 0)
    pos += CYCLES_PER_FRAME;
  pos %= CYCLES_PER_FRAME;
  int line = pos / CYCLES_PER_LINE;
  int h    = pos % CYCLES_PER_LINE;
  h = h == 0 ? 0 : h - 1;                                    // horizontal counter: 0, 0, 1 ... 63
  int v    = line < 256 ? line : line - 262 + 256;           // vertical counter: 250..255 for the last 6 lines
  int v3   = (v >> 6) & 1, v4 = (v >> 7) & 1;
  bool v2  = v & 0x20;
  int sum  = (0x0d + ((h >> 3) & 7) + ((v4 << 3) | (v3 << 2) | (v4 << 1) | v3)) & 0x0f;
  int addr = (h & 7) | (sum << 3) | ((v & 0x38) << 4);
  bool page2 = m_page2 && !m_80store;
  if (m_hires && !m_text && !(m_mixed && v4 && v2))
    addr |= ((v & 7) << 10) | (page2 ? 0x4000 : 0x2000);
  else
    addr |= page2 ? 0x800 : 0x400;
  return *videoMemory(addr, false);
}


uint8_t const * Machine::videoMemory(int addr, bool aux) const
{
  if (aux && m_auxBanks)
    return m_aux[0] + (m_config.auxKB == AUX_80COL ? addr & 0x3ff : addr);    // the video uses the first bank
  return m_main[addr >> 14] + (addr & 0x3fff);
}


void Machine::buildTextMap()
{
  // glyphs of Font: 0..31 MouseText, 32..127 ASCII
  for (int alt = 0; alt < 2; ++alt)
    for (int code = 0; code < 256; ++code) {
      int upper = (code & 0x1f) + (code & 0x20 ? 0x20 : 0x40);
      int c;
      if (code < 0x40)
        c = upper | INVERSE;
      else if (code < 0x80) {
        if (!alt || !isIIe())
          c = upper | FLASH;
        else if (code < 0x60)
          c = m_config.model == Model::AppleIIeEnh ? code & 0x1f : upper | INVERSE;
        else
          c = code | INVERSE;
      } else
        c = isIIe() && code >= 0xc0 ? code & 0x7f : (code & 0x3f) < 0x20 ? upper : (code & 0x1f) + 0x20;
      m_textMap[alt][code] = c;
    }
}


// draws from the last update to the current cycle
void Machine::videoUpdate()
{
  int pos = (int) (m_CPU.cycles() - m_frameStart);
  if (pos > VIDEO_LINES * CYCLES_PER_LINE)
    pos = VIDEO_LINES * CYCLES_PER_LINE;
  while (m_videoPos < pos) {
    int line  = m_videoPos / CYCLES_PER_LINE;
    int start = m_videoPos - line * CYCLES_PER_LINE;
    int end   = pos - line * CYCLES_PER_LINE;
    if (end > CYCLES_PER_LINE)
      end = CYCLES_PER_LINE;
    if (start == 0)
      m_videoFlags[line] = (m_text ? 1 : 0) | (m_text || (m_mixed && line >= 160) ? 2 : 0);
    if (start < BLANK_CYCLES)
      start = BLANK_CYCLES;
    if (start < end)
      drawColumns(line, start - BLANK_CYCLES, end - BLANK_CYCLES);
    if (end == CYCLES_PER_LINE) {
      memcpy(m_video + line * VIDEO_WORDS, m_line, sizeof(m_line));
      memset(m_line, 0, sizeof(m_line));
      m_lastDot = 0;
    }
    m_videoPos = line * CYCLES_PER_LINE + end;
  }
}


void Machine::drawColumns(int line, int from, int to)
{
  int  row    = line >> 3;
  int  offset = ((row & 7) << 7) + (row >> 3) * 40;
  bool page2  = m_page2 && !m_80store;
  bool text   = m_text || (m_mixed && line >= 160);
  bool wide   = m_80col && (text || m_dhires);              // 80 columns, double lores, double hires
  int  dot    = (wide ? VIDEO_LEFT80 : VIDEO_LEFT) + from * 14;

  uint8_t const * main;
  uint8_t const * aux = nullptr;
  int addr = !text && m_hires ? ((page2 ? 0x4000 : 0x2000) + ((line & 7) << 10) + offset) : ((page2 ? 0x800 : 0x400) + offset);
  main = videoMemory(addr, false);
  if (wide)
    aux = videoMemory(addr, true);

  auto put = [&](uint32_t dots) {
    int w = dot >> 5, s = dot & 31;
    m_line[w] |= dots << s;
    if (s > 18)
      m_line[w + 1] |= dots >> (32 - s);
    dot += 14;
  };

  if (text) {
    auto map    = m_textMap[m_altChar];
    auto font   = Font + (line & 7);
    bool flash  = m_flash & 16;
    auto glyph  = [&](uint8_t code) -> int {
      int g = map[code];
      int bits = font[(g & GLYPH_MASK) * 8];
      return (g & INVERSE) || ((g & FLASH) && flash) ? bits ^ 0x7f : bits;
    };
    if (wide)
      for (int c = from; c < to; ++c)
        put(glyph(aux[c]) | (glyph(main[c]) << 7));
    else
      for (int c = from; c < to; ++c)
        put(m_double[glyph(main[c])]);
    m_lastDot = 0;
  } else if (m_hires) {
    if (wide) {
      for (int c = from; c < to; ++c)
        put((aux[c] & 0x7f) | ((main[c] & 0x7f) << 7));
    } else {
      uint32_t last  = m_lastDot;
      uint8_t  delay = m_dhires ? 0 : 0x80;
      for (int c = from; c < to; ++c) {
        uint8_t  v    = main[c];
        uint32_t dots = m_double[v & 0x7f];
        put(v & delay ? ((dots << 1) | last) & 0x3fff : dots);
        last = dots >> 13;
      }
      m_lastDot = last;
    }
  } else {
    int shift = line & 4;
    // the nibble is repeated: its first bit depends on the column
    for (int c = from; c < to; ++c) {
      uint32_t m = ((main[c] >> shift) & 0x0f) * 0x11111;
      if (wide) {
        uint32_t a = ((aux[c] >> shift) & 0x0f) * 0x11111;
        int s = (c & 1) * 2;
        put(((a >> s) & 0x7f) | (((m >> s) & 0x7f) << 7));
      } else
        put((m >> ((c & 1) * 2)) & 0x3fff);
    }
    m_lastDot = 0;
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// speaker


// The speaker has two positions: each sample is the average of the 32 cycles, without the DC level
void Machine::soundUpdate(uint32_t cycles)
{
  int elapsed = (int) (cycles - m_soundTime);
  if (elapsed <= 0)
    return;
  m_soundTime = cycles;
  while (elapsed > 0) {
    int n = SAMPLE_CYCLES - m_soundPos;
    if (n > elapsed)
      n = elapsed;
    if (m_speaker)
      m_soundAcc += n;
    m_soundPos += n;
    elapsed    -= n;
    if (m_soundPos == SAMPLE_CYCLES) {
      int level = m_soundAcc * 512 - 8192;           // -8192..8192
      m_soundDC += (level * 256 - m_soundDC) >> 9;   // about 10 Hz
      if (m_samples && m_samplesCount < MAX_SAMPLES)
        m_samples[m_samplesCount++] = level - (m_soundDC >> 8);
      m_soundPos = 0;
      m_soundAcc = 0;
    }
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////


void Machine::key(uint8_t ascii)
{
  int next = (m_keyHead + 1) & 15;
  if (next != m_keyTail) {
    m_keys[m_keyHead] = ascii;
    m_keyHead = next;
  }
}


int Machine::runFrame(int16_t * samples)
{
  // the keyboard has no buffer: a key waits here until the program has read the previous one, for 1/10 s at most
  if (m_keyTail != m_keyHead && (!(m_key & 0x80) || ++m_keyWait > 6)) {
    m_key     = m_keys[m_keyTail] | 0x80;
    m_keyTail = (m_keyTail + 1) & 15;
    m_keyWait = 0;
  }

  m_samples      = samples;
  m_samplesCount = 0;

  for (int line = 0; line < LINES_PER_FRAME; ++line) {
    m_CPU.run(m_frameStart + (line + 1) * CYCLES_PER_LINE);
    if (line < VIDEO_LINES)
      videoUpdate();
  }

  soundUpdate(m_CPU.cycles());
  m_samples     = nullptr;
  m_frameStart += CYCLES_PER_FRAME;
  m_videoPos    = 0;
  ++m_flash;
  return m_samplesCount;
}


}  // namespace a2
