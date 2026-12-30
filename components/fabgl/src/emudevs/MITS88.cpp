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


#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#include "MITS88.h"


namespace fabgl {


////////////////////////////////////////////////////////////////////////////////////
// MITS88SIO


MITS88SIO::MITS88SIO(int address)
  : m_address(address),
    m_stream(nullptr)
{
}


bool MITS88SIO::read(int port, int * result)
{
  if (port == m_address) {
    // status: bit 0 = receive data available, bit 1 = ready to transmit
    bool available = m_stream && m_stream->available();
    *result = 0b10 | (available ? 1 : 0);
    return true;
  } else if (port == m_address + 1) {
    // data
    int ch = 0;
    if (m_stream && m_stream->available())
      ch = m_stream->read();
    *result = ch;
    return true;
  }
  return false;
}


bool MITS88SIO::write(int port, int value)
{
  if (port == m_address) {
    // control
    return true;
  } else if (port == m_address + 1) {
    // data
    if (m_stream)
      m_stream->write(value);
    return true;
  }
  return false;
}


// MITS88SIO
////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////
// MITS88Disk


namespace {

constexpr int sectorChangeDurationDisk     = 9500;  // us
constexpr int sectorChangeDurationMiniDisk = 11000; // us
constexpr int sectorChangeShortDuration    = 200;   // us
constexpr int readByteDuration             = 32;    // us
constexpr int sectorTrueDuration           = 90;    // us

constexpr int diskTracksCount              = 77;    // number of tracks (Disk_338K)
constexpr int diskSectorsPerTrack          = 32;    // number of sectors per track (Disk_338K)

constexpr int minidiskTracksCount          = 35;    // number of tracks (MiniDisk_76K)
constexpr int minidiskSectorsPerTrack      = 16;    // number of sectors per track (MiniDisk_76K)

constexpr int bufferedFileDataSize         = 4388;  // a whole Disk_338K track (32 * 137) + 4

}


// Altair 88-DSK Boot ROM (starts at 0xFF00)
const uint8_t MITS88Disk::BootROM[256] = {
  0x21, 0x00, 0x4c, 0x11, 0x18, 0xff, 0x0e, 0xe6, 0x1a, 0x77, 0x13, 0x23,
  0x0d, 0xc2, 0x08, 0xff, 0xc3, 0x00, 0x4c, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xf3, 0x31, 0x62, 0x4d, 0xaf, 0xd3, 0x08, 0x3e, 0x04, 0xd3, 0x09, 0xc3,
  0x19, 0x4c, 0xdb, 0x08, 0xe6, 0x02, 0xc2, 0x0e, 0x4c, 0x3e, 0x02, 0xd3,
  0x09, 0xdb, 0x08, 0xe6, 0x40, 0xc2, 0x0e, 0x4c, 0x11, 0x00, 0x00, 0x06,
  0x00, 0xdb, 0x08, 0xe6, 0x04, 0xc2, 0x25, 0x4c, 0x3e, 0x10, 0xf5, 0xd5,
  0xc5, 0xd5, 0x11, 0x86, 0x80, 0x21, 0xd4, 0x4c, 0xdb, 0x09, 0x1f, 0xda,
  0x38, 0x4c, 0xe6, 0x1f, 0xb8, 0xc2, 0x38, 0x4c, 0xdb, 0x08, 0xb7, 0xfa,
  0x44, 0x4c, 0xdb, 0x0a, 0x77, 0x23, 0x1d, 0xca, 0x5a, 0x4c, 0x1d, 0xdb,
  0x0a, 0x77, 0x23, 0xc2, 0x44, 0x4c, 0xe1, 0x11, 0xd7, 0x4c, 0x01, 0x80,
  0x00, 0x1a, 0x77, 0xbe, 0xc2, 0xc1, 0x4c, 0x80, 0x47, 0x13, 0x23, 0x0d,
  0xc2, 0x61, 0x4c, 0x1a, 0xfe, 0xff, 0xc2, 0x78, 0x4c, 0x13, 0x1a, 0xb8,
  0xc1, 0xeb, 0xc2, 0xb5, 0x4c, 0xf1, 0xf1, 0x2a, 0xd5, 0x4c, 0xd5, 0x11,
  0x00, 0xff, 0xcd, 0xce, 0x4c, 0xd1, 0xda, 0xbe, 0x4c, 0xcd, 0xce, 0x4c,
  0xd2, 0xae, 0x4c, 0x04, 0x04, 0x78, 0xfe, 0x20, 0xda, 0x2c, 0x4c, 0x06,
  0x01, 0xca, 0x2c, 0x4c, 0xdb, 0x08, 0xe6, 0x02, 0xc2, 0xa0, 0x4c, 0x3e,
  0x01, 0xd3, 0x09, 0xc3, 0x23, 0x4c, 0x3e, 0x80, 0xd3, 0x08, 0xc3, 0x00,
  0x00, 0xd1, 0xf1, 0x3d, 0xc2, 0x2e, 0x4c, 0x3e, 0x43, 0x01, 0x3e, 0x4f,
  0x01, 0x3e, 0x4d, 0x47, 0x3e, 0x80, 0xd3, 0x08, 0x78, 0xd3, 0x01, 0xc3,
  0xc9, 0x4c, 0x7a, 0xbc, 0xc0, 0x7b, 0xbd, 0xc9, 0x84, 0x00, 0x4c, 0x24,
  0x16, 0x56, 0x16, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00
};


// writes the buffered track and, optionally, flushes file
void MITS88Disk::fileFlush(FILE * file)
{
  if (m_bufChanged && m_bufFile && m_bufPos != -1) {
    fseek(m_bufFile, m_bufPos, SEEK_SET);
    fwrite(m_bufData, bufferedFileDataSize, 1, m_bufFile);
    fflush(m_bufFile);
    fsync(fileno(m_bufFile));
    m_bufChanged = false;
  }
  if (file) {
    fflush(file);
    fsync(fileno(file));
  }
}


// makes sure the buffer holds [position, position + size) (size cannot be > bufferedFileDataSize)
void MITS88Disk::fetchFileData(FILE * file, int position, int size)
{
  if (m_bufData == nullptr)
    m_bufData = new uint8_t[bufferedFileDataSize];
  if (m_bufFile != file) {
    fileFlush();
    m_bufPos  = -1;
    m_bufFile = file;
  }
  if (m_bufPos == -1 || position < m_bufPos || position + size >= m_bufPos + bufferedFileDataSize) {
    fileFlush();
    fseek(file, position, SEEK_SET);
    fread(m_bufData, bufferedFileDataSize, 1, file);
    m_bufPos = position;
  }
}


// size cannot be > SECTOR_SIZE
void MITS88Disk::fileRead(int position, void * buffer, int size, FILE * file)
{
  fetchFileData(file, position, size);
  memcpy(buffer, m_bufData + position - m_bufPos, size);
}


// size cannot be > SECTOR_SIZE
void MITS88Disk::fileWrite(int position, void const * buffer, int size, FILE * file)
{
  fetchFileData(file, position, size);
  memcpy(m_bufData + position - m_bufPos, buffer, size);
  m_bufChanged = true;
}


MITS88Disk::MITS88Disk(MITS88DiskFormat diskFormat)
  :     m_tick(0),
    m_diskFormat(diskFormat),
    m_drive(-1),
    m_enabled(false),
    m_bufFile(nullptr),
    m_bufData(nullptr),
    m_bufPos(-1),
    m_bufChanged(false)
{
  switch (diskFormat) {
    // 88-Disk 8'' inches has 77 tracks and 32 sectors
    case MITS88DiskFormat::Disk_338K:
      m_trackSize   = diskSectorsPerTrack;
      m_tracksCount = diskTracksCount;
      m_sectorChangeDuration = sectorChangeDurationDisk;  // us
      break;
    // minidisk has 35 tracks and 16 sectors
    case MITS88DiskFormat::MiniDisk_76K:
      m_trackSize   = minidiskSectorsPerTrack;
      m_tracksCount = minidiskTracksCount;
      m_sectorChangeDuration = sectorChangeDurationMiniDisk;  // us
      break;
  };

  for (int i = 0; i < DRIVES; ++i) {
    m_readOnlyBuffer[i]   = nullptr;
    m_fileSectorBuffer[i] = nullptr;
    m_file[i]             = nullptr;
    m_track[i]            = 0;
    m_sector[i]           = 0;
    m_pos[i]              = 0;
    m_readByteTime[i]     = 0;
    m_readByteReady[i]    = 1;
    m_sectorChangeTime[i] = 0;
    m_sectorTrue[i]       = 1;
    m_headLoaded[i]       = 1;
  }
}


MITS88Disk::~MITS88Disk()
{
  detachAll();
  delete [] m_bufData;
}


void MITS88Disk::detachAll()
{
  for (int i = 0; i < DRIVES; ++i)
    detach(i);
}


void MITS88Disk::detach(int drive)
{
  flush();
  if (m_readOnlyBuffer[drive]) {
    m_readOnlyBuffer[drive] = nullptr;
  } else if (m_file[drive]) {
    if (m_bufFile == m_file[drive]) {
      m_bufFile = nullptr;
      m_bufPos  = -1;
    }
    fclose(m_file[drive]);
    m_file[drive] = nullptr;
    delete [] m_fileSectorBuffer[drive];
    m_fileSectorBuffer[drive] = nullptr;
  }
}


void MITS88Disk::attachReadOnlyBuffer(int drive, uint8_t const * data)
{
  detach(drive);
  m_readOnlyBuffer[drive] = data;
}


void MITS88Disk::attachFile(int drive, char const * filename)
{
  detach(drive);

  m_fileSectorBuffer[drive] = new uint8_t[SECTOR_SIZE];

  // file exists?
  struct stat st;
  if (stat(filename, &st) != 0) {
    // file doesn't exist, create and fill with 0xE5
    m_file[drive] = fopen(filename, "w+");
    memset(m_fileSectorBuffer[drive], 0xE5, SECTOR_SIZE);
    for (int i = 0; i < (int) m_trackSize * m_tracksCount; ++i)
      fileWrite(i * SECTOR_SIZE, m_fileSectorBuffer[drive], SECTOR_SIZE, m_file[drive]);
  } else {
    // file already exists, just open for read/write
    m_file[drive] = fopen(filename, "r+");
  }

  flush();
}


// create a file (filename) from specified image (data), and mount it as RW
// file is not created if already exists
void MITS88Disk::attachFileFromImage(int drive, char const * filename, uint8_t const * data)
{
  // file exists?
  struct stat st;
  if (stat(filename, &st) != 0) {
    // file doesn't exist, create and fill with "data" content
    auto imageSize = diskSize();
    auto bufferSize = SECTOR_SIZE * sectorsPerTrack();
    auto fw = fopen(filename, "wb");
    if (!fw)
      return;
    while (imageSize > 0) {
      fwrite(data, bufferSize, 1, fw);
      imageSize -= bufferSize;
      data += bufferSize;
    }
    fclose(fw);
  }
  attachFile(drive, filename);
}


void MITS88Disk::flush()
{
  for (int i = 0; i < DRIVES; ++i)
    if (m_file[i])
      fileFlush(m_file[i]);
}


int MITS88Disk::readByteFromDisk()
{
  int value = 0;

  if (m_enabled && m_drive > -1 && m_headLoaded[m_drive] == 0) {

    const int track  = m_track[m_drive];
    const int sector = m_sector[m_drive];
    const int pos    = m_pos[m_drive];

    if (m_readOnlyBuffer[m_drive]) {
      int position = (int) m_trackSize * SECTOR_SIZE * track + sector * SECTOR_SIZE + pos;
      value = m_readOnlyBuffer[m_drive][position];
    } else if (m_file[m_drive]) {
      if (pos == 0) {
        // prefetch entire track if required
        fetchFileData(m_file[m_drive], (int) m_trackSize * SECTOR_SIZE * track, (int) m_trackSize * SECTOR_SIZE);
        // read the entire sector into the buffer
        int position = (int) m_trackSize * SECTOR_SIZE * track + sector * SECTOR_SIZE;
        fileRead(position, m_fileSectorBuffer[m_drive], SECTOR_SIZE, m_file[m_drive]);
      }
      value = m_fileSectorBuffer[m_drive][pos];
    } else
      value = 0xFF;

    //fprintf(stderr, "%lld: read d=%d t=%d s=%d p=%d =>%02x\n", m_tick, m_drive, m_track[m_drive], m_sector[m_drive], m_pos[m_drive], value);

    m_pos[m_drive] = (pos + 1) % SECTOR_SIZE;

  }

  return value;
}


void MITS88Disk::writeByteToDisk(int value)
{
  if (m_enabled && m_drive > -1 && m_headLoaded[m_drive] == 0) {

    if (m_file[m_drive] && m_pos[m_drive] < SECTOR_SIZE) {
      if (m_pos[m_drive] == 0) {
        // prefetch entire track if required
        fetchFileData(m_file[m_drive], (int) m_trackSize * SECTOR_SIZE * m_track[m_drive], (int) m_trackSize * SECTOR_SIZE);
      }

      int position = (int) m_trackSize * SECTOR_SIZE * m_track[m_drive] + m_sector[m_drive] * SECTOR_SIZE + m_pos[m_drive];
      uint8_t b = value;
      fileWrite(position, &b, 1, m_file[m_drive]);

      //fprintf(stderr, "%lld: write d=%d t=%d s=%d p=%d v=%02x\n", m_tick, m_drive, m_track[m_drive], m_sector[m_drive], m_pos[m_drive], value);

      m_pos[m_drive] += 1;
    }

  }
}


bool MITS88Disk::read(int port, int * result)
{
  //fprintf(stderr, "%lld: read(%02x)\n", m_tick, address);
  switch (port) {
    case 0x08:
      // Drive Status
      if (m_enabled && m_drive > -1) {
        int track0 = (m_track[m_drive] == 0 ? 0 : 1);
        *result = 0b00100000 | (track0 << 6) | (m_readByteReady[m_drive] << 7) | (m_headLoaded[m_drive] << 2);
        //fprintf(stderr, "%lld: status: track0=%s byteReady=%s\n", m_tick, track0?"F":"T", m_readByteReady[m_drive]?"F":"T");
      } else {
        *result = 0b11100111;
        //fprintf(stderr, "%lld: status: DISABLED\n", m_tick);
      }
      return true;

    case 0x09:
      // Sector Number
      if (m_enabled && m_drive > -1 && m_headLoaded[m_drive] == 0) {
        *result = (m_sector[m_drive] << 1) | m_sectorTrue[m_drive];
        //fprintf(stderr, "%lld: ask sector: num=%d sectorTrue=%s\n", m_tick, m_sector[m_drive], m_sectorTrue[m_drive]?"F":"T");
      } else {
        *result = 0xff;
        //fprintf(stderr, "%lld: ask sector: num=DISABLED\n", m_tick);
      }
      return true;

    case 0x0A:
      // read data
      if (m_enabled && m_drive > -1 && m_headLoaded[m_drive] == 0) {
        *result = readByteFromDisk();
        m_readByteReady[m_drive] = 1; // byte not ready
        m_readByteTime[m_drive] = m_tick;
      } else {
        *result = 0;
      }
      return true;

    default:
      return false;
  }
}


bool MITS88Disk::write(int port, int value)
{
  //fprintf(stderr, "%lld: write(%02x, %02x)\n", m_tick, address, value);
  switch (port) {

    case 0x08:
      //  Drive Select
      if (value & 0x80) {
        m_enabled = false;
        if (value != 0xff)
          setDrive(value & 0xF);
      } else {
        m_enabled = true;
        setDrive(value & 0xF);

        m_readByteReady[m_drive] = 1; // byte not ready
        m_readByteTime[m_drive] = 0;
        m_sectorChangeTime[m_drive] = m_tick;
        m_sector[m_drive] = 0;
        m_pos[m_drive] = 0;
        m_sectorTrue[m_drive] = 1;

        // on minidisk head is loaded when a drive is selected
        if (m_diskFormat == MITS88DiskFormat::MiniDisk_76K)
          m_headLoaded[m_drive] = 0;
      }

      //fprintf(stderr, "%lld: drive select=%d\n", m_tick, m_drive);
      return true;

    case 0x09:
      // Drive control
      if (m_drive > -1) {
        if ((value & (1 | 2))) {
          // change track
          if (value & 1)
            m_track[m_drive] = (m_track[m_drive] < m_tracksCount - 1 ? m_track[m_drive] + 1 : m_tracksCount - 1);
          else if (value & 2)
            m_track[m_drive] = (m_track[m_drive] > 0 ? m_track[m_drive] - 1 : 0);

          m_readByteReady[m_drive] = 1; // byte not ready
          m_readByteTime[m_drive] = 0;
          m_sectorChangeTime[m_drive] = m_tick;
          m_sector[m_drive] = 0;
          m_pos[m_drive] = 0;
          m_sectorTrue[m_drive] = 1;

          //fprintf(stderr, "%lld: selected track=%d\n", m_tick, m_track[m_drive]);
        }
        if (value & 4) {
          // head load
          m_enabled = true;
          m_headLoaded[m_drive] = 0;
        }
        if (value & 8) {
          // head unload
          m_headLoaded[m_drive] = 1;
        }
      }
      return true;

    case 0x0A:
      // write data
      if (m_enabled && m_drive > -1 && m_headLoaded[m_drive] == 0)
        writeByteToDisk(value);
      return true;

    default:
      return false;
  }
}


void MITS88Disk::tick(int cycles)
{
  m_tick += cycles;

  if (m_enabled == false || m_drive == -1 || m_headLoaded[m_drive] == 1)
    return;

  if (m_tick >= m_sectorChangeTime[m_drive] + m_sectorChangeDuration
      || (m_tick >= m_sectorChangeTime[m_drive] + sectorTrueDuration + readByteDuration + sectorChangeShortDuration && m_pos[m_drive] == 0)) {
    // it is time to change sector
    m_sector[m_drive] = (m_sector[m_drive] + 1) % m_trackSize;
    //fprintf(stderr, "%lld: new sector=%d track=%d\n", m_tick, m_sector[m_drive], m_track[m_drive]);

    m_readByteReady[m_drive] = 0;
    m_sectorTrue[m_drive] = 0;
    m_readByteTime[m_drive] = m_tick;
    m_sectorChangeTime[m_drive] = m_tick;
    m_pos[m_drive] = 0;
  }

  if (m_readByteTime[m_drive] > 0 && m_tick >= m_readByteTime[m_drive] + readByteDuration) {
    m_readByteReady[m_drive] = 0; // byte ready
  }

  if (m_tick >= m_sectorChangeTime[m_drive] + sectorTrueDuration) {
    m_sectorTrue[m_drive] = 1;
  }

}



void MITS88Disk::setDrive(int value)
{
  m_drive = fabgl::iclamp(value, 0, DRIVES - 1);
}



// selects the drive, enabled and with the head loaded (else nothing is read nor written), saving its state
void MITS88Disk::beginImageTransfer(int drive, DiskState * prevState)
{
  prevState->drive   = m_drive;
  prevState->enabled = m_enabled;
  setDrive(drive);
  prevState->track      = m_track[m_drive];
  prevState->sector     = m_sector[m_drive];
  prevState->pos        = m_pos[m_drive];
  prevState->headLoaded = m_headLoaded[m_drive];
  m_enabled             = true;
  m_headLoaded[m_drive] = 0;  // 0 = loaded
}


void MITS88Disk::endImageTransfer(DiskState const & prevState)
{
  flush();
  m_track[m_drive]      = prevState.track;
  m_sector[m_drive]     = prevState.sector;
  m_pos[m_drive]        = prevState.pos;
  m_headLoaded[m_drive] = prevState.headLoaded;
  m_enabled             = prevState.enabled;
  m_drive               = prevState.drive;
}


void MITS88Disk::sendDiskImageToStream(int drive, Stream * stream)
{
  DiskState prevState;
  beginImageTransfer(drive, &prevState);

  for (int t = 0; t < m_tracksCount; ++t) {
    m_track[m_drive] = t;
    for (int s = 0; s < m_trackSize; ++s) {
      m_sector[m_drive] = s;
      m_pos[m_drive] = 0;
      for (int b = 0; b < SECTOR_SIZE; ++b) {
        int v = readByteFromDisk();
        stream->write(v);
      }
    }
  }

  endImageTransfer(prevState);
}



void MITS88Disk::receiveDiskImageFromStream(int drive, Stream * stream)
{
  DiskState prevState;
  beginImageTransfer(drive, &prevState);

  for (int t = 0; t < m_tracksCount; ++t) {
    m_track[m_drive] = t;
    for (int s = 0; s < m_trackSize; ++s) {
      m_sector[m_drive] = s;
      m_pos[m_drive] = 0;
      for (int b = 0; b < SECTOR_SIZE; ++b) {
        while (stream->available() == 0)
          ;
        int v = stream->read();
        writeByteToDisk(v);
      }
      writeByteToDisk(0);   // flush
      stream->write(0x06);  // ACK
    }
  }

  endImageTransfer(prevState);
}


// MITS88Disk
////////////////////////////////////////////////////////////////////////////////////


} // end of namespace
