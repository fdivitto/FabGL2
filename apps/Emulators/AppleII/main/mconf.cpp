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


#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>

#include "mconf.h"
#include "programs.h"


#define MODEL_OPTIONS "iie+=Apple IIe Enhanced;iie=Apple IIe;ii+=Apple II Plus"
#define AUX_OPTIONS   "none=None;80col=80 columns, 1 KB;64=80 columns, 64 KB;256=RamWorks 256 KB;512=RamWorks 512 KB;1024=RamWorks 1 MB"

// "last", then the order of GraphicsAdapter::AppleIIMonitor and GraphicsAdapter::AppleIIScreen
#define MONITOR_OPTIONS "last=Last used;color=Color;rgb=RGB;white=White;green=Green;amber=Amber"
#define SCREEN_OPTIONS  "last=Last used;clean=Clean;scanlines=Scan lines;vintage=Vintage monitor"

// Format of the configurations file and editor fields. See the top of mconf.h
const fabgl::MachineConfField MachineConfFields[] = {
  // tag     label             type                                 options                                         default
  { "desc",  "Description",    fabgl::MachineConfFieldType::Text },
  { "model", "Model",          fabgl::MachineConfFieldType::Choice, MODEL_OPTIONS,                                  "iie+", nullptr, nullptr, 170 },
  { "ram",   "RAM",            fabgl::MachineConfFieldType::Choice, "48=48 KB;64=64 KB",                            "64",   nullptr, nullptr, 0, true },
  { "aux",   "Auxiliary Slot", fabgl::MachineConfFieldType::Choice, AUX_OPTIONS,                                    "64",   nullptr, "Memory expansion with the 80 columns, Apple IIe only" },
  { "monitor", "Monitor",      fabgl::MachineConfFieldType::Choice, MONITOR_OPTIONS,                                "last", nullptr, nullptr, 170 },
  { "screen", "Screen",        fabgl::MachineConfFieldType::Choice, SCREEN_OPTIONS,                                 "last", nullptr, nullptr, 0, true },
  { "rom",   "ROM",            fabgl::MachineConfFieldType::File,   nullptr, nullptr, nullptr, "Empty: built-in ROM (IIe Enhanced) or search the .rom files" },
  { "fd0",   "Drive 1",        fabgl::MachineConfFieldType::File },
  { "fd1",   "Drive 2",        fabgl::MachineConfFieldType::File,   nullptr, nullptr, nullptr, "Images: dsk, do, po, 2mg, nib, woz. Files or URLs" },
  // included programs (programs.h), not in the editor
  { "group", nullptr,          fabgl::MachineConfFieldType::Choice, "basic=Apple II;inc=Included programs;user=Machines", "user" },
};
const int MachineConfFieldsCount = sizeof(MachineConfFields) / sizeof(MachineConfFields[0]);


// proposed configurations, written when the SD card has no configuration file. URLs are downloaded to the SD card
// when the machine is started
#define NL "\r\n"
#define LORESRESCUE_URL "https://raw.githubusercontent.com/pmwasson/LoResRescue/v1.1/disk/loresrescue.dsk"
const char DefaultConfFile[] =
  "desc \"Apple IIe Enhanced 128K - LoRes Rescue\" model iie+  aux 64    fd0 " LORESRESCUE_URL                 NL
  "desc \"Apple IIe Enhanced 1 MB\"                model iie+  aux 1024"                                       NL
  "desc \"Apple IIe 128K (your ROM)\"              model iie   aux 64"                                         NL
  "desc \"Apple II Plus 64K (your ROM)\"           model ii+   ram 64"                                         NL
  "desc \"Apple II Plus 48K (your ROM)\"           model ii+   ram 48"                                         NL;


// zero filled image: to be formatted by the Apple II (INIT of DOS 3.3, ProDOS utilities)
const fabgl::DiskImageFormat DiskImageFormats[] = {
  { "Floppy 140K (not formatted)", 140, false },
};
const int DiskImageFormatsCount = sizeof(DiskImageFormats) / sizeof(DiskImageFormats[0]);



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// models and ROMs


static const a2::Model Models[]  = { a2::Model::AppleIIeEnh, a2::Model::AppleIIe, a2::Model::AppleIIPlus };   // order of MODEL_OPTIONS
static const int       AuxSize[] = { a2::AUX_NONE, a2::AUX_80COL, a2::AUX_EXT80, 256, 512, 1024 };            // order of AUX_OPTIONS


