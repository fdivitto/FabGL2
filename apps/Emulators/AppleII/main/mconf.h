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

** Machine configurations file (a2confs.txt, in the root of the SD card) **

Each line contains a machine configuration. Allowed tags:

"desc"  : Textual description of the configuration
"model" : iie+ (Apple IIe Enhanced, 65C02), iie (Apple IIe, 6502), ii+ (Apple II Plus, 6502). Default is iie+
"ram"   : Main memory in KB: 48 or 64 (language card) for the Apple II Plus. The Apple IIe always has 64
"aux"   : Card in the auxiliary slot of the Apple IIe. Default is 64:
            none   no card: 40 columns only
            80col  80-Column Text Card, 1 KB
            64     Extended 80-Column Text Card, 64 KB (Apple IIe with 128 KB: also double hi-res graphics)
            256, 512, 1024   RamWorks compatible cards, size in KB
"monitor" : color (NTSC composite), rgb, white, green, amber. Default is last: the last one selected with F11 or in the menu
"screen"  : Look of the screen: clean, scanlines, vintage (scan lines and frame of an old monitor). Default is last, as above
"rom"   : ROM image filename: 12 KB ($D000-$FFFF) or 20 KB for the Apple II Plus, 16 or 32 KB for the Apple IIe.
          When not specified, the Apple IIe Enhanced uses the free ROM included in the firmware (OpenII); the other
          models use the first ".rom" file of the SD card that contains the ROM of that model
"fd0"   : Drive 1 (slot 6), disk image filename: 140 KB images of sectors (.dsk, .do, .po, .2mg), .nib, .woz
"fd1"   : Drive 2

Filenames are relative to the root of the SD card and may contain a path (for example "apple2/DOS33.dsk").
A "http://..." or "https://..." value is downloaded once to the root of the SD card when the machine is started, then
used locally: the file name is the last part of the URL, decoded ("DOS%203.3.dsk" -> "DOS 3.3.dsk").

Examples:

    desc "Apple IIe Enhanced 128K"  aux 64  monitor green  screen vintage  fd0 "DOS 3.3.dsk"
    desc "Apple II Plus 48K"  model ii+  ram 48  rom "Apple2_Plus.rom"  fd0 games/disk1.woz
    desc "ProDOS, 1 MB"  model iie  aux 1024  rom apple2e.rom  fd0 https://www.example.com/ProDOS.po

*/


#pragma once


#include <stdint.h>

#include "fabgl.h"
#include "emudevs/machinelauncher.h"
#include "machine.h"


#define SD_MOUNT_PATH         "/SD"

#define MACHINE_CONF_FILENAME "a2confs.txt"

#define MAXPATH               256


// tags of the configurations file, layout of the configuration editor, predefined machines
extern const fabgl::MachineConfField MachineConfFields[];
extern const int                     MachineConfFieldsCount;
extern const char                    DefaultConfFile[];

// "Create Disk Image" of the configuration editor
extern const fabgl::DiskImageFormat  DiskImageFormats[];
extern const int                     DiskImageFormatsCount;


// model, memory sizes of a configuration (the values not valid for the model are corrected). ROM is not set
a2::Config machineConfig(fabgl::MachineConfItem * conf);

char const * modelName(a2::Model model);

// description of the card in the auxiliary slot
char const * auxName(int auxKB);

// ROM of the configuration. path (MAXPATH): the file, empty = the ROM included in the firmware. Returns false if there is
// no ROM (also when it is a URL not downloaded yet)
bool findROM(fabgl::MachineConfItem * conf, char * path);

// full path (MAXPATH) of an image (ROM, disk) given as path or URL (local name of the download). Empty for nullptr
void imagePath(fabgl::MachineConfItem * conf, char const * value, char * path);


// what the launcher shows of a configuration (fabgl::MachineLauncher::onLoadItem)
void describeMachine(fabgl::MachineLauncherItem * item);

// memory and card of the editor follow the model (fabgl::MachineLauncher::onEditorChange)
void editorChange(fabgl::MachineConfEditor * editor, char const * tag);
