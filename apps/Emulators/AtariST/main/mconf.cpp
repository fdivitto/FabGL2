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
#include <sys/stat.h>

#include "mconf.h"
#include "midi.h"


using fabgl::MachineConfFieldType;
using fabgl::MachineImageState;
using fabgl::LauncherColor;


enum { TOS_EMUTOS, TOS_104, TOS_206, TOS_FILE };        // same order of the "tos" options


// Allowed tags: see the top of mconf.h
fabgl::MachineConfField MachineConfFields[] = {
  // tag     label              type                          options                                                                    default
  { "desc",  "Description",     MachineConfFieldType::Text },
  { "tos",   "System",          MachineConfFieldType::Choice, "emutos=EmuTOS (included);1.04=TOS 1.04 US;2.06=TOS 2.06 US;file=ROM file", "emutos", nullptr, nullptr, 170 },
#if FABGL_HAS_VGA
  { "ram",   "RAM",             MachineConfFieldType::Choice, "512=512 KB;1024=1 MB;2048=2 MB", "1024", nullptr, nullptr, 0, true },
#else
  { "ram",   "RAM",             MachineConfFieldType::Choice, "512=512 KB;1024=1 MB;2048=2 MB;4096=4 MB", "1024", nullptr, nullptr, 0, true },
#endif
  { "rom",   "ROM File",        MachineConfFieldType::File,   nullptr, nullptr, nullptr, "Only with System = ROM file" },
  { "mon",   "Monitor",         MachineConfFieldType::Choice, "color=Color;mono=Monochrome", "color", nullptr, nullptr, 104 },
  { "speed", "CPU",             MachineConfFieldType::Choice, "max=Fastest;8=8 MHz", "max", nullptr, nullptr, 76, true },
  { "joy",   "Joystick",        MachineConfFieldType::Choice, "off=Off;keys=Keys", "off", nullptr, nullptr, 0, true },
  { "midi",  "MIDI",            MachineConfFieldType::Choice, "off=Off;usb=USB;gpio=GPIO", "off", nullptr, nullptr, 104 },
  { "midout", "OUT",            MachineConfFieldType::Choice, nullptr, nullptr, nullptr, nullptr, 0, true },      // options: setupMachineConfFields()
  { "midin", "IN",              MachineConfFieldType::Choice, nullptr, nullptr, nullptr, nullptr, 0, true },
  { "fd0",   "Floppy A",        MachineConfFieldType::File },
  { "fd1",   "Floppy B",        MachineConfFieldType::File },
  { "hd0",   "Hard Disk 1",     MachineConfFieldType::File },
  { "hd1",   "Hard Disk 2",     MachineConfFieldType::File,   nullptr, nullptr, nullptr, "A hard disk that doesn't exist is created at the start" },
};
const int MachineConfFieldsCount = sizeof(MachineConfFields) / sizeof(MachineConfFields[0]);


static fabgl::MachineConfField * confField(char const * tag)
{
  for (auto & field : MachineConfFields)
    if (strcmp(field.tag, tag) == 0)
      return &field;
  return nullptr;
}


// Only the GPIOs not used by the display, keyboard, mouse, sound, SD card and PSRAM of the board
void setupMachineConfFields()
{
  auto out = confField("midout");
  auto in  = confField("midin");
  // default values, not written in the file
#if FABGL_HAS_VGA
  out->defaultValue = "1";
  in->defaultValue  = "34";
#else
  out->defaultValue = "2";
  in->defaultValue  = "3";
#endif
#if FABGL_HAS_VGA
  // GPIO 1 also goes to the USB-UART chip, that only listens to it. GPIO 3 is driven by that chip: not usable
  if (fabgl::getChipPackage() == fabgl::ChipPackage::ESP32PICOD4) {
    // TTGO VGA32: GPIO 2 = SD card
    out->options = "1=GPIO 1;none=None";
    in->options  = "34=GPIO 34;35=GPIO 35;36=GPIO 36;39=GPIO 39;none=None";
  } else {
    // GPIO 35 = SD card
    out->options = "1=GPIO 1;2=GPIO 2;none=None";
    in->options  = "34=GPIO 34;36=GPIO 36;39=GPIO 39;2=GPIO 2;none=None";
  }
#else
  if (fabgl::Board::model() == fabgl::BoardModel::FreenoveFNK0115) {
    // no free GPIO
    confField("midi")->options = "off=Off;usb=USB";
    out->options = in->options = "none=None";
    out->label   = in->label   = nullptr;
  } else {
    out->options = "2=GPIO 2;3=GPIO 3;14=GPIO 14;21=GPIO 21;none=None";
    in->options  = "3=GPIO 3;2=GPIO 2;14=GPIO 14;21=GPIO 21;none=None";
  }
#endif
}


