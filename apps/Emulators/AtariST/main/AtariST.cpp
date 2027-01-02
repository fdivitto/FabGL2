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
  Atari ST emulator (PROTOTYPE): 68000 at 8 MHz or faster, 512 KB to 2 MB of RAM (4 MB on ESP32-S3), EmuTOS in the firmware or an
  original TOS, floppy and hard disks, YM2149 sound, mouse and joystick. To do: TFT picture with all the 512 colors.

  Requirements:
    - a board with PSRAM (TTGO VGA32 v1.4...) or an ESP32-S3 board with display (Freenove FNK0104, FNK0115)
    - keyboard and mouse: PS/2 (ESP32), Bluetooth LE (ESP32-S3)
    - ESP32-S3: Bluetooth LE gamepad as joystick
    - optional: SD card with the machine configurations (stconfs.txt, see mconf.h) and the disk images

  At the start the launcher shows the machine configurations: Enter run, F2 edit, Ins new, Del remove, F3 files, F4 WiFi.

  Keys:
    F12         emulator menu: disks, monitor, CPU speed, joystick, reset, other machine, speed test
    F11         joystick on the keyboard on / off: cursor keys, fire = right CTRL or right ALT
    Page Up     Help
    End         Undo
    ALT         Alternate

  The emulation runs on core 0 (the VGA interrupt is on core 1). ESP32-S3: on the core without the view task.
*/


#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_psram.h"
#include "soc/soc.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>

#include "fabgl.h"
#include "emudevs/graphicsadapter.h"
#include "network/downloader.h"

#include "machine.h"
#include "midi.h"
#include "mconf.h"
#include "emutos.h"
#include "romurl.h"
#include "speedtest.h"


using fabgl::InputBox;
using fabgl::InputResult;
using fabgl::FileBrowser;
using fabgl::VirtualKeyItem;
using fabgl::MouseDelta;
using fabgl::Preferences;


#define MAX_ROM_SIZE  (256 * 1024)
#define UI_WIDTH      512
#define UI_HEIGHT     384
#define UI_COLORS     16      // launcher
#define MENU_COLORS   4       // emulator menu, downloads

Preferences            preferences;
fabgl::WiFiManager     wifi;
InputBox               ibox;
st::Machine *          machine;
fabgl::GraphicsAdapter graphicsAdapter;
#if !FABGL_HAS_VGA
fabgl::TFT16Controller tft;
#endif
fabgl::SoundGenerator * soundGenerator;
fabgl::uiDarkTheme     theme(fabgl::uiThemeAccent::Green);

static fabgl::AtariSTFrame * frame;
static char          diskFile[st::DRIVES][MAXPATH];
static char          hardDiskFile[st::HARDDISKS][MAXPATH];
static char          romFile[MAXPATH];         // TOS ROM image, empty = EmuTOS
static char          romName[32];
static int           RAMSize;
static uint8_t *     romBuffer;                // MAX_ROM_SIZE bytes in PSRAM
static int           romSize;
static bool          monochrome;
static bool          maxSpeed;                 // the CPU uses all the time available, false = 8 MHz
static st::MIDIPort  midi;
static st::MIDIMode  midiMode;
static int           midiOut, midiIn;     // GPIOs, -1 = none
static bool          joystickKeys;             // cursor keys = joystick
static uint8_t       joystickBits  = 0;        // from the keyboard
static uint8_t       gamepadBits   = 0;
static bool          SDCardMounted = false;
static volatile bool menuRequest   = false;
static bool          capsLock      = false;



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// keyboard: PS/2 scancodes (set 2) -> Atari ST scancodes (physical positions)


struct KeyMap {
  uint8_t scancode;
  uint8_t code;
};


