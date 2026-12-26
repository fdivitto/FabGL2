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
  Machine configurations of the PC emulator: tags of the configurations file ("/SD/mconfs.txt"), predefined machines,
  layout of the configuration editor. Loading, saving, launcher and editor are fabgl::MachineConf and
  fabgl::MachineLauncher.
*/


#pragma once


#include "fabgl.h"
#include "emudevs/machinelauncher.h"

#include "bios.h"


#define SD_MOUNT_PATH         "/SD"

#define MACHINE_CONF_FILENAME "mconfs.txt"

#define NL                    "\r\n"


// Default machine configurations.
//
// This text is written to SD_MOUNT_PATH "/" MACHINE_CONF_FILENAME (i.e. "/SD/mconfs.txt") only when that
// file does not exist yet. After that the file on the SD card is the one actually used: edit it (or use the
// "Machine Configuration" dialog) to change the list; changing this string has no effect on an existing file.
//
// Format (parsed by fabgl::MachineConf::load()):
//
//   - one configuration per line; lines are terminated by NL ("\r\n", only the '\n' matters)
//   - each line is a sequence of space separated "tag value" pairs, in any order
//   - a value containing spaces must be enclosed in double quotes (here escaped as \"...\")
//   - tags are case sensitive; unknown tags are kept; a line without "desc" is discarded
//   - max tag length is 6 characters, max value length is 256 characters (longer ones are truncated)
//   - extra spaces are ignored, so columns can be aligned freely
//
// Tags:
//
//   desc  "text"            description shown in the selection menu (required)
//   fd0   path|URL          floppy A image          (alias: dska)
//   fd1   path|URL          floppy B image          (alias: dskb)
//   hd0   path|URL          hard disk C image       (alias: dskc)
//   hd1   path|URL          hard disk D image       (alias: dskd)
//   chs0  C,H,S             hard disk C geometry: cylinders,heads,sectors (e.g. 306,4,17). If omitted it is detected
//   chs1  C,H,S             hard disk D geometry
//   boot  fd0|fd1|hd0|hd1   boot drive. Default: fd0
//   cpu   8086|286|80286    emulated CPU. Default: 8086. 286 adds 1 MB of extended memory (HIMEM.SYS, Win 3.x Standard Mode)
//   fpu   no|yes            math coprocessor: 8087 with the 8086, 80287 with the 80286. Default: no
//   video cga|vga           video adapter (case insensitive). cga = CGA + Hercules. Default: cga
//
// Paths:
//
//   - "http://..." or "https://..." : the image is downloaded once to the SD card, then used locally
//   - anything else is a path relative to SD_MOUNT_PATH, e.g. "disks/disk1.img" -> "/SD/disks/disk1.img"
//
// Example of a line:
//
//   desc "My MS-DOS" hd0 HDD_10M.IMG chs0 306,4,17 boot hd0 cpu 286 video vga
//
static const char DefaultConfFile[] =
  "desc \"FreeDOS (floppy 1.44MB)\"                    fd0 https://www.fabglib.org/downloads/floppy_FREEDOS.img"           NL
  "desc \"MS-DOS 3.31 (floppy 1.44MB)\"                fd0 https://www.fabglib.org/downloads/floppy_MSDOS331.img"          NL
  "desc \"CP/M 86 + Turbo Pascal 3 (floppy 1.44MB)\"   fd0 https://www.fabglib.org/downloads/floppy_CPM86.img"             NL
  "desc \"Linux ELKS 0.4.0 (floppy 1.44MB)\"           fd0 https://www.fabglib.org/downloads/floppy_ELK040.img"            NL
  "desc \"FreeDOS (HDD 8MB)\"                          hd0 https://www.fabglib.org/downloads/hd8_FREEDOS.img     boot hd0" NL
  "desc \"DOS Programs and Games (HDD 20MB)\"          hd0 https://www.fabglib.org/downloads/hd20_DOSPROG.img    boot hd0" NL
  "desc \"DOS Programming Tools (HDD 20MB)\"           hd0 https://www.fabglib.org/downloads/hd20_DOSDEV.img     boot hd0" NL
  "desc \"Windows 3.0 (HDD 20MB)\"                     hd0 https://www.fabglib.org/downloads/hd20_WINHERC.img    boot hd0" NL
  "desc \"Windows 3.0 Standard Mode (286, HDD 20MB)\"  hd0 https://www.fabglib.org/downloads/hd20_WIN286.img     boot hd0 cpu 286" NL
  "desc \"Windows 3.1 VGA (286, HDD 33MB)\"            hd0 https://www.fabglib.org/downloads/windows31-vga.img   boot hd0 cpu 286 video vga" NL
  "desc \"GEM 3.13 (HDD 8MB)\"                         hd0 https://www.fabglib.org/downloads/hd8_GEM31.img       boot hd0" NL
  "desc \"GEOS 2.0 (HDD 20MB)\"                        hd0 https://www.fabglib.org/downloads/hd20_GEOS20.img     boot hd0" NL
  "desc \"MS-DOS 5.00 (HDD 8MB)\"                      hd0 https://www.fabglib.org/downloads/hd8_MSDOS500.img    boot hd0" NL
  "desc \"MS-DOS 6.22 (HDD 8MB)\"                      hd0 https://www.fabglib.org/downloads/hd8_MSDOS622.img    boot hd0" NL
  "desc \"SvarDOS (HDD 10MB)\"                          hd0 https://www.fabglib.org/downloads/hd10_SVARDOS.img    boot hd0" NL;


