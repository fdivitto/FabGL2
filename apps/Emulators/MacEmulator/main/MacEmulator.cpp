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
        * the ROM image (not included, copyright Apple): a file with extension ".rom", 64 KB (Macintosh 128K/512K,
          400K disks) or 128 KB (Macintosh 512Ke/Plus, 800K disks). Bigger files: the first 128 KB are used.
          The ROM of each machine is found by its checksum, or named in the configuration.
        * disk images: raw 400K/800K images (".dsk", ".img", ".image") or Disk Copy 4.2 images
        * "macconfs.txt", the machine configurations (created with some predefined machines, see mconf.h)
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
// TFT display (ESP32-S3): the display task converts the changed lines of the Macintosh screen into the 16 color
// frame buffer of the TFT controller, which sends the changed rows to the panel


fabgl::TFT16Controller tft;

enum class DisplayMode { Fit, OneToOne };

static constexpr int TFT_W = 480;
static constexpr int TFT_H = 320;
static constexpr int MAC_W = 512;
static constexpr int MAC_H = mac::VISIBLE_LINES;   // 342
static constexpr int MAC_ROWBYTES = MAC_W / 8;

static DisplayMode     displayMode    = DisplayMode::Fit;
static volatile bool   displayEnabled = false;
static volatile bool   displayReset   = true;      // convert all lines at the next update
static TaskHandle_t    displayTaskHandle;
static SemaphoreHandle_t displayMutex;             // held while the display task converts a frame

static uint8_t   shownFrame[MAC_ROWBYTES * MAC_H]; // copy of the Macintosh screen as converted the last time
static bool      changedLine[MAC_H];

// Fit: horizontal filter, output pixel x covers source pixels fitSrcX[x] (weight fitW0[x] / 16) and fitSrcX[x] + 1
static uint16_t  fitSrcX[TFT_W];
static uint8_t   fitW0[TFT_W];
// Fit: vertical filter, output row y covers up to 3 source rows from fitSrcY[y] (weights in 1/342)
static uint16_t  fitSrcY[TFT_H];
static uint16_t  fitWY[TFT_H][3];
// Fit: cache of horizontally filtered source rows (black coverage 0..16 of each output column)
static constexpr int HCACHE = 4;
static uint8_t   hRows[HCACHE][TFT_W];
static int       hRowTag[HCACHE];

// 1:1: window position (pan X in bytes, pan Y in lines) and source byte -> 8 pixels (4 frame buffer bytes)
static int       panX, panY;
static uint32_t  byteToPixels[256];


static void setGrayPalette()
{
  for (int i = 0; i < 16; ++i)
    tft.setPaletteItem(i, RGB888(i * 17, i * 17, i * 17));
}


static void initDisplayTables()
{
  // horizontal: source pixel = 15 units, output pixel = 16 units (512 -> 480)
  for (int x = 0; x < TFT_W; ++x) {
    int a  = x * 16;
    int s0 = a / 15;
    fitSrcX[x] = s0;
    fitW0[x]   = fabgl::imin(15 * (s0 + 1), a + 16) - a;
  }
  // vertical: source row = 320 units, output row = 342 units (342 -> 320)
  for (int y = 0; y < TFT_H; ++y) {
    int a  = y * MAC_H;
    int b  = a + MAC_H;
    int r0 = a / TFT_H;
    fitSrcY[y] = r0;
    for (int i = 0; i < 3; ++i) {
      int r  = r0 + i;
      int w  = fabgl::imin(b, (r + 1) * TFT_H) - fabgl::imax(a, r * TFT_H);
      fitWY[y][i] = (r < MAC_H && w > 0) ? w : 0;
    }
  }
  // 1:1: Macintosh bit 1 = black = palette index 0, white = 15. Left pixel in the high nibble
  for (int v = 0; v < 256; ++v) {
    uint8_t b[4];
    for (int k = 0; k < 4; ++k) {
      int p0 = (v & (0x80 >> (2 * k))) ? 0 : 15;
      int p1 = (v & (0x40 >> (2 * k))) ? 0 : 15;
      b[k] = (p0 << 4) | p1;
    }
    memcpy(&byteToPixels[v], b, 4);
  }
}


// black coverage (0..16) of each output column for the source row r
static uint8_t const * hFilteredRow(int r)
{
  int slot = r % HCACHE;
  uint8_t * dst = hRows[slot];
  if (hRowTag[slot] != r) {
    hRowTag[slot] = r;
    uint8_t const * src = shownFrame + r * MAC_ROWBYTES;
    for (int x = 0; x < TFT_W; ++x) {
      int s  = fitSrcX[x];
      int w0 = fitW0[x];
      int b0 = (src[s >> 3] >> (7 - (s & 7))) & 1;
      int s1 = s + 1;
      int b1 = s1 < MAC_W ? (src[s1 >> 3] >> (7 - (s1 & 7))) & 1 : 0;
      dst[x] = b0 * w0 + b1 * (16 - w0);
    }
  }
  return dst;
}


