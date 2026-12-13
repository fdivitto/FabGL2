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


#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>

#include "mconf.h"


// Format of the configurations file and editor fields. Allowed tags (see the top of mconf.h):
//   desc, model (128k, 512k, 512ke, plus), rom, ram (KB), fd0, fd1
const fabgl::MachineConfField MachineConfFields[] = {
  // tag     label             type                                 options                                                                        default
  { "desc",  "Description",    fabgl::MachineConfFieldType::Text },
  { "model", "Model",          fabgl::MachineConfFieldType::Choice, "128k=Macintosh 128K;512k=Macintosh 512K;512ke=Macintosh 512Ke;plus=Macintosh Plus", "plus", nullptr, nullptr, 170 },
  { "ram",   "RAM",            fabgl::MachineConfFieldType::Choice, "128=128 KB;512=512 KB;1024=1 MB;2048=2 MB",                                  nullptr, nullptr, nullptr, 0, true },
  { "rom",   "ROM",            fabgl::MachineConfFieldType::File,   nullptr, nullptr, nullptr, "Empty: search the .rom files of the SD card by checksum. Files or URLs" },
  { "fd0",   "Internal Drive", fabgl::MachineConfFieldType::File },
  { "fd1",   "External Drive", fabgl::MachineConfFieldType::File,   nullptr, nullptr, nullptr, "128K/512K: 400K disks only. 512Ke/Plus: any size (floppies, hard disks)" },
};
const int MachineConfFieldsCount = sizeof(MachineConfFields) / sizeof(MachineConfFields[0]);


// proposed configurations, written when the SD card has no configuration file. URLs are downloaded to the SD card
// when the machine is started
#define NL "\r\n"
#define DOWNLOADS_URL   "https://www.fabglib.org/downloads/mac/"
#define MACPLUS_ROM_URL DOWNLOADS_URL "4D1F8172%20-%20MacPlus%20v3.ROM"
#define SYSTEM32_URL    DOWNLOADS_URL "System%203.2.dsk"
#define SYSTEM608HD_URL DOWNLOADS_URL "System%206.0.8%20HD.dsk"
#define MSBASIC_URL     DOWNLOADS_URL "MSBASIC_2.dsk"
#define MACWRITE_URL    DOWNLOADS_URL "MacWrite%204.5.dsk"
#define MACPAINT_URL    DOWNLOADS_URL "MacPaint.img"
#define IIINAMAC_URL    DOWNLOADS_URL "IIinaMac.img"
const char DefaultConfFile[] =
  "desc \"Macintosh Plus - System 3.2\"                 model plus   ram 1024  rom " MACPLUS_ROM_URL "  fd0 " SYSTEM32_URL                       NL
  "desc \"Macintosh Plus 2 MB - System 6.0.8\"          model plus   ram 2048  rom " MACPLUS_ROM_URL "  fd0 " SYSTEM608HD_URL                    NL
  "desc \"Macintosh Plus - MacWrite 4.5\"               model plus   ram 1024  rom " MACPLUS_ROM_URL "  fd0 " MACWRITE_URL                       NL
  "desc \"Macintosh Plus - MacPaint\"                   model plus   ram 1024  rom " MACPLUS_ROM_URL "  fd0 " SYSTEM32_URL "  fd1 " MACPAINT_URL  NL
  "desc \"Macintosh Plus - Microsoft BASIC 2\"          model plus   ram 1024  rom " MACPLUS_ROM_URL "  fd0 " MSBASIC_URL                        NL
  "desc \"Macintosh Plus 2 MB - II in a Mac (Apple II)\" model plus   ram 2048  rom " MACPLUS_ROM_URL "  fd0 " SYSTEM608HD_URL "  fd1 " IIINAMAC_URL NL
  "desc \"Macintosh 512Ke - System 3.2\"                model 512ke  ram 512   rom " MACPLUS_ROM_URL "  fd0 " SYSTEM32_URL                       NL;


// blank disks: the Macintosh asks to initialize them
const fabgl::DiskImageFormat DiskImageFormats[] = {
  { "400K (single sided)", 400, false },
  { "800K (double sided)", 800, false },
};
const int DiskImageFormatsCount = sizeof(DiskImageFormats) / sizeof(DiskImageFormats[0]);



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// models and ROMs


struct ModelInfo {
  char const * name;
  bool         ROM64K;
  int          ramSizes[3];
  int          ramCount;
  int          defaultRAM;
  uint32_t     checksums[3];     // ROMs of the model, preferred first
};

// same order of the "model" options
static const ModelInfo Models[] = {
  { "Macintosh 128K",  true,  { 128, 512 },        2, 128,  { 0x28BA61CE, 0x28BA4E50, 0 } },
  { "Macintosh 512K",  true,  { 128, 512 },        2, 512,  { 0x28BA4E50, 0x28BA61CE, 0 } },
  { "Macintosh 512Ke", false, { 512, 1024, 2048 }, 3, 512,  { 0x4D1F8172, 0x4D1EEAE1, 0x4D1EEEE1 } },
  { "Macintosh Plus",  false, { 512, 1024, 2048 }, 3, 1024, { 0x4D1F8172, 0x4D1EEAE1, 0x4D1EEEE1 } },
};


