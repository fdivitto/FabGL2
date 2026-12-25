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

#include "MacIWM.h"


#pragma GCC optimize ("O2")


namespace fabgl {


// GCR 6-and-2 encoding (6 bit values to disk bytes)
static const uint8_t GCR6[64] = {
  0x96, 0x97, 0x9a, 0x9b, 0x9d, 0x9e, 0x9f, 0xa6, 0xa7, 0xab, 0xac, 0xad, 0xae, 0xaf, 0xb2, 0xb3,
  0xb4, 0xb5, 0xb6, 0xb7, 0xb9, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf, 0xcb, 0xcd, 0xce, 0xcf, 0xd3,
  0xd6, 0xd7, 0xd9, 0xda, 0xdb, 0xdc, 0xdd, 0xde, 0xdf, 0xe5, 0xe6, 0xe7, 0xe9, 0xea, 0xeb, 0xec,
  0xed, 0xee, 0xef, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf9, 0xfa, 0xfb, 0xfc, 0xfd, 0xfe, 0xff,
};

static uint8_t GCR6Inv[256];   // 0xff = invalid
static bool    GCR6InvReady = false;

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


// PWM of the motor speed (400K drives): pulse length of each 6 bit value. The pulse ends when a shift register loaded with
// the value (v = v >> 1 | (bit 0 ^ bit 1) << 5) reaches 0x20
static const uint8_t PWMLength[64] = {
   0,  1, 59,  2, 60, 40, 54,  3, 61, 32, 49, 41, 55, 19, 35,  4,
  62, 52, 30, 33, 50, 12, 14, 42, 56, 16, 27, 20, 36, 23, 44,  5,
  63, 58, 39, 53, 31, 48, 18, 34, 51, 29, 11, 13, 15, 26, 22, 43,
  57, 38, 47, 17, 28, 10, 25, 21, 37, 46,  9, 24, 45,  8,  7,  6,
};

static constexpr int PWMPERIOD = 42;     // pulse length of a 100% duty cycle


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



MacIWM::MacIWM()
  : m_headSel(false),
    m_doubleSided(false),
    m_PWMSpeed(0),
    m_allocContext(nullptr),
    m_allocator(nullptr),
    m_buffersAllocated(false),
    m_writeBuf(nullptr),
    m_readBuf(nullptr),
    m_ejectContext(nullptr),
    m_ejectCallback(nullptr)
{
  if (!GCR6InvReady) {
    memset(GCR6Inv, 0xff, sizeof(GCR6Inv));
    for (int i = 0; i < 64; ++i)
      GCR6Inv[GCR6[i]] = i;
    GCR6InvReady = true;
  }
  memset(m_drive, 0, sizeof(m_drive));
  for (int i = 0; i < DRIVES; ++i)
    m_drive[i].trackCylinder[0] = m_drive[i].trackCylinder[1] = -1;
  resetController();
}


MacIWM::~MacIWM()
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


// separate blocks: they fit in the internal RAM left by other allocations
void MacIWM::allocateBuffers()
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


void MacIWM::reset()
{
  if (!m_buffersAllocated)
    allocateBuffers();
  resetController();
  for (int i = 0; i < DRIVES; ++i) {
    m_drive[i].motorOn     = false;
    m_drive[i].cylinder    = 0;
    m_drive[i].stepDirPrev = false;
  }
}


void MacIWM::resetController()
{
  m_lines     = 0;
  m_mode      = 0;
  m_writing   = false;
  m_writeLen  = 0;
  m_lastWrite = 0;
}


MacIWM::Drive * MacIWM::currentDrive()
{
  return &m_drive[(m_lines & 0x20) ? 1 : 0];
}


void MacIWM::setLine(int line, bool level, uint64_t time)
{
  uint8_t old = m_lines;
  uint8_t bit = 1 << line;
  if (level)
    m_lines |= bit;
  else
    m_lines &= ~bit;
  if (old == m_lines)
    return;

  // LSTRB rising edge: command to the drive
  if (line == 3 && level)
    driveCommand(currentDrive());

  // end of write mode
  if (line == 7 && !level && m_writing)
    flushWrite();
}


uint8_t MacIWM::access(int reg, bool write, uint8_t value, uint64_t time)
{
  int n = reg & 15;
  setLine(n >> 1, n & 1, time);

  bool q6 = m_lines & 0x40;
  bool q7 = m_lines & 0x80;
  bool enable = m_lines & 0x10;

  if (write) {
    if (q6 && q7 && (n & 1)) {
      if (enable)
        writeData(value, time);
      else
        m_mode = value;
    }
    return 0;
  }

  if (!q7 && !q6) {
    // data register
    return enable ? driveReadByte(currentDrive(), time) : 0xff;
  } else if (!q7 && q6) {
    // status register
    return (driveSense(currentDrive(), time) ? 0x80 : 0) | (enable ? 0x20 : 0) | (m_mode & 0x1f);
  } else if (q7 && !q6) {
    // handshake register: bit 7 = ready for data, bit 6 = 0 on underrun
    if (m_writing && time - m_lastWrite > 300)
      return 0x80 | 0x3f;
    return 0xff;
  }
  return 0xff;
}


// the speed is linear with the duty cycle: 342.5 RPM at 9.4%, 702.5 RPM at 91% (middle of the ranges of the drive)
void MacIWM::setSpeedBuffer(uint8_t const * buffer, int count)
{
  int length = 0;
  for (int i = 0; i < count; ++i)
    length += PWMLength[buffer[i * 2 + 1] & 0x3f];
  m_PWMSpeed = 30103 + (int)((int64_t) 44118 * length / (count * PWMPERIOD));
}


bool MacIWM::driveSense(Drive * d, uint64_t time)
{
  int reg = (m_lines & 7) | (m_headSel ? 8 : 0);
  bool doubleSided = m_doubleSided;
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
        int speed = (doubleSided || !m_PWMSpeed) ? zoneRPM(d->cylinder) * 100 : m_PWMSpeed;
        uint64_t halfPeriods = time * 2 * speed / ((uint64_t) CLOCK * 100);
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


void MacIWM::driveCommand(Drive * d)
{
  int reg = (m_lines & 7) | (m_headSel ? 8 : 0);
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


long MacIWM::sectorOffset(Drive * d, int cylinder, int side, int sector)
{
  long lba = 0;
  for (int c = 0; c < cylinder; ++c)
    lba += sectorsPerTrack(c) * d->sides;
  lba += side * sectorsPerTrack(cylinder) + sector;
  return lba;
}


void MacIWM::driveBuildTrack(Drive * d, int cylinder, int side)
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


uint8_t MacIWM::driveReadByte(Drive * d, uint64_t time)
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


void MacIWM::writeData(uint8_t value, uint64_t time)
{
  if (!m_writing) {
    m_writing  = true;
    m_writeLen = 0;
  }
  if (m_writeLen < WRITEBUFSIZE)
    m_writeBuf[m_writeLen++] = value;
  m_lastWrite = time;
}


// decodes the data fields written to the disk and stores them into the image
void MacIWM::flushWrite()
{
  m_writing = false;
  auto d = currentDrive();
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


int MacIWM::diskImageSize(char const * filename)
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


bool MacIWM::insertDisk(int drive, char const * filename, bool writeProtected)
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
  if (dataSize == 0 || (dataSize == 819200 && !m_doubleSided)) {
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


void MacIWM::ejectDisk(int drive)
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


} // namespace fabgl
