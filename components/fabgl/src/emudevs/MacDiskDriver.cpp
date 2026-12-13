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

#include "MacDiskDriver.h"


#pragma GCC optimize ("O2")


namespace fabgl {


// Macintosh low memory
static constexpr uint32_t JIODone    = 0x08fc;
static constexpr uint32_t DrvQHdr    = 0x0308;    // qFlags (word), qHead, qTail
static constexpr uint32_t TimeVars   = 0x0b30;    // Time Manager variables, queue header at +8

// result codes
static constexpr int16_t noErr       = 0;
static constexpr int16_t controlErr  = -17;
static constexpr int16_t statusErr   = -18;
static constexpr int16_t eofErr      = -39;
static constexpr int16_t wPrErr      = -44;
static constexpr int16_t nsDrvErr    = -56;
static constexpr int16_t offLinErr   = -65;
static constexpr int16_t ioErr       = -36;

static constexpr int16_t SonyRefNum  = -5;

// parameter block and DCE offsets
static constexpr int ioTrap      = 6;
static constexpr int ioResult    = 16;
static constexpr int ioVRefNum   = 22;
static constexpr int csCode      = 26;
static constexpr int csParam     = 28;
static constexpr int ioBuffer    = 32;
static constexpr int ioReqCount  = 36;
static constexpr int ioActCount  = 40;
static constexpr int dCtlPosition = 16;

// driver variables (system heap, pointed by SonyVars): the area of the ROM driver (System patches read it, with the
// Time Manager task of the ROM driver at +0x118: System 6 expects it), then the VBL task element and, per drive, 4
// flag bytes + drive queue element (16 bytes)
static constexpr uint32_t SonyVars = 0x0134;
static constexpr int VarsTMTask  = 0x118;
static constexpr int VarsROM     = 0x310;
static constexpr int VarsVBL     = VarsROM;
static constexpr int VarsDrives  = VarsVBL + 16;
static constexpr int VarsDrive   = 20;
static constexpr int VarsSize    = VarsDrives + MacDiskDriver::DRIVES * VarsDrive;

// the driver: header (flags, delay, event mask and menu kept from the ROM driver), then the code. Line F words
// 0xFE0n call the host (handleTrap)
static constexpr int OffClose    = 0x18;
static constexpr int OffOpen     = 0x1c;
static constexpr int OffPrime    = 0x38;
static constexpr int OffControl  = 0x48;
static constexpr int OffStatus   = 0x58;
static constexpr int OffVBL      = 0x68;
static constexpr int DriverEnd   = 0x76;

static const uint16_t DriverCode[] = {
  // close
  0x7000,                   //   moveq   #0,d0
  0x4e75,                   //   rts
  // open
  0x48e7, 0x00c0,           //   movem.l a0-a1,-(sp)
  0x203c, 0x0000, VarsSize, //   move.l  #VarsSize,d0
  0xa71e,                   //   _NewPtr ,Sys,Clear
  0xfe00,                   //   host: open (A0 = variables) -> A0 = VBL task or 0
  0x2008,                   //   move.l  a0,d0
  0x6702,                   //   beq.s   +2
  0xa033,                   //   _VInstall
  0x4cdf, 0x0300,           //   movem.l (sp)+,a0-a1
  0x7000,                   //   moveq   #0,d0
  0x4e75,                   //   rts
  // prime
  0xfe01,                   //   host: prime -> D0 = result
  0x0828, 0x0001, ioTrap,   //   btst    #1,ioTrap(a0)       ; immediate call (noQueue bit 9)?
  0x6604,                   //   bne.s   +4
  0x2f38, JIODone,          //   move.l  JIODone,-(sp)
  0x4e75,                   //   rts
  // control
  0xfe02,
  0x0828, 0x0001, ioTrap,
  0x6604,
  0x2f38, JIODone,
  0x4e75,
  // status
  0xfe03,
  0x0828, 0x0001, ioTrap,
  0x6604,
  0x2f38, JIODone,
  0x4e75,
  // VBL task (A0 = task): posts the disk inserted events
  0xfe04,                   //   host: D0 = drive with a new disk, 0 = none
  0x4a80,                   //   tst.l   d0
  0x6706,                   //   beq.s   +6
  0x307c, 0x0007,           //   movea.w #diskEvt,a0
  0xa02f,                   //   _PostEvent
  0x4e75,                   //   rts
};

static_assert(sizeof(DriverCode) == DriverEnd - OffClose, "driver code size");

// icon (32x32) and mask of a hard disk, after the code: Finder icon of the volumes bigger than a floppy
static constexpr int OffIcon     = DriverEnd;
static constexpr int IconSize    = 256;

static const uint32_t HardDiskIcon[64] = {
  0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 
  0x00000000, 0x00000000, 0x7ffffffe, 0x40000002, 0x40000002, 0x40000002, 0x40000002, 0x40000002, 
  0x40000002, 0x40000002, 0x40000002, 0x7ffffffe, 0x40000002, 0x4e000aa2, 0x40000002, 0x7ffffffe, 
  0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 
  0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 
  0x00000000, 0x00000000, 0x7ffffffe, 0x7ffffffe, 0x7ffffffe, 0x7ffffffe, 0x7ffffffe, 0x7ffffffe, 
  0x7ffffffe, 0x7ffffffe, 0x7ffffffe, 0x7ffffffe, 0x7ffffffe, 0x7ffffffe, 0x7ffffffe, 0x7ffffffe, 
  0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000
};


static uint32_t parseDiskImage(FILE * f, uint32_t * dataOffset)
{
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  *dataOffset = 0;
  if (size > 84) {
    // Disk Copy 4.2
    uint8_t h[84];
    fseek(f, 0, SEEK_SET);
    if (fread(h, 1, 84, f) == 84 && h[0x52] == 0x01 && h[0x53] == 0x00) {
      uint32_t ds = (h[0x40] << 24) | (h[0x41] << 16) | (h[0x42] << 8) | h[0x43];
      uint32_t ts = (h[0x44] << 24) | (h[0x45] << 16) | (h[0x46] << 8) | h[0x47];
      if (ds > 0 && (ds & 511) == 0 && 84 + ds + ts <= (uint32_t) size) {
        *dataOffset = 84;
        return ds;
      }
    }
  }
  if (size > 0 && (size & 511) == 0)
    return size;
  return 0;
}


MacDiskDriver::MacDiskDriver()
  : m_driverAddress(0),
    m_vars(0),
    m_ejectContext(nullptr),
    m_ejectCallback(nullptr)
{
  memset(m_drive, 0, sizeof(m_drive));
}


MacDiskDriver::~MacDiskDriver()
{
  for (int i = 0; i < DRIVES; ++i)
    ejectDisk(i);
}


bool MacDiskDriver::install(uint8_t * romPage0, uint8_t * romPage1)
{
  uint8_t * pages[2] = { romPage0, romPage1 };
  for (int p = 0; p < 2; ++p) {
    uint8_t * rom = pages[p];
    if (!rom)
      continue;
    for (int i = 0x12; i + 6 <= 65536; i += 2) {
      if (memcmp(rom + i, "\x05.Sony", 6) != 0)
        continue;
      // a driver header: flags with read/write/control/status enabled, routine offsets inside the driver
      uint8_t * h = rom + i - 0x12;
      if ((h[0] & 0x0f) != 0x0f)
        continue;
      // the new driver must fit in the old one (its last routine starts after the end of the new driver)
      bool valid = true;
      int  maxOffset = 0;
      for (int r = 0; r < 5; ++r) {
        int offset = (h[8 + r * 2] << 8) | h[9 + r * 2];
        if (offset < 0x18 || offset > 0x2000 || (offset & 1))
          valid = false;
        if (offset > maxOffset)
          maxOffset = offset;
      }
      if (maxOffset < OffIcon + IconSize)
        valid = false;
      if (!valid || i - 0x12 + OffIcon + IconSize > 65536)
        continue;
      static const uint16_t offsets[5] = { OffOpen, OffPrime, OffControl, OffStatus, OffClose };
      for (int r = 0; r < 5; ++r) {
        h[8 + r * 2] = offsets[r] >> 8;
        h[9 + r * 2] = offsets[r] & 0xff;
      }
      for (int w = 0; w < (DriverEnd - OffClose) / 2; ++w) {
        h[OffClose + w * 2]     = DriverCode[w] >> 8;
        h[OffClose + w * 2 + 1] = DriverCode[w] & 0xff;
      }
      for (int w = 0; w < IconSize / 4; ++w)
        for (int b = 0; b < 4; ++b)
          h[OffIcon + w * 4 + b] = HardDiskIcon[w] >> (24 - b * 8);
      m_driverAddress = 0x400000 + p * 0x10000 + (i - 0x12);
      // the ROM tests its checksum at power on (sad Mac 01): the first long is the sum of the words after it
      uint32_t sum = 0;
      for (int q = 0; q < 2; ++q)
        if (pages[q])
          for (int k = q == 0 ? 4 : 0; k < 65536; k += 2)
            sum += (pages[q][k] << 8) | pages[q][k + 1];
      romPage0[0] = sum >> 24;
      romPage0[1] = sum >> 16;
      romPage0[2] = sum >> 8;
      romPage0[3] = sum;
      return true;
    }
  }
  return false;
}


void MacDiskDriver::reset()
{
  m_vars = 0;
  for (int i = 0; i < DRIVES; ++i)
    m_drive[i].insertPending = false;
}


bool MacDiskDriver::insertDisk(int drive, char const * filename, bool writeProtected)
{
  ejectDisk(drive);
  auto d = &m_drive[drive];
  FILE * f = writeProtected ? nullptr : fopen(filename, "r+b");
  if (!f) {
    f = fopen(filename, "rb");
    writeProtected = true;
  }
  if (!f)
    return false;
  uint32_t dataOffset;
  uint32_t size = parseDiskImage(f, &dataOffset);
  if (size == 0) {
    fclose(f);
    return false;
  }
  setvbuf(f, nullptr, _IONBF, 0);
  d->file           = f;
  d->filename       = strdup(filename);
  d->dataOffset     = dataOffset;
  d->size           = size;
  d->writeProtected = writeProtected;
  // the driver is open: tell the Macintosh at the next VBL task
  d->insertPending  = m_vars != 0;
  return true;
}


void MacDiskDriver::ejectDisk(int drive)
{
  auto d = &m_drive[drive];
  if (d->file) {
    fclose(d->file);
    d->file = nullptr;
  }
  free(d->filename);
  d->filename      = nullptr;
  d->insertPending = false;
}


uint32_t MacDiskDriver::diskImageSize(char const * filename)
{
  auto f = fopen(filename, "rb");
  if (!f)
    return 0;
  uint32_t dataOffset;
  uint32_t r = parseDiskImage(f, &dataOffset);
  fclose(f);
  return r;
}


// drive queue element and its flags (bytes -4..-1: write protected, disk in place, installed, sides)
void MacDiskDriver::writeDriveFlags(MC68000 * cpu, int drive)
{
  auto d = &m_drive[drive];
  uint32_t el = m_vars + VarsDrives + drive * VarsDrive + 4;
  uint32_t blocks = d->file ? d->size / 512 : 0;
  cpu->poke8(el - 4, d->file && d->writeProtected ? 0x80 : 0x00);
  cpu->poke8(el - 3, d->file ? 1 : 0);
  cpu->poke8(el - 2, 1);
  cpu->poke8(el - 1, blocks > 800 ? 0x80 : 0x00);
  poke16(cpu, el + 12, blocks & 0xffff);     // dQDrvSz
  poke16(cpu, el + 14, blocks >> 16);        // dQDrvSz2
}


void MacDiskDriver::setupDrive(MC68000 * cpu, int drive)
{
  uint32_t el = m_vars + VarsDrives + drive * VarsDrive + 4;
  poke32(cpu, el + 0, 0);              // qLink
  poke16(cpu, el + 4, 1);              // qType: dQDrvSz2 is valid
  poke16(cpu, el + 6, drive + 1);      // dQDrive
  poke16(cpu, el + 8, SonyRefNum);     // dQRefNum
  poke16(cpu, el + 10, 0);             // dQFSID
  writeDriveFlags(cpu, drive);
  // AddDrive
  uint32_t tail = cpu->peek32(DrvQHdr + 6);
  if (cpu->peek32(DrvQHdr + 2) == 0)
    poke32(cpu, DrvQHdr + 2, el);
  else
    poke32(cpu, tail, el);
  poke32(cpu, DrvQHdr + 6, el);
  m_drive[drive].insertPending = m_drive[drive].file != nullptr;
}


bool MacDiskDriver::handleTrap(MC68000 * cpu)
{
  uint32_t pc = cpu->PC();
  if (pc < m_driverAddress + OffClose || pc >= m_driverAddress + DriverEnd)
    return false;
  uint16_t op = cpu->peek16(pc);
  if ((op & 0xff00) != 0xfe00)
    return false;
  cpu->setPC(pc + 2);
  uint32_t a0 = cpu->A(0);
  uint32_t a1 = cpu->A(1);
  switch (op & 0xff) {

    // open: A0 = variables (0 = not allocated)
    case 0:
      if (a0) {
        m_vars = a0;
        poke32(cpu, SonyVars, a0);
        poke16(cpu, a0 + VarsVBL + 4, 1);                           // qType = vType
        poke32(cpu, a0 + VarsVBL + 6, m_driverAddress + OffVBL);    // vblAddr
        poke16(cpu, a0 + VarsVBL + 10, 10);                         // vblCount
        poke16(cpu, a0 + VarsVBL + 12, 0);                          // vblPhase
        for (int i = 0; i < DRIVES; ++i)
          setupDrive(cpu, i);
        // Time Manager task (never primed), at the place of the ROM driver task: _InsTime appends it to the queue
        uint32_t tm = a0 + VarsTMTask;
        poke32(cpu, tm + 6, m_driverAddress + OffClose + 2);     // tmAddr: an RTS
        uint32_t tv = cpu->peek32(TimeVars);
        if (tv && tv < 0x400000) {
          uint32_t q = tv + 8;
          if (cpu->peek32(q + 2) == 0)
            poke32(cpu, q + 2, tm);
          else
            poke32(cpu, cpu->peek32(q + 6), tm);
          poke32(cpu, q + 6, tm);
        }
        cpu->setA(0, a0 + VarsVBL);   // the driver code passes A0 to _VInstall
      }
      break;

    // prime, control, status: A0 = parameter block, A1 = DCE
    case 1:
    case 2:
    case 3:
    {
      int16_t r = (op & 0xff) == 1 ? prime(cpu, a0, a1) : (op & 0xff) == 2 ? control(cpu, a0, a1) : status(cpu, a0, a1);
      cpu->setD(0, (int32_t) r);
      if (cpu->peek16(a0 + ioTrap) & 0x0200)
        poke16(cpu, a0 + ioResult, r);    // immediate call: no IODone
      break;
    }

    // VBL task: A0 = task
    case 4:
    {
      poke16(cpu, a0 + 10, 10);
      int drive = 0;
      for (int i = 0; i < DRIVES; ++i)
        if (m_drive[i].insertPending) {
          m_drive[i].insertPending = false;
          writeDriveFlags(cpu, i);
          drive = i + 1;
          break;
        }
      cpu->setD(0, drive);
      break;
    }
  }
  return true;
}


void MacDiskDriver::copyToMac(MC68000 * cpu, uint32_t address, uint8_t const * src, int size)
{
  while (size > 0) {
    address &= 0xffffff;
    int len = 0x10000 - (address & 0xffff);
    if (len > size)
      len = size;
    uint8_t * page = cpu->writePage(address >> 16);
    if (page)
      memcpy(page + (address & 0xffff), src, len);
    else
      for (int i = 0; i < len; ++i)
        cpu->poke8(address + i, src[i]);
    address += len;
    src     += len;
    size    -= len;
  }
}


void MacDiskDriver::copyFromMac(MC68000 * cpu, uint32_t address, uint8_t * dst, int size)
{
  while (size > 0) {
    address &= 0xffffff;
    int len = 0x10000 - (address & 0xffff);
    if (len > size)
      len = size;
    uint8_t * page = cpu->readPage(address >> 16);
    if (page)
      memcpy(dst, page + (address & 0xffff), len);
    else
      for (int i = 0; i < len; ++i)
        dst[i] = cpu->peek8(address + i);
    address += len;
    dst     += len;
    size    -= len;
  }
}


int16_t MacDiskDriver::prime(MC68000 * cpu, uint32_t pb, uint32_t dce)
{
  int drive = (int16_t) cpu->peek16(pb + ioVRefNum) - 1;
  if (drive < 0 || drive >= DRIVES)
    return nsDrvErr;
  auto d = &m_drive[drive];
  poke32(cpu, pb + ioActCount, 0);
  if (!d->file)
    return offLinErr;
  bool write = (cpu->peek16(pb + ioTrap) & 0xff) == 3;   // _Write = A003
  if (write && d->writeProtected)
    return wPrErr;
  uint32_t buffer   = cpu->peek32(pb + ioBuffer);
  uint32_t count    = cpu->peek32(pb + ioReqCount);
  uint32_t position = cpu->peek32(dce + dCtlPosition);
  int16_t  result   = noErr;
  if (position >= d->size)
    return eofErr;
  if (count > d->size - position) {
    count  = d->size - position;
    result = eofErr;
  }
  // through an internal buffer: the Macintosh memory may be in PSRAM (SD card DMA)
  uint8_t * buf = m_buffer;
  uint32_t done = 0;
  if (fseek(d->file, d->dataOffset + position, SEEK_SET) != 0)
    return ioErr;
  while (done < count) {
    uint32_t len = count - done < BUFFERSIZE ? count - done : BUFFERSIZE;
    if (write) {
      copyFromMac(cpu, buffer + done, buf, len);
      if (fwrite(buf, 1, len, d->file) != len) {
        result = ioErr;
        break;
      }
    } else {
      if (fread(buf, 1, len, d->file) != len) {
        result = ioErr;
        break;
      }
      copyToMac(cpu, buffer + done, buf, len);
    }
    done += len;
  }
  if (write)
    fflush(d->file);
  poke32(cpu, pb + ioActCount, done);
  poke32(cpu, dce + dCtlPosition, position + done);
  return result;
}


int16_t MacDiskDriver::control(MC68000 * cpu, uint32_t pb, uint32_t dce)
{
  int code = cpu->peek16(pb + csCode);
  if (code == 1 || code == 65 || code == 8 || code == 9)      // killIO, accRun, tag buffer, track cache
    return noErr;
  int drive = (int16_t) cpu->peek16(pb + ioVRefNum) - 1;
  if (drive < 0 || drive >= DRIVES)
    return nsDrvErr;
  auto d = &m_drive[drive];
  switch (code) {
    case 5:     // verify
    case 6:     // format
      if (!d->file)
        return offLinErr;
      return code == 6 && d->writeProtected ? wPrErr : noErr;
    case 21:    // drive icon
    case 22:    // media icon
      // floppies: the icon of the Finder
      if (!d->file || d->size <= 1474560)
        return controlErr;
      poke32(cpu, pb + csParam, m_driverAddress + OffIcon);
      return noErr;
    case 7:     // eject
      if (d->file) {
        ejectDisk(drive);
        if (m_vars)
          writeDriveFlags(cpu, drive);
        if (m_ejectCallback)
          m_ejectCallback(m_ejectContext, drive);
      }
      return noErr;
    default:
      return controlErr;
  }
}


int16_t MacDiskDriver::status(MC68000 * cpu, uint32_t pb, uint32_t dce)
{
  int code = cpu->peek16(pb + csCode);
  int drive = (int16_t) cpu->peek16(pb + ioVRefNum) - 1;
  if (drive < 0 || drive >= DRIVES)
    return nsDrvErr;
  if (code != 8 || !m_vars)
    return statusErr;
  // drive status: current track, the 4 flag bytes, the drive queue element, two sided format, needs flush, errors
  uint32_t el = m_vars + VarsDrives + drive * VarsDrive + 4;
  uint32_t p  = pb + csParam;
  poke16(cpu, p, 0);
  for (int i = 0; i < 4; ++i)
    cpu->poke8(p + 2 + i, cpu->peek8(el - 4 + i));
  for (int i = 0; i < 12; ++i)
    cpu->poke8(p + 6 + i, cpu->peek8(el + i));
  cpu->poke8(p + 18, cpu->peek8(el - 1));
  cpu->poke8(p + 19, 0);
  poke16(cpu, p + 20, 0);
  return noErr;
}


} // namespace fabgl