// proposed configurations, written when the SD card has no configuration file
#define NL "\r\n"
const char DefaultConfFile[] =
  "desc \"Atari 1040 ST - EmuTOS\""                                                               NL
  "desc \"Atari 1040 ST - EmuTOS, monochrome\"  mon mono"                                         NL
  "desc \"Atari 1040 ST - EmuTOS, hard disk\"  hd0 atarist_hd.img"                                NL
  "desc \"Atari 520 ST - TOS 1.04\"  tos 1.04  ram 512"                                           NL
  "desc \"Atari 1040 ST - TOS 1.04\"  tos 1.04"                                                   NL
  "desc \"Atari Mega ST 2 MB - TOS 2.06, hard disk\"  tos 2.06  ram 2048  mon mono  hd0 atarist_hd.img" NL
  "desc \"Atari ST Language Disk (Logo) - TOS 1.04\"  tos 1.04  fd0 https://www.fabglib.org/atarist/Atari%20ST%20Language%20Disk.ST" NL
  "desc \"Atari ST U.K. Language Disk (BASIC) - TOS 1.04\"  tos 1.04  fd0 https://www.fabglib.org/atarist/Atari%20ST%20U.K.%20Language%20Disk.ST" NL
  "desc \"MIDI Master Drummer - EmuTOS, MIDI on USB\"  mon mono  midi usb  fd0 https://www.fabglib.org/atarist/MIDI%20Master%20Drummer.st" NL;


// what can start without SD card
const char BuiltInConfs[] =
  "desc\0" "Atari 1040 ST - EmuTOS\0" "\0"
  "desc\0" "Atari 1040 ST - EmuTOS, monochrome\0" "mon\0" "mono\0" "\0"
  "desc\0" "Atari 1040 ST - TOS 1.04\0" "tos\0" "1.04\0" "\0"
  "desc\0" "Atari 1040 ST - TOS 2.06\0" "tos\0" "2.06\0" "\0";


static bool createHardDisk(char const * filename, int64_t size, fabgl::InputBox * inputBox)
{
  return st::HardDisks::create(filename, size / 1048576);
}


const fabgl::DiskImageFormat DiskImageFormats[] = {
  { "Floppy 720K (double sided)", 720, true },
  { "Floppy 360K",                360, true },
  { "Hard disk (5 - 128 MB)",       0, false, createHardDisk },
};
const int DiskImageFormatsCount = sizeof(DiskImageFormats) / sizeof(DiskImageFormats[0]);



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// contents of a configuration


static const TOSFile TOSFiles[] = {
  { "TOS 1.04 US", "TOS104US.ROM" },
  { "TOS 2.06 US", "tos206uk.img" },
};


TOSFile const * machineTOS(fabgl::MachineConfItem * conf)
{
  switch (conf->choice("tos")) {
    case TOS_104: return &TOSFiles[0];
    case TOS_206: return &TOSFiles[1];
    default:      return nullptr;
  }
}


void machineROM(fabgl::MachineConfItem * conf, char * path)
{
  path[0] = 0;
  if (auto tos = machineTOS(conf))
    snprintf(path, MAXPATH, SPIFFS_MOUNT_PATH "/%s", tos->name);
  else if (conf->choice("tos") == TOS_FILE)
    imagePath(conf, conf->get("rom"), path);
}


int machineRAMKB(fabgl::MachineConfItem * conf)
{
  return 512 << conf->choice("ram");
}


bool machineMonochrome(fabgl::MachineConfItem * conf)
{
  return conf->choice("mon") == 1;
}


bool machineMaxSpeed(fabgl::MachineConfItem * conf)
{
  return conf->choice("speed") == 0;
}


bool machineJoystickKeys(fabgl::MachineConfItem * conf)
{
  return conf->choice("joy") == 1;
}


int machineMIDI(fabgl::MachineConfItem * conf)
{
  return conf->choice("midi");
}


int machineMIDIPin(fabgl::MachineConfItem * conf, char const * tag)
{
  char value[8];
  fabgl::MachineConf::optionValue(confField(tag)->options, conf->choice(tag), value, sizeof(value));
  return strcmp(value, "none") == 0 ? -1 : atoi(value);
}


// a value of the file that this board can't use (the option would silently be the default one)
static bool wrongOption(fabgl::MachineConfItem * conf, char const * tag)
{
  auto value = conf->get(tag);
  return value && fabgl::MachineConf::matchOption(confField(tag)->options, value) < 0;
}


void imagePath(fabgl::MachineConfItem * conf, char const * value, char * path)
{
  path[0] = 0;
  if (value)
    conf->conf()->fullPath(conf->conf()->imageInfo(value).name, path, MAXPATH);
}