a2::Config machineConfig(fabgl::MachineConfItem * conf)
{
  a2::Config c;
  c.model   = Models[conf->choice("model")];
  c.mainKB  = c.model == a2::Model::AppleIIPlus && conf->getInt("ram", 64) == 48 ? 48 : 64;
  c.auxKB   = c.model == a2::Model::AppleIIPlus ? a2::AUX_NONE : AuxSize[conf->choice("aux")];
  c.ROM     = nullptr;
  c.ROMSize = 0;
  return c;
}


char const * modelName(a2::Model model)
{
  switch (model) {
    case a2::Model::AppleIIPlus: return "Apple II Plus";
    case a2::Model::AppleIIe:    return "Apple IIe";
    default:                     return "Apple IIe Enhanced";
  }
}


char const * auxName(int auxKB)
{
  switch (auxKB) {
    case a2::AUX_NONE:  return "empty (40 columns)";
    case a2::AUX_80COL: return "80-Column Card, 1 KB";
    case a2::AUX_EXT80: return "80 columns, 64 KB";
    case 256:           return "RamWorks 256 KB";
    case 512:           return "RamWorks 512 KB";
    default:            return "RamWorks 1 MB";
  }
}


void imagePath(fabgl::MachineConfItem * conf, char const * value, char * path)
{
  path[0] = 0;
  if (value)
    conf->conf()->fullPath(conf->conf()->imageInfo(value).name, path, MAXPATH);
}


// the identification bytes of Apple, in the last 12 KB: $FBB3 = $EA (II Plus) or $06 (IIe), $FBC0 = $EA (IIe) or $E0
// (IIe Enhanced)
static bool isROMOf(char const * path, a2::Model model)
{
  bool r = false;
  struct stat st;
  int minSize = model == a2::Model::AppleIIPlus ? 12288 : 16384;
  if (stat(path, &st) == 0 && st.st_size >= minSize && st.st_size <= 65536) {
    if (auto f = fopen(path, "rb")) {
      int id = 0, id2 = 0;
      if (fseek(f, st.st_size - 0x10000 + 0xfbb3, SEEK_SET) == 0)
        id = fgetc(f);
      if (fseek(f, st.st_size - 0x10000 + 0xfbc0, SEEK_SET) == 0)
        id2 = fgetc(f);
      fclose(f);
      switch (model) {
        case a2::Model::AppleIIPlus: r = id == 0xea; break;
        case a2::Model::AppleIIe:    r = id == 0x06 && id2 == 0xea; break;
        case a2::Model::AppleIIeEnh: r = id == 0x06 && id2 == 0xe0; break;
      }
    }
  }
  return r;
}


