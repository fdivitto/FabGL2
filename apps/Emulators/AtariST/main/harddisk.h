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


/*
  Hard disks of the Atari ST: images of the sectors (512 bytes) on the ACSI port.

  - ACSI commands (class 0, and class 1 with the ICD extension) for EmuTOS and for the drivers on the disk (AHDI, HDDRIVER)
  - the original TOS doesn't contain a hard disk driver: it executes the first sector of the disk, which loads one. When
    the disk has no driver the TOS receives a small program instead of that sector: it installs a driver whose functions
    are executed here (BIOS functions Rwabs, Getbpb, Mediach). The disk image isn't changed

  Partitions: MS-DOS (FAT16), Atari (GEM, BGM, XGM), or a disk without partitions.
*/


#include <stdint.h>
#include <stdio.h>

#include "emudevs/MC68000.h"


namespace st {


constexpr int HARDDISKS = 2;


class HardDisks {

public:

  HardDisks();
  ~HardDisks();

  bool insert(int unit, char const * filename);
  void remove(int unit);
  bool present(int unit)                         { return unit < HARDDISKS && m_unit[unit].file; }

  // power on. hostDriver = the operating system has no driver
  void reset(uint8_t * ram, uint32_t ramSize, bool hostDriver);

  // ACSI: a byte of a command. first = first byte (A1 low). Returns true if a disk answers (interrupt)
  bool command(uint8_t value, bool first, uint32_t * address, uint8_t * sectors);
  uint8_t status()                               { return m_status; }

  // line F instruction: true if it is one of the driver
  bool handleTrap(fabgl::MC68000 * CPU);

  // true if the file can be a disk image. *size = bytes
  static bool checkImage(char const * filename, int64_t * size);

  // creates a disk with up to four FAT16 partitions of 32 MB, that EmuTOS, TOS and the computers can use
  static constexpr int MIN_CREATE_MB = 5;
  static constexpr int MAX_CREATE_MB = 128;
  static bool create(char const * filename, int MB);


private:

  static constexpr int MAXPARTITIONS = 14;      // C..P
  static constexpr int CHUNK         = 8;       // sectors transferred at once

  struct Unit {
    FILE *   file;        // for writing, or the same of reader
    FILE *   reader;
    bool     writeProtected;
    uint32_t sectors;
  };

  struct Partition {
    uint8_t  unit;
    bool     FAT16;
    bool     valid;       // the BPB is good
    uint32_t start;
    uint32_t size;
    uint16_t sectorSize;
    uint16_t clusterSectors;
    uint16_t rootSectors;
    uint16_t FATSectors;
    uint16_t FATStart;    // of the FAT used by the GEMDOS (the second)
    uint16_t dataStart;
    uint16_t clusters;
    bool     singleFAT;
  };

  bool transfer(int unit, uint32_t sector, uint32_t count, uint8_t * data, bool write);
  int  execute(uint32_t * address, uint8_t * sectors);
  bool reply(uint8_t const * data, int size, uint32_t * address);

  bool bootSector(uint8_t * sector);
  void scan();
  void scanMBR(int unit, uint8_t * sector);
  void scanAtari(int unit, uint8_t * sector);
  void addPartition(int unit, uint32_t start, uint32_t size, bool FAT12);

  void install(uint32_t base);
  void readWrite(fabgl::MC68000 * CPU);

  void put16(uint32_t address, uint16_t value);
  void put32(uint32_t address, uint32_t value);
  uint32_t get32(uint32_t address);

  Unit      m_unit[HARDDISKS];
  uint8_t * m_buffer;           // CHUNK sectors in internal RAM

  uint8_t * m_ram;
  uint32_t  m_ramSize;

  uint8_t   m_command[16];
  int       m_length;           // bytes received
  int       m_target;
  uint8_t   m_status;
  uint8_t   m_sense[HARDDISKS];

  bool      m_hostDriver;       // the TOS will receive the driver
  bool      m_installing;       // the TOS has received it
  uint32_t  m_driver;           // address of the installed driver, 0 = none
  uint32_t  m_oldVector[3];
  Partition m_partition[MAXPARTITIONS];
  int       m_partitions;
  int       m_maxSectorSize;
};


} // namespace st
