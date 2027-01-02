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
  Apple II emulator: Apple II Plus, Apple IIe, Apple IIe Enhanced, with the 80 column and memory expansion cards of the
  auxiliary slot and two Disk II drives.

  Requirements:
    - PS/2 keyboard (ESP32) or Bluetooth LE keyboard (ESP32-S3), optional mouse
    - optional: PSRAM (RAM of the auxiliary card: without PSRAM up to 64 KB + 80 columns)
    - optional: a SD card with disk images (.dsk, .do, .po, .2mg, .nib, .woz), ROM images and "a2confs.txt", the machine
      configurations (created with some predefined machines, see mconf.h). ROM and disk images given as URLs in the
      configuration are downloaded to the SD card when the machine is started

  Some free programs are included in the firmware (programs.h), and a free ROM for the Apple IIe Enhanced (roms.h).

  Keys:
    F12              emulator menu: disks, monitor, joystick, reset...
    F11              next monitor type
    SHIFT + F11      look of the screen: clean, scan lines, vintage (scan lines and frame of the monitor)
    CTRL + F12       Control-Reset (with left ALT: Open-Apple-Control-Reset, restarts from the disk)
    left ALT         Open Apple (button 0 of the joystick)
    right ALT        Solid Apple (button 1 of the joystick)
    Caps Lock        locked at start, like the Apple II programs expect
    numeric keypad   joystick (or cursor keys, or mouse: see the menu)

  ESP32: the VGA picture (640x480, 192 lines doubled) is drawn by fabgl::GraphicsAdapter from the video signal of the
  emulated machine; the emulation runs on core 0, the video interrupt on core 1.
  ESP32-S3: the picture is shown on the TFT panel (fabgl::ScanlineView), Bluetooth LE keyboard, mouse and gamepad, sound
  through the codec or amplifier of the board.
*/


#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"

#include <string.h>
#include <stdio.h>
#include <sys/stat.h>

#include "fabgl.h"
#include "devdrivers/gamecontroller.h"
#include "emudevs/graphicsadapter.h"
#include "network/downloader.h"

#include "machine.h"
#include "mconf.h"
#include "roms.h"
#include "programs.h"


using fabgl::InputBox;
using fabgl::InputResult;
using fabgl::FileBrowser;
using fabgl::GraphicsAdapter;
using fabgl::SoundGenerator;
using fabgl::VirtualKeyItem;
using fabgl::MouseDelta;
using fabgl::Preferences;


#define UI_WIDTH        512
#define UI_HEIGHT       384
#define UI_COLORS       16
#define MENU_COLORS     4

#define INTERNAL_CAPS   (MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL)

// free internal RAM to keep after the allocation of the machine: the menu (F12) needs a 48 KB frame buffer, plus the 40 KB
// the display driver keeps free in the largest block, plus the sound, the tasks and the buffers of the video drivers. With
// PSRAM the last 32 KB of the main RAM go there: in internal RAM the menu would have less than 384 lines
#if FABGL_HAS_VGA
#define INTERNAL_RESERVE 162000
#define INTERNAL_BLOCK    92000
#else
// TFT: the buffers of the view (allocated later, when the video starts), the connection of the Bluetooth keyboard, the menu
#define INTERNAL_RESERVE (60000 + fabgl::ScanlineView::INTERNAL_RAM_NEEDED)
#define INTERNAL_BLOCK    20000
#endif


Preferences      preferences;
InputBox         ibox;
a2::Machine *    machine;
GraphicsAdapter  graphicsAdapter;
#if !FABGL_HAS_VGA
fabgl::TFT16Controller tft;
#endif
SoundGenerator * soundGenerator;
fabgl::uiDarkTheme theme(fabgl::uiThemeAccent::Orange);

// WiFi credentials, shared by the FabGL apps (moved from the app preferences of the old versions), used to download ROM and disk images
static fabgl::WiFiManager wifi(&preferences);

static a2::Config    config;
static char          romFile[MAXPATH];                              // empty = included ROM
static char          diskFile[fabgl::DiskII::DRIVES][MAXPATH];      // "@n" = included program n
static bool          SDCardMounted = false;
static volatile bool menuRequest   = false;



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// settings (NVS)


enum class JoystickMode { None, Keypad, Cursor, Mouse, COUNT };

