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
  Amstrad CPC 464 emulator: Z80A, Gate Array and CRTC 6845, AY-3-8912, 64 KB of RAM, cassette recorder. It starts with
  Locomotive BASIC, like the real computer.

  Requirements:
    - PS/2 keyboard (ESP32), Bluetooth LE keyboard (ESP32-S3)
    - the ROM of the CPC 464 (32 KB: operating system + BASIC). It is copyrighted by Amstrad and Locomotive Software, so
      it isn't in this repository: the emulator offers to download it at the first start (WiFi), or it can be copied into
      the root of the SD card with the name cpc464.rom
    - optional: a SD card with cassette images (.cdt, .tzx) and snapshots (.sna). Free programs are included in the
      firmware (programs.h, menu "Included Programs")

  Keys:
    F12              emulator menu: included programs, cassette, snapshots, monitor, joystick, reset...
    F11              color monitor (CTM 644) / green monitor (GT 65)
    F1..F10          the keys f1..f9, f0 of the CPC. Also the numeric keypad, its Enter is the small ENTER
    Backspace        DEL
    Delete           CLR
    End, Insert      COPY (also left ALT when the joystick is off)
    cursor keys      cursor keys, or joystick when it is enabled in the menu (left ALT, right CTRL = fire)
    the symbols are typed as on the PC keyboard

  The Gate Array and the CRTC are emulated microsecond by microsecond (fabgl::AmstradCPCVideo): palette, mode and border
  changes inside the picture, scrolling, split screens, interrupts. ESP32: the VGA picture is drawn by
  fabgl::GraphicsAdapter from the data fetched by the Gate Array (no frame buffer); the emulation runs on core 0, the
  video interrupt on core 1. ESP32-S3: the picture is shown on the TFT panel (fabgl::ScanlineView), Bluetooth LE keyboard
  and gamepad, sound through the codec or amplifier of the board.
*/


#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"

#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/stat.h>

#include "fabgl.h"
#include "devdrivers/gamecontroller.h"
#include "emudevs/graphicsadapter.h"
#include "network/downloader.h"

#include "romurl.h"
#include "machine.h"
#include "programs.h"


using fabgl::InputBox;
using fabgl::InputResult;
using fabgl::FileBrowser;
using fabgl::SoundGenerator;
using fabgl::VirtualKey;
using fabgl::VirtualKeyItem;
using fabgl::SupportedLayouts;
using fabgl::Preferences;
using AmstradCPCMonitor = fabgl::GraphicsAdapter::AmstradCPCMonitor;


#define MAXPATH           256
#define SD_MOUNT_PATH     "/SD"
#define SPIFFS_MOUNT_PATH "/spiffs"

#define ROM_NAME          "cpc464.rom"

// programs saved by the CPC and text sent to its printer
#define SAVE_TAPE         SD_MOUNT_PATH "/CPCSAVE.CDT"
#define PRINTER_FILE      SD_MOUNT_PATH "/CPCPRINT.TXT"

#define MENU_WIDTH        512
#define MENU_HEIGHT       384
#define MENU_COLORS       4

#define INTERNAL_CAPS     (MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL)

#if FABGL_HAS_VGA
#define INTERNAL_RESERVE  0        // RAM of the CPC and captured pictures always in internal RAM
#else
// TFT: internal RAM left to the view and the sound (allocated when the video starts), the Bluetooth keyboard and the menu
#define INTERNAL_RESERVE  (60000 + fabgl::ScanlineView::INTERNAL_RAM_NEEDED)
#endif


Preferences            preferences;
InputBox               ibox;
cpc::Machine *         machine;
fabgl::GraphicsAdapter graphicsAdapter;
#if !FABGL_HAS_VGA
fabgl::TFT16Controller tft;
#endif
SoundGenerator *       soundGenerator;
fabgl::uiDarkTheme     theme(fabgl::uiThemeAccent::Orange);

static bool          SDCardMounted = false;
static char          tapeName[48];              // name of the inserted tape (shown in the menu)
static volatile bool menuRequest   = false;



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// settings (NVS)


static AmstradCPCMonitor monitor      = AmstradCPCMonitor::Color;
static bool              scanLines    = false;
static bool              fullBorder   = true;    // 800x600, the whole border visible on a real monitor. Otherwise 640x480
static bool              joystickKeys = false;   // cursor keys, left ALT and right CTRL = joystick
static bool              instantLoad  = true;    // the ROM reads the blocks of the tape at once
static bool              fastLoad     = true;    // no real time while the tape plays
static int               CRTCType     = 0;
static cpc::Brand        brand        = cpc::Brand::Amstrad;
static int               kbdLayout    = 3;       // US


static char const * const BrandNames[] = { "Isp", "Triumph", "Saisho", "Solavox", "Awa", "Schneider", "Orion", "Amstrad" };


static void loadSettings()
{
  monitor      = (AmstradCPCMonitor) preferences.getInt("monitor", (int) AmstradCPCMonitor::Color);
  scanLines    = preferences.getBool("scanlines", false);
  fullBorder   = preferences.getBool("border", true);
  joystickKeys = preferences.getBool("joy", false);
  instantLoad  = preferences.getBool("instant", true);
  fastLoad     = preferences.getBool("fast", true);
  CRTCType     = preferences.getInt("crtc", 0) == 1 ? 1 : 0;
  brand        = (cpc::Brand) (preferences.getInt("brand", (int) cpc::Brand::Amstrad) & 7);
  kbdLayout    = preferences.getInt("layout", 3);
  if (kbdLayout < 0 || kbdLayout >= SupportedLayouts::count())
    kbdLayout = 3;
}


