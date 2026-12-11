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
 * @brief This file contains the fabgl::MacDiskDriver definition.
 */


#include <stdint.h>
#include <stdio.h>
#include <stddef.h>

#include "MC68000.h"
#include "MacIWM.h"


namespace fabgl {


/**
 * @brief Disk driver of an emulated Macintosh Plus/512Ke: disk images of any size, without the floppy controller
 *
 * install() replaces the ".Sony" driver of the ROM (128 KB ROM, in the memory given to the emulator) with a small
 * 68000 driver that calls the emulator through line F instructions (handleTrap(), from the exception callback of
 * the CPU). Prime, Control and Status run on the host: reads and writes go straight between the image file and
 * the memory of the Macintosh. The Macintosh sees the images as Sony drives 1 and 2 of any size: 400K/800K
 * floppies, 1.4 MB floppies and hard disk volumes (raw HFS/MFS volume images, like the ".dsk" images of other
 * emulators, or Disk Copy 4.2 images).
 *
 * See the MacEmulator app.
 *
 * @ingroup emulation
 */
class MacDiskDriver {

public:

  static constexpr int DRIVES = 2;     // drive numbers 1 and 2 of the Macintosh: index 0 and 1 here

  MacDiskDriver();
  ~MacDiskDriver();

  /**
   * @brief Replaces the ".Sony" driver of a ROM
   *
   * @param romPage0 First 64 KB of the ROM (Macintosh address 0x400000)
   * @param romPage1 Second 64 KB (0x410000), or nullptr
   *
   * @return false if the driver was not found: the ROM is not changed (64 KB ROMs are not supported)
   */
  bool install(uint8_t * romPage0, uint8_t * romPage1);

  /** @brief true if install() replaced the driver */
  bool installed()                               { return m_driverAddress != 0; }

  /** @brief Resets the driver (power on, the Macintosh memory is cleared). Disks stay inserted */
  void reset();

  /**
   * @brief Executes a driver call: call it from the exception callback of the CPU for vector 11 (line F)
   *
   * @return true if the instruction belongs to the driver (the CPU continues after it), false = not handled
   */
  bool handleTrap(MC68000 * cpu);

  /**
   * @brief Inserts a disk
   *
   * @param drive 0 or 1
   * @param filename Image file
   * @param writeProtected Locks the disk (also when the file can't be opened for writing)
   *
   * @return false if the image is not valid
   */
  bool insertDisk(int drive, char const * filename, bool writeProtected = false);

  /** @brief Ejects a disk. The Macintosh is told only when the program ejects it */
  void ejectDisk(int drive);

  bool diskInserted(int drive)                   { return m_drive[drive].file != nullptr; }

  char const * diskFilename(int drive)           { return m_drive[drive].filename; }

  void setDiskEjectCallback(void * context, MacDiskEjectCallback value) { m_ejectContext = context; m_ejectCallback = value; }

  /**
   * @brief Size of the disk data
   *
   * @return Data size in bytes (multiple of 512: raw image or Disk Copy 4.2 data), 0 = not a valid image or not found
   */
  static uint32_t diskImageSize(char const * filename);

private:

  static constexpr int BUFFERSIZE = 2048;

  struct Drive {
    FILE *     file;
    char *     filename;
    uint32_t   dataOffset;
    uint32_t   size;
    bool       writeProtected;
    bool       insertPending;     // a disk inserted event must be posted
  };

  void setupDrive(MC68000 * cpu, int drive);
  void writeDriveFlags(MC68000 * cpu, int drive);
  int16_t prime(MC68000 * cpu, uint32_t pb, uint32_t dce);
  int16_t control(MC68000 * cpu, uint32_t pb, uint32_t dce);
  int16_t status(MC68000 * cpu, uint32_t pb, uint32_t dce);
  void copyToMac(MC68000 * cpu, uint32_t address, uint8_t const * src, int size);
  void copyFromMac(MC68000 * cpu, uint32_t address, uint8_t * dst, int size);
  static void poke16(MC68000 * cpu, uint32_t address, uint16_t value)   { cpu->poke16(address, value); }
  static void poke32(MC68000 * cpu, uint32_t address, uint32_t value)   { cpu->poke16(address, value >> 16); cpu->poke16(address + 2, value); }

  uint32_t             m_driverAddress;   // Macintosh address of the driver (0 = not installed)
  uint32_t             m_vars;            // driver variables in the system heap (0 = driver not open)
  Drive                m_drive[DRIVES];
  void *               m_ejectContext;
  MacDiskEjectCallback m_ejectCallback;
  uint8_t              m_buffer[BUFFERSIZE];   // file <-> Macintosh memory
};


} // namespace fabgl