bool hardDiskMissing(fabgl::MachineConfItem * conf, char const * tag)
{
  return conf->conf()->imageInfo(conf->get(tag)).state == MachineImageState::Missing;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////
// launcher


void describeMachine(fabgl::MachineLauncherItem * item)
{
  auto conf = item->conf;
  char const * error = nullptr;       // why it can't start
  bool download = false;

  // operating system
  char path[MAXPATH];
  struct stat st;
  if (auto tos = machineTOS(conf)) {
    machineROM(conf, path);
    item->addField("System", tos->title);
    if (stat(path, &st) != 0) {
      item->addField("", "Downloaded at start", LauncherColor::Accent);
      download = true;
    }
  } else if (conf->choice("tos") == TOS_FILE) {
    auto info = conf->conf()->imageInfo(conf->get("rom"));
    item->addField("System", info.state == MachineImageState::None ? "ROM file not specified" : info.name);
    if (info.state == MachineImageState::Download || info.state == MachineImageState::Resume) {
      item->addField("", "Downloaded at start", LauncherColor::Accent);
      download = true;
    } else if (info.state == MachineImageState::Ready) {
      uint8_t header[48] = { };
      int     version;
      machineROM(conf, path);
      if (auto f = fopen(path, "rb")) {
        fread(header, 1, sizeof(header), f);
        fclose(f);
      }
      if (st::Machine::checkROM(header, info.size, &version) != st::Machine::ROMCheck::OK) {
        item->addField("", "Not a TOS for the ST", LauncherColor::Error);
        error = "The ROM file is not a TOS for the ST: use 1.0, 1.02, 1.04 (192 KB) or 2.06 (256 KB)";
      }
    } else {
      item->addField("", "Not found", LauncherColor::Error);
      error = "The ROM file is not on the SD card: copy it or edit the configuration";
    }
  } else
    item->addField("System", "EmuTOS");

  int  KB = machineRAMKB(conf);
  char ram[16];
  snprintf(ram, sizeof(ram), KB < 1024 ? "%d KB" : "%d MB", KB < 1024 ? KB : KB / 1024);
  item->addField("RAM", ram);
  item->addField("Monitor", machineMonochrome(conf) ? "Monochrome" : "Color");
  item->addField("CPU", machineMaxSpeed(conf) ? "68000, fastest" : "68000, 8 MHz");
  if (machineJoystickKeys(conf))
    item->addField("Joystick", "Cursor keys, right CTRL/ALT");
  auto midi = (st::MIDIMode) machineMIDI(conf);
  if (midi == st::MIDIMode::USB)
    item->addField("MIDI", "USB connector");
  else if (midi == st::MIDIMode::GPIO) {
    int  out = machineMIDIPin(conf, "midout"), in = machineMIDIPin(conf, "midin");
    char text[48], o[12] = "none", i[12] = "none";
    if (out >= 0)
      snprintf(o, sizeof(o), "%d", out);
    if (in >= 0)
      snprintf(i, sizeof(i), "%d", in);
    snprintf(text, sizeof(text), "GPIO: OUT %s, IN %s", o, i);
    bool wrong = wrongOption(conf, "midout") || wrongOption(conf, "midin");
    bool same  = out >= 0 && out == in;
    item->addField("MIDI", wrong ? "GPIO not usable on this board" : text, wrong || same ? LauncherColor::Error : LauncherColor::Accent);
    if (!error && wrong)
      error = "A GPIO of the MIDI can't be used on this board: edit the configuration";
    else if (!error && same)
      error = "MIDI OUT and MIDI IN can't use the same GPIO: edit the configuration";
  } else if (wrongOption(conf, "midi"))
    item->addField("MIDI", "Not available on this board");

  // floppy disks
  static char const * FloppyTag[st::DRIVES]   = { "fd0", "fd1" };
  static char const * FloppyBadge[st::DRIVES] = { "A:", "B:" };
  for (int i = 0; i < st::DRIVES; ++i) {
    auto state = item->addImage(FloppyBadge[i], i == 0, conf->get(FloppyTag[i]));
    if (state == MachineImageState::Missing && !error)
      error = "A floppy disk image is not on the SD card: copy it or edit the configuration";
    download = download || state == MachineImageState::Download || state == MachineImageState::Resume;
  }

  // hard disks
  static char const * HardDiskTag[st::HARDDISKS]   = { "hd0", "hd1" };
  static char const * HardDiskBadge[st::HARDDISKS] = { "HD1", "HD2" };
  bool create = false;
  for (int i = 0; i < st::HARDDISKS; ++i) {
    auto value = conf->get(HardDiskTag[i]);
    auto info  = conf->conf()->imageInfo(value);
    if (info.state == MachineImageState::Missing) {
      item->addDrive(HardDiskBadge[i], i == 0, info.name, "Created at start", LauncherColor::Accent);
      create = true;
    } else if (info.state == MachineImageState::Ready && (info.size < 64 * 512 || (info.size & 511))) {
      item->addDrive(HardDiskBadge[i], i == 0, info.name, "Not a hard disk image", LauncherColor::Error);
      error = "A hard disk image is not valid: it must contain all the sectors of the disk";
    } else {
      item->addImage(HardDiskBadge[i], i == 0, value);
      download = download || info.state == MachineImageState::Download || info.state == MachineImageState::Resume;
    }
  }

  item->icon = conf->get("hd0") || conf->get("hd1") ? fabgl::LauncherIcon::HardDisk
                                                    : (conf->get("fd0") ? fabgl::LauncherIcon::Floppy : fabgl::LauncherIcon::Computer);
  if (error) {
    item->setState(LauncherColor::Error, "Missing file or wrong setting");
    item->setCannotRun(error);
  } else if (download)
    item->setState(LauncherColor::Accent, "Download needed");
  else if (create)
    item->setState(LauncherColor::Accent, "Ready, new hard disk");
  else
    item->setState(LauncherColor::Good, "Ready");
}
