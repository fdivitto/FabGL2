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
"model" : Macintosh model. Values: 128k, 512k (64 KB ROM, 400K disks), 512ke, plus (128 KB ROM, disks of any size).
          Default is plus
"rom"   : ROM image filename. When not specified, the ROM is searched among the ".rom" files of the SD card: the first
          4 bytes of a Macintosh ROM are its checksum, which identifies the model
"ram"   : RAM size in KB: 128 or 512 for the 128K/512K, 512, 1024 or 2048 for the 512Ke/Plus. Default depends on the model
"fd0"   : Internal drive, disk image filename: raw image or Disk Copy 4.2. 128K/512K: 400K floppies. 512Ke/Plus: any
          size (400K/800K/1.4 MB floppies, hard disk volumes like "System 6.0.8 HD.dsk")
"fd1"   : External drive, disk image filename

Filenames are relative to the root of the SD card and may contain a path (for example "mac/System 6.0.8.dsk").
A "http://..." or "https://..." value is downloaded once to the root of the SD card when the machine is started, then
used locally: the file name is the last part of the URL, decoded ("System%203.2.dsk" -> "System 3.2.dsk").

Examples:

    desc "Macintosh Plus - System 3.2"  model plus ram 1024 fd0 "System 3.2.dsk"
    desc "Macintosh 512K"  model 512k  rom "Mac512K.rom"  fd0 "System 2.0.dsk"  fd1 "MacWrite.dsk"
    desc "Macintosh Plus"  model plus  rom https://www.fabglib.org/downloads/mac/4D1F8172%20-%20MacPlus%20v3.ROM

*/


#pragma once


#include <stdint.h>

#include "fabgl.h"
#include "emudevs/machinelauncher.h"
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


// tags of the configurations file, layout of the configuration editor, predefined machines
extern const fabgl::MachineConfField MachineConfFields[];
extern const int                     MachineConfFieldsCount;
extern const char                    DefaultConfFile[];

// "Create Disk Image" of the configuration editor
extern const fabgl::DiskImageFormat  DiskImageFormats[];
extern const int                     DiskImageFormatsCount;


////////////////////////////////////////////////////////////////////////////////////////////////////////////
// models, ROMs and disks


char const * modelName(MacModel model);
bool modelHas64KROM(MacModel model);

// RAM sizes (KB) allowed for the model, count returned
int modelRAMSizes(MacModel model, int const * * sizes);

// ROM identified by its checksum (first 4 bytes), nullptr if unknown
char const * ROMDescription(uint32_t checksum);

// model of a configuration
MacModel machineModel(fabgl::MachineConfItem * conf);

// RAM actually used (KB): the configured one, if valid for the model, otherwise the default
int machineRAMKB(fabgl::MachineConfItem * conf);

// full path of the ROM of the configuration (searched on the SD card when not specified). Returns false if not found
// (also when it is a URL not downloaded yet)
bool findROM(fabgl::MachineConfItem * conf, char * path);

// full path (MAXPATH) of an image (ROM, disk) given as path or URL (local name of the download). Empty for nullptr
void imagePath(fabgl::MachineConfItem * conf, char const * value, char * path);


////////////////////////////////////////////////////////////////////////////////////////////////////////////
// launcher


// what the launcher shows of a configuration (fabgl::MachineLauncher::onLoadItem)
void describeMachine(fabgl::MachineLauncherItem * item);

// the RAM sizes of the editor follow the model (fabgl::MachineLauncher::onEditorChange)
void editorChange(fabgl::MachineConfEditor * editor, char const * tag);