// tags of the configurations file and layout of the configuration editor (one row per field, sameRow = at the right
// of the previous one)
static const fabgl::MachineConfField MachineConfFields[] = {
  // tag      label          type                                  options / count                                           default  aliases  hint                                                   width sameRow
  { "desc",  "Description", fabgl::MachineConfFieldType::Text },
  { "fd0",   "Floppy A",    fabgl::MachineConfFieldType::File,    nullptr,                                                  nullptr, "dska" },
  { "fd1",   "Floppy B",    fabgl::MachineConfFieldType::File,    nullptr,                                                  nullptr, "dskb" },
  { "hd0",   "Hard Disk C", fabgl::MachineConfFieldType::File,    nullptr,                                                  nullptr, "dskc" },
  { "chs0",  "",            fabgl::MachineConfFieldType::Numbers, "3",                                                      nullptr, nullptr, nullptr,                                                0,    true },
  { "hd1",   "Hard Disk D", fabgl::MachineConfFieldType::File,    nullptr,                                                  nullptr, "dskd" },
  { "chs1",  "",            fabgl::MachineConfFieldType::Numbers, "3",                                                      nullptr, nullptr, "Geometry: cylinders, heads, sectors. Leave 0 to detect it", 0, true },
  { "boot",  "Boot from",   fabgl::MachineConfFieldType::Choice,  "fd0=Floppy A;fd1=Floppy B;hd0=Hard Disk C;hd1=Hard Disk D", "fd0", nullptr, nullptr,                                                130 },
  { "cpu",   "CPU",         fabgl::MachineConfFieldType::Choice,  "8086;286|80286=80286",                                   "8086",  nullptr, nullptr,                                                80,   true },
  { "fpu",   "Coprocessor", fabgl::MachineConfFieldType::Choice,  "no=None;yes|8087|287|80287=8087 / 80287",                "no",    nullptr, nullptr,                                                130 },
  { "video", "Video",       fabgl::MachineConfFieldType::Choice,  "cga=CGA;vga=VGA",                                        "cga",   nullptr, nullptr,                                                0,    true },
};


// tag of each drive (index = drive number: 0 = A, 1 = B, 2 = C, 3 = D)
static char const * DriveTag[DISKCOUNT]  = { "fd0", "fd1", "hd0", "hd1" };
static char const * CHSTag[DISKCOUNT]    = { nullptr, nullptr, "chs0", "chs1" };


// "Create Disk Image" of the configuration editor
static const fabgl::DiskImageFormat DiskImageFormats[] = {
  { "Floppy 320K (FAT12)",     320,  true },
  { "Floppy 360K (FAT12)",     360,  true },
  { "Floppy 720K (FAT12)",     720,  true },
  { "Floppy 1.2M (FAT12)",     1200, true },
  { "Floppy 1.44M (FAT12)",    1440, true },
  { "Floppy 2.88M (FAT12)",    2880, true },
  { "Hard Disk (Unformatted)", 0,    false },
};