static const KeyMap normalKeys[] = {
  { 0x76, 0x01 }, { 0x16, 0x02 }, { 0x1e, 0x03 }, { 0x26, 0x04 }, { 0x25, 0x05 }, { 0x2e, 0x06 },   // Esc 1 2 3 4 5
  { 0x36, 0x07 }, { 0x3d, 0x08 }, { 0x3e, 0x09 }, { 0x46, 0x0a }, { 0x45, 0x0b }, { 0x4e, 0x0c },   // 6 7 8 9 0 -
  { 0x55, 0x0d }, { 0x66, 0x0e }, { 0x0d, 0x0f }, { 0x15, 0x10 }, { 0x1d, 0x11 }, { 0x24, 0x12 },   // = Backspace Tab Q W E
  { 0x2d, 0x13 }, { 0x2c, 0x14 }, { 0x35, 0x15 }, { 0x3c, 0x16 }, { 0x43, 0x17 }, { 0x44, 0x18 },   // R T Y U I O
  { 0x4d, 0x19 }, { 0x54, 0x1a }, { 0x5b, 0x1b }, { 0x5a, 0x1c }, { 0x14, 0x1d }, { 0x1c, 0x1e },   // P [ ] Return Ctrl A
  { 0x1b, 0x1f }, { 0x23, 0x20 }, { 0x2b, 0x21 }, { 0x34, 0x22 }, { 0x33, 0x23 }, { 0x3b, 0x24 },   // S D F G H J
  { 0x42, 0x25 }, { 0x4b, 0x26 }, { 0x4c, 0x27 }, { 0x52, 0x28 }, { 0x0e, 0x29 }, { 0x12, 0x2a },   // K L ; ' ` Shift
  { 0x5d, 0x2b }, { 0x1a, 0x2c }, { 0x22, 0x2d }, { 0x21, 0x2e }, { 0x2a, 0x2f }, { 0x32, 0x30 },   // \ Z X C V B
  { 0x31, 0x31 }, { 0x3a, 0x32 }, { 0x41, 0x33 }, { 0x49, 0x34 }, { 0x4a, 0x35 }, { 0x59, 0x36 },   // N M , . / Shift
  { 0x11, 0x38 }, { 0x29, 0x39 }, { 0x61, 0x60 },                                                   // Alt Space ISO
  { 0x05, 0x3b }, { 0x06, 0x3c }, { 0x04, 0x3d }, { 0x0c, 0x3e }, { 0x03, 0x3f },                   // F1..F5
  { 0x0b, 0x40 }, { 0x83, 0x41 }, { 0x0a, 0x42 }, { 0x01, 0x43 }, { 0x09, 0x44 },                   // F6..F10
  // keypad
  { 0x70, 0x70 }, { 0x69, 0x6d }, { 0x72, 0x6e }, { 0x7a, 0x6f }, { 0x6b, 0x6a }, { 0x73, 0x6b },   // 0 1 2 3 4 5
  { 0x74, 0x6c }, { 0x6c, 0x67 }, { 0x75, 0x68 }, { 0x7d, 0x69 }, { 0x71, 0x71 }, { 0x7c, 0x66 },   // 6 7 8 9 . *
  { 0x79, 0x4e }, { 0x7b, 0x4a },                                                                   // + -
};


constexpr uint8_t RIGHT_CTRL = 0x14;
constexpr uint8_t RIGHT_ALT  = 0x11;

static const KeyMap extendedKeys[] = {
  { RIGHT_CTRL, 0x1d }, { RIGHT_ALT, 0x38 },
  { 0x75, 0x48 }, { 0x72, 0x50 }, { 0x6b, 0x4b }, { 0x74, 0x4d },     // up down left right
  { 0x70, 0x52 }, { 0x71, 0x53 }, { 0x6c, 0x47 },                     // Insert Delete Home
  { 0x69, 0x61 }, { 0x7d, 0x62 },                                     // End = Undo, Page Up = Help
  { 0x4a, 0x65 }, { 0x5a, 0x72 },                                     // keypad / Enter
};


static int STKeyCode(VirtualKeyItem const & item, bool * down)
{
  uint8_t const * sc = item.scancode;
  if (*sc == 0)
    return -1;
  bool extended = *sc == 0xe0;
  if (extended)
    ++sc;
  *down = *sc != 0xf0;
  if (!*down)
    ++sc;
  if (extended) {
    for (auto const & k : extendedKeys)
      if (k.scancode == *sc)
        return k.code;
  } else {
    for (auto const & k : normalKeys)
      if (k.scancode == *sc)
        return k.code;
  }
  return -1;
}


