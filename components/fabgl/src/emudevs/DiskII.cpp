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
#include <strings.h>

#include "esp_heap_caps.h"

#include "DiskII.h"


#pragma GCC optimize ("O2")


namespace fabgl {


static constexpr int TRACKS        = 35;
static constexpr int SECTORS       = 16;
static constexpr int SECTOR_SIZE   = 256;
static constexpr int TRACK_BYTES   = SECTORS * SECTOR_SIZE;
static constexpr int NIB_TRACK     = 6656;
static constexpr int MAX_POSITION  = 39 * 4 + 3;
static constexpr int BIT_TIME      = 32;           // 4 CPU cycles, in units of 1/8
static constexpr uint32_t STOP_DELAY = 1020484;    // the motor runs for a second after the switch off


// 6 and 2 encoding: the 64 valid nibbles
static const uint8_t Encode62[64] = {
  0x96, 0x97, 0x9a, 0x9b, 0x9d, 0x9e, 0x9f, 0xa6, 0xa7, 0xab, 0xac, 0xad, 0xae, 0xaf, 0xb2, 0xb3,
  0xb4, 0xb5, 0xb6, 0xb7, 0xb9, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf, 0xcb, 0xcd, 0xce, 0xcf, 0xd3,
  0xd6, 0xd7, 0xd9, 0xda, 0xdb, 0xdc, 0xdd, 0xde, 0xdf, 0xe5, 0xe6, 0xe7, 0xe9, 0xea, 0xeb, 0xec,
  0xed, 0xee, 0xef, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf9, 0xfa, 0xfb, 0xfc, 0xfd, 0xfe, 0xff,
};


// sector number written on the disk -> position in the track of the image
static const uint8_t DOSOrderMap[16]    = { 0x0, 0x7, 0xe, 0x6, 0xd, 0x5, 0xc, 0x4, 0xb, 0x3, 0xa, 0x2, 0x9, 0x1, 0x8, 0xf };
static const uint8_t ProDOSOrderMap[16] = { 0x0, 0x8, 0x1, 0x9, 0x2, 0xa, 0x3, 0xb, 0x4, 0xc, 0x5, 0xd, 0x6, 0xe, 0x7, 0xf };


static uint32_t get32(uint8_t const * p)
{
  return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t) p[3] << 24);
}


static int get16(uint8_t const * p)
{
  return p[0] | (p[1] << 8);
}


static bool readAt(FILE * file, uint32_t offset, void * dest, int size)
{
  return fseek(file, offset, SEEK_SET) == 0 && fread(dest, 1, size, file) == (size_t) size;
}


DiskII::DiskII()
  : m_selected(0), m_phases(0), m_motor(false), m_spinning(false), m_motorOff(0), m_Q6(false), m_Q7(false),
    m_track(nullptr), m_sectors(nullptr), m_trackBits(0), m_trackIndex(-1), m_trackDrive(-1), m_dirty(false), m_bitPos(0),
    m_lastCycles(0), m_timeAcc(0), m_data(0), m_hold(0), m_window(0), m_random(0x2545f491)
{
  memset(m_drive, 0, sizeof(m_drive));
}


DiskII::~DiskII()
{
  for (int i = 0; i < DRIVES; ++i)
    eject(i);
  heap_caps_free(m_track);
  heap_caps_free(m_sectors);
}


