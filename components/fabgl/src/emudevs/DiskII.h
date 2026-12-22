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
 * @brief This file contains the fabgl::DiskII definition.
 */


#include <stdint.h>
#include <stdio.h>


namespace fabgl {


/** \ingroup Enumerations
 * @brief Format of the disk image inserted into a drive of fabgl::DiskII
 */
enum class DiskIIFormat : uint8_t {
  None,          /**< No disk */
  DOSOrder,      /**< 140 KB of sectors in DOS 3.3 order (.dsk, .do) */
  ProDOSOrder,   /**< 140 KB of sectors in ProDOS order (.po) */
  NIB,           /**< Nibbles of each track (.nib) */
  WOZ,           /**< Bits of each track, version 1 or 2 (.woz): also copy protected disks */
};


/**
 * @brief Apple Disk II floppy controller with two 5.25" drives
 *
 * The disk is emulated as the stream of bits that passes under the head (one every 4 CPU cycles), with the data
 * register that shifts them in, so the software of the original controller works unchanged: DOS 3.3, ProDOS, fast
 * loaders and most copy protections. Images of sectors (.dsk, .do, .po, .2mg) are encoded into bits (16 sectors, 6 and
 * 2 encoding) when a track is reached, and decoded back when a written track is left. A .woz image contains the
 * original bits.
 *
 * The time comes from the CPU: each access gets the value of its cycle counter (1.02 MHz), exact at the cycle
 * (fabgl::MOS65C02).
 *
 * The boot ROM of the card is not included.
 *
 * @ingroup emulation
 */
class DiskII {

public:

  static constexpr int DRIVES     = 2;

  /** @brief Size of the buffer of a track, in bytes */
  static constexpr int TRACK_SIZE = 8192;

  /** @brief Size of a sector image */
  static constexpr int IMAGE_SIZE = 35 * 16 * 256;

  DiskII();
  ~DiskII();

  /**
   * @brief Allocates the buffers (12 KB of internal RAM)
   *
   * @return False if there isn't enough memory
   */
  bool begin();

  /** @brief Reset line: stops the motor, the registers go to the read state */
  void reset();

  /**
   * @brief CPU access to one of the 16 switches of the controller ($C080..$C08F + slot * 16)
   *
   * @param reg Switch, 0..15
   * @param write True for a write
   * @param value Value written
   * @param cycles CPU cycle counter at the access
   *
   * @return Value read
   */
  uint8_t access(int reg, bool write, uint8_t value, uint32_t cycles);

  /**
   * @brief Inserts a disk image from a file
   *
   * The format comes from the content and the extension of the file. The disk is write protected when the file can't be
   * opened for writing or the image says it.
   *
   * @param drive Drive, 0 or 1
   * @param path Full path of the file
   *
   * @return False if the file can't be read or is not a 5.25" disk image
   */
  bool insert(int drive, char const * path);

  /**
   * @brief Inserts a write protected disk from memory (for example a program in flash)
   *
   * @param drive Drive, 0 or 1
   * @param data Sectors in DOS 3.3 order. It must stay valid
   * @param size Size of data, up to IMAGE_SIZE: the rest of the disk is filled with zeros
   *
   * @return False if size is not valid
   */
  bool insert(int drive, uint8_t const * data, int size);

  /** @brief Ejects a disk, saving what has been written */
  void eject(int drive);

  /** @brief Writes the current track to the image file, if modified */
  void flush();

  /** @brief Format of the inserted disk, DiskIIFormat::None = no disk */
  DiskIIFormat format(int drive) const                     { return m_drive[drive].format; }

  /** @brief Determines whether the inserted disk is write protected */
  bool writeProtected(int drive) const                     { return m_drive[drive].writeProtected; }

  /**
   * @brief Determines whether the disk of the selected drive is spinning
   *
   * The motor stops a second after it is switched off.
   *
   * @param cycles CPU cycle counter
   */
  bool spinning(uint32_t cycles);

  /** @brief Selected drive, 0 or 1 */
  int selectedDrive() const                                { return m_selected; }

  /** @brief Track under the head of a drive, in quarters of track (0..159) */
  int quarterTrack(int drive) const                        { return m_drive[drive].position; }

  /**
   * @brief Determines the format of an image file
   *
   * @param path Full path of the file
   *
   * @return The format, DiskIIFormat::None = not a supported image
   */
  static DiskIIFormat identify(char const * path);


private:

  struct Drive {
    DiskIIFormat    format;
    bool            writeProtected;
    FILE *          file;
    uint8_t const * data;           // image in memory
    int             dataSize;
    uint32_t        dataOffset;     // of the first track in the file (2MG header)
    uint8_t         volume;
    uint8_t         bitTiming;      // WOZ: duration of a bit, in units of 1/8 of CPU cycle (32 = 4 cycles)
    uint8_t         wozVersion;
    uint32_t        wozTRKS;        // offset of the content of the TRKS chunk
    uint8_t *       wozTMAP;        // 160 bytes: quarter track -> track
    int16_t         position;       // head, in quarters of track
  };

  static bool openImage(char const * path, Drive * drive);
  static bool parseWOZ(FILE * file, Drive * drive);

  void selectTrack();
  int trackIndex(Drive const & drive);
  bool readSectors(Drive & drive, int track);
  void loadTrack(Drive & drive, int track);
  void encodeTrack(Drive & drive, int track);
  bool decodeTrack(Drive & drive, int track);
  void nibblesToBits(int count);
  void saveNibbles(Drive & drive, int track);
  void moveHead();
  void update(uint32_t cycles);
  int readBit();
  void putBits(uint32_t value, int count);
  int nextNibble(int * pos, int * left);

  Drive     m_drive[DRIVES];
  uint8_t   m_selected;
  uint8_t   m_phases;       // stepper magnets
  bool      m_motor;        // switch
  bool      m_spinning;     // the motor stops after a delay
  uint32_t  m_motorOff;     // time of the switch off
  bool      m_Q6;
  bool      m_Q7;

  // track under the head
  uint8_t * m_track;        // bits, MSB first
  uint8_t * m_sectors;      // 16 sectors, temporary
  int       m_trackBits;    // 0 = no data (noise)
  int       m_trackIndex;   // loaded track (-1 = none), its meaning depends on the format
  int8_t    m_trackDrive;
  bool      m_dirty;
  int       m_bitPos;

  // sequencer
  uint32_t  m_lastCycles;
  uint32_t  m_timeAcc;      // 1/8 of CPU cycle
  uint8_t   m_data;         // data register
  uint8_t   m_hold;         // 0 = shifting, 1 = byte complete, 2 = first bit of the next byte received
  uint8_t   m_window;       // last bits from the head
  uint32_t  m_random;
};


}  // namespace fabgl