// joystick on the keyboard: returns true if the key is taken by the joystick
static bool joystickKey(VirtualKeyItem const & item)
{
  uint8_t const * sc = item.scancode;
  if (sc[0] != 0xe0)
    return false;
  bool down = sc[1] != 0xf0;
  int  bit;
  switch (down ? sc[1] : sc[2]) {
    case 0x75: bit = st::JOY_UP;    break;
    case 0x72: bit = st::JOY_DOWN;  break;
    case 0x6b: bit = st::JOY_LEFT;  break;
    case 0x74: bit = st::JOY_RIGHT; break;
    case RIGHT_CTRL:
    case RIGHT_ALT:
      bit = st::JOY_FIRE;
      break;
    default:
      return false;
  }
  if (down) {
    if (!joystickKeys)
      return false;
    joystickBits |= bit;
    return true;
  }
  // the release goes where the press went, also if the joystick has been switched in the meantime
  bool taken = joystickBits & bit;
  joystickBits &= ~bit;
  return taken;
}


#if CONFIG_FABGL_BLUETOOTH_INPUT

static void processGamepad()
{
  static fabgl::GameControllerBLE * gamepad = nullptr;
  if (!gamepad)
    gamepad = new fabgl::GameControllerBLE;
  gamepad->update();
  gamepadBits = (gamepad->isUp()   ? st::JOY_UP   : 0) | (gamepad->isDown()  ? st::JOY_DOWN  : 0) |
                (gamepad->isLeft() ? st::JOY_LEFT : 0) | (gamepad->isRight() ? st::JOY_RIGHT : 0) |
                (gamepad->isButtonA() || gamepad->isButtonB() ? st::JOY_FIRE : 0);
}

#else

static void processGamepad()
{
}

#endif