bool DiskII::begin()
{
  // internal RAM: the SD card reads and writes them directly
  if (!m_track)
    m_track = (uint8_t *) heap_caps_malloc(TRACK_SIZE, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  if (!m_sectors)
    m_sectors = (uint8_t *) heap_caps_malloc(TRACK_BYTES, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  return m_track && m_sectors;
}


void DiskII::reset()
{
  if (m_motor)
    m_motorOff = m_lastCycles;
  m_motor    = false;
  m_phases   = 0;
  m_Q6       = false;
  m_Q7       = false;
  m_selected = 0;
  m_hold     = 0;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// images


bool DiskII::parseWOZ(FILE * file, Drive * drive)
{
  uint8_t header[12];
  if (!readAt(file, 0, header, 12) || memcmp(header, "WOZ", 3) != 0 || (header[3] != '1' && header[3] != '2') || header[4] != 0xff)
    return false;
  drive->wozVersion = header[3] - '0';
  drive->bitTiming  = BIT_TIME;
  bool info = false, tmap = false;
  drive->wozTRKS = 0;
  uint32_t pos = 12;
  uint8_t chunk[8];
  while (readAt(file, pos, chunk, 8)) {
    uint32_t size = get32(chunk + 4);
    pos += 8;
    if (memcmp(chunk, "INFO", 4) == 0) {
      uint8_t data[60];
      if (size < sizeof(data) || !readAt(file, pos, data, sizeof(data)) || data[1] != 1)
        return false;   // 3.5" disk
      info = true;
      if (data[2])
        drive->writeProtected = true;
      if (data[0] >= 2 && data[39] >= 24 && data[39] <= 40)
        drive->bitTiming = data[39];
    } else if (memcmp(chunk, "TMAP", 4) == 0) {
      if (drive->wozTMAP && !readAt(file, pos, drive->wozTMAP, 160))
        return false;
      tmap = true;
    } else if (memcmp(chunk, "TRKS", 4) == 0) {
      drive->wozTRKS = pos;
    }
    if (info && tmap && drive->wozTRKS)
      return true;
    if (size > 0x1000000)
      break;
    pos += size;
  }
  return false;
}


// The extensions are not reliable: the content of a ProDOS or DOS 3.3 disk tells the order of its sectors
static DiskIIFormat sectorOrder(FILE * file, char const * path)
{
  uint8_t b[8];
  // directory of a ProDOS volume (block 2: links 0 and 3, storage type 15)
  auto prodos = [&](uint32_t offset) {
    return readAt(file, offset, b, 5) && b[0] == 0 && b[1] == 0 && b[2] == 3 && b[3] == 0 && (b[4] & 0xf0) == 0xf0;
  };
  // second sector (14) of the catalog of DOS 3.3 (track 17): its link is sector 13
  auto dos = [&](uint32_t offset) {
    return readAt(file, 17 * TRACK_BYTES + offset, b, 3) && b[1] == 17 && b[2] == 13;
  };
  if (prodos(0x400) || dos(0x100))
    return DiskIIFormat::ProDOSOrder;
  if (prodos(0xb00) || dos(0xe00))
    return DiskIIFormat::DOSOrder;
  auto ext = strrchr(path, '.');
  return ext && strcasecmp(ext, ".po") == 0 ? DiskIIFormat::ProDOSOrder : DiskIIFormat::DOSOrder;
}


// sets file, format, dataOffset, volume, writeProtected (and the fields of the WOZ images)
bool DiskII::openImage(char const * path, Drive * drive)
{
  drive->writeProtected = false;
  drive->file = fopen(path, "r+b");
  if (!drive->file) {
    drive->file = fopen(path, "rb");
    drive->writeProtected = true;
  }
  if (!drive->file)
    return false;

  drive->format     = DiskIIFormat::None;
  drive->dataOffset = 0;
  drive->volume     = 254;
  drive->bitTiming  = BIT_TIME;

  auto file = drive->file;
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  uint8_t header[64];

  if (size > 64 && readAt(file, 0, header, sizeof(header))) {
    if (memcmp(header, "WOZ", 3) == 0) {
      if (parseWOZ(file, drive))
        drive->format = DiskIIFormat::WOZ;
    } else if (memcmp(header, "2IMG", 4) == 0) {
      uint32_t offset = get32(header + 24);
      uint32_t flags  = get32(header + 16);
      uint32_t order  = get32(header + 12);
      long     length = size - (long) offset;
      if (offset < 0x10000 && order == 2 && length >= TRACKS * NIB_TRACK)
        drive->format = DiskIIFormat::NIB;
      else if (offset < 0x10000 && order < 2 && length >= IMAGE_SIZE && get32(header + 20) <= 280)
        drive->format = order == 0 ? DiskIIFormat::DOSOrder : DiskIIFormat::ProDOSOrder;
      drive->dataOffset = offset;
      if (flags & 0x80000000)
        drive->writeProtected = true;
      if (flags & 0x100)
        drive->volume = flags & 0xff;
    } else if (size == TRACKS * NIB_TRACK) {
      drive->format = DiskIIFormat::NIB;
    } else if (size >= IMAGE_SIZE && size < IMAGE_SIZE + 512) {
      drive->format = sectorOrder(file, path);
    }
  }

  if (drive->format == DiskIIFormat::None) {
    fclose(file);
    drive->file = nullptr;
    return false;
  }
  return true;
}


DiskIIFormat DiskII::identify(char const * path)
{
  Drive drive = { };
  if (!openImage(path, &drive))
    return DiskIIFormat::None;
  fclose(drive.file);
  return drive.format;
}


bool DiskII::insert(int drive, char const * path)
{
  eject(drive);
  auto & d = m_drive[drive];
  d.wozTMAP = (uint8_t *) malloc(160);
  if (!d.wozTMAP || !openImage(path, &d)) {
    d.format = DiskIIFormat::None;
    free(d.wozTMAP);
    d.wozTMAP = nullptr;
    return false;
  }
  if (d.format != DiskIIFormat::WOZ) {
    free(d.wozTMAP);
    d.wozTMAP = nullptr;
  }
  return true;
}


bool DiskII::insert(int drive, uint8_t const * data, int size)
{
  if (size <= 0 || size > IMAGE_SIZE)
    return false;
  eject(drive);
  auto & d = m_drive[drive];
  d.format         = DiskIIFormat::DOSOrder;
  d.data           = data;
  d.dataSize       = size;
  d.volume         = 254;
  d.bitTiming      = BIT_TIME;
  d.writeProtected = true;
  return true;
}


void DiskII::eject(int drive)
{
  auto & d = m_drive[drive];
  if (m_trackDrive == drive) {
    flush();
    m_trackDrive = -1;
    m_trackIndex = -1;
    m_trackBits  = 0;
  }
  if (d.file)
    fclose(d.file);
  free(d.wozTMAP);
  d.file     = nullptr;
  d.data     = nullptr;
  d.wozTMAP  = nullptr;
  d.format   = DiskIIFormat::None;
  d.writeProtected = false;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// tracks


// track of the image under the head, -1 = nothing recorded there
int DiskII::trackIndex(Drive const & drive)
{
  if (drive.format == DiskIIFormat::None)
    return -1;
  if (drive.format == DiskIIFormat::WOZ) {
    int t = drive.wozTMAP[drive.position];
    return t == 0xff ? -1 : t;
  }
  int t = (drive.position + 1) / 4;
  return t < TRACKS ? t : -1;
}


void DiskII::putBits(uint32_t value, int count)
{
  while (count-- > 0) {
    if (m_trackBits >= TRACK_SIZE * 8)
      return;
    if (m_trackBits & 7)
      m_track[m_trackBits >> 3] |= ((value >> count) & 1) << (7 - (m_trackBits & 7));
    else
      m_track[m_trackBits >> 3] = ((value >> count) & 1) << 7;
    ++m_trackBits;
  }
}


// the 16 sectors of a track of a sector image -> m_sectors (image order)
bool DiskII::readSectors(Drive & drive, int track)
{
  int offset = track * TRACK_BYTES;
  memset(m_sectors, 0, TRACK_BYTES);
  if (drive.data) {
    int size = drive.dataSize - offset;
    if (size > 0)
      memcpy(m_sectors, drive.data + offset, size < TRACK_BYTES ? size : TRACK_BYTES);
    return true;
  }
  return readAt(drive.file, drive.dataOffset + offset, m_sectors, TRACK_BYTES);
}


// sectors -> bits, as formatted by DOS 3.3: self-sync nibbles have 10 bits
void DiskII::encodeTrack(Drive & drive, int track)
{
  auto map = drive.format == DiskIIFormat::ProDOSOrder ? ProDOSOrderMap : DOSOrderMap;

  auto sync = [&](int count) {
    while (count--)
      putBits(0x3fc, 10);
  };
  auto put44 = [&](uint8_t value) {
    putBits((value >> 1) | 0xaa, 8);
    putBits(value | 0xaa, 8);
  };

  sync(64);
  for (int sector = 0; sector < SECTORS; ++sector) {
    putBits(0xd5aa96, 24);
    put44(drive.volume);
    put44(track);
    put44(sector);
    put44(drive.volume ^ track ^ sector);
    putBits(0xdeaaeb, 24);
    sync(7);

    putBits(0xd5aaad, 24);
    uint8_t const * src = m_sectors + map[sector] * SECTOR_SIZE;
    // the low 2 bits (swapped) of three bytes in each of the first 86 values, then the high 6 bits
    uint8_t last = 0;
    for (int i = 0; i < 86; ++i) {
      auto low = [&](int pos) { return pos < SECTOR_SIZE ? ((src[pos] & 1) << 1) | ((src[pos] >> 1) & 1) : 0; };
      uint8_t value = low(i) | (low(i + 86) << 2) | (low(i + 172) << 4);
      putBits(Encode62[value ^ last], 8);
      last = value;
    }
    for (int i = 0; i < SECTOR_SIZE; ++i) {
      uint8_t value = src[i] >> 2;
      putBits(Encode62[value ^ last], 8);
      last = value;
    }
    putBits(Encode62[last], 8);
    putBits(0xdeaaeb, 24);
    sync(16);
  }
}


// next nibble of the track from bit *pos, as the data register would assemble it. *left = bits to read, -1 at the end
int DiskII::nextNibble(int * pos, int * left)
{
  uint8_t value = 0;
  while (*left > 0) {
    int bit = (m_track[*pos >> 3] >> (7 - (*pos & 7))) & 1;
    if (++*pos == m_trackBits)
      *pos = 0;
    --*left;
    value = (value << 1) | bit;
    if (value & 0x80)
      return value;
  }
  return -1;
}


// bits -> sectors (over the ones already in m_sectors). Returns false if no sector has been found
bool DiskII::decodeTrack(Drive & drive, int track)
{
  auto map = drive.format == DiskIIFormat::ProDOSOrder ? ProDOSOrderMap : DOSOrderMap;

  uint8_t decode[256];
  memset(decode, 0xff, sizeof(decode));
  for (int i = 0; i < 64; ++i)
    decode[Encode62[i]] = i;

  // a revolution, and a sector more for the one that crosses the start
  int  pos    = 0;
  int  left   = m_trackBits + 3500;
  int  sector = -1;
  bool found  = false;
  uint32_t last3 = 0;
  while (true) {
    int n = nextNibble(&pos, &left);
    if (n < 0)
      break;
    last3 = ((last3 << 8) | n) & 0xffffff;
    if (last3 == 0xd5aa96) {
      uint8_t v[4];
      for (int i = 0; i < 4 && n >= 0; ++i) {
        n = nextNibble(&pos, &left);
        int n2 = nextNibble(&pos, &left);
        v[i] = ((n << 1) | 1) & n2;
        if (n2 < 0)
          n = -1;
      }
      sector = n >= 0 && (v[0] ^ v[1] ^ v[2]) == v[3] && v[1] == track && v[2] < SECTORS ? v[2] : -1;
      last3  = 0;
    } else if (last3 == 0xd5aaad && sector >= 0) {
      uint8_t buf[343];
      uint8_t last = 0;
      bool    ok   = true;
      for (int i = 0; i < 343 && ok; ++i) {
        n  = nextNibble(&pos, &left);
        ok = n >= 0 && decode[n] != 0xff;
        if (ok) {
          last ^= decode[n];
          buf[i] = last;
        }
      }
      if (ok && last == 0) {
        uint8_t * dest = m_sectors + map[sector] * SECTOR_SIZE;
        for (int i = 0; i < SECTOR_SIZE; ++i) {
          int bits = buf[i % 86] >> (i / 86 * 2);
          dest[i] = (buf[86 + i] << 2) | ((bits & 1) << 1) | ((bits >> 1) & 1);
        }
        found = true;
      }
      sector = -1;
      last3  = 0;
    }
  }
  return found;
}


// m_track contains count nibbles: they are expanded to bits, with runs of $FF as 10 bit self-sync nibbles
void DiskII::nibblesToBits(int count)
{
  // to the end of the buffer, then expanded from the start: the output never reaches the input. The longest gaps are
  // limited by the free space
  int spare = (TRACK_SIZE - count) * 4;    // 2 bits each
  auto src  = m_track + TRACK_SIZE - count;
  memmove(src, m_track, count);
  m_trackBits = 0;
  for (int i = 0; i < count; ) {
    int run = 0;
    while (i + run < count && src[i + run] == 0xff)
      ++run;
    if (run >= 5) {
      i += run;
      while (run--) {
        if (spare > 64) {
          putBits(0x3fc, 10);
          --spare;
        } else
          putBits(0xff, 8);
      }
    } else {
      putBits(src[i], 8);
      ++i;
    }
  }
}


// writes the bits of the track as NIB_TRACK nibbles, starting from an address field: a nibble may cross the end of m_track
void DiskII::saveNibbles(Drive & drive, int track)
{
  int pos = 0, left = m_trackBits + 4096;
  int start[3] = { 0, 0, 0 };
  uint32_t last3 = 0;
  while (last3 != 0xd5aa96) {
    start[0] = start[1];
    start[1] = start[2];
    start[2] = pos;
    int n = nextNibble(&pos, &left);
    if (n < 0)
      break;
    last3 = ((last3 << 8) | n) & 0xffffff;
  }
  pos  = last3 == 0xd5aa96 ? start[0] : 0;
  left = m_trackBits;

  fseek(drive.file, drive.dataOffset + track * NIB_TRACK, SEEK_SET);
  for (int remain = NIB_TRACK; remain > 0; ) {
    int size = remain < TRACK_BYTES ? remain : TRACK_BYTES;
    for (int i = 0; i < size; ++i) {
      int n = nextNibble(&pos, &left);
      m_sectors[i] = n < 0 ? 0xff : n;
    }
    fwrite(m_sectors, 1, size, drive.file);
    remain -= size;
  }
}


void DiskII::loadTrack(Drive & drive, int track)
{
  m_trackBits = 0;
  if (track < 0)
    return;
  switch (drive.format) {
    case DiskIIFormat::None:
      break;
    case DiskIIFormat::DOSOrder:
    case DiskIIFormat::ProDOSOrder:
      if (readSectors(drive, track))
        encodeTrack(drive, track);
      break;
    case DiskIIFormat::NIB:
      if (readAt(drive.file, drive.dataOffset + track * NIB_TRACK, m_track, NIB_TRACK))
        nibblesToBits(NIB_TRACK);
      break;
    case DiskIIFormat::WOZ:
      if (drive.wozVersion == 1) {
        uint8_t info[4];
        uint32_t offset = drive.wozTRKS + track * 6656;
        if (readAt(drive.file, offset + 6646, info, 4) && get16(info) <= 6646 && get16(info + 2) <= 6646 * 8 && readAt(drive.file, offset, m_track, 6646))
          m_trackBits = get16(info + 2);
      } else {
        uint8_t info[8];
        if (readAt(drive.file, drive.wozTRKS + track * 8, info, 8)) {
          uint32_t bits = get32(info + 4);
          if (get16(info) >= 3 && bits <= TRACK_SIZE * 8 && readAt(drive.file, get16(info) * 512, m_track, (bits + 7) / 8))
            m_trackBits = bits;
        }
      }
      break;
  }
}


void DiskII::flush()
{
  if (!m_dirty || m_trackDrive < 0)
    return;
  m_dirty = false;
  auto & drive = m_drive[m_trackDrive];
  if (!drive.file || m_trackIndex < 0)
    return;
  int track = m_trackIndex;
  switch (drive.format) {
    case DiskIIFormat::None:
      break;
    case DiskIIFormat::DOSOrder:
    case DiskIIFormat::ProDOSOrder:
      if (readSectors(drive, track) && decodeTrack(drive, track)) {
        fseek(drive.file, drive.dataOffset + track * TRACK_BYTES, SEEK_SET);
        fwrite(m_sectors, 1, TRACK_BYTES, drive.file);
      }
      break;
    case DiskIIFormat::NIB:
      saveNibbles(drive, track);
      break;
    case DiskIIFormat::WOZ:
    {
      uint8_t info[8];
      uint32_t offset = drive.wozTRKS + track * 6656;
      if (drive.wozVersion == 2)
        offset = readAt(drive.file, drive.wozTRKS + track * 8, info, 8) ? get16(info) * 512 : 0;
      if (offset) {
        fseek(drive.file, offset, SEEK_SET);
        fwrite(m_track, 1, (m_trackBits + 7) / 8, drive.file);
        // CRC of the file: 0 = not calculated
        static const uint8_t noCRC[4] = { 0, 0, 0, 0 };
        fseek(drive.file, 8, SEEK_SET);
        fwrite(noCRC, 1, 4, drive.file);
      }
      break;
    }
  }
  fflush(drive.file);
}


// loads the track under the head of the selected drive. The disk keeps its angular position
void DiskII::selectTrack()
{
  auto & drive = m_drive[m_selected];
  int track = trackIndex(drive);
  if (m_trackDrive == m_selected && m_trackIndex == track)
    return;
  flush();
  int oldBits = m_trackBits ? m_trackBits : 50000;
  loadTrack(drive, track);
  m_trackDrive = m_selected;
  m_trackIndex = track;
  m_bitPos = (int) ((int64_t) m_bitPos * (m_trackBits ? m_trackBits : 50000) / oldBits);
  if (m_bitPos >= (m_trackBits ? m_trackBits : 50000))
    m_bitPos = 0;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// controller


// The head is attracted by the active magnets: magnet n is at the half tracks n, n + 4, n + 8... (two quarters of track
// each), two adjacent magnets keep it in the middle
void DiskII::moveHead()
{
  // target position modulo 8 quarters of track
  static const int8_t Target[16] = { -1, 0, 2, 1, 4, -1, 3, 2, 6, 7, -1, 0, 5, 6, 4, -1 };
  int target = Target[m_phases];
  if (target < 0)
    return;
  auto & drive = m_drive[m_selected];
  int delta = ((target - drive.position + 12) & 7) - 4;
  if (delta == -4)
    return;     // the opposite magnet pulls in both directions
  int position = drive.position + delta;
  drive.position = position < 0 ? 0 : (position > MAX_POSITION ? MAX_POSITION : position);
}


bool DiskII::spinning(uint32_t cycles)
{
  if (m_spinning && !m_motor && cycles - m_motorOff > STOP_DELAY)
    m_spinning = false;
  return m_spinning;
}


// next bit from the read amplifier. Without flux changes its gain grows until it reads noise
int DiskII::readBit()
{
  int bit = 0;
  if (m_trackBits) {
    bit = (m_track[m_bitPos >> 3] >> (7 - (m_bitPos & 7))) & 1;
    if (++m_bitPos >= m_trackBits)
      m_bitPos = 0;
  }
  m_window = (m_window << 1) | bit;
  if ((m_window & 0x0f) == 0) {
    m_random ^= m_random << 13;
    m_random ^= m_random >> 17;
    m_random ^= m_random << 5;
    return (m_random & 0xff) < 77;    // about 30% of ones
  }
  return bit;
}


// rotates the disk up to the given time
void DiskII::update(uint32_t cycles)
{
  uint32_t elapsed = cycles - m_lastCycles;
  m_lastCycles = cycles;
  if (!spinning(cycles))
    return;

  bool writing  = m_Q7 && m_trackBits && m_trackDrive == m_selected && !m_drive[m_selected].writeProtected;
  uint32_t time = writing ? BIT_TIME : m_drive[m_selected].bitTiming;
  if (time == 0)
    time = BIT_TIME;
  if (elapsed > 0x10000000)
    elapsed = 0x10000000;
  m_timeAcc += elapsed * 8;
  uint32_t bits = m_timeAcc / time;
  m_timeAcc -= bits * time;

  if (m_Q7) {
    // the data register shifts out: 1 = flux change
    while (bits--) {
      if (writing) {
        uint8_t mask = 0x80 >> (m_bitPos & 7);
        if (m_data & 0x80)
          m_track[m_bitPos >> 3] |= mask;
        else
          m_track[m_bitPos >> 3] &= ~mask;
        if (++m_bitPos >= m_trackBits)
          m_bitPos = 0;
        m_dirty = true;
      }
      m_data <<= 1;
      if (!writing && m_data == 0)
        break;
    }
    return;
  }

  if (bits > 128) {
    // nobody is looking: only the last bits matter
    if (m_trackBits)
      m_bitPos = (m_bitPos + bits - 64) % m_trackBits;
    bits = 64;
  }
  while (bits--) {
    int bit = readBit();
    switch (m_hold) {
      case 0:
        m_data = (m_data << 1) | bit;
        if (m_data & 0x80)
          m_hold = 1;
        break;
      case 1:
        // the complete byte stays until the first bit of the next one
        if (bit)
          m_hold = 2;
        break;
      case 2:
        m_data = 2 | bit;
        m_hold = 0;
        break;
    }
  }
}


uint8_t DiskII::access(int reg, bool write, uint8_t value, uint32_t cycles)
{
  update(cycles);

  switch (reg) {
    case 0x0: case 0x1: case 0x2: case 0x3: case 0x4: case 0x5: case 0x6: case 0x7:
    {
      uint8_t mask = 1 << (reg >> 1);
      m_phases = reg & 1 ? m_phases | mask : m_phases & ~mask;
      if (m_spinning) {
        moveHead();
        // the track is loaded when it is read: a seek passes over many of them
      }
      break;
    }
    case 0x8:
      if (m_motor) {
        m_motor    = false;
        m_motorOff = cycles;
        if (m_dirty)
          flush();
      }
      break;
    case 0x9:
      m_motor    = true;
      m_spinning = true;
      break;
    case 0xa:
    case 0xb:
      m_selected = reg & 1;
      break;
    case 0xc:
      if (m_Q6 && !m_Q7)
        m_data = 0;     // end of the write protect sense
      m_Q6 = false;
      break;
    case 0xd:
      m_Q6 = true;
      break;
    case 0xe:
      m_Q7 = false;
      break;
    case 0xf:
      m_Q7 = true;
      break;
  }

  if (reg >= 0xc && m_spinning)
    selectTrack();

  if (m_Q6) {
    if (m_Q7) {
      // load
      if (write && (reg & 1)) {
        m_data    = value;
        m_timeAcc = 0;
      }
    } else {
      // write protect sense: the sequencer is kept at its start
      m_data = m_drive[m_selected].writeProtected ? 0xff : 0x00;
      m_hold = 0;
    }
  }
  // only the even switches put the data register on the bus
  return reg & 1 ? 0 : m_data;
}


}  // namespace fabgl