static void convertFitRow(int y)
{
  constexpr int SCALE = 16 * MAC_H;
  uint8_t const * h[3];
  int w[3];
  int n = 0;
  for (int i = 0; i < 3; ++i)
    if (fitWY[y][i]) {
      h[n] = hFilteredRow(fitSrcY[y] + i);
      w[n] = fitWY[y][i];
      ++n;
    }
  uint8_t * dst = tft.getScanline(y);
  for (int x = 0; x < TFT_W; x += 2) {
    int c0 = 0, c1 = 0;
    for (int i = 0; i < n; ++i) {
      c0 += h[i][x] * w[i];
      c1 += h[i][x + 1] * w[i];
    }
    int g0 = 15 - (c0 * 15 + SCALE / 2) / SCALE;
    int g1 = 15 - (c1 * 15 + SCALE / 2) / SCALE;
    dst[x >> 1] = (g0 << 4) | g1;
  }
}


static void convertOneToOneRow(int y)
{
  uint8_t const * src = shownFrame + (y + panY) * MAC_ROWBYTES + panX;
  uint8_t * dst = tft.getScanline(y);
  for (int i = 0; i < TFT_W / 8; ++i, dst += 4)
    memcpy(dst, &byteToPixels[src[i]], 4);
}


// moves the 1:1 window when the pointer gets near its borders. Returns true when it moved
static bool updatePan()
{
  constexpr int MARGIN = 32;
  // low memory global Mouse (0x830): current pointer position, big endian v, h
  uint8_t const * m = machine->RAM() + 0x830;
  int v = fabgl::tclamp((m[0] << 8) | m[1], 0, MAC_H - 1);
  int h = fabgl::tclamp((m[2] << 8) | m[3], 0, MAC_W - 1);
  int px = panX, py = panY;
  if (h < panX * 8 + MARGIN)
    px = (h - MARGIN) / 8;
  else if (h >= panX * 8 + TFT_W - MARGIN)
    px = (h - (TFT_W - MARGIN) + 8) / 8;
  if (v < panY + MARGIN)
    py = v - MARGIN;
  else if (v >= panY + TFT_H - MARGIN)
    py = v - (TFT_H - MARGIN) + 1;
  px = fabgl::tclamp(px, 0, (MAC_W - TFT_W) / 8);
  py = fabgl::tclamp(py, 0, MAC_H - TFT_H);
  bool moved = px != panX || py != panY;
  panX = px;
  panY = py;
  return moved;
}


static void markRows(int y1, int y2)
{
  if (y1 <= y2)
    tft.markDirty(fabgl::Rect(0, y1, TFT_W - 1, y2));
}


static void updateDisplay()
{
  bool all = displayReset;
  displayReset = false;

  // compare and copy the changed lines (the emulation may write the screen meanwhile: compare a copy)
  uint8_t const * frame = machine->frameBuffer();
  bool any = all;
  for (int r = 0; r < MAC_H; ++r) {
    uint32_t line[MAC_ROWBYTES / 4];
    memcpy(line, frame + r * MAC_ROWBYTES, MAC_ROWBYTES);
    uint8_t * shown = shownFrame + r * MAC_ROWBYTES;
    changedLine[r] = all || memcmp(line, shown, MAC_ROWBYTES) != 0;
    if (changedLine[r]) {
      memcpy(shown, line, MAC_ROWBYTES);
      any = true;
    }
  }

  if (displayMode == DisplayMode::OneToOne) {
    if (updatePan())
      all = any = true;
    if (!any)
      return;
    int runStart = -1;
    for (int y = 0; y < TFT_H; ++y) {
      if (all || changedLine[y + panY]) {
        convertOneToOneRow(y);
        if (runStart < 0)
          runStart = y;
      } else if (runStart >= 0) {
        markRows(runStart, y - 1);
        runStart = -1;
      }
    }
    if (runStart >= 0)
      markRows(runStart, TFT_H - 1);
  } else {
    if (!any)
      return;
    for (int i = 0; i < HCACHE; ++i)
      hRowTag[i] = -1;
    int runStart = -1;
    for (int y = 0; y < TFT_H; ++y) {
      int r = fitSrcY[y];
      bool changed = changedLine[r] || (fitWY[y][1] && changedLine[r + 1]) || (fitWY[y][2] && changedLine[r + 2]);
      if (changed) {
        convertFitRow(y);
        if (runStart < 0)
          runStart = y;
      } else if (runStart >= 0) {
        markRows(runStart, y - 1);
        runStart = -1;
      }
    }
    if (runStart >= 0)
      markRows(runStart, TFT_H - 1);
  }
}


static void displayTask(void * arg)
{
  while (true) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    xSemaphoreTake(displayMutex, portMAX_DELAY);
    if (displayEnabled)
      updateDisplay();
    xSemaphoreGive(displayMutex);
  }
}


