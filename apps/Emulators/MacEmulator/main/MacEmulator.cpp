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
  Macintosh 128K / 512K / Plus emulator.

  Requirements:
    - a board with PSRAM (TTGO VGA32 v1.4 or newer, ESP32-SBC-FabGL...)
    - a SD card containing, in its root folder:
        * the ROM image: a file with extension ".rom", 64 KB (Macintosh 128K/512K, 400K disks) or 128 KB
          (Macintosh 512Ke/Plus, 800K disks). Bigger files: the first 128 KB are used.
          The ROM of each machine is found by its checksum, or named in the configuration.
        * disk images: raw 400K/800K images (".dsk", ".img", ".image") or Disk Copy 4.2 images
        * "macconfs.txt", the machine configurations (created with some predefined machines, see mconf.h)
      ROM and disk images given as URLs in the configuration are downloaded to the SD card when the machine is
      started (WiFi: F4 in the launcher, or asked at the first download)
    - PS/2 keyboard and mouse

  Keys:
    CTRL, WIN        Command
    ALT              Option
    F12              emulator menu: insert/eject disks, restart, interrupt switch...

  The emulation task runs on core 0 (the VGA interrupt is on core 1). PSRAM is mapped in the address space
  (CONFIG_SPIRAM_USE_MEMMAP=y) and the Macintosh RAM is in its lower 2 MB.

  ESP32-S3 (Freenove ESP32-S3 Display FNK0104): 480x320 TFT, Bluetooth LE keyboard and mouse, SD card on SDMMC,
  sound through the ES8311 codec. The 512x342 screen is shown scaled to 480x320 with 16 gray levels ("Fit") or 1:1
  with a window that follows the mouse pointer ("1:1"): F11 or the F12 menu switch between them. The emulation task
  runs on core 1, the screen conversion and the TFT updates on core 0.
*/


#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_psram.h"
#include "esp_memory_utils.h"
#include "soc/soc.h"

#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <time.h>
#include <sys/stat.h>
#include <dirent.h>

#include "fabgl.h"
#include "network/downloader.h"
#if FABGL_HAS_VGA
#include "emudevs/graphicsadapter.h"
#endif

#include "machine.h"
#include "mconf.h"


using fabgl::InputBox;
using fabgl::InputResult;
using fabgl::FileBrowser;
#if FABGL_HAS_VGA
using fabgl::GraphicsAdapter;
#endif
using fabgl::SoundGenerator;
using fabgl::VirtualKeyItem;
using fabgl::MouseDelta;
using fabgl::Preferences;


#define PRAM_FILE       SD_MOUNT_PATH "/macpram.bin"

#define UI_WIDTH        512
#define UI_HEIGHT       384
#define UI_COLORS       16
#define MENU_WIDTH      512
#define MENU_HEIGHT     384
#define MENU_COLORS     4

// seconds from 1 Jan 1904 (Macintosh epoch) to 1 Jan 1970 (Unix epoch)
#define MAC_EPOCH_OFFSET 2082844800u

// free internal RAM to keep after the ROM and the disk buffers have been placed in internal RAM (SD card, sound...).
// The menu (F12) moves the ROM to PSRAM while it is open. With 90 KB only the first ROM page goes to internal RAM:
// the second one there gave no measurable speed-up (the CPU core runs from IRAM, the Macintosh RAM is in PSRAM)
#define INTERNAL_RESERVE 90000

// disk buffers of the machine: tracks of the two drives, write and read buffers
#define DISK_BUFFERS_SIZE (mac::DRIVES * 2 * mac::TRACKBUFSIZE + mac::WRITEBUFSIZE + mac::READBUFSIZE)

Preferences      preferences;
InputBox         ibox;
mac::Machine   * machine;
#if FABGL_HAS_VGA
GraphicsAdapter  graphicsAdapter;
#endif
SoundGenerator * soundGenerator;
fabgl::uiDarkTheme theme(fabgl::uiThemeAccent::Orange);

// WiFi credentials in the app preferences ("SSID", "WiFiPsw"), used to download ROM and disk images
static fabgl::WiFiManager wifi(&preferences);