static char const * const JoystickNames[] = { "none (gamepad only)", "numeric keypad", "cursor keys", "mouse" };
static char const * const MonitorNames[]  = { "color, NTSC composite", "color, RGB (sharp)", "monochrome, white", "monochrome, green", "monochrome, amber" };
constexpr int MONITORS = sizeof(MonitorNames) / sizeof(MonitorNames[0]);
static char const * const ScreenNames[]   = { "clean", "scan lines", "vintage monitor" };
constexpr int SCREENS  = sizeof(ScreenNames) / sizeof(ScreenNames[0]);

static JoystickMode joystickMode = JoystickMode::Keypad;
static bool         fastDisk     = true;     // no real time while a drive is spinning
static bool         confMonitor  = false;    // monitor and screen chosen by the machine configuration: changes made
static bool         confScreen   = false;    // while it runs are not remembered


static void loadSettings()
{
  int joy = preferences.getInt("joy", (int) JoystickMode::Keypad);
  joystickMode = joy >= 0 && joy < (int) JoystickMode::COUNT ? (JoystickMode) joy : JoystickMode::Keypad;
  fastDisk     = preferences.getBool("fastdisk", true);
  int monitor  = preferences.getInt("monitor", 0);
  graphicsAdapter.setAppleIIMonitor((GraphicsAdapter::AppleIIMonitor) (monitor >= 0 && monitor < MONITORS ? monitor : 0));
  int screen   = preferences.getInt("screen", 0);
  graphicsAdapter.setAppleIIScreen((GraphicsAdapter::AppleIIScreen) (screen >= 0 && screen < SCREENS ? screen : 0));
}


static void nextMonitor()
{
  int monitor = ((int) graphicsAdapter.AppleIIMonitorType() + 1) % MONITORS;
  graphicsAdapter.setAppleIIMonitor((GraphicsAdapter::AppleIIMonitor) monitor);
  if (!confMonitor)
    preferences.putInt("monitor", monitor);
}


