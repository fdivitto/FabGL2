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
 * @brief This file contains the fabgl::MacIWM definition.
 */


#include <stdint.h>
#include <stdio.h>
#include <stddef.h>


namespace fabgl {


/** @brief Called when the program ejects a disk */
typedef void (*MacDiskEjectCallback)(void * context, int drive);

/** @brief Allocates a disk buffer. The memory is never freed */
typedef void * (*MacAllocCallback)(void * context, size_t size);


/**
 * @brief Macintosh floppy controller (IWM, Integrated Woz Machine) with two Sony 3.5" drives
 *
 * The drives read raw disk images (400K or 800K sectors, or Disk Copy 4.2 images with tags). The GCR stream of a
 * track side is built on demand from the image (one read of the whole side), the written data fields are decoded
 * and stored into the image when the program leaves write mode. 800K disks need double sided drives
 * (setDoubleSidedDrives(), Macintosh 512Ke/Plus: 128 KB ROM).
 *
 * Times are in CPU cycles of the Macintosh (7.8336 MHz): they drive the tachometer and the write handshake.
 * The machine passes the head select line (VIA PA5) with setHeadSelect().
 *
 * See the MacEmulator app.
 *
 * @ingroup emulation
 */
class MacIWM {

public:

  static constexpr int CLOCK        = 7833600;            // Hz, CPU clock (unit of the times)
  static constexpr int DRIVES       = 2;                  // internal and external
  static constexpr int TRACKBUFSIZE = 9216;               // GCR stream of a track (12 sectors: 8836 bytes)
  static constexpr int WRITEBUFSIZE = 12288;
  static constexpr int READBUFSIZE  = 12 * 512 + 12 * 12; // sectors (and tags) of a track side, read at once

  /** @brief Total size of the disk buffers (allocated by the first reset()) */
  static constexpr int BUFFERSSIZE  = DRIVES * 2 * TRACKBUFSIZE + WRITEBUFSIZE + READBUFSIZE;

  MacIWM();
  ~MacIWM();

  /**
   * @brief Sets the allocator of the disk buffers (one block of 2 * TRACKBUFSIZE per drive, WRITEBUFSIZE, READBUFSIZE)
   *
   * Without it the buffers are allocated with malloc() and freed by the destructor. Call before reset()
   */
  void setAllocator(void * context, MacAllocCallback allocator)   { m_allocContext = context; m_allocator = allocator; }

  void setDiskEjectCallback(void * context, MacDiskEjectCallback value) { m_ejectContext = context; m_ejectCallback = value; }

  /** @brief Double sided (800K) drives: Macintosh 512Ke/Plus */
  void setDoubleSidedDrives(bool value)          { m_doubleSided = value; }

  /**
   * @brief Motor speed of the single sided (400K) drives, set by the Macintosh 128K/512K
   *
   * The hardware makes a PWM signal from the lower bytes of the sound buffer (one per scan line). The 64 KB ROM measures
   * the speed (tachometer) at two PWM values to calibrate it, then changes it for each zone of the disk. Call it once per
   * frame. Without it, and with double sided drives (which regulate their speed), each zone has its nominal speed.
   *
   * @param buffer Sound buffer (big endian words)
   * @param count Number of words
   */
  void setSpeedBuffer(uint8_t const * buffer, int count);

  /** @brief Head select line (VIA PA5): selects the side and the drive registers 8-15 */
  void setHeadSelect(bool value)                 { m_headSel = value; }

  /** @brief Resets controller and drives (power on). The first call allocates the buffers */
  void reset();

  /** @brief Resets the controller only (68000 RESET instruction) */
  void resetController();

  /**
   * @brief Accesses a register
   *
   * @param reg Register number 0..15 (address bits 9-12): bit 0 = level, bits 1-3 = line (0-3 phases CA0, CA1, CA2,
   *            LSTRB, 4 enable, 5 drive select, 6 Q6, 7 Q7)
   * @param write true = write
   * @param value Value to write
   * @param time Current time
   *
   * @return Value read
   */
  uint8_t access(int reg, bool write, uint8_t value, uint64_t time);

  /**
   * @brief Inserts a disk
   *
   * @return false if the image is not valid, or it is a 800K disk and the drives are single sided
   */
  bool insertDisk(int drive, char const * filename, bool writeProtected = false);

  void ejectDisk(int drive);

  bool diskInserted(int drive)                   { return m_drive[drive].file != nullptr; }

  char const * diskFilename(int drive)           { return m_drive[drive].filename; }

  /** @brief Size of the disk data (409600 or 819200), 0 = not a valid disk image */
  static int diskImageSize(char const * filename);

private:

  // raw image of a 3.5" disk (400K or 800K, raw sectors or Disk Copy 4.2)
  struct Drive {
    FILE *     file;
    char *     filename;
    uint32_t   dataOffset;     // offset of sector 0 in the file
    int32_t    tagOffset;      // offset of the tags (Disk Copy 4.2), -1 = no tags
    uint8_t    sides;          // sides of the disk: 1 = 400K, 2 = 800K
    bool       writeProtected;
    bool       motorOn;
    bool       stepDirPrev;    // true = towards track 0
    bool       diskSwitched;
    uint8_t    cylinder;

    // GCR stream of the current track (both sides)
    uint8_t *  track[2];
    int        trackLength[2];
    int        trackCylinder[2];  // -1 = not valid
    int        pos;               // next byte to read
  };

  void allocateBuffers();
  void setLine(int line, bool level, uint64_t time);
  Drive * currentDrive();
  bool driveSense(Drive * d, uint64_t time);
  void driveCommand(Drive * d);
  uint8_t driveReadByte(Drive * d, uint64_t time);
  void driveBuildTrack(Drive * d, int cylinder, int side);
  void writeData(uint8_t value, uint64_t time);
  void flushWrite();
  long sectorOffset(Drive * d, int cylinder, int side, int sector);

  uint8_t              m_lines;    // bit 0-3 = phases, 4 = enable, 5 = select, 6 = Q6, 7 = Q7
  uint8_t              m_mode;
  bool                 m_headSel;
  bool                 m_doubleSided;
  int                  m_PWMSpeed;    // speed of the single sided drives (RPM * 100), 0 = nominal speed of the zone
  void *               m_allocContext;
  MacAllocCallback     m_allocator;
  bool                 m_buffersAllocated;
  uint8_t *            m_writeBuf;
  uint8_t *            m_readBuf;
  int                  m_writeLen;
  uint64_t             m_lastWrite;
  bool                 m_writing;
  Drive                m_drive[DRIVES];
  void *               m_ejectContext;
  MacDiskEjectCallback m_ejectCallback;
};


} // namespace fabgl