static char      romFile[MAXPATH];
static char      diskFile[mac::DRIVES][MAXPATH];
static int       RAMSize      = 1024 * 1024;
#if FABGL_HAS_VGA
static uint8_t * frameCopy;              // frame buffer shown by the VGA interrupt (internal RAM)
#endif
static volatile bool menuRequest = false;
static bool      capsLock     = false;



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// sound: the machine gives 370 samples per frame (22255 Hz), played through a ring buffer


class MacSoundGenerator : public fabgl::WaveformGenerator {
public:
  static constexpr int RINGSIZE = 2048;    // power of two

  MacSoundGenerator() : m_head(0), m_tail(0), m_last(0) { }

  void setFrequency(int value) { }

  // called by the sound interrupt
  int getSample() {
    if (m_tail != m_head) {
      m_last = m_ring[m_tail];
      m_tail = (m_tail + 1) & (RINGSIZE - 1);
    } else if (m_last) {
      // underrun: move slowly to zero (no clicks)
      m_last += m_last > 0 ? -1 : 1;
    }
    return m_last * volume() / 127;
  }

  void push(int8_t const * samples, int count) {
    for (int i = 0; i < count; ++i) {
      int next = (m_head + 1) & (RINGSIZE - 1);
      if (next == m_tail)
        break;    // full
      m_ring[m_head] = samples[i];
      m_head = next;
    }
  }

  int queued() { return (m_head - m_tail) & (RINGSIZE - 1); }

private:
  int8_t       m_ring[RINGSIZE];
  volatile int m_head;
  volatile int m_tail;
  int          m_last;
};


static MacSoundGenerator soundGen;


static void soundCallback(void * context, uint8_t const * samples, int count, int volume, bool enabled)
{
  int8_t buf[mac::SOUND_SAMPLES];
  if (enabled && volume > 0) {
    for (int i = 0; i < count; ++i)
      buf[i] = (int8_t) (((int) samples[i] - 128) * volume / 7);
  } else
    memset(buf, 0, count);
  // avoid an increasing latency when the emulation is faster than real time
  if (soundGen.queued() < MacSoundGenerator::RINGSIZE / 2)
    soundGen.push(buf, count);
}



static void playSound(bool value)
{
  if (soundGenerator)
    soundGenerator->play(value);
}



#if !FABGL_HAS_VGA

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// TFT display (ESP32-S3): fabgl::MonoFrameView converts the changed lines of the Macintosh screen (512x342) into the
// 16 color frame buffer of the TFT controller (480x320): scaled with gray levels (Fit) or 1:1 following the pointer


fabgl::TFT16Controller tft;
fabgl::MonoFrameView   macView;


static void setDisplayMode(fabgl::MonoFrameViewMode mode)
{
  macView.setMode(mode);
  preferences.putInt("display", (int) mode);
}


static void toggleDisplayMode()
{
  setDisplayMode(macView.mode() == fabgl::MonoFrameViewMode::Fit ? fabgl::MonoFrameViewMode::OneToOne : fabgl::MonoFrameViewMode::Fit);
}


// shows the Macintosh screen; the 1:1 view follows the pointer (low memory global Mouse at 0x830: v, h big endian)
static void presentFrame()
{
  uint8_t const * m = machine->RAM() + 0x830;
  macView.present(machine->frameBuffer(), (m[2] << 8) | m[3], (m[0] << 8) | m[1]);
}

#endif  // !FABGL_HAS_VGA



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// keyboard: PS/2 scancodes (set 2) -> Macintosh Plus key codes (US layout, physical positions)


struct KeyMap {
  uint8_t scancode;
  uint8_t macCode;
};


