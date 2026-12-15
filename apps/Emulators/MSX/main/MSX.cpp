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
  MSX1 emulator: Z80, TMS9918A video chip, AY-3-8910 sound chip, 64 KB of RAM, two cartridge slots.

  Requirements:
    - PS/2 keyboard (ESP32; Bluetooth LE when no PS/2 device answers), Bluetooth LE keyboard (ESP32-S3)
    - a SD card with cartridge images (.rom, .mx1, .mx2) and, optionally, cassette images (.cas). Optional: seven free
      games are included in the firmware (programs.h, menu "Included Games")

  Keys:
    F12              emulator menu: included games, cartridges, cassette, BIOS, 50/60 Hz, joystick, reset
    the other keys   the MSX key in the same place of a US keyboard (positional: every MSX key, also in games)
    left ALT         GRAPH (joystick trigger B when the joystick is enabled)
    right ALT        CODE
    End              STOP
    Page Down        SELECT
    cursor keys      cursor keys, also joystick port 1 when enabled (Space = trigger A)

  BIOS: C-BIOS (embedded, roms.h, BSD license): it starts cartridges, it has no MSX-BASIC. A BIOS with MSX-BASIC
  (a 32 KB MSX1 main ROM) can be selected from the SD card in the menu: then .CAS cassette images load with
  CLOAD, BLOAD "CAS:",R or RUN "CAS:" (the BIOS cassette routines are emulated, loading is instant).
  ESP32: the VGA picture (640x480, each MSX pixel doubled) is drawn by fabgl::GraphicsAdapter from the video RAM of
  the emulated TMS9918 (no frame buffer); the emulation runs on core 0, the video interrupt on core 1.
  ESP32-S3: the picture is shown on the TFT panel (fabgl::ScanlineView), Bluetooth LE keyboard and gamepad, sound
  through the codec or amplifier of the board.
*/


#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"

#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <sys/stat.h>

#include "fabgl.h"
#include "devdrivers/gamecontroller.h"
#include "emudevs/graphicsadapter.h"

#include "machine.h"
#include "roms.h"
#include "programs.h"


using fabgl::InputBox;
using fabgl::InputResult;
using fabgl::FileBrowser;
using fabgl::SoundGenerator;
using fabgl::VirtualKeyItem;
using fabgl::Preferences;


#define MAXPATH         256
#define SD_MOUNT_PATH   "/SD"

#define MENU_WIDTH      512
#define MENU_HEIGHT     384
#define MENU_COLORS     4


Preferences            preferences;
InputBox               ibox;
msx::Machine *         machine;
fabgl::GraphicsAdapter graphicsAdapter;
#if !FABGL_HAS_VGA
fabgl::TFT16Controller tft;
#endif
SoundGenerator *       soundGenerator;
fabgl::uiDarkTheme     theme(fabgl::uiThemeAccent::Orange);

static bool          SDCardMounted = false;
static volatile bool menuRequest   = false;



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// settings (NVS)


static msx::Region region       = msx::Region::Hz60;
static bool        joystickKeys = true;     // cursor keys, Space and left ALT = joystick port 1
static uint8_t *   externalBIOS = nullptr;  // 32 KB MSX1 main ROM from the SD card (nullptr = C-BIOS)
static char        biosPath[MAXPATH];
static char        tapeName[48];