bool findROM(fabgl::MachineConfItem * conf, char * path)
{
  path[0] = 0;
  auto model = machineConfig(conf).model;
  if (auto rom = conf->get("rom")) {
    imagePath(conf, rom, path);
    struct stat st;
    return stat(path, &st) == 0 && st.st_size >= (model == a2::Model::AppleIIPlus ? 12288 : 16384);
  }
  if (model == a2::Model::AppleIIeEnh)
    return true;    // included

  bool found = false;
  if (auto dir = opendir(SD_MOUNT_PATH)) {
    while (auto ent = readdir(dir)) {
      auto dot = strrchr(ent->d_name, '.');
      if (ent->d_name[0] == '.' || !dot || strcasecmp(dot, ".rom") != 0)
        continue;
      conf->conf()->fullPath(ent->d_name, path, MAXPATH);
      if (isROMOf(path, model)) {
        found = true;
        break;
      }
    }
    closedir(dir);
  }
  if (!found)
    path[0] = 0;
  return found;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// launcher


void describeMachine(fabgl::MachineLauncherItem * item)
{
  using fabgl::LauncherColor;
  using fabgl::MachineImageState;

  auto conf   = item->conf;
  auto config = machineConfig(conf);

  // ROM
  char path[MAXPATH];
  bool hasROM  = findROM(conf, path);
  auto ROMInfo = conf->conf()->imageInfo(conf->get("rom"));
  bool ROMDownload = ROMInfo.state == MachineImageState::Download || ROMInfo.state == MachineImageState::Resume;
  if (!hasROM && !ROMDownload)
    item->setCannotRun(config.model == a2::Model::AppleIIPlus
                       ? "ROM not found: copy a 12 KB Apple II Plus ROM (.rom) to the SD card, or choose the Apple IIe Enhanced"
                       : "ROM not found: copy a 16 KB Apple IIe ROM (.rom) to the SD card, or choose the Apple IIe Enhanced");

  // an included program, in drive 1 (a copy of its configuration may have another disk there)
  if (auto prog = conf->get("prog"); prog && !conf->get("fd0")) {
    if (int index = a2::findProgram(prog); index >= 0) {
      auto const & p = a2::IncludedPrograms[index];
      char author[64];
      snprintf(author, sizeof(author), "%s, %d", p.author, p.year);
      item->icon = fabgl::LauncherIcon::Floppy;
      if (hasROM || ROMDownload)
        item->setState(LauncherColor::Good, p.kind);
      else
        item->setState(LauncherColor::Error, "ROM missing");
      item->addField("Author", author);
      item->addField("License", p.license);
      item->addField("Machine", modelName(config.model), LauncherColor::Dim);
      item->setNotes(p.description);
      return;
    }
  }

  char ram[16];
  snprintf(ram, sizeof(ram), "%d KB", config.mainKB);
  item->addField("Model", modelName(config.model));
  item->addField("RAM", ram);
  if (config.model != a2::Model::AppleIIPlus)
    item->addField("Aux slot", auxName(config.auxKB), config.auxKB ? LauncherColor::Accent : LauncherColor::Dim);
  if (hasROM)
    item->addField("ROM", path[0] ? path + strlen(SD_MOUNT_PATH) + 1 : "OpenII (built in)");
  else if (ROMDownload)
    item->addField("ROM", ROMInfo.state == MachineImageState::Resume ? "Partial, resumed at start" : "Downloaded at start",
                   ROMInfo.state == MachineImageState::Resume ? LauncherColor::Warning : LauncherColor::Accent);
  else
    item->addField("ROM", conf->get("rom") ? ROMInfo.name : "not found on the SD card", LauncherColor::Error);

  if (conf->choice("monitor") > 0 || conf->choice("screen") > 0) {
    static char const * MonitorName[] = { "", "Color", "RGB", "White", "Green", "Amber" };
    static char const * ScreenName[]  = { "", "clean", "scan lines", "vintage" };
    auto monitor = MonitorName[conf->choice("monitor")];
    auto screen  = ScreenName[conf->choice("screen")];
    char text[32];
    snprintf(text, sizeof(text), "%s%s%s", monitor, monitor[0] && screen[0] ? ", " : "", screen);
    item->addField("Monitor", text);
  }

  // disks
  static char const * DriveTag[fabgl::DiskII::DRIVES]  = { "fd0", "fd1" };
  static char const * DriveName[fabgl::DiskII::DRIVES] = { "1", "2" };
  bool invalid = false, missing = false, download = ROMDownload;
  for (int i = 0; i < fabgl::DiskII::DRIVES; ++i) {
    auto value = conf->get(DriveTag[i]);
    if (!value) {
      item->addDrive(DriveName[i], i == 0, nullptr, nullptr, LauncherColor::Dim);
      continue;
    }
    auto info = conf->conf()->imageInfo(value);
    if (info.state == MachineImageState::Ready) {
      imagePath(conf, value, path);
      if (fabgl::DiskII::identify(path) == fabgl::DiskIIFormat::None) {
        item->addDrive(DriveName[i], i == 0, info.name, "Not a 5.25\" disk image", LauncherColor::Error);
        invalid = true;
        continue;
      }
    }
    item->addImage(DriveName[i], i == 0, value);
    missing  = missing || info.state == MachineImageState::Missing;
    download = download || info.state == MachineImageState::Download || info.state == MachineImageState::Resume;
  }

  // state, and why it can't start
  if (!hasROM && !ROMDownload) {
    item->setState(LauncherColor::Error, "ROM missing");
  } else if (invalid) {
    item->setState(LauncherColor::Error, "Disk image not valid");
    item->setCannotRun("A disk image is not valid: only 5.25\" disks (dsk, do, po, 2mg, nib, woz)");
  } else if (missing) {
    item->setState(LauncherColor::Error, "Disk image missing");
    item->setCannotRun("A disk image is not on the SD card: copy it or edit the configuration");
  } else if (download)
    item->setState(LauncherColor::Accent, "Download needed");
  else
    item->setState(LauncherColor::Good, conf->get("fd0") ? "Ready" : "Ready, starts BASIC");
}


void editorChange(fabgl::MachineConfEditor * editor, char const * tag)
{
  if (tag && strcmp(tag, "model") != 0)
    return;
  bool plus = strcmp(editor->value("model"), "ii+") == 0;
  editor->setChoices("ram", plus ? "48=48 KB;64=64 KB" : "64=64 KB", plus ? editor->value("ram") : "64");
  // going back to an Apple IIe: the default card
  static bool wasPlus;
  char aux[8];
  strlcpy(aux, tag && wasPlus ? "64" : editor->value("aux"), sizeof(aux));
  editor->setChoices("aux", plus ? "none=None (Apple IIe only)" : AUX_OPTIONS, aux);
  wasPlus = plus;
}