static void processInput()
{
  processGamepad();

  auto keyboard = fabgl::PS2Controller::keyboard();
  VirtualKeyItem item;
  while (keyboard && keyboard->isKeyboardAvailable() && keyboard->getNextVirtualKey(&item, 0)) {
    if (item.vk == fabgl::VK_F12) {
      if (!item.down)
        menuRequest = true;
      continue;
    }
    if (item.vk == fabgl::VK_F11) {
      if (item.down && !joystickBits)
        joystickKeys = !joystickKeys;
      continue;
    }
    if (joystickKey(item))
      continue;
    if (item.vk == fabgl::VK_CAPSLOCK) {
      // like on the ST the lock is made by the operating system: a press and a release for each key press
      if (item.down && !capsLock) {
        machine->keyEvent(0x3a, true);
        machine->keyEvent(0x3a, false);
      }
      capsLock = item.down;
      continue;
    }
    bool down;
    int code = STKeyCode(item, &down);
    if (code > 0)
      machine->keyEvent(code, down);
  }

  machine->setJoystick(1, joystickBits | gamepadBits);

  auto mouse = fabgl::PS2Controller::mouse();
  MouseDelta delta;
  while (mouse && mouse->isMouseAvailable() && mouse->deltaAvailable() && mouse->getNextDelta(&delta, 0))
    machine->mouseEvent(delta.deltaX, -delta.deltaY, (delta.buttons.left ? 1 : 0) | (delta.buttons.right ? 2 : 0));
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// sound: the samples of each frame go through a ring buffer. The emulation is paced by it


class STSound : public fabgl::WaveformGenerator {
public:
  static constexpr int RINGSIZE = 4096;    // power of two

  void setFrequency(int value) { }

  // called by the sound interrupt (or the I2S task)
  int getSample16() {
    int tail = m_tail;
    if (tail != m_head) {
      m_last = m_ring[tail];
      m_tail = (tail + 1) & (RINGSIZE - 1);
    } else if (m_last)
      m_last -= m_last > 63 ? 64 : (m_last < -63 ? -64 : m_last);   // nothing to play: slowly to zero (no clicks)
    return m_last * volume() / 127;
  }

  int getSample() { return getSample16() >> 8; }

  void push(int16_t const * samples, int count) {
    int head = m_head;
    for (int i = 0; i < count; ++i) {
      int next = (head + 1) & (RINGSIZE - 1);
      if (next == m_tail)
        break;    // full
      m_ring[head] = samples[i];
      head = next;
    }
    m_head = head;
  }

  int queued() { return (m_head - m_tail) & (RINGSIZE - 1); }

private:
  int16_t      m_ring[RINGSIZE] = { };
  volatile int m_head = 0;
  volatile int m_tail = 0;
  int          m_last = 0;
};


static STSound sound;
static bool    soundOn = false;     // false = the samples are lost (speed test)


static void soundCallback(void * context, int16_t const * samples, int count)
{
  if (soundOn)
    sound.push(samples, count);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// user interface


static void beginUI(int colors)
{
#if FABGL_HAS_VGA
  ibox.begin(VGA_640x480_60Hz, UI_WIDTH, UI_HEIGHT, colors);
  if (colors == 16)
    theme.setupPalette(static_cast<fabgl::VGA16Controller *>(ibox.getDisplayController()));
  else
    theme.setupPalette(static_cast<fabgl::VGA4Controller *>(ibox.getDisplayController()));
#else
  tft.setExternalFrame(nullptr);
  ibox.begin(&tft);
  theme.setupPalette(&tft);
#endif
  ibox.setBackgroundColor(theme.ink(fabgl::uiThemeInk::Desktop));
  static bool themed = false;
  if (!themed) {
    theme.apply(&ibox);
    themed = true;
  }
}


static bool selectFile(char const * title, char * path)
{
  if (!SDCardMounted) {
    ibox.message(title, "No SD card");
    return false;
  }
  char dir[MAXPATH]      = SD_MOUNT_PATH;
  char filename[MAXPATH] = "";
  auto s = strrchr(path, '/');
  if (s) {
    strlcpy(dir, path, s - path + 1);
    strcpy(filename, s + 1);
  }
  if (ibox.fileSelector(title, "Filename", dir, sizeof(dir) - 1, filename, sizeof(filename) - 1) != InputResult::Enter || !filename[0])
    return false;
  strlcpy(path, dir, MAXPATH);
  strlcat(path, "/", MAXPATH);
  strlcat(path, filename, MAXPATH);
  return true;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// machine configurations


static char const * FloppyTag[st::DRIVES]      = { "fd0", "fd1" };
static char const * HardDiskTag[st::HARDDISKS] = { "hd0", "hd1" };


// Loads the ROM image romFile in PSRAM. Returns nullptr or the error
static char const * loadROM()
{
#if FABGL_HAS_VGA
  romBuffer = (uint8_t *) SOC_EXTRAM_DATA_LOW + RAMSize;    // just after the RAM of the ST
#else
  if (!romBuffer)
    romBuffer = (uint8_t *) heap_caps_malloc(MAX_ROM_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
  if (!romBuffer)
    return "Not enough memory";
  auto f = fopen(romFile, "rb");
  if (!f)
    return "Can't open the ROM file";
  uint8_t header[48] = { };
  int     version;
  fread(header, 1, sizeof(header), f);
  fseek(f, 0, SEEK_END);
  romSize    = ftell(f);
  auto check = st::Machine::checkROM(header, romSize, &version);
  if (check != st::Machine::ROMCheck::OK) {
    fclose(f);
    return check == st::Machine::ROMCheck::NotForST ? "This TOS is not for the ST: use 1.0, 1.02, 1.04 or 2.06" : "Not a TOS ROM image (192 or 256 KB)";
  }
  fseek(f, 0, SEEK_SET);
  bool ok = fread(romBuffer, 1, romSize, f) == (size_t) romSize;
  fclose(f);
  if (!ok)
    return "Error reading the ROM file";
  if (memcmp(header + 0x2c, "ETOS", 4) == 0)
    strcpy(romName, "EmuTOS (file)");
  else
    snprintf(romName, sizeof(romName), "TOS %x.%02x", version >> 8, version & 0xff);
  return nullptr;
}


static bool needsDownload(fabgl::MachineConfItem * conf, char const * value)
{
  auto state = conf->conf()->imageInfo(value).state;
  return state == fabgl::MachineImageState::Download || state == fabgl::MachineImageState::Resume;
}


static bool TOSMissing(fabgl::MachineConfItem * conf)
{
  char path[MAXPATH];
  struct stat st;
  machineROM(conf, path);
  return machineTOS(conf) && stat(path, &st) != 0;
}


static bool downloadsNeeded(fabgl::MachineConfItem * conf)
{
  bool r = TOSMissing(conf) || (!machineTOS(conf) && needsDownload(conf, conf->get("rom")));
  for (auto tag : FloppyTag)
    r = r || needsDownload(conf, conf->get(tag));
  for (auto tag : HardDiskTag)
    r = r || needsDownload(conf, conf->get(tag));
  return r;
}


// downloads an original TOS to the internal flash
static bool downloadTOS(TOSFile const * tos)
{
  if (!FileBrowser::mountSPIFFS(true, SPIFFS_MOUNT_PATH)) {
    ibox.message("Error", "Internal flash storage not available");
    return false;
  }
  char path[MAXPATH];
  char URL[128];
  snprintf(path, sizeof(path), SPIFFS_MOUNT_PATH "/%s", tos->name);
  snprintf(URL, sizeof(URL), ROM_URL "%s", tos->name);
  fabgl::Downloader downloader;
  downloader.setResume(false);
  return downloader.download(&ibox, URL, path) == fabgl::DownloadResult::OK;    // shows the errors
}


// downloads an image given as URL to the SD card, unless it is already there
static bool downloadImage(fabgl::MachineConfItem * conf, char const * value)
{
  if (!needsDownload(conf, value))
    return true;
  char path[MAXPATH];
  imagePath(conf, value, path);
  fabgl::Downloader downloader;
  return downloader.download(&ibox, value, path) == fabgl::DownloadResult::OK;  // shows the errors
}


static bool downloadAll(fabgl::MachineConfItem * conf)
{
  if (!wifi.check(&ibox))
    return false;
  if (TOSMissing(conf) && !downloadTOS(machineTOS(conf)))
    return false;
  if (!machineTOS(conf) && !downloadImage(conf, conf->get("rom")))
    return false;
  for (auto tag : FloppyTag)
    if (!downloadImage(conf, conf->get(tag)))
      return false;
  for (auto tag : HardDiskTag)
    if (!downloadImage(conf, conf->get(tag)))
      return false;
  return true;
}


// Takes the machine from the configuration: ROM, disks, settings. Returns false when it can't start (error already shown)
static bool prepareMachine(fabgl::MachineConfItem * conf)
{
  RAMSize      = machineRAMKB(conf) * 1024;
  monochrome   = machineMonochrome(conf);
  maxSpeed     = machineMaxSpeed(conf);
  joystickKeys = machineJoystickKeys(conf);
  midiMode     = (st::MIDIMode) machineMIDI(conf);
  midiOut      = machineMIDIPin(conf, "midout");
  midiIn       = machineMIDIPin(conf, "midin");

  machineROM(conf, romFile);
  if (romFile[0]) {
    if (auto error = loadROM()) {
      if (machineTOS(conf))
        unlink(romFile);        // damaged: the next time it is downloaded again
      ibox.message("Error", error);
      return false;
    }
  } else
    strcpy(romName, "EmuTOS");

  for (int i = 0; i < st::DRIVES; ++i)
    imagePath(conf, conf->get(FloppyTag[i]), diskFile[i]);

  for (int i = 0; i < st::HARDDISKS; ++i) {
    imagePath(conf, conf->get(HardDiskTag[i]), hardDiskFile[i]);
    if (!hardDiskMissing(conf, HardDiskTag[i]))
      continue;
    char size[5] = "32";
    if (ibox.textInput("New Hard Disk", "Size in megabytes (5 - 128)", size, 4) != InputResult::Enter)
      return false;
    int MB = atoi(size);
    if (MB < st::HardDisks::MIN_CREATE_MB || MB > st::HardDisks::MAX_CREATE_MB) {
      ibox.message("Error", "The size must be from 5 to 128 megabytes");
      return false;
    }
    if (!st::HardDisks::create(hardDiskFile[i], MB)) {
      ibox.message("Error", "Can't create the hard disk image: is the SD card full?");
      return false;
    }
  }
  return true;
}


// WiFi network shown by the launcher
static void setWiFiStatus(fabgl::MachineLauncher * launcher)
{
  char SSID[33];
  char status[48] = "WiFi: not configured";
  if (wifi.getSSID(SSID, sizeof(SSID)))
    snprintf(status, sizeof(status), "WiFi: %s", SSID);
  launcher->setStatusText(status);
}


// The launcher: selects a machine configuration, edits them, browses files, configures the WiFi. Downloads what is missing
static void selectMachine()
{
  // the original TOS already downloaded (the partition is formatted by the first download)
  FileBrowser::mountSPIFFS(false, SPIFFS_MOUNT_PATH);

  setupMachineConfFields();
  fabgl::MachineConf mconf(MachineConfFields, MachineConfFieldsCount, SD_MOUNT_PATH, MACHINE_CONF_FILENAME, DefaultConfFile);
  if (!SDCardMounted)
    mconf.setBuiltIn(BuiltInConfs);

  int selected = preferences.getInt("dconf", 0);

  // restarted after the downloads
  if (preferences.getBool("run", false)) {
    preferences.putBool("run", false);
    if (mconf.load()) {
      auto conf = mconf.item(selected);
      if (conf && !downloadsNeeded(conf) && prepareMachine(conf)) {
        FileBrowser::unmountSPIFFS();
        return;
      }
    }
  }

  fabgl::MachineLauncher launcher(&ibox, &theme, &mconf, "Atari ST Emulator", "www.fabgl.com - Fabrizio Di Vittorio");
  launcher.setListWidth(250);
  launcher.setHints("Enter run  F2 edit  Ins new  F5 clone  Del remove  F3 files  F4 WiFi");
  launcher.setDiskImageFormats(DiskImageFormats, DiskImageFormatsCount, "newdisk.img");
  launcher.onLoadItem = describeMachine;
  launcher.addCommand("WiFi", fabgl::VirtualKey::VK_F4, "F4", [&]() {
    // only to save the credentials: the network is used when something must be downloaded
    wifi.configure(&ibox);
    wifi.disconnect();
    setWiFiStatus(&launcher);
  });

  while (true) {
    setWiFiStatus(&launcher);
    auto conf = launcher.run(selected);
    selected  = launcher.selectedIndex();
    preferences.putInt("dconf", selected);

    if (downloadsNeeded(conf)) {
#if FABGL_HAS_VGA
      // the 16 color frame buffer (96 KB) leaves too little internal RAM for WiFi and TLS: 4 colors while downloading
      ibox.end();
      beginUI(MENU_COLORS);
#endif
      bool ok = downloadAll(conf);
      if (ok) {
        // the WiFi leaves the internal RAM fragmented: restarts, then the machine starts by itself
        preferences.putBool("run", true);
        esp_restart();
      }
      wifi.disconnect();
#if FABGL_HAS_VGA
      ibox.end();
      beginUI(UI_COLORS);
#endif
      continue;
    }

    if (prepareMachine(conf))
      break;
  }
  FileBrowser::unmountSPIFFS();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// emulator menu (F12)


static void showScreen()
{
#if !FABGL_HAS_VGA
  graphicsAdapter.setDisplay(&tft);
#endif
  graphicsAdapter.setAtariSTFrame(frame);
  graphicsAdapter.setEmulation(fabgl::GraphicsAdapter::Emulation::AtariST);
  graphicsAdapter.enableVideo(true);
}


// percentage of the speed of a real ST for each program of speedtest.h, with the picture on the screen
static void speedTest(char * text, int size)
{
  constexpr int FRAMES = 50;
  machine->setSpeed(st::NORMAL_SPEED);
  int len = 0;
  for (auto const & test : speedTests) {
    machine->reset();
    memcpy(machine->RAM() + 0x2000, test.code, test.size);
    auto CPU = machine->CPU();
    CPU->setSR(0x2700);
    CPU->setA(7, 0x1f000);
    CPU->setPC(0x2000);
    int64_t cycles = 0;
    int64_t start  = esp_timer_get_time();
    for (int i = 0; i < FRAMES; ++i)
      cycles += machine->runFrame();
    int time    = esp_timer_get_time() - start;
    int percent = cycles * 1000000 / st::CPU_CLOCK * 100 / time;
    printf("speed test: %-14s %d%%, %d us per frame\n", test.name, percent, time / FRAMES);
    len += snprintf(text + len, size - len, "%s%s %d%%", len ? ", " : "", test.name, percent);
    vTaskDelay(20);
  }
  machine->reset();
}


static void emulatorMenu()
{
  char items[320];
  snprintf(items, sizeof(items), "Continue;Insert Disk A;Insert Disk B;Eject Disks;Monitor: %s;CPU Speed: %s;"
                                 "Joystick on the Keyboard: %s;Reset;Choose Another Machine;Speed Test",
           monochrome ? "monochrome" : "color", maxSpeed ? "fastest" : "8 MHz", joystickKeys ? "Cursor keys, right CTRL/ALT" : "off");
  soundOn = false;
  graphicsAdapter.enableVideo(false);
  beginUI(MENU_COLORS);
  int  s = ibox.menu("", romName, items);
  bool test = false;
  switch (s) {
    case 1:
    case 2:
    {
      char path[MAXPATH];
      strcpy(path, diskFile[s - 1]);
      if (selectFile("Insert Disk", path)) {
        if (machine->insertDisk(s - 1, path))
          strcpy(diskFile[s - 1], path);
        else
          ibox.message("Error", "Not a valid disk image (.st, .msa)");
      }
      break;
    }
    case 3:
      for (int i = 0; i < st::DRIVES; ++i) {
        machine->ejectDisk(i);
        diskFile[i][0] = 0;
      }
      break;
    case 4:
      monochrome = !monochrome;
      machine->setMonochrome(monochrome);
      machine->reset();
      break;
    case 5:
      maxSpeed = !maxSpeed;
      machine->setSpeed(st::NORMAL_SPEED);
      break;
    case 6:
      joystickKeys = !joystickKeys;
      break;
    case 7:
      machine->reset();
      break;
    case 8:
      esp_restart();
      break;
    case 9:
      test = true;
      break;
    default:
      break;
  }
  ibox.end();
  showScreen();
  if (test) {
    char text[160];
    speedTest(text, sizeof(text));
    graphicsAdapter.enableVideo(false);
    beginUI(MENU_COLORS);
    ibox.message("Speed Test", text, nullptr, "OK");
    ibox.end();
    showScreen();
  }
  fabgl::PS2Controller::keyboard()->enableVirtualKeys(true, true);
  fabgl::PS2Controller::keyboard()->emptyVirtualKeyQueue();
  joystickBits = 0;
  soundOn = true;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// setup and emulation


// maximum speed: changes the speed of the CPU so that a frame takes all its time but IDLE_TIME (the other tasks of the
// core need some). time, frameTime = duration of the last frame on the host and on the ST, in microseconds
static void adjustSpeed(int time, int frameTime)
{
  constexpr int IDLE_TIME = 2500;
  int speed  = machine->speed();
  int wanted = speed * (frameTime - IDLE_TIME) / fabgl::imax(time, 1);
  if (wanted < speed)
    speed = wanted;                                    // too slow: at once
  else if (!machine->idle())
    speed += (wanted - speed + 7) / 8;                 // a CPU waiting for interrupts doesn't tell how fast it can go
  machine->setSpeed(fabgl::iclamp(speed, st::NORMAL_SPEED, st::MAX_SPEED));
}


static void emulationTask(void * arg)
{
#if FABGL_HAS_VGA
  // core 0 works reliably only with the lower 2 MB of PSRAM, without the compiler workaround (see PCEmulator)
  auto RAM = (uint8_t *) SOC_EXTRAM_DATA_LOW;
  frame = (fabgl::AtariSTFrame *) heap_caps_calloc(1, sizeof(fabgl::AtariSTFrame), MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
#else
  // the Bluetooth leaves the internal RAM fragmented: no block is large enough for the picture
  auto RAM = (uint8_t *) heap_caps_malloc(RAMSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  frame = (fabgl::AtariSTFrame *) heap_caps_calloc(1, sizeof(fabgl::AtariSTFrame), MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
#endif
  if (!RAM || !frame) {
    printf("Not enough memory\n");
    vTaskDelete(nullptr);
  }

  machine = new st::Machine;
  machine->setRAM(RAM, RAMSize);
  if (romFile[0])
    machine->setROM(romBuffer, romSize);
  else
    machine->setROM((uint8_t const *) EmuTOSROM);
  machine->setFrame(frame);
  machine->setMonochrome(monochrome);
  machine->setSoundCallback(nullptr, soundCallback);
  for (int i = 0; i < st::DRIVES; ++i)
    if (diskFile[i][0] && !machine->insertDisk(i, diskFile[i]))
      diskFile[i][0] = 0;
  for (int i = 0; i < st::HARDDISKS; ++i)
    if (hardDiskFile[i][0] && !machine->hardDisks()->insert(i, hardDiskFile[i]))
      printf("Hard disk %d: can't open %s\n", i + 1, hardDiskFile[i]);

  time_t t = time(nullptr);
  struct tm tm;
  localtime_r(&t, &tm);
  if (tm.tm_year > 100) {
    uint8_t clock[6] = { (uint8_t)(tm.tm_year % 100), (uint8_t)(tm.tm_mon + 1), (uint8_t) tm.tm_mday,
                         (uint8_t) tm.tm_hour, (uint8_t) tm.tm_min, (uint8_t) tm.tm_sec };
    machine->setClock(clock);
  }
  machine->reset();
  showScreen();
  printf("Atari ST started, %s. Free internal RAM %d bytes (largest block %d)\n", romName, (int) heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
         (int) heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));

  // the MIDI on the USB port takes the place of the console: nothing is printed from now on
  if (!midi.begin(midiMode, machine, xPortGetCoreID() ^ 1, midiOut, midiIn))
    printf("MIDI not available\n");

  soundGenerator->attach(&sound);
  sound.enable(true);
  soundGenerator->play(true);
  soundOn = true;

  int64_t statTime  = esp_timer_get_time();
  int64_t emulated  = 0;
  int64_t lastDelay = statTime;
  int     speeds    = 0;
  int     busy = 0, busyMax = 0, frames = 0;

  while (true) {
    processInput();
    midi.receive();

    int64_t start   = esp_timer_get_time();
    int     frameUS = (int64_t) machine->runFrame() * 1000000 / st::CPU_CLOCK;
    int64_t now     = esp_timer_get_time();
    int     time    = now - start;
    busy     += time;
    busyMax   = fabgl::imax(busyMax, time);
    emulated += frameUS;
    speeds   += machine->speed();
    ++frames;
    if (maxSpeed)
      adjustSpeed(time, frameUS);

    // real time: a frame is executed when less than three are waiting to be played
    int     queue = (int64_t) 3 * st::SAMPLE_RATE * frameUS / 1000000;
    int64_t limit = now + 100000;
    while (sound.queued() > queue && esp_timer_get_time() < limit) {
      vTaskDelay(1);
      lastDelay = now;
    }

    if (now - lastDelay > 1000000) {
      // never faster than a real ST: the idle task must run anyway
      vTaskDelay(1);
      lastDelay = now;
    }

    if (now - statTime >= 5000000) {
      if (!midi.usesConsole())
        printf("speed %d%%, CPU %d MHz, %d us per frame (max %d)\n", (int)(emulated * 100 / (now - statTime)),
             speeds * 8 / st::NORMAL_SPEED / frames, busy / frames, busyMax);
      statTime = now;
      emulated = 0;
      busy = busyMax = frames = speeds = 0;
    }

    if (menuRequest) {
      menuRequest = false;
      emulatorMenu();
      statTime  = esp_timer_get_time();
      emulated  = 0;
      busy = busyMax = frames = speeds = 0;
    }
  }
}


extern "C" void app_main()
{
  preferences.begin("AtariST", false);

#if CONFIG_BT_NIMBLE_ENABLED
  fabgl::BLEHIDHost::setGamepadEnabled(true);
#endif
  fabgl::PS2Controller::begin(fabgl::PS2Preset::KeyboardPort0_MousePort1, fabgl::KbdMode::CreateVirtualKeysQueue);
  fabgl::PS2Controller::keyboard()->enableVirtualKeys(true, true);

#if !FABGL_HAS_VGA
  tft.setFrameBufferCaps(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  fabgl::beginDisplay16(&tft, nullptr);   // the whole panel: 480x320 (FNK0104) or 800x480 (FNK0115)
  graphicsAdapter.setDisplay(&tft);
#endif

  if (!esp_psram_is_initialized()) {
    printf("This app requires a board with PSRAM\n");
    vTaskDelete(nullptr);
  }

  SDCardMounted = FileBrowser::mountSDCard(false, SD_MOUNT_PATH, 10);
  if (!SDCardMounted)
    printf("No SD card\n");

  beginUI(UI_COLORS);
  selectMachine();
  ibox.end();
  fabgl::PS2Controller::keyboard()->enableVirtualKeys(true, true);
  fabgl::PS2Controller::keyboard()->emptyVirtualKeyQueue();

  // DAC on ESP32, the codec or amplifier of the board on ESP32-S3 (SoundI2SConfig)
  soundGenerator = new fabgl::SoundGenerator(st::SAMPLE_RATE);

#if FABGL_HAS_VGA
  // the emulation runs on the core without the VGA interrupt
  int core = fabgl::CoreUsage::quietCore();
#else
  int core = graphicsAdapter.scanlineView()->taskCore() ^ 1;
#endif
  xTaskCreatePinnedToCore(emulationTask, "atarist", 8192, nullptr, 5, nullptr, core);
  vTaskDelete(nullptr);
}