static void loadSettings()
{
  region       = (msx::Region) preferences.getInt("region", (int) msx::Region::Hz60);
  joystickKeys = preferences.getBool("joy", true);
  preferences.getString("bios", biosPath, sizeof(biosPath));
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// sound: each frame gives 521 (60 Hz) or 625 (50 Hz) samples at 31250 Hz, played through a ring buffer. The emulation
// is paced by it


class MSXSound : public fabgl::WaveformGenerator {
public:
  static constexpr int RINGSIZE = 4096;    // power of two

  MSXSound() : m_head(0), m_tail(0), m_last(0) { }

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


static MSXSound msxSound;


static void soundCallback(void * context, int16_t const * samples, int count)
{
  msxSound.push(samples, count);
}


static void playSound(bool value)
{
  if (soundGenerator)
    soundGenerator->play(value);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// keyboard: positional, the PS/2 scancode (set 2) of each PC key -> the MSX key in the same place


using namespace msx;   // Key names only (KEY_...)


struct ScancodeMapItem {
  uint16_t scancode;   // 0xe0 prefix in bit 8
  uint8_t  key;
};


static const ScancodeMapItem ScancodeMap[] = {
  { 0x45, KEY_0 }, { 0x16, KEY_1 }, { 0x1e, KEY_2 }, { 0x26, KEY_3 }, { 0x25, KEY_4 }, { 0x2e, KEY_5 },
  { 0x36, KEY_6 }, { 0x3d, KEY_7 }, { 0x3e, KEY_8 }, { 0x46, KEY_9 },
  { 0x4e, KEY_MINUS }, { 0x55, KEY_EQUAL }, { 0x5d, KEY_BACKSLASH }, { 0x61, KEY_BACKSLASH },
  { 0x54, KEY_LBRACKET }, { 0x5b, KEY_RBRACKET }, { 0x4c, KEY_SEMICOLON }, { 0x52, KEY_QUOTE },
  { 0x0e, KEY_BACKQUOTE }, { 0x41, KEY_COMMA }, { 0x49, KEY_PERIOD }, { 0x4a, KEY_SLASH },
  { 0x1c, KEY_A }, { 0x32, KEY_B }, { 0x21, KEY_C }, { 0x23, KEY_D }, { 0x24, KEY_E }, { 0x2b, KEY_F },
  { 0x34, KEY_G }, { 0x33, KEY_H }, { 0x43, KEY_I }, { 0x3b, KEY_J }, { 0x42, KEY_K }, { 0x4b, KEY_L },
  { 0x3a, KEY_M }, { 0x31, KEY_N }, { 0x44, KEY_O }, { 0x4d, KEY_P }, { 0x15, KEY_Q }, { 0x2d, KEY_R },
  { 0x1b, KEY_S }, { 0x2c, KEY_T }, { 0x3c, KEY_U }, { 0x2a, KEY_V }, { 0x1d, KEY_W }, { 0x22, KEY_X },
  { 0x35, KEY_Y }, { 0x1a, KEY_Z },
  { 0x12, KEY_SHIFT }, { 0x59, KEY_SHIFT }, { 0x14, KEY_CTRL }, { 0x114, KEY_CTRL },
  { 0x11, KEY_GRAPH }, { 0x111, KEY_CODE }, { 0x58, KEY_CAPS },
  { 0x05, KEY_F1 }, { 0x06, KEY_F2 }, { 0x04, KEY_F3 }, { 0x0c, KEY_F4 }, { 0x03, KEY_F5 },
  { 0x76, KEY_ESC }, { 0x0d, KEY_TAB }, { 0x169, KEY_STOP }, { 0x66, KEY_BS }, { 0x17a, KEY_SELECT },
  { 0x5a, KEY_RETURN }, { 0x15a, KEY_RETURN },
  { 0x29, KEY_SPACE }, { 0x16c, KEY_HOME }, { 0x170, KEY_INS }, { 0x171, KEY_DEL },
  { 0x16b, KEY_LEFT }, { 0x175, KEY_UP }, { 0x172, KEY_DOWN }, { 0x174, KEY_RIGHT },
  { 0x7c, KEY_KP_MUL }, { 0x79, KEY_KP_PLUS }, { 0x14a, KEY_KP_DIV }, { 0x7b, KEY_KP_MINUS },
  { 0x70, KEY_KP_0 }, { 0x69, KEY_KP_1 }, { 0x72, KEY_KP_2 }, { 0x7a, KEY_KP_3 }, { 0x6b, KEY_KP_4 },
  { 0x73, KEY_KP_5 }, { 0x74, KEY_KP_6 }, { 0x6c, KEY_KP_7 }, { 0x75, KEY_KP_8 }, { 0x7d, KEY_KP_9 },
  { 0x71, KEY_KP_PERIOD },
};


// PS/2 scancode (set 2) of a virtual key item -> scancode id (0xe0 prefix in bit 8). Sets *down
static int scancodeId(VirtualKeyItem const & item, bool * down)
{
  uint8_t const * sc = item.scancode;
  int i = 0;
  int id = 0;
  if (sc[i] == 0xe0) {
    id = 0x100;
    ++i;
  }
  *down = true;
  if (sc[i] == 0xf0) {
    *down = false;
    ++i;
  }
  return id | sc[i];
}


static int findKey(int scancode)
{
  for (auto const & k : ScancodeMap)
    if (k.scancode == scancode)
      return k.key;
  return KEY_NONE;
}


// The BIOS scans the keyboard at every interrupt (60 or 50 per second): key changes are queued and applied at most
// one per key and frame, a key stays down for at least two frames (fast typing or a script doesn't lose keys)
struct KeyEvent {
  uint8_t key;
  bool    down;
};

static constexpr int KEY_MIN_DOWN_FRAMES = 2;
static constexpr int MAXPENDING          = 32;
static KeyEvent  pendingKeys[MAXPENDING];
static int       pendingCount = 0;
static uint32_t  keyFrameCount = 0;
static uint32_t  keyLastChange[KEY_COUNT];
static bool      keyDown[KEY_COUNT];
static uint8_t   gamepadBits = 0;


static void queueKeyEvent(int key, bool down)
{
  if (pendingCount < MAXPENDING)
    pendingKeys[pendingCount++] = { (uint8_t) key, down };
}


// joystick port 1 from the keys (when enabled) and the gamepad
static void updateJoystick()
{
  uint8_t bits = gamepadBits;
  if (joystickKeys) {
    if (keyDown[KEY_UP])
      bits |= JOY_UP;
    if (keyDown[KEY_DOWN])
      bits |= JOY_DOWN;
    if (keyDown[KEY_LEFT])
      bits |= JOY_LEFT;
    if (keyDown[KEY_RIGHT])
      bits |= JOY_RIGHT;
    if (keyDown[KEY_SPACE])
      bits |= JOY_TRIGA;
    if (keyDown[KEY_GRAPH])
      bits |= JOY_TRIGB;
  }
  machine->setJoystick(0, bits);
}


// one frame: applies the queued key changes (in order, stopping at a key that changed too recently)
static void keyFrame()
{
  ++keyFrameCount;
  int done = 0;
  for (; done < pendingCount; ++done) {
    auto const & e = pendingKeys[done];
    if (keyDown[e.key] == e.down)
      continue;   // typematic repeat
    uint32_t minFrames = e.down ? 1 : KEY_MIN_DOWN_FRAMES;
    if (keyFrameCount - keyLastChange[e.key] < minFrames)
      break;
    keyDown[e.key]       = e.down;
    keyLastChange[e.key] = keyFrameCount;
    // left ALT is the trigger B of the joystick only, when the joystick is enabled
    if (!(joystickKeys && e.key == KEY_GRAPH))
      machine->setKey(e.key, e.down);
  }
  pendingCount -= done;
  memmove(pendingKeys, pendingKeys + done, pendingCount * sizeof(KeyEvent));
  updateJoystick();
}


static void releaseKeys()
{
  pendingCount = 0;
  memset(keyDown, 0, sizeof(keyDown));
  machine->releaseAllKeys();
  updateJoystick();
}


static void processKeyboard()
{
  auto keyboard = fabgl::PS2Controller::keyboard();
  if (keyboard && keyboard->isKeyboardAvailable()) {
    VirtualKeyItem item;
    while (keyboard->getNextVirtualKey(&item, 0)) {
      if (item.vk == fabgl::VK_F12) {
        if (!item.down)
          menuRequest = true;
        continue;
      }
      bool down;
      int key = findKey(scancodeId(item, &down));
      if (key != KEY_NONE)
        queueKeyEvent(key, down);
    }
  }
  keyFrame();
}


#if CONFIG_FABGL_BLUETOOTH_INPUT

static fabgl::GameControllerBLE * gamepad;

static void processGamepad()
{
  if (!gamepad)
    gamepad = new fabgl::GameControllerBLE;
  gamepad->update();
  uint8_t bits = 0;
  if (gamepad->isLeft())
    bits |= JOY_LEFT;
  if (gamepad->isRight())
    bits |= JOY_RIGHT;
  if (gamepad->isUp())
    bits |= JOY_UP;
  if (gamepad->isDown())
    bits |= JOY_DOWN;
  if (gamepad->isButtonA())
    bits |= JOY_TRIGA;
  if (gamepad->isButtonB())
    bits |= JOY_TRIGB;
  gamepadBits = bits;
}

#else

static void processGamepad()
{
}

#endif



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// video


static void enableMSXVideo()
{
#if !FABGL_HAS_VGA
  graphicsAdapter.setDisplay(&tft);
#endif
  graphicsAdapter.setTMS9918(machine->VDP());
  graphicsAdapter.setEmulation(fabgl::GraphicsAdapter::Emulation::TMS9918);
  graphicsAdapter.enableVideo(true);
}


static void disableMSXVideo()
{
  graphicsAdapter.enableVideo(false);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// files


// reads a whole file (PSRAM when available). Returns nullptr on error.
// ESP32 < rev.3: a store to PSRAM followed by a load may be lost without the compiler workaround (disabled for speed,
// see sdkconfig.defaults): the file is read into internal RAM and copied a word at a time with MEMW
static uint8_t * loadFile(char const * path, int minSize, int maxSize, int * size)
{
  auto f = fopen(path, "rb");
  if (!f)
    return nullptr;
  fseek(f, 0, SEEK_END);
  *size = ftell(f);
  fseek(f, 0, SEEK_SET);
  uint8_t * data = nullptr;
  if (*size >= minSize && *size <= maxSize) {
    int allocSize = (*size + 3) & ~3;
    bool psram = true;
    data = (uint8_t *) heap_caps_malloc(allocSize, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    if (!data) {
      data = (uint8_t *) heap_caps_malloc(allocSize, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
      psram = false;
    }
    constexpr int CHUNK = 4096;
    auto chunk = psram ? (uint32_t *) heap_caps_malloc(CHUNK, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) : nullptr;
    if (data && psram && !chunk) {
      heap_caps_free(data);
      data = nullptr;
    }
    if (data) {
      bool ok = true;
      if (psram) {
        for (int pos = 0; ok && pos < *size; pos += CHUNK) {
          int len = *size - pos < CHUNK ? *size - pos : CHUNK;
          memset(chunk, 0xff, CHUNK);
          ok = fread(chunk, 1, len, f) == (size_t) len;
          auto dst = (uint32_t volatile *) (data + pos);
          for (int i = 0; i < (len + 3) / 4; ++i) {
            dst[i] = chunk[i];
            ASM_MEMW
          }
        }
      } else
        ok = fread(data, 1, *size, f) == (size_t) *size;
      if (!ok) {
        heap_caps_free(data);
        data = nullptr;
      }
    }
    heap_caps_free(chunk);
  }
  fclose(f);
  return data;
}


// inserts a cartridge image. mapper COUNT = guessed from the content
// path "@n" = included program n (programs.h, ROM read from flash)
static bool loadCartridge(int slot, char const * path, msx::Mapper mapper = msx::Mapper::COUNT)
{
  if (path[0] == '@') {
    int index = atoi(path + 1);
    if (index < 0 || index >= msx::IncludedProgramsCount)
      return false;
    auto const & p = msx::IncludedPrograms[index];
    if (mapper == msx::Mapper::COUNT)
      mapper = p.mapper;
    machine->insertCartridge(slot, p.ROM, p.size, mapper, false);
    printf("Cartridge %d: %s (included), %d KB, mapper %s\n", slot + 1, p.title, p.size / 1024, msx::mapperName(mapper));
    return true;
  }
  if (!SDCardMounted)
    return false;
  int size;
  auto ROM = loadFile(path, 1, msx::MAX_ROM_SIZE, &size);
  if (!ROM)
    return false;
  if (mapper == msx::Mapper::COUNT)
    mapper = msx::Machine::guessMapper(ROM, size);
  machine->insertCartridge(slot, ROM, size, mapper);
  printf("Cartridge %d: %s, %d KB, mapper %s\n", slot + 1, path, size / 1024, msx::mapperName(mapper));
  return true;
}


static void setBIOS()
{
  if (externalBIOS)
    machine->setBIOS(externalBIOS, nullptr, region);
  else
    machine->setBIOS(region == msx::Region::Hz50 ? msx::CBIOS_MAIN_EU : msx::CBIOS_MAIN, msx::CBIOS_LOGO, region);
}


// loads the BIOS selected in the settings (biosPath, empty = C-BIOS)
static bool loadExternalBIOS()
{
  heap_caps_free(externalBIOS);
  externalBIOS = nullptr;
  if (biosPath[0] && SDCardMounted) {
    int size;
    externalBIOS = loadFile(biosPath, 32768, 32768, &size);
    if (!externalBIOS)
      printf("BIOS %s not loaded: using C-BIOS\n", biosPath);
  }
  return externalBIOS != nullptr;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// emulator menu (F12)


static void beginUI()
{
#if FABGL_HAS_VGA
  ibox.begin(VGA_640x480_60Hz, MENU_WIDTH, MENU_HEIGHT, MENU_COLORS);
  theme.setupPalette(static_cast<fabgl::VGA4Controller *>(ibox.getDisplayController()));
#else
  // the panel shows the frame buffer of the controller again (not the MSX screen)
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


// lets the user select a file of the SD card. Returns false on cancel
static bool selectFile(char const * title, char * path)
{
  char dir[MAXPATH] = "";
  char filename[MAXPATH];
  preferences.getString("dir", dir, sizeof(dir));
  struct stat st;
  if (dir[0] == 0 || stat(dir, &st) != 0 || !S_ISDIR(st.st_mode))
    strcpy(dir, SD_MOUNT_PATH);
  filename[0] = 0;
  if (ibox.fileSelector(title, "Filename", dir, sizeof(dir) - 1, filename, sizeof(filename) - 1) == InputResult::Enter && filename[0]) {
    preferences.putString("dir", dir);
    strlcpy(path, dir, MAXPATH);
    strlcat(path, "/", MAXPATH);
    strlcat(path, filename, MAXPATH);
    return true;
  }
  return false;
}


static char const * cartKey(int slot)
{
  return slot == 0 ? "cart1" : "cart2";
}


static char const * mapperKey(int slot)
{
  return slot == 0 ? "mapper1" : "mapper2";
}


static void selectCartridge(int slot)
{
  if (!SDCardMounted) {
    ibox.message("Load Cartridge", "No SD card");
    return;
  }
  char path[MAXPATH] = "";
  char title[48];
  snprintf(title, sizeof(title), "Cartridge Slot %d (ROM, MX1, MX2)", slot + 1);
  if (!selectFile(title, path))
    return;
  if (loadCartridge(slot, path)) {
    preferences.putString(cartKey(slot), path);
    preferences.remove(mapperKey(slot));
  } else
    ibox.message("Error", "Unable to load the cartridge (too big or not enough memory)");
}


// one of the included free games in slot 1
static void selectIncluded()
{
  char items[1024] = "";
  for (int i = 0; i < msx::IncludedProgramsCount; ++i) {
    auto const & p = msx::IncludedPrograms[i];
    char item[128];
    snprintf(item, sizeof(item), "%s%s (%s, %d) - %s", i ? ";" : "", p.title, p.author, p.year, p.description);
    strlcat(items, item, sizeof(items));
  }
  int s = ibox.menu("Included Games", "Free MSX1 games: cursor keys and Space (see each title screen)", items);
  if (s < 0)
    return;
  char path[16];
  snprintf(path, sizeof(path), "@%d", s);
  if (loadCartridge(0, path)) {
    preferences.putString(cartKey(0), path);
    preferences.remove(mapperKey(0));
  }
}


// another mapper for the cartridge of a slot (when the guess is wrong). The ROM is reloaded
static void changeMapper(int slot)
{
  auto c = machine->cartridge(slot);
  if (!c->size)
    return;
  char items[128] = "";
  for (int i = 0; i < (int) msx::Mapper::COUNT; ++i) {
    if (i)
      strlcat(items, ";", sizeof(items));
    strlcat(items, msx::mapperName((msx::Mapper) i), sizeof(items));
  }
  int s = ibox.menu("Cartridge Mapper", "Memory mapper of the cartridge", items);
  if (s < 0)
    return;
  char path[MAXPATH] = "";
  preferences.getString(cartKey(slot), path, sizeof(path));
  if (loadCartridge(slot, path, (msx::Mapper) s))
    preferences.putInt(mapperKey(slot), s);
}


static void selectBIOS()
{
  int s = ibox.menu("BIOS", "C-BIOS starts cartridges. A 32 KB MSX1 BIOS with MSX-BASIC runs BASIC and cassettes",
                    "C-BIOS (built in);MSX1 BIOS from the SD card...");
  if (s == 0) {
    biosPath[0] = 0;
  } else if (s == 1) {
    if (!SDCardMounted) {
      ibox.message("BIOS", "No SD card");
      return;
    }
    char path[MAXPATH] = "";
    if (!selectFile("MSX1 BIOS (32 KB)", path))
      return;
    strlcpy(biosPath, path, sizeof(biosPath));
  } else
    return;
  preferences.putString("bios", biosPath);
  if (biosPath[0] && !loadExternalBIOS()) {
    ibox.message("Error", "Unable to load the BIOS (it must be a 32 KB file)");
    biosPath[0] = 0;
    preferences.putString("bios", biosPath);
  }
  setBIOS();
}


static void selectTape()
{
  if (!SDCardMounted) {
    ibox.message("Cassette", "No SD card");
    return;
  }
  char path[MAXPATH] = "";
  if (!selectFile("Cassette (CAS)", path))
    return;
  if (machine->insertTape(path))
    strlcpy(tapeName, strrchr(path, '/') + 1, sizeof(tapeName));
  else
    ibox.message("Error", "Unable to open the cassette image");
}


static void cartridgeName(int slot, char * name, int size)
{
  auto c = machine->cartridge(slot);
  if (!c->size) {
    strlcpy(name, "empty", size);
    return;
  }
  char path[MAXPATH] = "";
  preferences.getString(cartKey(slot), path, sizeof(path));
  char const * p = strrchr(path, '/');
  if (path[0] == '@')
    p = msx::IncludedPrograms[atoi(path + 1)].title - 1;
  snprintf(name, size, "%.32s, %d KB, %s", p ? p + 1 : path, c->size / 1024, msx::mapperName(c->mapper));
}


static void emulatorMenu()
{
  playSound(false);
  disableMSXVideo();
  beginUI();

  bool done = false;
  while (!done) {
    char cart1[64], cart2[64];
    cartridgeName(0, cart1, sizeof(cart1));
    cartridgeName(1, cart2, sizeof(cart2));
    char tapeState[80] = "no cassette";
    if (machine->tapeInserted())
      snprintf(tapeState, sizeof(tapeState), "%.32s, %d%%", tapeName, machine->tapeSize() ? (int) (100LL * machine->tapePosition() / machine->tapeSize()) : 0);
    char bios[48];
    if (externalBIOS) {
      auto p = strrchr(biosPath, '/');
      snprintf(bios, sizeof(bios), "%.32s", p ? p + 1 : biosPath);
    } else
      strcpy(bios, "C-BIOS");
    char items[700];
    snprintf(items, sizeof(items),
             "Continue;"
             "Included Games;"
             "Slot 1: %s;"
             "Slot 2: %s;"
             "Slot 1: Change Mapper;"
             "Eject Cartridges;"
             "Cassette: %s;"
             "Cassette: Rewind;"
             "Cassette: Eject;"
             "BIOS: %s;"
             "Frequency: %s (reset);"
             "Joystick on the Keyboard: %s;"
             "Reset MSX;"
             "Restart Emulator",
             cart1, cart2, tapeState, bios,
             region == msx::Region::Hz50 ? "50 Hz (Europe)" : "60 Hz",
             joystickKeys ? "Cursor keys, Space, left ALT" : "off");
    int s = ibox.menu("", "MSX Emulator", items);
    switch (s) {
      case 1:
        selectIncluded();
        done = true;
        break;
      case 2:
        selectCartridge(0);
        done = true;
        break;
      case 3:
        selectCartridge(1);
        done = true;
        break;
      case 4:
        changeMapper(0);
        done = true;
        break;
      case 5:
        for (int i = 0; i < msx::CARTRIDGE_SLOTS; ++i) {
          machine->ejectCartridge(i);
          preferences.remove(cartKey(i));
          preferences.remove(mapperKey(i));
        }
        machine->reset();
        done = true;
        break;
      case 6:
        selectTape();
        break;
      case 7:
        machine->rewindTape();
        break;
      case 8:
        machine->ejectTape();
        break;
      case 9:
        selectBIOS();
        done = true;
        break;
      case 10:
        region = region == msx::Region::Hz50 ? msx::Region::Hz60 : msx::Region::Hz50;
        preferences.putInt("region", (int) region);
        setBIOS();
        done = true;
        break;
      case 11:
        joystickKeys = !joystickKeys;
        preferences.putBool("joy", joystickKeys);
        break;
      case 12:
        machine->reset();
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
  enableMSXVideo();
  playSound(true);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// emulation


static void emulationTask(void * arg)
{
  machine = new msx::Machine;
  loadExternalBIOS();
  if (!machine->begin(msx::CBIOS_MAIN, msx::CBIOS_LOGO, region)) {
    printf("Not enough memory\n");
    vTaskDelete(nullptr);
  }
  setBIOS();
  machine->setSoundCallback(nullptr, soundCallback);

  // the cartridges of the last session
  for (int slot = 0; slot < msx::CARTRIDGE_SLOTS; ++slot) {
    char path[MAXPATH] = "";
    preferences.getString(cartKey(slot), path, sizeof(path));
    if (path[0] && (path[0] == '@' || SDCardMounted)) {
      auto mapper = (msx::Mapper) preferences.getInt(mapperKey(slot), (int) msx::Mapper::COUNT);
      if (!loadCartridge(slot, path, mapper))
        preferences.remove(cartKey(slot));
    }
  }

  printf("MSX, %s. Free internal RAM %d bytes (largest block %d)\n", externalBIOS ? biosPath : "C-BIOS",
         heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL), heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));

  enableMSXVideo();

  if (soundGenerator) {
    soundGenerator->attach(&msxSound);
    msxSound.enable(true);
    soundGenerator->play(true);
  }

  int64_t frameTime = esp_timer_get_time();
  int64_t statTime  = frameTime;
  int     frames    = 0;

  while (true) {
    processGamepad();
    processKeyboard();

    machine->runFrame();
    ++frames;

    int64_t now = esp_timer_get_time();
    if (soundGenerator) {
      // paced by the sound output: a frame is run when less than three frames are queued
      int queue = 3 * msx::SAMPLE_RATE * machine->frameTStates() / msx::CPU_CLOCK;
      int64_t limit = now + 100000;
      while (msxSound.queued() > queue && esp_timer_get_time() < limit)
        vTaskDelay(1);
    } else {
      frameTime += machine->frameMicros();
      if (frameTime > now) {
        int64_t wait = frameTime - now;
        if (wait >= 2000)
          vTaskDelay(pdMS_TO_TICKS(wait / 1000));
      } else if (now - frameTime > 100000)
        frameTime = now;
    }

    if (now - statTime >= 5000000) {
      printf("%d frames/s (MSX %d)\n", (int) (frames * 1000000LL / (now - statTime)), machine->region() == msx::Region::Hz50 ? 50 : 60);
      statTime = now;
      frames   = 0;
    }

    if (menuRequest) {
      menuRequest = false;
      emulatorMenu();
    }
  }
}


extern "C" void app_main()
{
  preferences.begin("MSX", false);
  loadSettings();

  // ESP32: PS/2 keyboard (Bluetooth LE when no PS/2 device answers). ESP32-S3: Bluetooth LE. Gamepads: Bluetooth LE
#if CONFIG_BT_NIMBLE_ENABLED
  fabgl::BLEHIDHost::setGamepadEnabled(true);
#endif
  fabgl::PS2Controller::setBluetoothFallback(true);
  fabgl::PS2Controller::begin(fabgl::PS2Preset::KeyboardPort0_MousePort1, fabgl::KbdMode::CreateVirtualKeysQueue);   // the mouse drives the menu

#if !FABGL_HAS_VGA
  // the whole panel: 480x320 (FNK0104) or 800x480 (FNK0115), frame buffer in PSRAM
  tft.setFrameBufferCaps(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  fabgl::beginDisplay16(&tft, nullptr);
  graphicsAdapter.setDisplay(&tft);
#endif

  SDCardMounted = FileBrowser::mountSDCard(false, SD_MOUNT_PATH, 8);
  if (!SDCardMounted)
    printf("No SD card\n");

  // DAC on ESP32, the codec or amplifier of the board on ESP32-S3 (SoundI2SConfig)
  soundGenerator = new SoundGenerator(msx::SAMPLE_RATE);

#if FABGL_HAS_VGA
  // the emulation runs on the core without the VGA interrupt
  int core = fabgl::CoreUsage::quietCore();
#else
  // TFT: the emulation on the core without the view task (and the LCD interrupt of RGB panels)
  int core = graphicsAdapter.scanlineView()->taskCore() ^ 1;
#endif
  xTaskCreatePinnedToCore(emulationTask, "msx", 6144, nullptr, 5, nullptr, core);
  vTaskDelete(nullptr);
}