static const KeyMap normalKeys[] = {
  { 0x1c, 0x00 }, { 0x1b, 0x01 }, { 0x23, 0x02 }, { 0x2b, 0x03 }, { 0x33, 0x04 }, { 0x34, 0x05 },   // A S D F H G
  { 0x1a, 0x06 }, { 0x22, 0x07 }, { 0x21, 0x08 }, { 0x2a, 0x09 }, { 0x32, 0x0b }, { 0x15, 0x0c },   // Z X C V B Q
  { 0x1d, 0x0d }, { 0x24, 0x0e }, { 0x2d, 0x0f }, { 0x35, 0x10 }, { 0x2c, 0x11 }, { 0x16, 0x12 },   // W E R Y T 1
  { 0x1e, 0x13 }, { 0x26, 0x14 }, { 0x25, 0x15 }, { 0x36, 0x16 }, { 0x2e, 0x17 }, { 0x55, 0x18 },   // 2 3 4 6 5 =
  { 0x46, 0x19 }, { 0x3d, 0x1a }, { 0x4e, 0x1b }, { 0x3e, 0x1c }, { 0x45, 0x1d }, { 0x5b, 0x1e },   // 9 7 - 8 0 ]
  { 0x44, 0x1f }, { 0x3c, 0x20 }, { 0x54, 0x21 }, { 0x43, 0x22 }, { 0x4d, 0x23 }, { 0x5a, 0x24 },   // O U [ I P Return
  { 0x4b, 0x25 }, { 0x3b, 0x26 }, { 0x52, 0x27 }, { 0x42, 0x28 }, { 0x4c, 0x29 }, { 0x5d, 0x2a },   // L J ' K ; '\'
  { 0x41, 0x2b }, { 0x4a, 0x2c }, { 0x31, 0x2d }, { 0x3a, 0x2e }, { 0x49, 0x2f }, { 0x0d, 0x30 },   // , / N M . Tab
  { 0x29, 0x31 }, { 0x0e, 0x32 }, { 0x66, 0x33 }, { 0x76, 0x32 },                                   // Space ` Backspace Esc
  { 0x12, 0x38 }, { 0x59, 0x38 }, { 0x14, 0x37 }, { 0x11, 0x3a },                                   // Shift Shift Ctrl Alt
  // keypad
  { 0x70, 0x52 }, { 0x69, 0x53 }, { 0x72, 0x54 }, { 0x7a, 0x55 }, { 0x6b, 0x56 }, { 0x73, 0x57 },   // 0 1 2 3 4 5
  { 0x74, 0x58 }, { 0x6c, 0x59 }, { 0x75, 0x5b }, { 0x7d, 0x5c }, { 0x71, 0x41 }, { 0x7c, 0x43 },   // 6 7 8 9 . *
  { 0x79, 0x45 }, { 0x7b, 0x4e }, { 0x77, 0x47 },                                                   // + - Clear (NumLock)
};


static const KeyMap extendedKeys[] = {
  { 0x14, 0x37 }, { 0x1f, 0x37 }, { 0x27, 0x37 }, { 0x11, 0x3a },     // right Ctrl, Win, Win, right Alt
  { 0x75, 0x4d }, { 0x72, 0x48 }, { 0x6b, 0x46 }, { 0x74, 0x42 },     // up down left right
  { 0x4a, 0x4b }, { 0x5a, 0x4c },                                     // keypad / Enter
};


static int macKeyCode(VirtualKeyItem const & item, bool * down)
{
  uint8_t const * sc = item.scancode;
  if (sc[0] == 0)
    return -1;
  bool extended = false;
  int i = 0;
  if (sc[i] == 0xe0) {
    extended = true;
    ++i;
  }
  *down = true;
  if (sc[i] == 0xf0) {
    *down = false;
    ++i;
  }
  uint8_t code = sc[i];
  if (extended) {
    for (auto const & k : extendedKeys)
      if (k.scancode == code)
        return k.macCode;
  } else {
    for (auto const & k : normalKeys)
      if (k.scancode == code)
        return k.macCode;
  }
  return -1;
}


static void processKeyboard()
{
  auto keyboard = fabgl::PS2Controller::keyboard();
  if (!keyboard || !keyboard->isKeyboardAvailable())
    return;
  VirtualKeyItem item;
  while (keyboard->getNextVirtualKey(&item, 0)) {
    if (item.vk == fabgl::VK_F12) {
      if (!item.down)
        menuRequest = true;
      continue;
    }
#if !FABGL_HAS_VGA
    if (item.vk == fabgl::VK_F11) {
      if (!item.down)
        toggleDisplayMode();
      continue;
    }
#endif
    if (item.vk == fabgl::VK_CAPSLOCK) {
      // Macintosh Caps Lock is a locking key: down while locked
      if (item.down) {
        capsLock = !capsLock;
        machine->keyEvent(0x39, capsLock);
      }
      continue;
    }
    bool down;
    int code = macKeyCode(item, &down);
    if (code >= 0)
      machine->keyEvent(code, down);
  }
}