static ModelInfo const & modelInfo(MacModel model)
{
  return Models[(int) model];
}


char const * modelName(MacModel model)
{
  return modelInfo(model).name;
}


bool modelHas64KROM(MacModel model)
{
  return modelInfo(model).ROM64K;
}


int modelRAMSizes(MacModel model, int const * * sizes)
{
  *sizes = modelInfo(model).ramSizes;
  return modelInfo(model).ramCount;
}


char const * ROMDescription(uint32_t checksum)
{
  switch (checksum) {
    case 0x28BA61CE: return "Macintosh 128K/512K ROM v1";
    case 0x28BA4E50: return "Macintosh 512K ROM v2";
    case 0x4D1EEEE1: return "Macintosh Plus ROM v1";
    case 0x4D1EEAE1: return "Macintosh Plus ROM v2";
    case 0x4D1F8172: return "Macintosh Plus ROM v3";
    default:         return nullptr;
  }
}


MacModel machineModel(fabgl::MachineConfItem * conf)
{
  return (MacModel) conf->choice("model");
}


static int RAMKB(MacModel model, int KB)
{
  auto const & info = modelInfo(model);
  for (int i = 0; i < info.ramCount; ++i)
    if (KB == info.ramSizes[i])
      return KB;
  return info.defaultRAM;
}


int machineRAMKB(fabgl::MachineConfItem * conf)
{
  return RAMKB(machineModel(conf), conf->getInt("ram"));
}


static uint32_t ROMChecksum(char const * fullpath)
{
  uint32_t r = 0;
  auto f = fopen(fullpath, "rb");
  if (f) {
    uint8_t b[4];
    if (fread(b, 1, 4, f) == 4)
      r = (b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3];
    fclose(f);
  }
  return r;
}


void imagePath(fabgl::MachineConfItem * conf, char const * value, char * path)
{
  path[0] = 0;
  if (value)
    conf->conf()->fullPath(conf->conf()->imageInfo(value).name, path, MAXPATH);
}