static void applyKeyboardLayout()
{
  auto keyboard = fabgl::PS2Controller::keyboard();
  if (keyboard)
    keyboard->setLayout(SupportedLayouts::layouts()[kbdLayout]);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// sound: each slice (a frame of the CPC) gives 624 samples (31250 Hz), played through a ring buffer. The emulation is
// paced by it


class CPCSound : public fabgl::WaveformGenerator {
public:
  static constexpr int RINGSIZE = 4096;    // power of two

  CPCSound() : m_head(0), m_tail(0), m_last(0), m_muted(false) { }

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
    if (m_muted)
      return;
    for (int i = 0; i < count; ++i) {
      int next = (m_head + 1) & (RINGSIZE - 1);
      if (next == m_tail)
        break;    // full
      m_ring[m_head] = samples[i];
      m_head = next;
    }
  }

  int queued() { return (m_head - m_tail) & (RINGSIZE - 1); }

  // while loading fast: the sound is dropped
  void setMuted(bool value) { m_muted = value; }

private:
  int16_t      m_ring[RINGSIZE];
  volatile int m_head;
  volatile int m_tail;
  int          m_last;
  bool         m_muted;
};


static CPCSound cpcSound;


static void soundCallback(void * context, int16_t const * samples, int count)
{
  cpcSound.push(samples, count);
}


