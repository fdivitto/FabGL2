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


/*

** Machine configurations file (macconfs.txt, in the root of the SD card) **

Each line contains a machine configuration. Allowed tags:

"desc"  : Textual description of the configuration
"model" : Macintosh model. Values: 128k, 512k (64 KB ROM, 400K drives), 512ke, plus (128 KB ROM, 800K drives).
          Default is plus
"rom"   : ROM image filename. When not specified, the ROM is searched among the ".rom" files of the SD card: the first
          4 bytes of a Macintosh ROM are its checksum, which identifies the model
"ram"   : RAM size in KB: 128 or 512 for the 128K/512K, 512, 1024 or 2048 for the 512Ke/Plus. Default depends on the model
"fd0"   : Internal floppy drive, disk image filename (raw 400K/800K image or Disk Copy 4.2)
"fd1"   : External floppy drive, disk image filename

Filenames are relative to the root of the SD card and may contain a path (for example "mac/System 6.0.8.dsk").

Examples:

    desc "Macintosh Plus - System 3.2"  model plus ram 1024 fd0 "System 3.2.dsk"
    desc "Macintosh 512K"  model 512k  rom "Mac512K.rom"  fd0 "System 2.0.dsk"  fd1 "MacWrite.dsk"

*/


#pragma once


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "fabgl.h"
#include "machine.h"


#define SD_MOUNT_PATH         "/SD"

#define MACHINE_CONF_FILENAME "macconfs.txt"

#define MAXPATH               256


enum class MacModel : uint8_t {
  Mac128K,
  Mac512K,
  Mac512Ke,
  MacPlus,
};


struct MachineConfItem {
  MachineConfItem * next;
  char            * desc;
  MacModel          model;
  char            * rom;                    // nullptr = search by checksum
  int               ramKB;                  // 0 = model default
  char            * disk[mac::DRIVES];      // path relative to SD_MOUNT_PATH

  MachineConfItem();
  ~MachineConfItem();

  bool isValid()                                { return desc != nullptr; }

  void setDesc(char const * value)              { setString(&desc, value); }
  void setROM(char const * value)               { setString(&rom, value); }
  void setDisk(int index, char const * value)   { setString(&disk[index], value); }
  void setModel(char const * value);
  void setRAM(char const * value)               { ramKB = atoi(value); }

  // RAM actually used (KB): the configured one, if valid for the model, otherwise the default
  int RAMKB();

  static void setString(char * * dest, char const * value);
};


class MachineConf {
public:
  MachineConf();
  ~MachineConf();

  void loadFromFile(FILE * file);
  void saveToFile(FILE * file);

  bool deleteItem(int index);

  void addItem(MachineConfItem * item);
  void insertItem(int insertingPoint, MachineConfItem * item);

  MachineConfItem * getFirstItem()     { return m_itemsList; }
  MachineConfItem * getItem(int index);

private:

  void cleanUp();

  MachineConfItem * m_itemsList;
};



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// models, ROMs and disks


char const * modelName(MacModel model);
char const * modelTag(MacModel model);
bool modelHas64KROM(MacModel model);

// RAM sizes (KB) allowed for the model, count returned
int modelRAMSizes(MacModel model, int const * * sizes);

// ROM identified by its checksum (first 4 bytes), nullptr if unknown
char const * ROMDescription(uint32_t checksum);

// full path of the ROM of the configuration (searched on the SD card when not specified). Returns false if not found
bool findROM(MachineConfItem * conf, char * path);

// full path of a file of the SD card
void SDPath(char * dest, char const * path);

// size of a file of the SD card (path relative to the root), -1 if it doesn't exist
long SDFileSize(char const * path);



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// helpers


void loadMachineConfiguration(MachineConf * mconf);

void saveMachineConfiguration(MachineConf * mconf);

void editConfigDialog(fabgl::InputBox * ibox, MachineConf * mconf, int idx);

void newConfigDialog(fabgl::InputBox * ibox, MachineConf * mconf, int idx);

void delConfigDialog(fabgl::InputBox * ibox, MachineConf * mconf, int idx);

// theme of the user interface (launcher, dialogs, configuration editor), defined in MacEmulator.cpp
extern fabgl::uiDarkTheme theme;

// header of the screens (title, line below)
void drawInfo(fabgl::Canvas * canvas);