bool findROM(fabgl::MachineConfItem * conf, char * path)
{
  if (auto rom = conf->get("rom")) {
    imagePath(conf, rom, path);
    struct stat st;
    return stat(path, &st) == 0 && st.st_size >= 65536;
  }

  // search the ".rom" files of the root: the one with the preferred checksum of the model, otherwise any ROM of the
  // right size
  auto const & info = modelInfo(machineModel(conf));
  int bestScore = 0;
  auto dir = opendir(SD_MOUNT_PATH);
  if (dir) {
    while (auto ent = readdir(dir)) {
      auto dot = strrchr(ent->d_name, '.');
      if (ent->d_name[0] == '.' || !dot || strcasecmp(dot, ".rom") != 0)
        continue;
      char fullpath[MAXPATH];
      conf->conf()->fullPath(ent->d_name, fullpath, MAXPATH);
      struct stat st;
      if (stat(fullpath, &st) != 0)
        continue;
      bool sizeOK = info.ROM64K ? (st.st_size >= 65536 && st.st_size < 131072) : st.st_size >= 131072;
      if (!sizeOK)
        continue;
      int score = 1;
      uint32_t checksum = ROMChecksum(fullpath);
      for (int i = 0; i < 3; ++i)
        if (info.checksums[i] && checksum == info.checksums[i])
          score = 4 - i;
      if (score > bestScore) {
        bestScore = score;
        strcpy(path, fullpath);
      }
    }
    closedir(dir);
  }
  return bestScore > 0;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// launcher


void describeMachine(fabgl::MachineLauncherItem * item)
{
  using fabgl::LauncherColor;

  auto conf  = item->conf;
  auto model = machineModel(conf);

  // ROM (a URL not downloaded yet: its checksum is not known)
  char ROMPath[MAXPATH];
  int  ROMSize = 0;
  bool hasROM  = findROM(conf, ROMPath);
  auto ROMInfo = conf->conf()->imageInfo(conf->get("rom"));
  bool ROMDownload = ROMInfo.state == fabgl::MachineImageState::Download || ROMInfo.state == fabgl::MachineImageState::Resume;
  char ROMDesc[40] = "";
  if (hasROM) {
    struct stat st;
    if (stat(ROMPath, &st) == 0)
      ROMSize = st.st_size >= 131072 ? 131072 : 65536;
    auto desc = ROMDescription(ROMChecksum(ROMPath));
    snprintf(ROMDesc, sizeof(ROMDesc), "%s", desc ? desc : (ROMSize == 65536 ? "64 KB ROM" : "128 KB ROM"));
  }

  // details
  char ram[16];
  int KB = machineRAMKB(conf);
  snprintf(ram, sizeof(ram), KB < 1024 ? "%d KB" : "%d MB", KB < 1024 ? KB : KB / 1024);
  item->addField("Model", modelName(model));
  item->addField("RAM", ram);
  if (hasROM) {
    item->addField("ROM", ROMDesc);
    item->addField("", ROMPath + strlen(SD_MOUNT_PATH) + 1, LauncherColor::Dim);
  } else if (ROMDownload) {
    item->addField("ROM", ROMInfo.state == fabgl::MachineImageState::Resume ? "Partial, resumed at start" : "Downloaded at start",
                   ROMInfo.state == fabgl::MachineImageState::Resume ? LauncherColor::Warning : LauncherColor::Accent);
    item->addField("", ROMInfo.name, LauncherColor::Dim);
  } else
    item->addField("ROM", conf->get("rom") ? ROMInfo.name : "not found on the SD card", LauncherColor::Error);

  // disks
  enum { Ready, Download, NoDisk, DiskMissing, DiskInvalid } state = ROMDownload ? Download : Ready;
  static char const * DriveTag[mac::DRIVES]  = { "fd0", "fd1" };
  static char const * DriveName[mac::DRIVES] = { "INT", "EXT" };
  for (int i = 0; i < mac::DRIVES; ++i) {
    auto name = conf->get(DriveTag[i]);
    if (!name) {
      if (i == 0 && state < NoDisk)
        state = NoDisk;
      item->addDrive(DriveName[i], i == 0, nullptr, nullptr, LauncherColor::Dim);
      continue;
    }
    auto info = conf->conf()->imageInfo(name);
    if (info.state == fabgl::MachineImageState::Download || info.state == fabgl::MachineImageState::Resume) {
      // a URL: downloaded when the machine is started
      item->addImage(DriveName[i], i == 0, name);
      if (state < Download)
        state = Download;
      continue;
    }
    char const * status;
    LauncherColor color = LauncherColor::Good;
    int64_t size = -1;
    char sizeStatus[40];
    if (info.state == fabgl::MachineImageState::Ready) {
      char path[MAXPATH];
      conf->conf()->fullPath(info.name, path, MAXPATH);
      size = mac::Machine::diskImageSize(path);
    }
    if (size == -1) {
      status = "Not found on SD card";
      color  = LauncherColor::Error;
      if (state < DiskMissing)
        state = DiskMissing;
    } else if (size == 0 || (size != 409600 && ROMSize == 65536)) {
      status = size == 0 ? "Not a disk image" : "Not a 400K disk: needs a 512Ke/Plus";
      color  = LauncherColor::Error;
      state  = DiskInvalid;
    } else {
      if (size == 409600 || size == 819200)
        snprintf(sizeStatus, sizeof(sizeStatus), "On SD card, %dK", (int) (size / 1024));
      else if (size == 1474560)
        snprintf(sizeStatus, sizeof(sizeStatus), "On SD card, 1.4 MB");
      else
        snprintf(sizeStatus, sizeof(sizeStatus), "On SD card, %d MB", (int) ((size + 524288) / 1048576));
      status = sizeStatus;
    }
    item->addDrive(DriveName[i], i == 0, info.name, status, color);
  }

  // state, and why it can't start
  if (!hasROM && !ROMDownload) {
    item->setState(LauncherColor::Error, "ROM missing");
    item->setCannotRun(modelHas64KROM(model) ? "ROM not found: copy a 64 KB Macintosh 128K/512K ROM (.rom) to the SD card"
                                             : "ROM not found: copy a 128 KB Macintosh Plus ROM (.rom) to the SD card");
  } else if (state == DiskInvalid) {
    item->setState(LauncherColor::Error, "Disk image not valid");
    item->setCannotRun("A disk image is not valid: 400K/800K images only, 800K disks need a 512Ke/Plus");
  } else if (state == DiskMissing) {
    item->setState(LauncherColor::Error, "Disk image missing");
    item->setCannotRun("A disk image is not on the SD card: copy it or edit the configuration");
  } else if (state == NoDisk)
    item->setState(LauncherColor::Warning, "Ready, no startup disk");
  else if (state == Download)
    item->setState(LauncherColor::Accent, "Download needed");
  else
    item->setState(LauncherColor::Good, "Ready");
}


void editorChange(fabgl::MachineConfEditor * editor, char const * tag)
{
  if (tag && strcmp(tag, "model") != 0)
    return;
  // the RAM sizes of the selected model, keeping the current size if possible
  auto model = (MacModel) fabgl::imax(0, fabgl::MachineConf::matchOption(MachineConfFields[1].options, editor->value("model")));
  int current = tag ? atoi(editor->value("ram")) : machineRAMKB(editor->item());
  int const * sizes;
  int count = modelRAMSizes(model, &sizes);
  char options[64] = "";
  for (int i = 0; i < count; ++i) {
    int len = strlen(options);
    snprintf(options + len, sizeof(options) - len, sizes[i] < 1024 ? "%s%d=%d KB" : "%s%d=%d MB", i ? ";" : "", sizes[i], sizes[i] < 1024 ? sizes[i] : sizes[i] / 1024);
  }
  char select[8];
  snprintf(select, sizeof(select), "%d", RAMKB(model, current));
  editor->setChoices("ram", options, select);
}