static void playSound(bool value)
{
  if (soundGenerator)
    soundGenerator->play(value);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// printer: the text goes to a file of the SD card, closed when nothing has been printed for two seconds


static constexpr int PRINTER_IDLE_SLICES = 100;
static FILE * printerFile = nullptr;
static int    printerIdle = 0;


static void printerCallback(void * context, uint8_t c)
{
  if (!printerFile)
    printerFile = fopen(PRINTER_FILE, "ab");
  if (printerFile)
    fputc(c, printerFile);
  printerIdle = 0;
}


static void printerStep(bool close)
{
  if (printerFile && (close || ++printerIdle > PRINTER_IDLE_SLICES)) {
    fclose(printerFile);
    printerFile = nullptr;
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// keyboard: PC keys -> CPC keys. The symbols are typed as on the PC keyboard: SHIFT is added or removed


using namespace cpc;   // Key names only (KEY_...)


enum KeyFlags : uint8_t {
  KF_NONE    = 0,
  KF_PLAIN   = 1,     // without SHIFT also when the PC SHIFT is down
  KF_SHIFTED = 2,     // with SHIFT
  KF_SHIFT   = 4,     // the PC SHIFT key
  KF_MODIFIER = 8,    // SHIFT, CTRL
};


struct KeyMapItem {
  VirtualKey vk;
  uint8_t    key;
  uint8_t    flags;
};


// letters are not here: see findKey()
static const KeyMapItem KeyMap[] = {
  { fabgl::VK_0, KEY_0, KF_PLAIN },
  { fabgl::VK_1, KEY_1, KF_PLAIN },
  { fabgl::VK_2, KEY_2, KF_PLAIN },
  { fabgl::VK_3, KEY_3, KF_PLAIN },
  { fabgl::VK_4, KEY_4, KF_PLAIN },
  { fabgl::VK_5, KEY_5, KF_PLAIN },
  { fabgl::VK_6, KEY_6, KF_PLAIN },
  { fabgl::VK_7, KEY_7, KF_PLAIN },
  { fabgl::VK_8, KEY_8, KF_PLAIN },
  { fabgl::VK_9, KEY_9, KF_PLAIN },
  { fabgl::VK_KP_0, KEY_F0, KF_NONE },
  { fabgl::VK_KP_1, KEY_F1, KF_NONE },
  { fabgl::VK_KP_2, KEY_F2, KF_NONE },
  { fabgl::VK_KP_3, KEY_F3, KF_NONE },
  { fabgl::VK_KP_4, KEY_F4, KF_NONE },
  { fabgl::VK_KP_5, KEY_F5, KF_NONE },
  { fabgl::VK_KP_6, KEY_F6, KF_NONE },
  { fabgl::VK_KP_7, KEY_F7, KF_NONE },
  { fabgl::VK_KP_8, KEY_F8, KF_NONE },
  { fabgl::VK_KP_9, KEY_F9, KF_NONE },
  { fabgl::VK_F1, KEY_F1, KF_NONE },
  { fabgl::VK_F2, KEY_F2, KF_NONE },
  { fabgl::VK_F3, KEY_F3, KF_NONE },
  { fabgl::VK_F4, KEY_F4, KF_NONE },
  { fabgl::VK_F5, KEY_F5, KF_NONE },
  { fabgl::VK_F6, KEY_F6, KF_NONE },
  { fabgl::VK_F7, KEY_F7, KF_NONE },
  { fabgl::VK_F8, KEY_F8, KF_NONE },
  { fabgl::VK_F9, KEY_F9, KF_NONE },
  { fabgl::VK_F10, KEY_F0, KF_NONE },
  { fabgl::VK_KP_PERIOD, KEY_FDOT, KF_NONE },
  { fabgl::VK_KP_ENTER, KEY_ENTER, KF_NONE },
  { fabgl::VK_KP_INSERT, KEY_F0, KF_NONE },
  { fabgl::VK_KP_DELETE, KEY_FDOT, KF_NONE },
  { fabgl::VK_KP_END, KEY_F1, KF_NONE },
  { fabgl::VK_KP_DOWN, KEY_F2, KF_NONE },
  { fabgl::VK_KP_PAGEDOWN, KEY_F3, KF_NONE },
  { fabgl::VK_KP_LEFT, KEY_F4, KF_NONE },
  { fabgl::VK_KP_CENTER, KEY_F5, KF_NONE },
  { fabgl::VK_KP_RIGHT, KEY_F6, KF_NONE },
  { fabgl::VK_KP_HOME, KEY_F7, KF_NONE },
  { fabgl::VK_KP_UP, KEY_F8, KF_NONE },
  { fabgl::VK_KP_PAGEUP, KEY_F9, KF_NONE },
  { fabgl::VK_RETURN, KEY_RETURN, KF_NONE },
  { fabgl::VK_SPACE, KEY_SPACE, KF_NONE },
  { fabgl::VK_BACKSPACE, KEY_DEL, KF_NONE },
  { fabgl::VK_DELETE, KEY_CLR, KF_NONE },
  { fabgl::VK_INSERT, KEY_COPY, KF_NONE },
  { fabgl::VK_END, KEY_COPY, KF_NONE },
  { fabgl::VK_LALT, KEY_COPY, KF_NONE },
  { fabgl::VK_TAB, KEY_TAB, KF_NONE },
  { fabgl::VK_ESCAPE, KEY_ESC, KF_NONE },
  { fabgl::VK_CAPSLOCK, KEY_CAPSLOCK, KF_NONE },
  { fabgl::VK_UP, KEY_UP, KF_NONE },
  { fabgl::VK_DOWN, KEY_DOWN, KF_NONE },
  { fabgl::VK_LEFT, KEY_LEFT, KF_NONE },
  { fabgl::VK_RIGHT, KEY_RIGHT, KF_NONE },
  { fabgl::VK_LSHIFT, KEY_SHIFT, KF_SHIFT | KF_MODIFIER },
  { fabgl::VK_RSHIFT, KEY_SHIFT, KF_SHIFT | KF_MODIFIER },
  { fabgl::VK_LCTRL, KEY_CTRL, KF_MODIFIER },
  { fabgl::VK_RCTRL, KEY_CTRL, KF_MODIFIER },
  { fabgl::VK_EXCLAIM, KEY_1, KF_SHIFTED },
  { fabgl::VK_QUOTEDBL, KEY_2, KF_SHIFTED },
  { fabgl::VK_HASH, KEY_3, KF_SHIFTED },
  { fabgl::VK_DOLLAR, KEY_4, KF_SHIFTED },
  { fabgl::VK_PERCENT, KEY_5, KF_SHIFTED },
  { fabgl::VK_AMPERSAND, KEY_6, KF_SHIFTED },
  { fabgl::VK_QUOTE, KEY_7, KF_SHIFTED },
  { fabgl::VK_LEFTPAREN, KEY_8, KF_SHIFTED },
  { fabgl::VK_RIGHTPAREN, KEY_9, KF_SHIFTED },
  { fabgl::VK_UNDERSCORE, KEY_0, KF_SHIFTED },
  { fabgl::VK_MINUS, KEY_MINUS, KF_PLAIN },
  { fabgl::VK_KP_MINUS, KEY_MINUS, KF_PLAIN },
  { fabgl::VK_EQUALS, KEY_MINUS, KF_SHIFTED },
  { fabgl::VK_CARET, KEY_CARET, KF_PLAIN },
  { fabgl::VK_POUND, KEY_CARET, KF_SHIFTED },
  { fabgl::VK_AT, KEY_AT, KF_PLAIN },
  { fabgl::VK_VERTICALBAR, KEY_AT, KF_SHIFTED },
  { fabgl::VK_LEFTBRACKET, KEY_LBRACKET, KF_PLAIN },
  { fabgl::VK_LEFTBRACE, KEY_LBRACKET, KF_SHIFTED },
  { fabgl::VK_RIGHTBRACKET, KEY_RBRACKET, KF_PLAIN },
  { fabgl::VK_RIGHTBRACE, KEY_RBRACKET, KF_SHIFTED },
  { fabgl::VK_SEMICOLON, KEY_SEMICOLON, KF_PLAIN },
  { fabgl::VK_PLUS, KEY_SEMICOLON, KF_SHIFTED },
  { fabgl::VK_KP_PLUS, KEY_SEMICOLON, KF_SHIFTED },
  { fabgl::VK_COLON, KEY_COLON, KF_PLAIN },
  { fabgl::VK_ASTERISK, KEY_COLON, KF_SHIFTED },
  { fabgl::VK_KP_MULTIPLY, KEY_COLON, KF_SHIFTED },
  { fabgl::VK_COMMA, KEY_COMMA, KF_PLAIN },
  { fabgl::VK_LESS, KEY_COMMA, KF_SHIFTED },
  { fabgl::VK_PERIOD, KEY_DOT, KF_PLAIN },
  { fabgl::VK_GREATER, KEY_DOT, KF_SHIFTED },
  { fabgl::VK_SLASH, KEY_SLASH, KF_PLAIN },
  { fabgl::VK_KP_DIVIDE, KEY_SLASH, KF_PLAIN },
  { fabgl::VK_QUESTION, KEY_SLASH, KF_SHIFTED },
  { fabgl::VK_BACKSLASH, KEY_BACKSLASH, KF_PLAIN },
  { fabgl::VK_GRAVEACCENT, KEY_BACKSLASH, KF_SHIFTED },
};


static const uint8_t LetterKeys[26] = {
  KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J, KEY_K, KEY_L, KEY_M,
  KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T, KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z,
};


// CPC key of a PC key. Letters: CAPS LOCK is the one of the CPC, the SHIFT key is sent as it is
static bool findKey(VirtualKey vk, KeyMapItem * item)
{
  *item = { vk, KEY_NONE, KF_NONE };
  if (vk >= fabgl::VK_a && vk <= fabgl::VK_z)
    item->key = LetterKeys[vk - fabgl::VK_a];
  else if (vk >= fabgl::VK_A && vk <= fabgl::VK_Z)
    item->key = LetterKeys[vk - fabgl::VK_A];
  else {
    for (auto const & k : KeyMap)
      if (k.vk == vk) {
        *item = k;
        break;
      }
  }
  return item->key != KEY_NONE;
}


// a PC key held down: identified by its scancode (the virtual key of the release may differ, e.g. SHIFT released
// before the key). The operating system reads the keyboard 50 times per second: a key is kept down for at least
// KEY_MIN_FRAMES frames and up for at least KEY_UP_FRAMES before it is pressed again, and a new key is pressed at most
// every frame (fast typing, or keys pasted by a script, aren't lost)
struct HeldKey {
  uint16_t   id;
  KeyMapItem item;
  uint8_t    frames;     // frames still to be held
  bool       released;   // released by the user, up when frames is 0
};

struct KeyEvent {
  uint16_t   id;
  VirtualKey vk;
  bool       down;
};

static constexpr int KEY_MIN_FRAMES = 3;
static constexpr int KEY_UP_FRAMES  = 2;
static constexpr int MAXHELD        = 12;
static constexpr int MAXPENDING     = 48;
static HeldKey   heldKeys[MAXHELD];
static int       heldCount = 0;
static KeyEvent  pendingKeys[MAXPENDING];
static int       pendingCount  = 0;
static uint32_t  keyFrameCount = 0;
static uint32_t  keyLastDown[KEY_COUNT];   // last frame each CPC key was down
static uint32_t  shiftLastDown = 0;        // last frame the CPC SHIFT was down
static bool      shiftSuppressed = false;  // SHIFT released, waiting to press a key without it
static uint8_t   gamepadBits   = 0;        // bit n = JOY_UP + n
static VirtualKey ignoredKey   = fabgl::VK_NONE;   // still held from the menu (Enter, Esc): not for the CPC until released


// PS/2 scancode (set 2) of a virtual key item -> key id (0xe0 prefix in bit 8). Sets *down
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


// joystick line of a PC key, KEY_NONE when it isn't one. A joystick with one button uses the line "fire 2"
static int joystickKey(VirtualKey vk)
{
  if (!joystickKeys)
    return KEY_NONE;
  switch (vk) {
    case fabgl::VK_UP:
    case fabgl::VK_KP_UP:
      return JOY_UP;
    case fabgl::VK_DOWN:
    case fabgl::VK_KP_DOWN:
      return JOY_DOWN;
    case fabgl::VK_LEFT:
    case fabgl::VK_KP_LEFT:
      return JOY_LEFT;
    case fabgl::VK_RIGHT:
    case fabgl::VK_KP_RIGHT:
      return JOY_RIGHT;
    case fabgl::VK_LALT:
    case fabgl::VK_RCTRL:
      return JOY_FIRE2;
    default:
      return KEY_NONE;
  }
}


// the CPC keyboard matrix from the held keys and the gamepad
static void updateMatrix()
{
  machine->releaseAllKeys();
  bool shift = false, plain = false, shifted = false;
  for (int i = 0; i < heldCount; ++i) {
    auto const & item = heldKeys[i].item;
    int joy = joystickKey(item.vk);
    if (joy != KEY_NONE) {
      machine->setKey(joy, true);
      continue;
    }
    if (item.flags & KF_SHIFT) {
      shift = true;
      continue;
    }
    plain   = plain || (item.flags & KF_PLAIN);
    shifted = shifted || (item.flags & KF_SHIFTED);
    machine->setKey(item.key, true);
  }
  if (shifted || (shift && !plain && !shiftSuppressed)) {
    machine->setKey(KEY_SHIFT, true);
    shiftLastDown = keyFrameCount;
  }
  for (int b = 0; b < 6; ++b)
    if (gamepadBits & (1 << b))
      machine->setKey(JOY_UP + b, true);
}


static int findHeldKey(int id)
{
  for (int i = 0; i < heldCount; ++i)
    if (heldKeys[i].id == id)
      return i;
  return -1;
}


static void queueKeyEvent(VirtualKeyItem const & item)
{
  bool down;
  int id = scancodeId(item, &down);
  if (pendingCount < MAXPENDING)
    pendingKeys[pendingCount++] = { (uint16_t) id, item.vk, down };
}


// one frame: releases the keys held long enough, presses the queued keys (one new key per frame)
static void keyFrame()
{
  ++keyFrameCount;
  for (int i = 0; i < heldCount; ) {
    auto & h = heldKeys[i];
    if (h.frames)
      --h.frames;
    if (h.released && h.frames == 0)
      heldKeys[i] = heldKeys[--heldCount];
    else
      ++i;
  }

  bool shift = false;     // PC SHIFT
  for (int i = 0; i < heldCount; ++i)
    shift = shift || (heldKeys[i].item.flags & KF_SHIFT);
  shiftSuppressed = false;

  bool newKey = false;
  int done = 0;
  for (; done < pendingCount; ++done) {
    auto const & e = pendingKeys[done];
    int idx = findHeldKey(e.id);
    if (!e.down) {
      if (idx >= 0)
        heldKeys[idx].released = true;
      continue;
    }
    if (idx >= 0) {
      if (!heldKeys[idx].released)
        continue;    // typematic repeat (the CPC has its own)
      break;         // pressed again: wait until its release has been seen
    }
    KeyMapItem item;
    if (!findKey(e.vk, &item))
      continue;
    if (!(item.flags & KF_MODIFIER)) {
      if (newKey || keyFrameCount - keyLastDown[item.key] <= KEY_UP_FRAMES)
        break;
      // SHIFT is common to all the keys: a key that needs another state of it waits for the previous ones
      bool wait = false;
      for (int i = 0; i < heldCount; ++i)
        wait = wait || (heldKeys[i].released && ((heldKeys[i].item.flags ^ item.flags) & (KF_PLAIN | KF_SHIFTED)));
      if (wait)
        break;
      // the operating system still sees SHIFT in the scan after its release
      bool needShift = (item.flags & KF_SHIFTED) || (shift && !(item.flags & KF_PLAIN));
      if (!needShift && keyFrameCount - shiftLastDown < 2 && joystickKey(item.vk) == KEY_NONE) {
        shiftSuppressed = true;
        break;
      }
      newKey = true;
    } else if (item.flags & KF_SHIFT)
      shift = true;
    if (heldCount < MAXHELD)
      heldKeys[heldCount++] = { e.id, item, KEY_MIN_FRAMES, false };
  }
  pendingCount -= done;
  memmove(pendingKeys, pendingKeys + done, pendingCount * sizeof(KeyEvent));

  for (int i = 0; i < heldCount; ++i)
    keyLastDown[heldKeys[i].item.key] = keyFrameCount;
}


static void releaseKeys()
{
  heldCount    = 0;
  pendingCount = 0;
  gamepadBits  = 0;
  ignoredKey   = fabgl::VK_NONE;
  auto keyboard = fabgl::PS2Controller::keyboard();
  if (keyboard && keyboard->isKeyboardAvailable()) {
    keyboard->emptyVirtualKeyQueue();
    for (auto vk : { fabgl::VK_RETURN, fabgl::VK_KP_ENTER, fabgl::VK_ESCAPE })
      if (keyboard->isVKDown(vk))
        ignoredKey = vk;
  }
  machine->releaseAllKeys();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// typing for the user: RUN" after selecting a tape


struct AutoKey {
  uint8_t key;
  bool    shift;
};

// RUN", then a key for "Press PLAY then any key"
static const AutoKey RunKeys[] = {
  { KEY_R, false }, { KEY_U, false }, { KEY_N, false }, { KEY_2, true }, { KEY_RETURN, false }, { KEY_SPACE, false },
};

static constexpr int AUTO_BOOT_FRAMES = 60;      // from the reset to "Ready"
static int  autoIndex = sizeof(RunKeys) / sizeof(AutoKey);
static int  autoWait  = 0;
static bool autoDown  = false;


static bool autoTyping()
{
  return autoIndex < (int) (sizeof(RunKeys) / sizeof(AutoKey));
}


// one frame of typing. Returns true while typing (the keyboard is ignored)
static bool autoTypeStep()
{
  if (!autoTyping())
    return false;
  if (autoWait > 0) {
    --autoWait;
    return true;
  }
  machine->releaseAllKeys();
  autoDown = !autoDown;
  if (autoDown) {
    machine->setKey(RunKeys[autoIndex].key, true);
    if (RunKeys[autoIndex].shift)
      machine->setKey(KEY_SHIFT, true);
  } else
    ++autoIndex;
  autoWait = 2;
  return true;
}


// resets the machine and types RUN"
static void autoRunTape()
{
  machine->reset();
  machine->tape()->rewind();
  machine->pressPlay(true);
  autoIndex = 0;
  autoWait  = AUTO_BOOT_FRAMES;
  autoDown  = false;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// input


static void processKeyboard()
{
  bool typing = autoTypeStep();
  auto keyboard = fabgl::PS2Controller::keyboard();
  if (keyboard && keyboard->isKeyboardAvailable()) {
    VirtualKeyItem item;
    while (keyboard->getNextVirtualKey(&item, 0)) {
      if (item.vk == ignoredKey) {
        if (!item.down)
          ignoredKey = fabgl::VK_NONE;
        continue;
      }
      if (item.vk == fabgl::VK_F12) {
        if (!item.down)
          menuRequest = true;
        continue;
      }
      if (item.vk == fabgl::VK_F11) {
        if (!item.down) {
          monitor = monitor == AmstradCPCMonitor::Color ? AmstradCPCMonitor::Green : AmstradCPCMonitor::Color;
          graphicsAdapter.setAmstradCPCMonitor(monitor);
          preferences.putInt("monitor", (int) monitor);
        }
        continue;
      }
      if (!typing)
        queueKeyEvent(item);
    }
  }
  if (!typing) {
    keyFrame();
    updateMatrix();
  }
}


#if CONFIG_FABGL_BLUETOOTH_INPUT

static fabgl::GameControllerBLE * gamepad;

static void processGamepad()
{
  if (!gamepad)
    gamepad = new fabgl::GameControllerBLE;
  gamepad->update();
  uint8_t bits = 0;
  if (gamepad->isUp())
    bits |= 1 << (JOY_UP - JOY_UP);
  if (gamepad->isDown())
    bits |= 1 << (JOY_DOWN - JOY_UP);
  if (gamepad->isLeft())
    bits |= 1 << (JOY_LEFT - JOY_UP);
  if (gamepad->isRight())
    bits |= 1 << (JOY_RIGHT - JOY_UP);
  if (gamepad->isButtonA())
    bits |= 1 << (JOY_FIRE2 - JOY_UP);
  if (gamepad->isButtonB())
    bits |= 1 << (JOY_FIRE1 - JOY_UP);
  gamepadBits = bits;
}

#else

static void processGamepad()
{
}

#endif



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// video


static void enableCPCVideo()
{
#if !FABGL_HAS_VGA
  graphicsAdapter.setDisplay(&tft);
#endif
  graphicsAdapter.setAmstradCPCVideo(machine->video());
  graphicsAdapter.setAmstradCPCMonitor(monitor);
  graphicsAdapter.setAmstradCPCScanLines(scanLines);
  graphicsAdapter.setAmstradCPCBorder(fullBorder);
  graphicsAdapter.setEmulation(fabgl::GraphicsAdapter::Emulation::AmstradCPC);
  graphicsAdapter.enableVideo(true);
}


static void disableCPCVideo()
{
  graphicsAdapter.enableVideo(false);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// user interface


static void beginUI()
{
#if FABGL_HAS_VGA
  ibox.begin(VGA_640x480_60Hz, MENU_WIDTH, MENU_HEIGHT, MENU_COLORS);
  theme.setupPalette(static_cast<fabgl::VGA4Controller *>(ibox.getDisplayController()));
#else
  // the panel shows the frame buffer of the controller again (not the CPC screen)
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
  if (!SDCardMounted) {
    ibox.message(title, "No SD card");
    return false;
  }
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


static bool hasExtension(char const * path, char const * ext)
{
  auto e = strrchr(path, '.');
  return e && strcasecmp(e, ext) == 0;
}


static bool insertTape(char const * path)
{
  if (!machine->tape()->open(path)) {
    ibox.message("Error", "Unable to open the tape image");
    return false;
  }
  strlcpy(tapeName, strrchr(path, '/') + 1, sizeof(tapeName));
  machine->pressPlay(true);
  return true;
}


// inserts a tape and types RUN", or loads a snapshot. Returns true to go back to the CPC
static bool loadProgram()
{
  char path[MAXPATH] = "";
  if (!selectFile("Load Program (CDT, TZX, SNA)", path))
    return false;
  if (hasExtension(path, ".cdt") || hasExtension(path, ".tzx")) {
    if (!insertTape(path))
      return false;
    autoRunTape();
    return true;
  }
  if (hasExtension(path, ".sna")) {
    switch (machine->loadSnapshot(path)) {
      case SnapshotResult::OK:
        return true;
      case SnapshotResult::Only64KB:
        ibox.message("Warning", "Snapshot of a CPC with 128 KB: it may not work");
        return true;
      default:
        ibox.message("Error", "Unable to load the snapshot");
        return false;
    }
  }
  ibox.message("Error", "Supported files: .cdt, .tzx, .sna");
  return false;
}


// programs included in the firmware (programs.h, made by tools/make_programs.py)
static bool loadIncludedProgram()
{
  constexpr int SIZE = 2560;
  auto items = (char *) malloc(SIZE);
  if (!items)
    return false;
  items[0] = 0;
  for (int i = 0; i < IncludedProgramsCount; ++i) {
    auto const & p = IncludedPrograms[i];
    char item[128];
    snprintf(item, sizeof(item), "%s%s - %s", i ? ";" : "", p.title, p.description);
    strlcat(items, item, SIZE);
  }
  int s = ibox.menu("Included Programs", "Free programs, on tape", items);
  free(items);
  if (s < 0)
    return false;
  auto const & p = IncludedPrograms[s];
  char title[80];
  snprintf(title, sizeof(title), "%s, by %s", p.title, p.author);
  if (p.keys[0] && ibox.message(title, p.keys, "Cancel", "Run") != InputResult::Enter)
    return false;
  if (!machine->tape()->open(p.tape, p.size))
    return false;
  strlcpy(tapeName, p.title, sizeof(tapeName));
  if (p.joystick)
    joystickKeys = true;    // not saved: only for this session
  autoRunTape();
  return true;
}


static void saveSnapshot()
{
  if (!SDCardMounted) {
    ibox.message("Save Snapshot", "No SD card");
    return;
  }
  char name[64] = "SNAPSHOT.SNA";
  if (ibox.textInput("Save Snapshot", "File name (SD card root)", name, sizeof(name) - 1) != InputResult::Enter || !name[0])
    return;
  if (!hasExtension(name, ".sna"))
    strlcat(name, ".SNA", sizeof(name));
  char path[MAXPATH];
  snprintf(path, sizeof(path), "%s/%s", SD_MOUNT_PATH, name);
  if (!machine->saveSnapshot(path))
    ibox.message("Error", "Unable to save the snapshot");
}


static int menu(char const * title, char const * text, char const * const * names, int count)
{
  char items[256] = "";
  for (int i = 0; i < count; ++i) {
    if (i)
      strlcat(items, ";", sizeof(items));
    strlcat(items, names[i], sizeof(items));
  }
  return ibox.menu(title, text, items);
}


static void selectKeyboardLayout()
{
  int sel = menu("Keyboard Layout", "Layout of the PC keyboard", SupportedLayouts::names(), SupportedLayouts::count());
  if (sel >= 0) {
    kbdLayout = sel;
    preferences.putInt("layout", kbdLayout);
    applyKeyboardLayout();
  }
}


static void selectBrand()
{
  int sel = menu("Brand", "Name shown at power on (jumpers of the board)", BrandNames, 8);
  if (sel >= 0) {
    brand = (Brand) sel;
    preferences.putInt("brand", sel);
    machine->setBrand(brand);
    machine->reset();
  }
}


static void toggle(bool * value, char const * key)
{
  *value = !*value;
  preferences.putBool(key, *value);
}


static void emulatorMenu()
{
  playSound(false);
  disableCPCVideo();
  printerStep(true);
  // the menu needs the memory of the CPC picture
  machine->video()->end();
  beginUI();

  bool done = false;
  while (!done) {
    auto tape = machine->tape();
    char tapeState[96] = "empty";
    if (tape->isOpen())
      snprintf(tapeState, sizeof(tapeState), "%.36s, block %d of %d", tapeName, fabgl::imin(tape->currentBlock() + 1, tape->blockCount()), tape->blockCount());
    char items[1000];
    snprintf(items, sizeof(items),
             "Continue;"
             "Included Programs;"
             "Load Program and Run (CDT, TZX, SNA);"
             "Tape: %s - Insert...;"
             "Tape: PLAY key %s;"
             "Tape: Rewind;"
             "Tape: Eject;"
             "Save Snapshot (SNA);"
             "Monitor: %s (F11);"
             "Scan Lines: %s;"
             "Border: %s;"
             "Joystick on the Keyboard: %s;"
             "Keyboard Layout: %s;"
             "Instant Tape Loading: %s;"
             "Fast Tape Loading: %s;"
             "CRTC: %s;"
             "Brand: %s (reset);"
             "Reset CPC 464;"
             "Restart Emulator",
             tapeState,
             machine->playPressed() ? "down" : "up",
             monitor == AmstradCPCMonitor::Color ? "Color (CTM 644)" : "Green (GT 65)",
             scanLines ? "on" : "off",
             fullBorder ? "full" : "small, larger picture",
             joystickKeys ? "Cursor keys, left ALT" : "off",
             SupportedLayouts::names()[kbdLayout],
             instantLoad ? "on" : "off",
             fastLoad ? "on" : "off",
             CRTCType ? "type 1 (UM6845R)" : "type 0 (HD6845S)",
             BrandNames[(int) brand]);
    int s = ibox.menu("", "Amstrad CPC 464 Emulator", items);
    switch (s) {
      case 1:
        done = loadIncludedProgram();
        break;
      case 2:
        done = loadProgram();
        break;
      case 3:
      {
        char path[MAXPATH] = "";
        if (selectFile("Insert Tape (CDT, TZX)", path))
          insertTape(path);
        break;
      }
      case 4:
        machine->pressPlay(!machine->playPressed());
        break;
      case 5:
        tape->rewind();
        break;
      case 6:
        tape->close();
        tapeName[0] = 0;
        break;
      case 7:
        saveSnapshot();
        break;
      case 8:
        monitor = monitor == AmstradCPCMonitor::Color ? AmstradCPCMonitor::Green : AmstradCPCMonitor::Color;
        preferences.putInt("monitor", (int) monitor);
        break;
      case 9:
        toggle(&scanLines, "scanlines");
        break;
      case 10:
        toggle(&fullBorder, "border");
        break;
      case 11:
        toggle(&joystickKeys, "joy");
        break;
      case 12:
        selectKeyboardLayout();
        break;
      case 13:
        toggle(&instantLoad, "instant");
        machine->enableTapeTraps(instantLoad);
        break;
      case 14:
        toggle(&fastLoad, "fast");
        break;
      case 15:
        CRTCType ^= 1;
        preferences.putInt("crtc", CRTCType);
        machine->video()->setCRTCType(CRTCType);
        break;
      case 16:
        selectBrand();
        break;
      case 17:
        machine->reset();
        done = true;
        break;
      case 18:
        esp_restart();
        break;
      default:
        done = true;
        break;
    }
  }

  ibox.end();
  if (!machine->video()->begin()) {
    printf("Not enough memory for the picture\n");
    esp_restart();
  }
  auto keyboard = fabgl::PS2Controller::keyboard();
  if (keyboard)
    keyboard->enableVirtualKeys(true, true);
  releaseKeys();
  enableCPCVideo();
  playSound(true);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// ROM


// reads the ROM file. Returns nullptr when it doesn't exist or isn't the ROM of a CPC 464 (*wrong = true).
// PSRAM when available. ESP32 < rev.3: a store to PSRAM followed by a load may be lost without the compiler workaround
// (disabled for speed, see sdkconfig.defaults): the file is read into internal RAM and copied a word at a time with MEMW
static uint8_t * loadROM(char const * path, bool * wrong)
{
  struct stat st;
  if (stat(path, &st) != 0)
    return nullptr;
  *wrong = true;
  if (st.st_size != ROM_SIZE)
    return nullptr;
  auto f = fopen(path, "rb");
  if (!f)
    return nullptr;
  auto data = (uint8_t *) heap_caps_malloc(ROM_SIZE, INTERNAL_CAPS);
  if (data && (fread(data, 1, ROM_SIZE, f) != ROM_SIZE || !Machine::validROM(data))) {
    heap_caps_free(data);
    data = nullptr;
  }
  fclose(f);
  if (data) {
    *wrong = false;
    auto psram = (uint32_t volatile *) heap_caps_malloc(ROM_SIZE, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    if (psram) {
      auto src = (uint32_t const *) data;
      for (int i = 0; i < ROM_SIZE / 4; ++i) {
        psram[i] = src[i];
        ASM_MEMW
      }
      heap_caps_free(data);
      data = (uint8_t *) psram;
    }
  }
  return data;
}


// the ROM copied by the user into the SD card, or the one downloaded in the internal flash (SPIFFS)
static uint8_t * findROM(bool * wrong)
{
  uint8_t * r = nullptr;
  if (SDCardMounted)
    r = loadROM(SD_MOUNT_PATH "/" ROM_NAME, wrong);
  if (!r) {
    bool w = false;
    r = loadROM(SPIFFS_MOUNT_PATH "/" ROM_NAME, &w);
    *wrong = !r && (*wrong || w);
  }
  return r;
}


// The ROM is copyrighted (Amstrad and Locomotive Software, not free software): the user is
// asked before the download. Returns only when there is a ROM: otherwise the emulator can't start
static void downloadROM(bool wrong)
{
  auto wifi = new fabgl::WiFiManager(&preferences);
  beginUI();
  while (true) {
    if (ibox.message(wrong ? "The ROM file is not valid" : "Amstrad CPC 464 ROM not found",
                     "Do you want to download it (32 KB, WiFi)?", "No", "Download") == InputResult::Enter) {
      if (wifi->check(&ibox)) {
        // internal flash: no SD card needed
        char const * path = SPIFFS_MOUNT_PATH "/" ROM_NAME;
        unlink(path);
        fabgl::Downloader downloader;
        downloader.setResume(false);
        if (downloader.download(&ibox, ROM_URL, path) == fabgl::DownloadResult::OK) {   // shows the errors
          bool bad = false;
          if (loadROM(path, &bad)) {
            ibox.setAutoOK(2);
            ibox.message("Amstrad CPC 464", "ROM downloaded. Restarting...");
            esp_restart();
          }
          unlink(path);
          ibox.message("Error", "The downloaded file is not a CPC 464 ROM");
        }
        wifi->disconnect();
      }
    } else {
      ibox.message("Amstrad CPC 464", "Or copy " ROM_NAME " (32 KB) into the root of the SD card", nullptr, "Retry");
      if (!SDCardMounted)
        SDCardMounted = FileBrowser::mountSDCard(false, SD_MOUNT_PATH, 8);
      bool w = false;
      if (findROM(&w))
        esp_restart();
      wrong = w;
    }
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// emulation


static void emulationTask(void * arg)
{
  auto ROM = (uint8_t const *) arg;

  machine = new Machine;
#if !FABGL_HAS_VGA
  // the captured pictures (80 KB) are read by the view task, not by an interrupt
  machine->video()->setFrameCaps(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
#endif
  if (!machine->begin(ROM, INTERNAL_RESERVE)) {
    printf("Not enough memory\n");
    vTaskDelete(nullptr);
  }
  machine->setBrand(brand);
  machine->video()->setCRTCType(CRTCType);
  machine->enableTapeTraps(instantLoad);
  machine->pressPlay(true);
  machine->setSoundCallback(nullptr, soundCallback);
  if (SDCardMounted) {
    machine->setSaveFile(SAVE_TAPE);
    machine->setPrinterCallback(nullptr, printerCallback);
  }

  printf("Amstrad CPC 464. Free internal RAM %d bytes (largest block %d)\n",
         (int) heap_caps_get_free_size(INTERNAL_CAPS), (int) heap_caps_get_largest_free_block(INTERNAL_CAPS));

  enableCPCVideo();

  if (soundGenerator) {
    soundGenerator->attach(&cpcSound);
    cpcSound.enable(true);
    soundGenerator->play(true);
  }

  int64_t frameTime = esp_timer_get_time();
  int64_t statTime  = frameTime;
  int64_t busyTime  = 0;
  int     slices    = 0;

  while (true) {
    int64_t start = esp_timer_get_time();
    processGamepad();
    processKeyboard();

    // no real time while a tape is loading (if enabled) and while the machine boots before typing RUN"
    bool fast = (fastLoad && (machine->tapeLoading() || machine->tapeWaiting())) || (autoTyping() && autoIndex == 0);
    cpcSound.setMuted(fast);
    machine->setFast(fast);

    machine->runSlice();
    printerStep(false);
    ++slices;

    int64_t now = esp_timer_get_time();
    busyTime += now - start;
    if (fast) {
      frameTime = now;
      // the other tasks of this core (drawing, USB, Bluetooth) need some time
      if ((slices & 15) == 0)
        vTaskDelay(1);
    } else if (soundGenerator) {
      // paced by the sound output: a slice is run when less than three are queued
      int64_t limit = now + 100000;
      while (cpcSound.queued() > 3 * SLICE_SAMPLES && esp_timer_get_time() < limit)
        vTaskDelay(1);
    } else {
      frameTime += SLICE_MICROS;
      if (frameTime > now) {
        int64_t wait = frameTime - now;
        if (wait >= 2000)
          vTaskDelay(pdMS_TO_TICKS(wait / 1000));
      } else if (now - frameTime > 100000)
        frameTime = now;
    }

    if (now - statTime >= 5000000) {
      printf("%d frames/s (CPC 50), %d us per frame\n", (int) (slices * 1000000LL / (now - statTime)), (int) (busyTime / slices));
      statTime = now;
      busyTime = 0;
      slices   = 0;
    }

    if (menuRequest) {
      menuRequest = false;
      emulatorMenu();
      statTime = frameTime = esp_timer_get_time();
      busyTime = 0;
      slices   = 0;
    }
  }
}


extern "C" void app_main()
{
  preferences.begin("CPC464", false);
  loadSettings();

  // ESP32: PS/2 keyboard and mouse. ESP32-S3: Bluetooth LE (also gamepads)
#if CONFIG_BT_NIMBLE_ENABLED
  fabgl::BLEHIDHost::setGamepadEnabled(true);
#endif
  fabgl::PS2Controller::begin(fabgl::PS2Preset::KeyboardPort0_MousePort1, fabgl::KbdMode::CreateVirtualKeysQueue);   // the mouse drives the menu
  applyKeyboardLayout();

#if !FABGL_HAS_VGA
  // the whole panel: 480x320 (FNK0104) or 800x480 (FNK0115), frame buffer in PSRAM
  tft.setFrameBufferCaps(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  fabgl::beginDisplay16(&tft, nullptr);
  graphicsAdapter.setDisplay(&tft);
#endif

  SDCardMounted = FileBrowser::mountSDCard(false, SD_MOUNT_PATH, 8);
  if (!SDCardMounted)
    printf("No SD card\n");
  if (!FileBrowser::mountSPIFFS(true, SPIFFS_MOUNT_PATH))
    printf("SPIFFS not mounted\n");

  bool wrong = false;
  auto ROM = findROM(&wrong);
  if (!ROM)
    downloadROM(wrong);    // doesn't return

  // the ROM is in RAM: SPIFFS is no longer needed
  FileBrowser::unmountSPIFFS();

  // DAC on ESP32, the codec or amplifier of the board on ESP32-S3 (SoundI2SConfig)
  soundGenerator = new SoundGenerator(SAMPLE_RATE);

#if FABGL_HAS_VGA
  // the emulation runs on the core without the VGA interrupt
  int core = fabgl::CoreUsage::quietCore();
#else
  // TFT: the emulation on the core without the view task (and the LCD interrupt of RGB panels)
  int core = graphicsAdapter.scanlineView()->taskCore() ^ 1;
#endif
  xTaskCreatePinnedToCore(emulationTask, "cpc464", 8192, ROM, 5, nullptr, core);
  vTaskDelete(nullptr);
}