static void nextScreen()
{
  int screen = ((int) graphicsAdapter.AppleIIScreenType() + 1) % SCREENS;
  graphicsAdapter.setAppleIIScreen((GraphicsAdapter::AppleIIScreen) screen);
  if (!confScreen)
    preferences.putInt("screen", screen);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// sound: each frame gives about 532 samples at 31890 Hz, played through a ring buffer. The emulation is paced by it


class SpeakerSound : public fabgl::WaveformGenerator {
public:
  static constexpr int RINGSIZE = 4096;    // power of two

  SpeakerSound() : m_head(0), m_tail(0), m_last(0) { }

  void setFrequency(int value) { }

  // called by the sound interrupt (or the I2S task)
  int getSample16() {
    if (m_tail != m_head) {
      m_last = m_ring[m_tail];
      m_tail = (m_tail + 1) & (RINGSIZE - 1);
    } else if (m_last) {
      // underrun: move slowly to zero (no clicks)
      m_last += m_last > 0 ? -64 : 64;
      if (m_last > -64 && m_last < 64)
        m_last = 0;
    }
    return m_last * volume() / 127;
  }

  int getSample() {
    return getSample16() >> 8;
  }

  void push(int16_t const * samples, int count) {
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
  int16_t      m_ring[RINGSIZE];
  volatile int m_head;
  volatile int m_tail;
  int          m_last;
};


static SpeakerSound speaker;


static void playSound(bool value)
{
  if (soundGenerator)
    soundGenerator->play(value);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// keyboard and joystick


// keys of the emulated joystick
enum { JKEY_LEFT = 1, JKEY_RIGHT = 2, JKEY_UP = 4, JKEY_DOWN = 8, JKEY_BUTTON0 = 16, JKEY_BUTTON1 = 32 };

static uint8_t joyKeys      = 0;       // JKEY_xxx pressed
static bool    openApple    = false;
static bool    solidApple   = false;
static bool    capsLock     = true;
static int     lastKeyDown  = 0;       // virtual key held down (the "any key down" flag of the Apple IIe)
static int     ignoredKey   = 0;       // key still held from the launcher or the menu (Enter, Esc): its repetitions are not for the Apple II
static int     mouseX       = 128 << 4;
static int     mouseY       = 128 << 4;
static uint8_t mouseButtons = 0;


// numeric keypad, whatever the state of Num Lock is: scancode (set 2, without the 0xe0 prefix) -> joystick
static uint8_t keypadJoystick(VirtualKeyItem const & item)
{
  uint8_t const * sc = item.scancode;
  switch (sc[0] == 0xf0 ? sc[1] : sc[0]) {
    case 0x6b: return JKEY_LEFT;                  // 4
    case 0x74: return JKEY_RIGHT;                 // 6
    case 0x75: return JKEY_UP;                    // 8
    case 0x72:                                    // 2
    case 0x73: return JKEY_DOWN;                  // 5
    case 0x6c: return JKEY_LEFT | JKEY_UP;        // 7
    case 0x7d: return JKEY_RIGHT | JKEY_UP;       // 9
    case 0x69: return JKEY_LEFT | JKEY_DOWN;      // 1
    case 0x7a: return JKEY_RIGHT | JKEY_DOWN;     // 3
    case 0x70: return JKEY_BUTTON0;               // 0
    case 0x71: return JKEY_BUTTON1;               // .
    default:   return 0;
  }
}


static uint8_t cursorJoystick(fabgl::VirtualKey vk)
{
  switch (vk) {
    case fabgl::VK_LEFT:  return JKEY_LEFT;
    case fabgl::VK_RIGHT: return JKEY_RIGHT;
    case fabgl::VK_UP:    return JKEY_UP;
    case fabgl::VK_DOWN:  return JKEY_DOWN;
    default:              return 0;
  }
}


// Apple II code of a key, -1 = none
static int appleKey(VirtualKeyItem const & item)
{
  switch (item.vk) {
    case fabgl::VK_LEFT:      return 8;
    case fabgl::VK_RIGHT:     return 21;
    case fabgl::VK_UP:        return 11;
    case fabgl::VK_DOWN:      return 10;
    case fabgl::VK_ESCAPE:    return 27;
    case fabgl::VK_TAB:       return 9;
    case fabgl::VK_RETURN:
    case fabgl::VK_KP_ENTER:  return 13;
    case fabgl::VK_BACKSPACE: return 8;      // the left arrow, which deletes in BASIC. DELETE = the key of the Apple IIe
    case fabgl::VK_DELETE:    return 127;
    default:                  break;
  }
  int c = item.ASCII;
  if (c == 0 || c > 126)
    return item.CTRL && item.vk == fabgl::VK_SPACE ? ' ' : -1;
  if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
    if (item.CTRL)
      return c & 0x1f;
    // Caps Lock of the emulated keyboard. The Apple II Plus has only uppercase letters
    c |= 0x20;
    if (capsLock || item.SHIFT || config.model == a2::Model::AppleIIPlus)
      c &= ~0x20;
  }
  return c;
}


static void processKeyboard()
{
  auto keyboard = fabgl::PS2Controller::keyboard();
  if (!keyboard || !keyboard->isKeyboardAvailable())
    return;
  VirtualKeyItem item;
  while (keyboard->getNextVirtualKey(&item, 0)) {
    if (item.vk == ignoredKey) {
      if (!item.down)
        ignoredKey = 0;
      continue;
    }
    switch (item.vk) {
      case fabgl::VK_F12:
        if (item.CTRL) {
          // Control-Reset. Open Apple held: restart from the disk (the ROM looks at the button 0)
          if (item.down)
            machine->reset(false);
        } else if (!item.down)
          menuRequest = true;
        continue;
      case fabgl::VK_F11:
        if (item.down) {
          if (item.SHIFT)
            nextScreen();
          else
            nextMonitor();
        }
        continue;
      case fabgl::VK_LALT:
        openApple = item.down;
        continue;
      case fabgl::VK_RALT:
        solidApple = item.down;
        continue;
      case fabgl::VK_CAPSLOCK:
        if (item.down)
          capsLock = !capsLock;
        continue;
      default:
        break;
    }
    uint8_t joy = 0;
    if (joystickMode == JoystickMode::Keypad)
      joy = keypadJoystick(item);
    else if (joystickMode == JoystickMode::Cursor)
      joy = cursorJoystick(item.vk);
    if (joy) {
      if (item.down)
        joyKeys |= joy;
      else
        joyKeys &= ~joy;
      continue;
    }
    if (item.down) {
      int code = appleKey(item);
      if (code >= 0) {
        // the repetition of a key doesn't fill the queue: a program slower than the keyboard would go on after the release
        if (item.vk != lastKeyDown || !machine->keyPending())
          machine->key(code);
        lastKeyDown = item.vk;
        machine->setKeyDown(true);
      }
    } else if (item.vk == lastKeyDown) {
      lastKeyDown = 0;
      machine->setKeyDown(false);
    }
  }
}


static void processMouse()
{
  auto mouse = fabgl::PS2Controller::mouse();
  if (!mouse || !mouse->isMouseAvailable())
    return;
  MouseDelta delta;
  while (mouse->deltaAvailable() && mouse->getNextDelta(&delta, 0)) {
    // the range of the paddles is about 500 counts of the mouse
    mouseX = fabgl::iclamp(mouseX + delta.deltaX * 8, 0, 255 << 4);
    mouseY = fabgl::iclamp(mouseY - delta.deltaY * 8, 0, 255 << 4);
    mouseButtons = delta.buttons.left | (delta.buttons.right << 1);
  }
}


// joystick (or paddles) and buttons from keys, mouse and gamepad
static void updateJoystick()
{
  int  x  = 128;
  int  y  = 128;
  bool b0 = openApple;
  bool b1 = solidApple;

  if (joyKeys & JKEY_LEFT)
    x = 0;
  if (joyKeys & JKEY_RIGHT)
    x = 255;
  if (joyKeys & JKEY_UP)
    y = 0;
  if (joyKeys & JKEY_DOWN)
    y = 255;
  b0 = b0 || (joyKeys & JKEY_BUTTON0);
  b1 = b1 || (joyKeys & JKEY_BUTTON1);

  if (joystickMode == JoystickMode::Mouse) {
    x  = mouseX >> 4;
    y  = mouseY >> 4;
    b0 = b0 || (mouseButtons & 1);
    b1 = b1 || (mouseButtons & 2);
  }

#if CONFIG_FABGL_BLUETOOTH_INPUT
  static fabgl::GameControllerBLE * gamepad = new fabgl::GameControllerBLE;
  gamepad->update();
  auto const & state = gamepad->state();
  if (state.connected) {
    if (state.x < -2000 || state.x > 2000)
      x = fabgl::iclamp(128 + state.x / 240, 0, 255);
    if (state.y < -2000 || state.y > 2000)
      y = fabgl::iclamp(128 + state.y / 240, 0, 255);
    if (state.dpad & fabgl::GamepadLeft)
      x = 0;
    if (state.dpad & fabgl::GamepadRight)
      x = 255;
    if (state.dpad & fabgl::GamepadUp)
      y = 0;
    if (state.dpad & fabgl::GamepadDown)
      y = 255;
    b0 = b0 || gamepad->isButtonA();
    b1 = b1 || gamepad->isButtonB();
  }
#endif

  machine->setPaddle(0, x);
  machine->setPaddle(1, y);
  machine->setButton(0, b0);
  machine->setButton(1, b1);
}


static void releaseKeys()
{
  joyKeys      = 0;
  mouseButtons = 0;
  lastKeyDown  = 0;
  openApple    = false;
  solidApple   = false;
  ignoredKey   = 0;
  auto keyboard = fabgl::PS2Controller::keyboard();
  if (keyboard && keyboard->isKeyboardAvailable()) {
    keyboard->emptyVirtualKeyQueue();
    for (auto vk : { fabgl::VK_RETURN, fabgl::VK_KP_ENTER, fabgl::VK_ESCAPE })
      if (keyboard->isVKDown(vk))
        ignoredKey = vk;
  }
  machine->setKeyDown(false);
  updateJoystick();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// video


static void enableAppleVideo()
{
#if !FABGL_HAS_VGA
  graphicsAdapter.setDisplay(&tft);
#endif
  graphicsAdapter.setAppleIIVideo(machine->videoLines(), machine->videoFlags());
  graphicsAdapter.setEmulation(GraphicsAdapter::Emulation::AppleII);
  graphicsAdapter.enableVideo(true);
}


static void beginUI(int colors)
{
#if FABGL_HAS_VGA
  ibox.begin(VGA_640x480_60Hz, UI_WIDTH, UI_HEIGHT, colors);
  if (colors == 16)
    theme.setupPalette(static_cast<fabgl::VGA16Controller *>(ibox.getDisplayController()));
  else
    theme.setupPalette(static_cast<fabgl::VGA4Controller *>(ibox.getDisplayController()));
#else
  // the panel shows the frame buffer of the controller again (not the Apple II screen)
  tft.setExternalFrame(nullptr);
  ibox.begin(&tft);
  theme.setupPalette(&tft);
#endif
  ibox.setBackgroundColor(theme.ink(fabgl::uiThemeInk::Desktop));
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// disks


// "@n" = included program n
static bool insertDisk(int drive, char const * path)
{
  bool r;
  if (path[0] == '@') {
    int index = atoi(path + 1);
    if (index < 0 || index >= a2::IncludedProgramsCount)
      return false;
    r = machine->disk().insert(drive, a2::IncludedPrograms[index].data, a2::IncludedPrograms[index].size);
  } else
    r = machine->disk().insert(drive, path);
  if (r)
    strlcpy(diskFile[drive], path, MAXPATH);
  else
    diskFile[drive][0] = 0;
  return r;
}


static void ejectDisk(int drive)
{
  machine->disk().eject(drive);
  diskFile[drive][0] = 0;
}


static void diskName(int drive, char * name, int size)
{
  auto path = diskFile[drive];
  if (!path[0])
    strlcpy(name, "empty", size);
  else if (path[0] == '@')
    snprintf(name, size, "%s (included)", a2::IncludedPrograms[atoi(path + 1)].title);
  else {
    auto s = strrchr(path, '/');
    snprintf(name, size, "%.40s%s", s ? s + 1 : path, machine->disk().writeProtected(drive) ? " (write protected)" : "");
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// launcher


// WiFi network shown by the launcher
static void setWiFiStatus(fabgl::MachineLauncher * launcher)
{
  char SSID[33];
  char status[48] = "WiFi: not configured";
  if (!SDCardMounted)
    strcpy(status, "SD card: none");
  else if (wifi.getSSID(SSID, sizeof(SSID)))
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


// the launcher: select an included program or a machine configuration, edit them, browse files, configure WiFi. Downloads
// the images given as URLs (then restarts: the WiFi memory goes back to the heap). Sets config, romFile and diskFile
static void selectMachine()
{
  static char const * DriveTag[fabgl::DiskII::DRIVES] = { "fd0", "fd1" };

  fabgl::MachineConf mconf(MachineConfFields, MachineConfFieldsCount, SD_MOUNT_PATH, MACHINE_CONF_FILENAME, DefaultConfFile);
  mconf.setBuiltIn(a2::IncludedConfs);
  fabgl::MachineLauncher launcher(&ibox, &theme, &mconf, "Apple II Emulator", "www.fabgl.com - Fabrizio Di Vittorio");
  launcher.setListWidth(250);
  launcher.setListTitle("Programs and Machines");
  launcher.setGroupTag("group");
  launcher.setHints("Enter run  F2 edit  Ins new  F5 clone  Del remove  F3 files  F4 WiFi");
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
    for (int i = 0; i < fabgl::DiskII::DRIVES; ++i)
      download = download || needsDownload(conf, conf->get(DriveTag[i]));
    if (!download)
      break;
#if FABGL_HAS_VGA
    // the 16 color frame buffer (96 KB) leaves too little internal RAM for WiFi + TLS: 4 colors while downloading (same
    // video mode). ESP32-S3: TLS and WiFi in PSRAM
    ibox.end();
    beginUI(MENU_COLORS);
#endif
    bool downloaded = false;
    bool ok = getImage(conf, conf->get("rom"), &downloaded);
    for (int i = 0; i < fabgl::DiskII::DRIVES && ok; ++i)
      ok = getImage(conf, conf->get(DriveTag[i]), &downloaded);
    if (ok && downloaded) {
      ibox.setAutoOK(2);
      ibox.message("", "Images downloaded. Restarting...");
      esp_restart();
    }
    wifi.disconnect();
    if (ok)
      break;
    // back to the launcher
#if FABGL_HAS_VGA
    ibox.end();
    beginUI(UI_COLORS);
#endif
  }

  config = machineConfig(conf);
  // monitor and look of the screen: given by the configuration, else the last ones used (loadSettings())
  if (int monitor = conf->choice("monitor"); monitor > 0) {
    graphicsAdapter.setAppleIIMonitor((GraphicsAdapter::AppleIIMonitor) (monitor - 1));
    confMonitor = true;
  }
  if (int screen = conf->choice("screen"); screen > 0) {
    graphicsAdapter.setAppleIIScreen((GraphicsAdapter::AppleIIScreen) (screen - 1));
    confScreen = true;
  }
  findROM(conf, romFile);
  for (int i = 0; i < fabgl::DiskII::DRIVES; ++i)
    imagePath(conf, conf->get(DriveTag[i]), diskFile[i]);
  if (auto prog = conf->get("prog"); prog && !conf->get("fd0"))
    snprintf(diskFile[0], MAXPATH, "@%d", a2::findProgram(prog));
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// emulator menu (F12)


// lets the user select a disk image of the SD card. Returns false on cancel
static bool selectFile(char const * title, char * path)
{
  char dir[MAXPATH] = "";
  char filename[MAXPATH] = "";
  preferences.getString("dir", dir, sizeof(dir));
  struct stat st;
  if (dir[0] == 0 || stat(dir, &st) != 0 || !S_ISDIR(st.st_mode))
    strcpy(dir, SD_MOUNT_PATH);
  if (ibox.fileSelector(title, "Filename", dir, sizeof(dir) - 1, filename, sizeof(filename) - 1) == InputResult::Enter && filename[0]) {
    preferences.putString("dir", dir);
    strlcpy(path, dir, MAXPATH);
    strlcat(path, "/", MAXPATH);
    strlcat(path, filename, MAXPATH);
    return true;
  }
  return false;
}


static bool selectDisk(int drive)
{
  if (!SDCardMounted) {
    ibox.message("Insert Disk", "No SD card");
    return false;
  }
  char path[MAXPATH];
  if (!selectFile(drive == 0 ? "Drive 1 (dsk, do, po, 2mg, nib, woz)" : "Drive 2 (dsk, do, po, 2mg, nib, woz)", path))
    return false;
  for (int i = 0; i < fabgl::DiskII::DRIVES; ++i)
    if (i != drive && strcasecmp(diskFile[i], path) == 0) {
      ibox.message("Insert Disk", "This disk is in the other drive");
      return false;
    }
  if (insertDisk(drive, path))
    return true;
  ibox.message("Error", "Not a 5.25\" disk image (supported: dsk, do, po, 2mg, nib, woz)");
  return false;
}


// Returns true when a program has been inserted
static bool selectIncluded()
{
  char items[1024] = "";
  for (int i = 0; i < a2::IncludedProgramsCount; ++i) {
    char item[96];
    snprintf(item, sizeof(item), "%s%s (%s, %d)", i ? ";" : "", a2::IncludedPrograms[i].title, a2::IncludedPrograms[i].author, a2::IncludedPrograms[i].year);
    strlcat(items, item, sizeof(items));
  }
  int s = ibox.menu("Included Programs", "The program goes into drive 1 and the computer restarts", items);
  if (s < 0)
    return false;
  char path[16];
  snprintf(path, sizeof(path), "@%d", s);
  return insertDisk(0, path);
}


static void swapDisks()
{
  char path[2][MAXPATH];
  for (int i = 0; i < 2; ++i)
    strcpy(path[i], diskFile[i]);
  for (int i = 0; i < 2; ++i)
    ejectDisk(i);
  for (int i = 0; i < 2; ++i)
    if (path[i ^ 1][0])
      insertDisk(i, path[i ^ 1]);
}


static void emulatorMenu()
{
  machine->disk().flush();
  playSound(false);
  graphicsAdapter.enableVideo(false);
  beginUI(MENU_COLORS);

  bool done = false;
  while (!done) {
    char disk[2][72];
    diskName(0, disk[0], sizeof(disk[0]));
    diskName(1, disk[1], sizeof(disk[1]));
    char items[640];
    snprintf(items, sizeof(items),
             "Continue;"
             "Drive 1: %s;"
             "Drive 2: %s;"
             "Eject Disk 1;"
             "Eject Disk 2;"
             "Swap Disks;"
             "Included Programs;"
             "Monitor: %s (F11);"
             "Screen: %s (SHIFT + F11);"
             "Joystick: %s;"
             "Disk Speed: %s;"
             "Control-Reset (CTRL + F12);"
             "Power Off and On;"
             "Back to the Machines",
             disk[0], disk[1], MonitorNames[(int) graphicsAdapter.AppleIIMonitorType()],
             ScreenNames[(int) graphicsAdapter.AppleIIScreenType()], JoystickNames[(int) joystickMode],
             fastDisk ? "fast" : "original");
    char title[80];
    if (config.auxKB)
      snprintf(title, sizeof(title), "%s, %d KB + %d KB", modelName(config.model), config.mainKB, config.auxKB);
    else
      snprintf(title, sizeof(title), "%s, %d KB", modelName(config.model), config.mainKB);
    int s = ibox.menu("", title, items);
    switch (s) {
      case 1:
      case 2:
        done = selectDisk(s - 1);
        break;
      case 3:
      case 4:
        ejectDisk(s - 3);
        break;
      case 5:
        swapDisks();
        break;
      case 6:
        if (selectIncluded()) {
          machine->reset(true);
          done = true;
        }
        break;
      case 7:
        nextMonitor();
        break;
      case 8:
        nextScreen();
        break;
      case 9:
        joystickMode = (JoystickMode) (((int) joystickMode + 1) % (int) JoystickMode::COUNT);
        preferences.putInt("joy", (int) joystickMode);
        break;
      case 10:
        fastDisk = !fastDisk;
        preferences.putBool("fastdisk", fastDisk);
        break;
      case 11:
        machine->reset(false);
        done = true;
        break;
      case 12:
        machine->reset(true);
        done = true;
        break;
      case 13:
        esp_restart();
        break;
      default:
        done = true;
        break;
    }
  }

  ibox.end();
  auto keyboard = fabgl::PS2Controller::keyboard();
  if (keyboard)
    keyboard->enableVirtualKeys(true, true);
  releaseKeys();
  enableAppleVideo();
  playSound(true);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// setup and emulation


// memory of the machine: internal RAM when preferred and there is room, otherwise PSRAM
static void * allocate(size_t size, bool preferInternal)
{
  if (preferInternal && heap_caps_get_free_size(INTERNAL_CAPS) >= size + INTERNAL_RESERVE) {
    auto p = heap_caps_malloc(size, INTERNAL_CAPS);
    if (p && heap_caps_get_largest_free_block(INTERNAL_CAPS) >= INTERNAL_BLOCK)
      return p;
    heap_caps_free(p);
  }
  auto p = heap_caps_malloc(size, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  // no PSRAM (or full)
  return p ? p : heap_caps_malloc(size, INTERNAL_CAPS);
}


// sets config.ROM and config.ROMSize
static bool loadROM()
{
  if (!romFile[0]) {
    config.ROM     = a2::OpenIIROM;
    config.ROMSize = sizeof(a2::OpenIIROM);
    return true;
  }
  bool r = false;
  if (auto f = fopen(romFile, "rb")) {
    // the last 12 KB ($D000-$FFFF) or 16 KB ($C000-$FFFF) of the file
    int size = config.model == a2::Model::AppleIIPlus ? 12288 : 16384;
    auto ROM = (uint8_t *) allocate(size, true);
    r = ROM && fseek(f, -size, SEEK_END) == 0 && fread(ROM, 1, size, f) == (size_t) size;
    config.ROM     = ROM;
    config.ROMSize = size;
    fclose(f);
  }
  return r;
}


static bool beginMachine()
{
  machine = new a2::Machine;
  return loadROM() && machine->begin(config, allocate);
}


static void emulationTask(void * arg)
{
  for (int i = 0; i < fabgl::DiskII::DRIVES; ++i)
    if (diskFile[i][0])
      insertDisk(i, diskFile[i]);

  printf("%s, RAM %d KB, auxiliary card %d KB, ROM %s. Free internal RAM %d bytes (largest block %d)\n",
         modelName(config.model), config.mainKB, config.auxKB, romFile[0] ? romFile : "OpenII",
         (int) heap_caps_get_free_size(INTERNAL_CAPS), (int) heap_caps_get_largest_free_block(INTERNAL_CAPS));

  enableAppleVideo();
  releaseKeys();

  speaker.enable(true);
  soundGenerator->attach(&speaker);
  soundGenerator->play(true);

  static int16_t samples[a2::Machine::MAX_SAMPLES];
  constexpr int64_t FRAME_US = 1000000LL * a2::Machine::CYCLES_PER_FRAME / a2::Machine::CPU_FREQUENCY;   // 16688 us
  constexpr int     QUEUE    = 3 * a2::Machine::MAX_SAMPLES;

  int64_t statTime  = esp_timer_get_time();
  int64_t busyTime  = 0;
  int     frames    = 0;
  bool    wasActive = false;

  while (true) {
    int64_t t0 = esp_timer_get_time();

    processKeyboard();
    processMouse();
    updateJoystick();

    int count = machine->runFrame(samples);
    speaker.push(samples, count);
    ++frames;

    // a written track goes to the image file when the drive stops
    bool active = machine->diskActive();
    if (wasActive && !active)
      machine->disk().flush();
    wasActive = active;

    int64_t now = esp_timer_get_time();
    busyTime += now - t0;

    if (!(fastDisk && active)) {
      // paced by the sound output: a frame is run when less than three frames are queued
      int64_t limit = now + 100000;
      while (speaker.queued() > QUEUE && esp_timer_get_time() < limit)
        vTaskDelay(1);
    }

    if (now - statTime >= 5000000) {
      printf("speed: %d%% of a real Apple II, emulation %d%% of the time\n", (int) (frames * FRAME_US * 100 / (now - statTime)), (int) (busyTime * 100 / (now - statTime)));
      statTime = now;
      busyTime = 0;
      frames   = 0;
    }

    if (menuRequest) {
      menuRequest = false;
      emulatorMenu();
      statTime = esp_timer_get_time();
      busyTime = 0;
      frames   = 0;
    }
  }
}


extern "C" void app_main()
{
  preferences.begin("AppleII", false);
  loadSettings();

  // ESP32: PS/2 keyboard and mouse. ESP32-S3: Bluetooth LE, also a gamepad
#if CONFIG_FABGL_BLUETOOTH_INPUT
  fabgl::BLEHIDHost::setGamepadEnabled(true);
#endif
  fabgl::PS2Controller::begin(fabgl::PS2Preset::KeyboardPort0_MousePort1, fabgl::KbdMode::CreateVirtualKeysQueue);

#if !FABGL_HAS_VGA
  // the whole panel: 480x320 (FNK0104) or 800x480 (FNK0115), frame buffer in PSRAM
  tft.setFrameBufferCaps(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  fabgl::beginDisplay16(&tft, nullptr);
  graphicsAdapter.setDisplay(&tft);
#endif

  // optional: without SD card there are the included programs
  SDCardMounted = FileBrowser::mountSDCard(false, SD_MOUNT_PATH, 8);
  if (!SDCardMounted)
    printf("No SD card\n");

  beginUI(UI_COLORS);
  theme.apply(&ibox);
  selectMachine();
  ibox.end();

  if (!beginMachine()) {
    beginUI(MENU_COLORS);
    ibox.message("Error", config.ROM ? "Not enough memory: this board has no PSRAM? Choose a smaller auxiliary card" : "Unable to read the ROM image");
    preferences.putInt("dconf", 0);
    esp_restart();
  }

  auto keyboard = fabgl::PS2Controller::keyboard();
  if (keyboard)
    keyboard->enableVirtualKeys(true, true);

  // DAC on ESP32, the codec or amplifier of the board on ESP32-S3 (SoundI2SConfig)
  soundGenerator = new SoundGenerator(a2::Machine::SAMPLE_RATE);

#if FABGL_HAS_VGA
  // the emulation runs on the core without the VGA interrupt
  int core = fabgl::CoreUsage::quietCore();
#else
  // TFT: the emulation on the core without the view task (and the LCD interrupt of RGB panels)
  int core = graphicsAdapter.scanlineView()->taskCore() ^ 1;
#endif
  xTaskCreatePinnedToCore(emulationTask, "apple2", 8192, nullptr, 5, nullptr, core);
  vTaskDelete(nullptr);
}