static void processMouse()
{
  auto mouse = fabgl::PS2Controller::mouse();
  if (!mouse || !mouse->isMouseAvailable())
    return;
  MouseDelta delta;
  while (mouse->deltaAvailable() && mouse->getNextDelta(&delta, 0)) {
    if (delta.deltaX || delta.deltaY)
      machine->mouseMove(delta.deltaX, -delta.deltaY);
    machine->mouseButton(delta.buttons.left || delta.buttons.right);
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// files


// lets the user select a file of the SD card. Returns false on cancel
static bool selectFile(char const * title, char * path)
{
  char dir[MAXPATH];
  char filename[MAXPATH];
  strcpy(dir, SD_MOUNT_PATH);
  filename[0] = 0;
  if (path[0]) {
    strcpy(dir, path);
    auto s = strrchr(dir, '/');
    if (s) {
      strcpy(filename, s + 1);
      *s = 0;
    }
  }
  if (ibox.fileSelector(title, "Filename", dir, sizeof(dir) - 1, filename, sizeof(filename) - 1) == InputResult::Enter && filename[0]) {
    strlcpy(path, dir, MAXPATH);
    strlcat(path, "/", MAXPATH);
    strlcat(path, filename, MAXPATH);
    return true;
  }
  return false;
}


static void beginUI(int width, int height, int colors)
{
#if FABGL_HAS_VGA
  ibox.begin(VGA_640x480_60Hz, width, height, colors);
  if (colors == 16)
    theme.setupPalette(static_cast<fabgl::VGA16Controller *>(ibox.getDisplayController()));
  else
    theme.setupPalette(static_cast<fabgl::VGA4Controller *>(ibox.getDisplayController()));
#else
  // the TFT controller is shared by the UI and the Macintosh screen (480x320, 16 colors)
  ibox.begin(&tft);
  theme.setupPalette(&tft);
#endif
  ibox.setBackgroundColor(theme.ink(fabgl::uiThemeInk::Desktop));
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


// true when an image (ROM, disk) is a URL not downloaded yet, or downloaded partially
static bool needsDownload(fabgl::MachineConfItem * conf, char const * value)
{
  auto state = conf->conf()->imageInfo(value).state;
  return state == fabgl::MachineImageState::Download || state == fabgl::MachineImageState::Resume;
}


// downloads an image (ROM, disk) given as URL to the SD card, unless it is already there (fabgl::Downloader:
// "<name>.part" renamed when complete, resumed after a failure, an abort or a reset). Returns false on failure
static bool getImage(fabgl::MachineConfItem * conf, char const * value, bool * downloaded)
{
  if (!needsDownload(conf, value))
    return true;
  auto info = conf->conf()->imageInfo(value);
  if (!wifi.check(&ibox))
    return false;
  char path[MAXPATH];
  conf->conf()->fullPath(info.name, path, MAXPATH);
  fabgl::Downloader downloader;
  if (downloader.download(&ibox, value, path) != fabgl::DownloadResult::OK)   // shows the error
    return false;
  *downloaded = true;
  return true;
}


// the launcher: select a machine configuration, edit them, browse files, configure WiFi. Downloads the images given
// as URLs (then restarts: the WiFi memory goes back to the heap). Sets romFile, diskFile and RAMSize
static void selectMachine()
{
  static char const * DriveTag[mac::DRIVES] = { "fd0", "fd1" };

  fabgl::MachineConf mconf(MachineConfFields, MachineConfFieldsCount, SD_MOUNT_PATH, MACHINE_CONF_FILENAME, DefaultConfFile);
  fabgl::MachineLauncher launcher(&ibox, &theme, &mconf, "Macintosh Emulator", "www.fabgl.com - Fabrizio Di Vittorio");
  launcher.setListWidth(250);
  launcher.setHints("Enter run  F2 edit  Ins new  Del remove  F3 files  F4 WiFi");
  launcher.setDiskImageFormats(DiskImageFormats, DiskImageFormatsCount, "Blank.dsk");
  launcher.onLoadItem     = describeMachine;
  launcher.onEditorChange = editorChange;
  launcher.addCommand("WiFi", fabgl::VirtualKey::VK_F4, "F4", [&]() {
    // only to save the credentials: the network is used when an image must be downloaded
    wifi.configure(&ibox);
    wifi.disconnect();
    setWiFiStatus(&launcher);
  });
  setWiFiStatus(&launcher);

  fabgl::MachineConfItem * conf;
  int selected = preferences.getInt("dconf", 0);
  while (true) {
    conf = launcher.run(selected);
    selected = launcher.selectedIndex();
    preferences.putInt("dconf", selected);

    // ROM and disks given as URLs
    bool download = needsDownload(conf, conf->get("rom"));
    for (int i = 0; i < mac::DRIVES; ++i)
      download = download || needsDownload(conf, conf->get(DriveTag[i]));
    if (!download)
      break;
#if FABGL_HAS_VGA
    // the 16 color frame buffer (96 KB) leaves too little internal RAM for WiFi + TLS (handshake failed with
    // 42 KB free): 4 colors while downloading (same video mode, like the F12 menu). ESP32-S3: TLS and WiFi in PSRAM
    ibox.end();
    beginUI(UI_WIDTH, UI_HEIGHT, MENU_COLORS);
#endif
    bool downloaded = false;
    bool ok = getImage(conf, conf->get("rom"), &downloaded);
    for (int i = 0; i < mac::DRIVES && ok; ++i)
      ok = getImage(conf, conf->get(DriveTag[i]), &downloaded);
    if (ok && downloaded) {
      ibox.setAutoOK(2);
      ibox.message("", "Images downloaded. Restarting...");
      esp_restart();
    }
    wifi.disconnect();
    if (ok)
      break;
    // back to the launcher, without the countdown
#if FABGL_HAS_VGA
    ibox.end();
    beginUI(UI_WIDTH, UI_HEIGHT, UI_COLORS);
#endif
    launcher.setAutoRun(0);
  }

  findROM(conf, romFile);
  for (int i = 0; i < mac::DRIVES; ++i)
    imagePath(conf, conf->get(DriveTag[i]), diskFile[i]);
  RAMSize = machineRAMKB(conf) * 1024;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// emulator menu (F12)


#if FABGL_HAS_VGA
static void releaseInternalMemory();
static void restoreInternalMemory();
#endif


static void emulatorMenu()
{
  playSound(false);
#if FABGL_HAS_VGA
  graphicsAdapter.enableVideo(false);
  releaseInternalMemory();
#else
  macView.disable();
#endif
  beginUI(MENU_WIDTH, MENU_HEIGHT, MENU_COLORS);

  char items[4 * MAXPATH];
  snprintf(items, sizeof(items), "Continue;Insert Disk (Internal);Insert Disk (External);Eject Disk (Internal);Eject Disk (External);"
                                 "Interrupt Switch;Restart Macintosh;Restart Emulator"
#if !FABGL_HAS_VGA
                                 ";Display: %s (F11)", macView.mode() == fabgl::MonoFrameViewMode::Fit ? "1:1, follow the pointer" : "fit to screen"
#endif
                                 );
  int s = ibox.menu("", "Macintosh Emulator", items);
  switch (s) {
    case 1:
    case 2:
    {
      int drive = s - 1;
      if (machine->diskInserted(drive)) {
        // replacing a mounted disk would make the Macintosh write its volume data (cached blocks, directory) into
        // the new image and damage it: the Macintosh must eject it first
        ibox.message("Insert Disk", "The drive is in use: eject the disk from the Macintosh first (drag it to the Trash)");
        break;
      }
      char path[MAXPATH];
      strcpy(path, diskFile[drive]);
      if (selectFile("Insert Disk", path)) {
        if (machine->insertDisk(drive, path))
          strcpy(diskFile[drive], path);
        else if (mac::Machine::diskImageSize(path) > 0 && !machine->isPlus())
          ibox.message("Error", "Not a 400K disk: needs a 512Ke/Plus");
        else
          ibox.message("Error", "Unable to open the disk image (supported: raw images, Disk Copy 4.2)");
      }
      break;
    }
    case 3:
    case 4:
      machine->ejectDisk(s - 3);
      diskFile[s - 3][0] = 0;
      break;
    case 5:
      machine->interruptSwitch(true);
      break;
    case 6:
      machine->reset();
      break;
    case 7:
      esp_restart();
      break;
#if !FABGL_HAS_VGA
    case 8:
      toggleDisplayMode();
      break;
#endif
    default:
      break;
  }
  ibox.end();
  fabgl::PS2Controller::keyboard()->enableVirtualKeys(true, true);
#if FABGL_HAS_VGA
  restoreInternalMemory();
  graphicsAdapter.setEmulation(GraphicsAdapter::Emulation::Mac_512x342);
  graphicsAdapter.setVideoBuffer(frameCopy);
  graphicsAdapter.enableVideo(true);
#else
  macView.enable();
#endif
  playSound(true);

  // release the interrupt switch after a few frames
  if (s == 5) {
    for (int i = 0; i < 3; ++i)
      machine->runFrame();
    machine->interruptSwitch(false);
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// parameter RAM and clock, saved on the SD card


static void loadPRAM()
{
  auto f = fopen(PRAM_FILE, "rb");
  if (f) {
    uint32_t clock = 0;
    if (fread(machine->PRAM(), 1, 256, f) == 256 && fread(&clock, 1, 4, f) == 4) {
      // the ESP32 has no battery backed clock: continue from the last saved time if the system time is not set
      uint32_t now = (uint32_t) time(nullptr) + MAC_EPOCH_OFFSET;
      machine->setClock(now > clock ? now : clock);
    }
    fclose(f);
  }
  machine->PRAMChanged();
}


static void savePRAM()
{
  auto f = fopen(PRAM_FILE, "wb");
  if (f) {
    uint32_t clock = machine->clock();
    fwrite(machine->PRAM(), 1, 256, f);
    fwrite(&clock, 1, 4, f);
    fclose(f);
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// setup and emulation


// copies the ROM into internal RAM (one 64 KB page at a time) when there is room, otherwise into PSRAM.
// buffersPending: the disk buffers have not been allocated yet, they must still fit in internal RAM
static uint8_t * allocROMPage(uint8_t * PSRAMArea, bool buffersPending)
{
  constexpr uint32_t caps = MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL;
  int needed = INTERNAL_RESERVE + (buffersPending ? DISK_BUFFERS_SIZE : 0);
  if (heap_caps_get_free_size(caps) >= 65536 + needed) {
    auto p = (uint8_t *) heap_caps_malloc(65536, caps);
    if (p) {
      if (!buffersPending || heap_caps_get_largest_free_block(caps) >= 2 * mac::TRACKBUFSIZE)
        return p;
      heap_caps_free(p);
    }
  }
  return PSRAMArea;
}


// disk buffers (the SD card reads tracks into them): internal RAM, otherwise PSRAM after the ROM
static uint8_t * diskBuffersPSRAM;

static void * allocDiskBuffer(void * context, size_t size)
{
  auto p = heap_caps_malloc(size, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  if (!p) {
    p = diskBuffersPSRAM;
    diskBuffersPSRAM += (size + 3) & ~3;
  }
  return p;
}


static uint8_t * romPSRAMArea;           // PSRAM area of the ROM pages (used when they are not in internal RAM)
static uint8_t * romPage[2];             // current ROM pages (internal RAM or romPSRAMArea)
static int       romSize;


static bool loadROM(uint8_t * PSRAMArea)
{
  auto f = fopen(romFile, "rb");
  if (!f)
    return false;
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  romSize = size >= 131072 ? 131072 : 65536;
  romPSRAMArea = PSRAMArea;
  for (int i = 0; i < romSize / 65536; ++i) {
    romPage[i] = allocROMPage(PSRAMArea + i * 65536, true);
    fread(romPage[i], 1, 65536, f);
  }
  fclose(f);
  machine->setROM(romPage[0], romPage[1], romSize);
  printf("ROM: %d KB, page 0 %s, page 1 %s\n", romSize / 1024,
         esp_ptr_internal(romPage[0]) ? "internal" : "PSRAM", romPage[1] ? (esp_ptr_internal(romPage[1]) ? "internal" : "PSRAM") : "-");
  return true;
}


#if FABGL_HAS_VGA

// the menu needs a 48 KB frame buffer plus the 40 KB the display driver keeps free in the largest block: while it is
// open the ROM pages go to PSRAM and the frame copy is released (the Macintosh screen is not shown)
static void releaseInternalMemory()
{
  for (int i = 0; i < romSize / 65536; ++i) {
    if (esp_ptr_internal(romPage[i])) {
      memcpy(romPSRAMArea + i * 65536, romPage[i], 65536);
      heap_caps_free(romPage[i]);
      romPage[i] = romPSRAMArea + i * 65536;
    }
  }
  machine->relocateROM(romPage[0], romPage[1]);
  heap_caps_free(frameCopy);
  frameCopy = nullptr;
}


static void restoreInternalMemory()
{
  frameCopy = (uint8_t *) heap_caps_malloc(64 * mac::VISIBLE_LINES, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  memcpy(frameCopy, machine->frameBuffer(), 64 * mac::VISIBLE_LINES);
  for (int i = 0; i < romSize / 65536; ++i) {
    auto page = allocROMPage(romPage[i], false);
    if (page != romPage[i]) {
      memcpy(page, romPage[i], 65536);
      romPage[i] = page;
    }
  }
  machine->relocateROM(romPage[0], romPage[1]);
}

#endif  // FABGL_HAS_VGA


static void emulationTask(void * arg)
{
#if FABGL_HAS_VGA
  // core 0 works reliably only with the lower 2 MB of PSRAM, without the compiler workaround (see PCEmulator)
  auto PSRAM = (uint8_t *) SOC_EXTRAM_DATA_LOW;
#else
  // ESP32-S3: PSRAM in the heap. RAM, then ROM (128 KB) and disk buffers when they don't fit in internal RAM
  auto PSRAM = (uint8_t *) heap_caps_malloc(RAMSize + 131072 + DISK_BUFFERS_SIZE + 64, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!PSRAM) {
    printf("Not enough PSRAM\n");
    vTaskDelete(nullptr);
  }
#endif

  machine = new mac::Machine;
  machine->setRAM(PSRAM, RAMSize);
  memset(PSRAM, 0, RAMSize);

  // PSRAM after the RAM (the upper 2 MB with a 2 MB machine): ROM (128 KB) and disk buffers (55 KB), when they
  // don't fit in internal RAM
#if FABGL_HAS_VGA
  uint8_t * extra = RAMSize >= 2048 * 1024 ? PSRAM + 2048 * 1024 : PSRAM + RAMSize;
#else
  uint8_t * extra = PSRAM + RAMSize;
#endif

  // ROM in internal RAM if possible (first: it needs 64 KB blocks)
  loadROM(extra);

  // disk buffers, allocated by reset()
  diskBuffersPSRAM = extra + 131072;
  machine->setAllocator(nullptr, allocDiskBuffer);

  machine->setSoundCallback(nullptr, soundCallback);

  loadPRAM();
  machine->reset();

  for (int i = 0; i < mac::DRIVES; ++i)
    if (diskFile[i][0] && !machine->insertDisk(i, diskFile[i]))
      diskFile[i][0] = 0;

  printf("Macintosh %s, RAM %d KB. Free internal RAM %d bytes (largest block %d)\n", machine->isPlus() ? "Plus" : "128K/512K",
         machine->RAMSize() / 1024, heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL), heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));

#if FABGL_HAS_VGA
  graphicsAdapter.setEmulation(GraphicsAdapter::Emulation::Mac_512x342);
  graphicsAdapter.setVideoBuffer(frameCopy);
  graphicsAdapter.enableVideo(true);
#else
  macView.enable();
#endif

  if (soundGenerator) {
    soundGenerator->attach(&soundGen);
    soundGen.enable(true);
    soundGenerator->play(true);
  }


  constexpr int64_t FRAME_US = 1000000LL * mac::CYCLES_PER_FRAME / mac::CPU_CLOCK;   // 16626 us
  int64_t frameTime  = esp_timer_get_time();
  int64_t statTime   = frameTime;
  int     frames     = 0;
  int64_t lastPRAMCheck = frameTime;

  while (true) {
    processKeyboard();
    processMouse();

    machine->runFrame();
#if FABGL_HAS_VGA
    memcpy(frameCopy, machine->frameBuffer(), 64 * mac::VISIBLE_LINES);
#else
    presentFrame();
#endif
    ++frames;

    // real time: wait when faster than a real Macintosh, don't accumulate the delay when slower
    frameTime += FRAME_US;
    int64_t now = esp_timer_get_time();
    if (frameTime > now) {
      int64_t wait = frameTime - now;
      if (wait >= 2000)
        vTaskDelay(pdMS_TO_TICKS(wait / 1000));
    } else if (now - frameTime > 100000)
      frameTime = now;

    if (now - statTime >= 5000000) {
      printf("speed: %d%% of a real Macintosh\n", (int) (frames * FRAME_US * 100 / (now - statTime)));
      statTime = now;
      frames   = 0;
    }

    if (now - lastPRAMCheck >= 2000000) {
      lastPRAMCheck = now;
      if (machine->PRAMChanged())
        savePRAM();
    }

    if (menuRequest) {
      menuRequest = false;
      emulatorMenu();
      frameTime = esp_timer_get_time();
    }
  }
}


extern "C" void app_main()
{
  preferences.begin("MacEmulator", false);

  fabgl::PS2Controller::begin(fabgl::PS2Preset::KeyboardPort0_MousePort1, fabgl::KbdMode::CreateVirtualKeysQueue);

#if !FABGL_HAS_VGA
  // frame buffer in PSRAM: the emulator needs the internal RAM (Bluetooth, disk buffers, menus)
  tft.setFrameBufferCaps(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  fabgl::beginDisplay16(&tft, nullptr);   // the whole panel: 480x320 (FNK0104) or 800x480 (FNK0115, Mac screen 1:1)
  macView.begin(&tft, 512, mac::VISIBLE_LINES, true, (fabgl::MonoFrameViewMode) preferences.getInt("display", (int) fabgl::MonoFrameViewMode::Fit));
#endif

  beginUI(UI_WIDTH, UI_HEIGHT, UI_COLORS);
  theme.apply(&ibox);

  // PSRAM is mapped into the address space (CONFIG_SPIRAM_USE_MEMMAP=y) and accessed directly
  if (!esp_psram_is_initialized())
    ibox.message("Error!", "This app requires a board with PSRAM!", nullptr, nullptr);

  if (!FileBrowser::mountSDCard(false, SD_MOUNT_PATH, 8))
    ibox.message("Error!", "This app requires a SD-CARD!", nullptr, nullptr);

  selectMachine();

  ibox.end();

  fabgl::PS2Controller::keyboard()->enableVirtualKeys(true, true);

#if FABGL_HAS_VGA
  frameCopy = (uint8_t *) heap_caps_malloc(64 * mac::VISIBLE_LINES, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  memset(frameCopy, 0, 64 * mac::VISIBLE_LINES);
#endif

  // DAC on ESP32, the ES8311 codec of the board on ESP32-S3 (SoundI2SConfig)
  soundGenerator = new SoundGenerator(mac::CPU_CLOCK / mac::CYCLES_PER_LINE);   // 22254 Hz

#if FABGL_HAS_VGA
  // the emulation runs on the core without the VGA interrupt
  xTaskCreatePinnedToCore(emulationTask, "mac", 8192, nullptr, 5, nullptr, fabgl::CoreUsage::quietCore());
#else
  // TFT: the screen conversion (macView task) runs with the TFT updates (core 0), the emulation alone on core 1
  xTaskCreatePinnedToCore(emulationTask, "mac", 8192, nullptr, 5, nullptr, fabgl::CoreUsage::quietCore() ^ 1);
#endif
  vTaskDelete(nullptr);
}