// starts showing the Macintosh screen (after the UI)
static void enableDisplay()
{
  setGrayPalette();
  displayReset   = true;
  displayEnabled = true;
}


// stops the conversion of the Macintosh screen (waits for the current one) before the UI uses the display
static void disableDisplay()
{
  xSemaphoreTake(displayMutex, portMAX_DELAY);
  displayEnabled = false;
  xSemaphoreGive(displayMutex);
}


static void setDisplayMode(DisplayMode mode)
{
  displayMode  = mode;
  displayReset = true;
  preferences.putInt("display", (int) mode);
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
        setDisplayMode(displayMode == DisplayMode::Fit ? DisplayMode::OneToOne : DisplayMode::Fit);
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


#include "launcher.h"


// the launcher: select a machine configuration, edit them, browse files. Sets romFile, diskFile and RAMSize
static void selectMachine()
{
  MachineConf mconf;
  int idx     = preferences.getInt("dconf", 0);
  int autoRun = 6;    // seconds

  for (bool showLauncher = true; showLauncher; ) {

    loadMachineConfiguration(&mconf);

    LauncherApp launcher(&mconf, idx, autoRun);
    launcher.run(ibox.getDisplayController());
    idx     = launcher.selected;
    autoRun = 0;

    switch (launcher.action) {
      case LauncherAction::Run:
        showLauncher = false;
        break;
      case LauncherAction::Edit:
        editConfigDialog(&ibox, &mconf, idx);
        break;
      case LauncherAction::New:
        newConfigDialog(&ibox, &mconf, idx < 0 ? 0 : idx);
        break;
      case LauncherAction::Remove:
        delConfigDialog(&ibox, &mconf, idx);
        break;
      case LauncherAction::Files:
        ibox.folderBrowser("Browse Files", SD_MOUNT_PATH);
        break;
    }
  }

  preferences.putInt("dconf", idx);

  auto conf = mconf.getItem(idx);
  findROM(conf, romFile);
  for (int i = 0; i < mac::DRIVES; ++i) {
    if (conf->disk[i])
      SDPath(diskFile[i], conf->disk[i]);
    else
      diskFile[i][0] = 0;
  }
  RAMSize = conf->RAMKB() * 1024;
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
  disableDisplay();
#endif
  beginUI(MENU_WIDTH, MENU_HEIGHT, MENU_COLORS);

  char items[4 * MAXPATH];
  snprintf(items, sizeof(items), "Continue;Insert Disk (Internal);Insert Disk (External);Eject Disk (Internal);Eject Disk (External);"
                                 "Interrupt Switch;Restart Macintosh;Restart Emulator"
#if !FABGL_HAS_VGA
                                 ";Display: %s (F11)", displayMode == DisplayMode::Fit ? "1:1, follow the pointer" : "fit to screen"
#endif
                                 );
  int s = ibox.menu("", "Macintosh Emulator", items);
  switch (s) {
    case 1:
    case 2:
    {
      int drive = s - 1;
      char path[MAXPATH];
      strcpy(path, diskFile[drive]);
      if (selectFile("Insert Disk", path)) {
        if (machine->diskInserted(drive)) {
          // the Macintosh should eject it first: swap it anyway (like pulling the disk with a clip)
          machine->ejectDisk(drive);
        }
        if (machine->insertDisk(drive, path))
          strcpy(diskFile[drive], path);
        else if (mac::Machine::diskImageSize(path) == 819200 && !machine->isPlus())
          ibox.message("Error", "800K disk: needs a 512Ke/Plus");
        else
          ibox.message("Error", "Unable to open the disk image (supported: 400K/800K raw images, Disk Copy 4.2)");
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
      setDisplayMode(displayMode == DisplayMode::Fit ? DisplayMode::OneToOne : DisplayMode::Fit);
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
  enableDisplay();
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
  enableDisplay();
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
    xTaskNotifyGive(displayTaskHandle);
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
  tft.begin();
  tft.setResolution(TFT_480x320);
  displayMode  = (DisplayMode) preferences.getInt("display", (int) DisplayMode::Fit);
  displayMutex = xSemaphoreCreateMutex();
  initDisplayTables();
#endif

  beginUI(UI_WIDTH, UI_HEIGHT, UI_COLORS);
  ibox.onInitApp = [&](fabgl::uiApp * app) { theme.apply(app); };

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
  // TFT: the screen conversion runs with the TFT updates (core 0), the emulation alone on core 1
  xTaskCreatePinnedToCore(displayTask, "macdisp", 4096, nullptr, 5, &displayTaskHandle, fabgl::CoreUsage::quietCore());
  xTaskCreatePinnedToCore(emulationTask, "mac", 8192, nullptr, 5, nullptr, fabgl::CoreUsage::quietCore() ^ 1);
#endif
  vTaskDelete(nullptr);
}
