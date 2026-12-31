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

** Machine configurations file (stconfs.txt, in the root of the SD card) **

Each line contains a machine configuration. Allowed tags:

"desc"  : Textual description of the configuration
"tos"   : Operating system:
            emutos : EmuTOS, included in the emulator (default)
            1.04   : TOS 1.04 US, downloaded the first time and kept in the internal flash
            2.06   : TOS 2.06 US, as above
            file   : the ROM image given by "rom"
"rom"   : ROM image filename (tos = file): 192 KB (TOS 1.0, 1.02, 1.04, EmuTOS) or 256 KB (TOS 2.06, EmuTOS)
"ram"   : RAM size in KB: 512, 1024 (default), 2048. ESP32-S3: also 4096
"mon"   : Monitor: color (default), mono (640x400)
"speed" : Speed of the CPU: max (all the time available, default), 8 (8 MHz like the real one)
"joy"   : Joystick on the keyboard: off (default), keys (cursor keys, fire = right CTRL or ALT)
"midi"  : MIDI ports:
            off  : not connected (default)
            usb  : USB connector of the board, 115200 baud (ESP32-S3 native USB: any speed)
            gpio : GPIOs of the board, 31250 baud, given by "midout" and "midin"
"midout": GPIO of MIDI OUT, or none. ESP32: 1 (default), 2 (not on the TTGO VGA32). FNK0104: 2 (default), 3, 14, 21
"midin" : GPIO of MIDI IN, or none. ESP32: 34 (default), 36, 39, 35 (TTGO VGA32), 2 (other boards). FNK0104: 3 (default), 2, 14, 21
"fd0"   : Floppy disk A, image filename (.st, .msa)
"fd1"   : Floppy disk B
"hd0"   : Hard disk, image filename: the sectors of a whole disk. When the file doesn't exist it is created at the start
"hd1"   : Second hard disk

Filenames are relative to the root of the SD card and may contain a path (for example "atari/game.st").
A "http://..." or "https://..." value is downloaded once to the root of the SD card when the machine is started, then
used locally: the file name is the last part of the URL, decoded.

Examples:

    desc "1040 ST with hard disk"  hd0 atari_hd.img
    desc "My game"  tos 1.04  speed 8  joy keys  fd0 "games/my game.msa"

*/


#pragma once


#include <stdint.h>

#include "fabgl.h"
#include "emudevs/machinelauncher.h"
#include "machine.h"


#define SD_MOUNT_PATH         "/SD"
#define SPIFFS_MOUNT_PATH     "/spiffs"

#define MACHINE_CONF_FILENAME "stconfs.txt"

#define MAXPATH               256


// tags of the configurations file, layout of the configuration editor, predefined machines
extern fabgl::MachineConfField       MachineConfFields[];
extern const int                     MachineConfFieldsCount;
extern const char                    DefaultConfFile[];
extern const char                    BuiltInConfs[];          // without SD card

// the options that depend on the board (GPIOs of the MIDI): to call before using MachineConfFields
void setupMachineConfFields();

// "Create Disk Image" of the configuration editor
extern const fabgl::DiskImageFormat  DiskImageFormats[];
extern const int                     DiskImageFormatsCount;


// original operating systems, downloaded and kept in the internal flash (SPIFFS)
struct TOSFile {
  char const * title;
  char const * name;
};

// the ROM to download for a configuration, nullptr = EmuTOS or a file
TOSFile const * machineTOS(fabgl::MachineConfItem * conf);

// full path of the ROM image, empty for the included EmuTOS
void machineROM(fabgl::MachineConfItem * conf, char * path);

int  machineRAMKB(fabgl::MachineConfItem * conf);
bool machineMonochrome(fabgl::MachineConfItem * conf);
bool machineMaxSpeed(fabgl::MachineConfItem * conf);
bool machineJoystickKeys(fabgl::MachineConfItem * conf);
int  machineMIDI(fabgl::MachineConfItem * conf);                 // index of the option (st::MIDIMode)
int  machineMIDIPin(fabgl::MachineConfItem * conf, char const * tag);   // "midout" or "midin": GPIO, -1 = none

// full path (MAXPATH) of an image given as path or URL (local name of the download). Empty for nullptr
void imagePath(fabgl::MachineConfItem * conf, char const * value, char * path);

// a hard disk that will be created when the machine starts
bool hardDiskMissing(fabgl::MachineConfItem * conf, char const * tag);

// what the launcher shows of a configuration (fabgl::MachineLauncher::onLoadItem)
void describeMachine(fabgl::MachineLauncherItem * item);
