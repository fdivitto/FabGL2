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


#pragma once


/**
 * @file
 *
 * @brief This file contains the MITS Altair 8800 I/O boards: fabgl::MITS88Device, fabgl::MITS88SIO and fabgl::MITS88Disk.
 */


#include <stdint.h>
#include <stdio.h>

#include "fabutils.h"


namespace fabgl {


/**
 * @brief Base of the emulated Altair 8800 I/O boards
 *
 * The machine keeps a list of devices (linked by `next`) and offers each I/O port access to them in turn until one
 * handles it. tick() is called after every CPU instruction with its cycles (2 MHz clock).
 *
 * See the Altair8800 app.
 *
 * @ingroup emulation
 */
struct MITS88Device {
  virtual ~MITS88Device() { }

  /**
   * @brief Reads an I/O port
   *
   * @param port 8 bit port address
   * @param result Receives the value read
   *
   * @return True if the port belongs to this device
   */
  virtual bool read(int port, int * result) = 0;

  /**
   * @brief Writes an I/O port
   *
   * @param port 8 bit port address
   * @param value Value to write
   *
   * @return True if the port belongs to this device
   */
  virtual bool write(int port, int value) = 0;

  /** @brief Advances the device time by the cycles of the last instruction */
  virtual void tick(int cycles) { }

  /** @brief Next device of the machine list */
  MITS88Device * next = nullptr;
};



/**
 * @brief MITS 88-SIO / 88-2SIO serial port, connected to a fabgl::Stream
 *
 * Two ports: status at the base address (bit 0 = a character is available, bit 1 = ready to transmit), data at base + 1.
 * The CP/M and BASIC disks of the Altair8800 app use 0x00 (88-SIO) and 0x10, 0x12 (88-2SIO).
 *
 * @ingroup emulation
 */
class MITS88SIO : public MITS88Device {

public:

  /**
   * @brief Creates the serial port
   *
   * @param address Base I/O address (status port)
   */
  MITS88SIO(int address);

  /** @brief Sets the stream that receives the transmitted characters and gives the received ones (nullptr = none) */
  void attachStream(Stream * value)  { m_stream = value; }

  bool read(int port, int * result);
  bool write(int port, int value);

private:

  int      m_address;
  Stream * m_stream;
};



/** @brief Disk format of fabgl::MITS88Disk */
enum class MITS88DiskFormat {
  Disk_338K,      /**< 8" disk, 77 tracks of 32 sectors (88-DCDD) */
  MiniDisk_76K,   /**< 5.25" minidisk, 35 tracks of 16 sectors (88-MDS) */
};



/**
 * @brief MITS 88-DCDD (8") and 88-MDS (minidisk) floppy disk controller, up to 4 drives
 *
 * Ports 0x08 (drive select / status), 0x09 (drive control / sector position) and 0x0A (data). Sectors are 137 bytes
 * in the Altair format (images as produced by the SIMH Altair emulator), timings follow the real controller
 * (sector changes, byte ready). A drive can mount a read-only image in memory, an image file (read/write, created
 * filled with 0xE5 when missing) or a file created from an image in memory. File accesses are buffered one track at a
 * time: call flush() before the files are read by other code.
 *
 * The boot ROM of the controller (BootROM, at BootROMAddress) loads the first sectors of drive 0.
 *
 * @ingroup emulation
 */
class MITS88Disk : public MITS88Device {

public:

  static constexpr int DRIVES      = 4;      /**< Number of drives */
  static constexpr int SECTOR_SIZE = 137;    /**< Bytes per sector */

  /** @brief 88-DCDD disk boot loader ROM */
  static const uint8_t BootROM[256];

  /** @brief Address of the boot ROM (also its entry point) */
  static constexpr int BootROMAddress = 0xFF00;

  /**
   * @brief Creates the controller
   *
   * @param diskFormat Format of every drive
   */
  MITS88Disk(MITS88DiskFormat diskFormat);

  ~MITS88Disk();

  MITS88DiskFormat diskFormat()   { return m_diskFormat; }

  /** @brief Size of a disk image in bytes */
  size_t diskSize()               { return tracksCount() * sectorsPerTrack() * SECTOR_SIZE; }

  int sectorsPerTrack()           { return m_trackSize; }

  int tracksCount()               { return m_tracksCount; }

  /** @brief Mounts a read-only image in memory (diskSize() bytes, must stay valid) */
  void attachReadOnlyBuffer(int drive, uint8_t const * data);

  /** @brief Mounts an image file read/write; a missing file is created as a blank (0xE5) disk */
  void attachFile(int drive, char const * filename);

  /** @brief Creates filename from an image in memory when it doesn't exist yet, then mounts it read/write */
  void attachFileFromImage(int drive, char const * filename, uint8_t const * data);

  /** @brief Unmounts a drive (pending writes are flushed) */
  void detach(int drive);

  /** @brief Unmounts every drive */
  void detachAll();

  /** @brief Writes the buffered data to the image files */
  void flush();

  /** @brief Sends the whole image of a drive to a stream (raw bytes, track by track) */
  void sendDiskImageToStream(int drive, Stream * stream);

  /** @brief Receives a whole image from a stream, sending 0x06 (ACK) after each sector */
  void receiveDiskImageFromStream(int drive, Stream * stream);

  /** @brief Selects the current drive (0 to DRIVES - 1) */
  void setDrive(int value);

  int drive()                     { return m_drive; }

  bool read(int port, int * result);
  bool write(int port, int value);
  void tick(int cycles);

private:

  struct DiskState {
    int8_t  drive;
    bool    enabled;
    uint8_t track;
    int8_t  sector;
    uint8_t pos;
    int8_t  headLoaded;
  };

  int  readByteFromDisk();
  void writeByteToDisk(int value);

  void beginImageTransfer(int drive, DiskState * prevState);
  void endImageTransfer(DiskState const & prevState);

  void fileFlush(FILE * file = nullptr);
  void fetchFileData(FILE * file, int position, int size);
  void fileRead(int position, void * buffer, int size, FILE * file);
  void fileWrite(int position, void const * buffer, int size, FILE * file);

  uint64_t         m_tick;
  MITS88DiskFormat m_diskFormat;
  uint8_t const *  m_readOnlyBuffer[DRIVES];    // when using attachReadOnlyBuffer
  FILE *           m_file[DRIVES];              // when using attachFile
  uint8_t *        m_fileSectorBuffer[DRIVES];  // when using attachFile (sector buffer)
  int8_t           m_drive;
  uint8_t          m_track[DRIVES];
  int8_t           m_sector[DRIVES];
  uint8_t          m_pos[DRIVES];               // read/write position
  uint8_t          m_trackSize;                 // number of sectors per track
  uint8_t          m_tracksCount;               // number of tracks per disc
  // status word (0 = active, 1 = inactive)
  int8_t           m_readByteReady[DRIVES];
  int8_t           m_sectorTrue[DRIVES];
  int8_t           m_headLoaded[DRIVES];
  // state changes timings (in ticks)
  uint64_t         m_readByteTime[DRIVES];
  uint64_t         m_sectorChangeTime[DRIVES];
  bool             m_enabled;
  int32_t          m_sectorChangeDuration;      // us

  // file buffer (one track)
  FILE *           m_bufFile;
  uint8_t *        m_bufData;
  int              m_bufPos;                    // file position of m_bufData, -1 = empty
  bool             m_bufChanged;
};


} // end of namespace
