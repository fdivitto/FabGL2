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

#include "harddisk.h"


namespace st {


// SCSI sense codes
constexpr uint8_t SENSE_NONE           = 0x00;
constexpr uint8_t SENSE_ERROR          = 0x03;
constexpr uint8_t SENSE_ILLEGAL        = 0x05;
constexpr uint8_t SENSE_PROTECTED      = 0x07;

constexpr uint8_t STATUS_OK            = 0;
constexpr uint8_t STATUS_CHECK         = 2;

// BIOS errors
constexpr int32_t E_UNITNOTREADY       = -2;
constexpr int32_t E_WRITE              = -10;
constexpr int32_t E_READ               = -11;
constexpr int32_t E_PROTECTED          = -13;

// system variables
constexpr uint32_t bootdev             = 0x446;
constexpr uint32_t hdv_bpb             = 0x472;
constexpr uint32_t hdv_rw              = 0x476;
constexpr uint32_t hdv_mediach         = 0x47e;
constexpr uint32_t bufl                = 0x4b2;
constexpr uint32_t drvbits             = 0x4c2;
constexpr uint32_t pun_ptr             = 0x516;

// driver in the RAM of the ST: functions (a line F instruction and RTS), description of the partitions for the disk
// utilities, BPB of each partition, buffers of the GEMDOS
constexpr int OffBPB       = 0x00;
constexpr int OffRW        = 0x04;
constexpr int OffMediach   = 0x08;
constexpr int OffPUN       = 0x10;
constexpr int OffBPBs      = 0x80;
constexpr int BPBSize      = 32;
constexpr int OffBCBs      = OffBPBs + 14 * BPBSize;
constexpr int BCBS         = 4;
constexpr int BCBSize      = 20;
constexpr int OffBuffers   = OffBCBs + BCBS * BCBSize;


static uint16_t le16(uint8_t const * p)  { return p[0] | (p[1] << 8); }
static uint32_t le32(uint8_t const * p)  { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t) p[3] << 24); }
static uint32_t be32(uint8_t const * p)  { return ((uint32_t) p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

static void setLE16(uint8_t * p, uint16_t v)  { p[0] = v; p[1] = v >> 8; }
static void setLE32(uint8_t * p, uint32_t v)  { setLE16(p, v); setLE16(p + 2, v >> 16); }
static void setBE16(uint8_t * p, uint16_t v)  { p[0] = v >> 8; p[1] = v; }
static void setBE32(uint8_t * p, uint32_t v)  { setBE16(p, v >> 16); setBE16(p + 2, v); }


// a boot sector is executed when the sum of its words is 0x1234
static uint16_t checksum(uint8_t const * sector)
{
  uint16_t sum = 0;
  for (int i = 0; i < 512; i += 2)
    sum += (sector[i] << 8) | sector[i + 1];
  return sum;
}


HardDisks::HardDisks()
  : m_buffer(nullptr),
    m_ram(nullptr),
    m_ramSize(0),
    m_length(0),
    m_target(0),
    m_status(0),
    m_hostDriver(false),
    m_installing(false),
    m_driver(0),
    m_partitions(0),
    m_maxSectorSize(512)
{
  memset(m_unit, 0, sizeof(m_unit));
  memset(m_sense, 0, sizeof(m_sense));
}


HardDisks::~HardDisks()
{
  for (int i = 0; i < HARDDISKS; ++i)
    remove(i);
  free(m_buffer);
}


void HardDisks::put16(uint32_t address, uint16_t value)  { setBE16(m_ram + address, value); }
void HardDisks::put32(uint32_t address, uint32_t value)  { setBE32(m_ram + address, value); }
uint32_t HardDisks::get32(uint32_t address)              { return be32(m_ram + address); }



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// images


bool HardDisks::checkImage(char const * filename, int64_t * size)
{
  auto f = fopen(filename, "rb");
  if (!f)
    return false;
  fseek(f, 0, SEEK_END);
  *size = ftell(f);
  fclose(f);
  return *size >= 64 * 512 && (*size & 511) == 0;
}


bool HardDisks::insert(int unit, char const * filename)
{
  remove(unit);
  int64_t size;
  if (!checkImage(filename, &size))
    return false;
  if (!m_buffer)
    m_buffer = (uint8_t *) malloc(CHUNK * 512);
  if (!m_buffer)
    return false;
  // opened twice: FatFs goes quickly to any position (fast seek) only in the files opened for reading
  auto & u = m_unit[unit];
  u.reader = fopen(filename, "rb");
  if (!u.reader)
    return false;
  u.file = fopen(filename, "r+b");
  u.writeProtected = !u.file;
  if (u.file)
    setvbuf(u.file, nullptr, _IONBF, 0);
  else
    u.file = u.reader;
  setvbuf(u.reader, nullptr, _IONBF, 0);
  u.sectors = size / 512;
  return true;
}


void HardDisks::remove(int unit)
{
  auto & u = m_unit[unit];
  if (u.file && u.file != u.reader)
    fclose(u.file);
  if (u.reader)
    fclose(u.reader);
  memset(&u, 0, sizeof(u));
}


// the RAM of the ST is in PSRAM: the data go through a buffer in internal RAM
bool HardDisks::transfer(int unit, uint32_t sector, uint32_t count, uint8_t * data, bool write)
{
  auto & u = m_unit[unit];
  if (sector > u.sectors || count > u.sectors - sector || (write && u.writeProtected))
    return false;
  auto f = write ? u.file : u.reader;
  if (fseek(f, sector * 512, SEEK_SET))
    return false;
  while (count) {
    uint32_t n    = count < CHUNK ? count : CHUNK;
    size_t   size = n * 512;
    if (write) {
      memcpy(m_buffer, data, size);
      if (fwrite(m_buffer, 1, size, f) != size)
        return false;
    } else {
      if (fread(m_buffer, 1, size, f) != size)
        return false;
      memcpy(data, m_buffer, size);
    }
    data  += size;
    count -= n;
  }
  return !write || fflush(f) == 0;
}


bool HardDisks::create(char const * filename, int MB)
{
  if (MB < MIN_CREATE_MB || MB > MAX_CREATE_MB)
    return false;

  // TOS wants clusters of two sectors and no more than 32766 of them: 32 MB. Bigger partitions need bigger sectors, that
  // macOS doesn't read
  constexpr uint32_t FIRST         = 64;       // first sector of the first partition
  constexpr uint32_t ROOTENTRIES   = 512;
  constexpr uint32_t ROOTSECTORS   = ROOTENTRIES * 32 / 512;
  constexpr int      BUFFERSECTORS = 8;
  int      partitions = (MB + 31) / 32;
  uint32_t total      = MB * 2048;
  uint32_t sectors    = ((total - FIRST) / partitions) & ~1;
  uint32_t FATSectors = ((sectors / 2 + 2) * 2 + 511) / 512;

  auto buffer = (uint8_t *) calloc(BUFFERSECTORS, 512);
  if (!buffer)
    return false;
  auto f = fopen(filename, "wb");
  if (!f) {
    free(buffer);
    return false;
  }

  auto write = [&](uint32_t sector, int count) {
    return fseek(f, sector * 512, SEEK_SET) == 0 && fwrite(buffer, 512, count, f) == (size_t) count;
  };

  // first the size: a write at the end allocates the file without filling it
  bool ok = write(total - 1, 1) && write(0, 1);

  for (int i = 0; i < partitions; ++i) {
    uint32_t start = FIRST + i * sectors;

    // everything before the data: zeros
    memset(buffer, 0, BUFFERSECTORS * 512);
    uint32_t size = 1 + 2 * FATSectors + ROOTSECTORS;
    for (uint32_t done = 0; ok && done < size; done += BUFFERSECTORS)
      ok = write(start + done, size - done < BUFFERSECTORS ? size - done : BUFFERSECTORS);

    // boot sector
    buffer[0] = 0xeb; buffer[1] = 0x3c; buffer[2] = 0x90;
    memcpy(buffer + 3, "FABGL2  ", 8);
    setLE16(buffer + 0x0b, 512);
    buffer[0x0d] = 2;
    setLE16(buffer + 0x0e, 1);
    buffer[0x10] = 2;
    setLE16(buffer + 0x11, ROOTENTRIES);
    setLE16(buffer + 0x13, sectors);
    buffer[0x15] = 0xf8;
    setLE16(buffer + 0x16, FATSectors);
    setLE16(buffer + 0x18, 63);
    setLE16(buffer + 0x1a, 255);
    setLE32(buffer + 0x1c, start);
    buffer[0x24] = 0x80;
    buffer[0x26] = 0x29;
    setLE32(buffer + 0x27, 0x20261231 + i);
    memcpy(buffer + 0x2b, "ATARI ST   FAT16   ", 19);
    buffer[0x2b + 9] = 'C' + i;
    buffer[0x1fe] = 0x55;
    buffer[0x1ff] = 0xaa;
    ok = ok && write(start, 1);

    // the two FATs
    memset(buffer, 0, 512);
    setLE32(buffer, 0xfffffff8);
    ok = ok && write(start + 1, 1) && write(start + 1 + FATSectors, 1);
  }

  // table of the partitions
  memset(buffer, 0, 512);
  for (int i = 0; i < partitions; ++i) {
    auto p = buffer + 0x1be + i * 16;
    p[1] = 1; p[2] = 1;                 // CHS, not used
    p[4] = 0x04;
    p[5] = 0xfe; p[6] = 0xff; p[7] = 0xff;
    setLE32(p + 8, FIRST + i * sectors);
    setLE32(p + 12, sectors);
  }
  buffer[0x1fe] = 0x55;
  buffer[0x1ff] = 0xaa;
  ok = ok && write(0, 1);

  ok = fclose(f) == 0 && ok;
  free(buffer);
  if (!ok)
    ::remove(filename);
  return ok;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ACSI


void HardDisks::reset(uint8_t * ram, uint32_t ramSize, bool hostDriver)
{
  m_ram        = ram;
  m_ramSize    = ramSize;
  m_length     = 0;
  m_status     = STATUS_OK;
  m_driver     = 0;
  m_partitions = 0;
  memset(m_sense, 0, sizeof(m_sense));
  m_hostDriver = hostDriver;
  m_installing = false;
}


bool HardDisks::command(uint8_t value, bool first, uint32_t * address, uint8_t * sectors)
{
  if (first) {
    m_length  = 0;
    m_target  = value >> 5;
    value    &= 0x1f;
  } else if (!m_length)
    return false;
  if (!present(m_target)) {
    m_length = 0;
    return false;
  }
  m_command[m_length++] = value;

  // ICD extension: 0x1f and then the SCSI command
  bool    extended = m_command[0] == 0x1f;
  int     size     = 6;
  if (extended) {
    static const uint8_t SIZE[8] = { 6, 10, 10, 6, 6, 12, 6, 6 };
    size = m_length < 2 ? 16 : 1 + SIZE[m_command[1] >> 5];
  }
  if (m_length == size) {
    if (extended)
      memmove(m_command, m_command + 1, size - 1);
    m_length = 0;
    int sense         = execute(address, sectors);
    m_sense[m_target] = sense;
    m_status          = sense ? STATUS_CHECK : STATUS_OK;
  }
  return true;
}


bool HardDisks::reply(uint8_t const * data, int size, uint32_t * address)
{
  if (*address + size > m_ramSize)
    return false;
  memcpy(m_ram + *address, data, size);
  *address += size;
  return true;
}


// returns the sense code
int HardDisks::execute(uint32_t * address, uint8_t * sectors)
{
  auto     c   = m_command;
  auto &   u   = m_unit[m_target];
  int      LUN = c[1] >> 5;
  uint32_t sector, count;
  uint8_t  data[36] = { };

  if (LUN && c[0] != 0x03 && c[0] != 0x12)
    return SENSE_ILLEGAL;

  switch (c[0]) {

    case 0x00:    // test unit ready
    case 0x01:    // rezero
    case 0x0b:    // seek
    case 0x15:    // mode select
    case 0x1b:    // start, stop
    case 0x2f:    // verify
      return SENSE_NONE;

    case 0x03:    // request sense
    {
      int size = c[4] ? c[4] : 4;
      data[0]  = size > 4 ? 0x70 : m_sense[m_target];
      data[2]  = m_sense[m_target];
      data[7]  = 10;
      return reply(data, size < 18 ? size : 18, address) ? SENSE_NONE : SENSE_ERROR;
    }

    case 0x12:    // inquiry
      data[0] = LUN ? 0x7f : 0x00;
      data[2] = 1;
      data[4] = 31;
      memcpy(data + 8, "FabGL   Hard Disk       1.0 ", 28);
      return reply(data, c[4] < 36 ? c[4] : 36, address) ? SENSE_NONE : SENSE_ERROR;

    case 0x1a:    // mode sense: only the size
      data[0] = 11;
      data[2] = u.writeProtected ? 0x80 : 0;
      data[3] = 8;
      data[5] = u.sectors >> 16;
      data[6] = u.sectors >> 8;
      data[7] = u.sectors;
      data[10] = 2;
      return reply(data, c[4] < 12 ? c[4] : 12, address) ? SENSE_NONE : SENSE_ERROR;

    case 0x25:    // read capacity
      setBE32(data, u.sectors - 1);
      setBE32(data + 4, 512);
      return reply(data, 8, address) ? SENSE_NONE : SENSE_ERROR;

    case 0x08:    // read, write
    case 0x0a:
      sector = ((c[1] & 0x1f) << 16) | (c[2] << 8) | c[3];
      count  = c[4] ? c[4] : 256;
      break;

    case 0x28:
    case 0x2a:
      sector = be32(c + 2);
      count  = (c[7] << 8) | c[8];
      break;

    default:
      return SENSE_ILLEGAL;
  }

  bool write = c[0] & 2;
  if (write && u.writeProtected)
    return SENSE_PROTECTED;
  if (sector > u.sectors || count > u.sectors - sector)
    return SENSE_ILLEGAL;
  // the DMA stops when its counter is 0
  if (count > *sectors)
    count = *sectors;
  if (*address + count * 512 > m_ramSize)
    return SENSE_ERROR;
  auto data512 = m_ram + *address;
  if (!transfer(m_target, sector, count, data512, write))
    return SENSE_ERROR;
  if (!write && sector == 0 && count && m_hostDriver)
    bootSector(data512);
  *address += count * 512;
  *sectors -= count;
  return SENSE_NONE;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// driver for the TOS


// The TOS is reading the first sector of a disk: if it can't boot, replaces it with the program that installs the driver
bool HardDisks::bootSector(uint8_t * sector)
{
  m_hostDriver = false;         // only the first disk
  if (checksum(sector) == 0x1234)
    return false;
  scan();
  if (!m_partitions)
    return false;

  uint32_t size = OffBuffers + BCBS * m_maxSectorSize;
  static const uint16_t CODE[] = {
    0x2f3c, 0x0000, 0x0000,     //   move.l  #size,-(sp)
    0x3f3c, 0x0048,             //   move.w  #$48,-(sp)     ; Malloc
    0x4e41,                     //   trap    #1
    0x5c8f,                     //   addq.l  #6,sp
    0x4a80,                     //   tst.l   d0
    0x6710,                     //   beq.s   exit
    0x2040,                     //   movea.l d0,a0
    0xfe00,                     //   host: install at A0
    0x3f3c, 0x0002,             //   move.w  #2,-(sp)       ; C:
    0x3f3c, 0x000e,             //   move.w  #$0e,-(sp)     ; Dsetdrv
    0x4e41,                     //   trap    #1
    0x588f,                     //   addq.l  #4,sp
    0x4e75,                     // exit: rts
  };
  memset(sector, 0, 512);
  for (unsigned i = 0; i < sizeof(CODE) / 2; ++i)
    setBE16(sector + i * 2, CODE[i]);
  setBE32(sector + 2, size);
  setBE16(sector + 510, 0x1234 - checksum(sector));
  m_installing = true;
  return true;
}


void HardDisks::addPartition(int unit, uint32_t start, uint32_t size, bool FAT12)
{
  uint8_t s[512];
  if (m_partitions == MAXPARTITIONS || !transfer(unit, start, 1, s, false))
    return;
  auto & p = m_partition[m_partitions++];
  memset(&p, 0, sizeof(p));
  p.unit  = unit;
  p.start = start;
  p.size  = size;

  uint32_t sectorSize = le16(s + 0x0b);
  uint32_t cluster    = s[0x0d];
  uint32_t reserved   = le16(s + 0x0e);
  uint32_t FATs       = s[0x10];
  uint32_t root       = le16(s + 0x11);
  uint32_t sectors    = le16(s + 0x13);
  uint32_t FATSectors = le16(s + 0x16);
  if (!sectors)
    sectors = le32(s + 0x20);
  // a partition that the GEMDOS can't use keeps its letter
  if (sectorSize < 512 || sectorSize > 16384 || (sectorSize & (sectorSize - 1)) || !cluster || (cluster & (cluster - 1)) ||
      cluster * sectorSize > 32768 || !reserved || FATs < 1 || FATs > 2 || !root || !FATSectors)
    return;
  uint32_t rootSectors = (root * 32 + sectorSize - 1) / sectorSize;
  uint32_t dataStart   = reserved + FATs * FATSectors + rootSectors;
  if (sectors <= dataStart || dataStart > 65535)
    return;
  uint32_t clusters = (sectors - dataStart) / cluster;
  p.FAT16          = !FAT12;
  // Rwabs has 16 bits for the number of the sector, the GEMDOS 15 for the one of the cluster
  if (sectors > 65536)
    clusters = (65536 - dataStart) / cluster;
  p.clusters       = clusters < 32766 ? clusters : 32766;
  p.sectorSize     = sectorSize;
  p.clusterSectors = cluster;
  p.rootSectors    = rootSectors;
  p.FATSectors     = FATSectors;
  p.FATStart       = reserved + (FATs - 1) * FATSectors;
  p.dataStart      = dataStart;
  p.singleFAT      = FATs == 1;
  // a wrong size would make the file system write out of the partition
  p.valid          = sectors <= 65536 && clusters <= 32766 && (uint64_t) sectors * (sectorSize / 512) <= size;
  if (p.valid && (int) sectorSize > m_maxSectorSize)
    m_maxSectorSize = sectorSize;
}


void HardDisks::scanMBR(int unit, uint8_t * s)
{
  uint32_t base = 0, extended = 0;
  for (int tables = 0; tables < MAXPARTITIONS; ++tables) {
    uint32_t next = 0;
    for (int i = 0; i < 4; ++i) {
      auto     e     = s + 0x1be + i * 16;
      uint32_t start = le32(e + 8);
      uint32_t size  = le32(e + 12);
      if (!size)
        continue;
      switch (e[4]) {
        case 0x05:
        case 0x0f:
          if (!next)
            next = start + extended;
          break;
        case 0x01:
        case 0x04:
        case 0x06:
        case 0x0e:
          addPartition(unit, base + start, size, e[4] == 0x01);
          break;
      }
    }
    if (!next || !transfer(unit, next, 1, s, false) || s[0x1fe] != 0x55 || s[0x1ff] != 0xaa)
      break;
    if (!extended)
      extended = next;
    base = next;
  }
}


void HardDisks::scanAtari(int unit, uint8_t * root)
{
  auto isID = [](uint8_t const * e, char const * ID) { return (e[0] & 1) && memcmp(e + 1, ID, 3) == 0; };
  for (int i = 0; i < 4; ++i) {
    auto     e     = root + 0x1c6 + i * 12;
    uint32_t start = be32(e + 4);
    uint32_t size  = be32(e + 8);
    if (!start || start >= m_unit[unit].sectors)
      continue;
    if (isID(e, "GEM") || isID(e, "BGM"))
      addPartition(unit, start, size, false);
    else if (isID(e, "XGM")) {
      uint8_t  s[512];
      uint32_t table = start;
      for (int n = 0; n < MAXPARTITIONS && transfer(unit, table, 1, s, false); ++n) {
        auto e = s + 0x1c6;
        if (!isID(e, "GEM") && !isID(e, "BGM"))
          break;
        addPartition(unit, table + be32(e + 4), be32(e + 8), false);
        e += 12;
        if (!isID(e, "XGM"))
          break;
        table = start + be32(e + 4);
      }
    }
  }
}


void HardDisks::scan()
{
  m_partitions    = 0;
  m_maxSectorSize = 512;
  uint8_t s[512];
  for (int unit = 0; unit < HARDDISKS; ++unit) {
    if (!present(unit) || !transfer(unit, 0, 1, s, false))
      continue;
    if (s[0x1fe] == 0x55 && s[0x1ff] == 0xaa) {
      uint32_t sectorSize = le16(s + 0x0b);
      if (sectorSize >= 512 && !(sectorSize & (sectorSize - 1)) && s[0x0d] && le16(s + 0x0e) && (s[0x10] == 1 || s[0x10] == 2)) {
        // no partitions
        uint32_t sectors = le16(s + 0x13) ? le16(s + 0x13) : le32(s + 0x20);
        addPartition(unit, 0, m_unit[unit].sectors, sectors / s[0x0d] < 4085);
      } else
        scanMBR(unit, s);
    } else
      scanAtari(unit, s);
  }
}


void HardDisks::install(uint32_t base)
{
  if (!m_partitions || (base & 1) || base + OffBuffers + BCBS * m_maxSectorSize > m_ramSize)
    return;
  memset(m_ram + base, 0, OffBuffers);
  static const uint32_t VECTORS[3] = { hdv_bpb, hdv_rw, hdv_mediach };
  for (int i = 0; i < 3; ++i) {
    put16(base + i * 4, 0xfe01 + i);
    put16(base + i * 4 + 2, 0x4e75);
    m_oldVector[i] = get32(VECTORS[i]);
    put32(VECTORS[i], base + i * 4);
  }
  m_driver = base;

  // partitions, like the driver of Atari does (AHDI 3)
  uint32_t pun = base + OffPUN;
  put16(pun, m_partitions + 2);
  memset(m_ram + pun + 2, 0xff, 16);
  uint32_t drives = get32(drvbits);
  for (int i = 0; i < m_partitions; ++i) {
    auto const & p = m_partition[i];
    m_ram[pun + 2 + 2 + i] = p.unit;
    put32(pun + 18 + (2 + i) * 4, p.start);
    drives |= 4 << i;
    if (p.valid) {
      uint32_t b = base + OffBPBs + i * BPBSize;
      uint16_t const values[] = { p.sectorSize, p.clusterSectors, (uint16_t)(p.sectorSize * p.clusterSectors), p.rootSectors, p.FATSectors,
                                  p.FATStart, p.dataStart, p.clusters, (uint16_t)((p.FAT16 ? 1 : 0) | (p.singleFAT ? 2 : 0)) };
      for (int j = 0; j < 9; ++j)
        put16(b + j * 2, values[j]);
    }
  }
  put32(pun + 82, 0x41484449);                // "AHDI"
  put32(pun + 86, pun + 82);
  put16(pun + 90, 0x0300);
  put16(pun + 92, m_maxSectorSize);
  put32(pun_ptr, pun);
  put32(drvbits, drives);
  put16(bootdev, 2);

  // buffers for the biggest sector: two for the FATs, two for the data
  for (int i = 0; i < BCBS; ++i) {
    uint32_t b = base + OffBCBs + i * BCBSize;
    put32(b, i & 1 ? 0 : b + BCBSize);
    put16(b + 4, 0xffff);
    put32(b + 16, base + OffBuffers + i * m_maxSectorSize);
  }
  put32(bufl, base + OffBCBs);
  put32(bufl + 4, base + OffBCBs + 2 * BCBSize);
}


// Rwabs(rw, buffer, count, sector, drive [, long sector])
void HardDisks::readWrite(fabgl::MC68000 * CPU)
{
  uint32_t sp     = CPU->A(7);
  int      rw     = CPU->peek16(sp + 4);
  uint32_t buffer = CPU->peek32(sp + 6) & 0xffffff;
  uint32_t count  = CPU->peek16(sp + 10);
  uint32_t sector = CPU->peek16(sp + 12);
  int      drive  = CPU->peek16(sp + 14);
  if (sector == 0xffff)
    sector = CPU->peek32(sp + 16);

  int      unit;
  uint32_t scale = 1, start = 0, size;
  if (rw & 8) {
    // sectors of the whole disk
    unit = drive - 2;
    if (unit < 0 || !present(unit)) {
      CPU->setD(0, E_UNITNOTREADY);
      return;
    }
    size = m_unit[unit].sectors;
  } else {
    auto const & p = m_partition[drive - 2];
    if (!p.valid) {
      CPU->setD(0, E_UNITNOTREADY);
      return;
    }
    unit  = p.unit;
    start = p.start;
    size  = p.size;
    scale = p.sectorSize / 512;
  }
  bool write = rw & 1;
  int32_t r  = 0;
  if (write && m_unit[unit].writeProtected)
    r = E_PROTECTED;
  else if ((uint64_t)(sector) * scale + count * scale > size || buffer + (uint64_t) count * scale * 512 > m_ramSize ||
           !transfer(unit, start + sector * scale, count * scale, m_ram + buffer, write))
    r = write ? E_WRITE : E_READ;
  CPU->setD(0, r);
}


bool HardDisks::handleTrap(fabgl::MC68000 * CPU)
{
  if (!m_partitions)
    return false;
  uint32_t PC = CPU->PC();
  uint16_t op = CPU->peek16(PC);
  if (m_installing && op == 0xfe00 && PC < m_ramSize) {
    m_installing = false;
    CPU->setPC(PC + 2);
    install(CPU->A(0));
    return true;
  }
  if (!m_driver || PC < m_driver || PC > m_driver + OffMediach || (op & 0xfffc) != 0xfe00)
    return false;

  int function = (PC - m_driver) >> 2;
  uint32_t sp  = CPU->A(7);
  int drive    = CPU->peek16(sp + (function == 1 ? 14 : 4));
  bool physical = function == 1 && (CPU->peek16(sp + 4) & 8);
  if (!physical && (drive < 2 || drive >= m_partitions + 2)) {
    CPU->setPC(m_oldVector[function]);        // floppy disks
    return true;
  }
  CPU->setPC(PC + 2);
  switch (function) {
    case 0:
      CPU->setD(0, m_partition[drive - 2].valid ? m_driver + OffBPBs + (drive - 2) * BPBSize : 0);
      break;
    case 1:
      readWrite(CPU);
      break;
    case 2:
      CPU->setD(0, 0);
      break;
  }
  return true;
}


} // namespace st
