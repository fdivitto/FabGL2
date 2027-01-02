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
  CHIP-8 / SUPER-CHIP / XO-CHIP emulator.

  The 104 programs of the Chip8 Community Archive (Creative Commons 0) are included in the firmware, grouped by kind
  in the launcher. Other programs (.ch8) can be added from the SD card with New (saved in /SD/chip8confs.txt).

  Requirements:
    - PS/2 keyboard, or a Bluetooth LE keyboard (ESP32-S3, or ESP32 when no PS/2 device answers at boot)
    - optional: a Bluetooth LE gamepad (D-pad / left stick, A, B, X, Y)
    - optional: a SD card with more programs

  Keys:
    1 2 3 4 / Q W E R / A S D F / Z X C V   the 16 keys of the CHIP-8 keypad (by position: 1 2 3 C / 4 5 6 D / ...)
    cursor keys, SPACE, CTRL / ALT, ENTER    the directions and buttons A, B, X of the program (like the gamepad)
    F12 or ESC                               menu: restart, speed, back to the programs
    F11                                      restart the program

  The CHIP8 interpreter is fabgl::CHIP8, the picture fabgl::GraphicsAdapter (Emulation::CHIP8): VGA 640x480 (each
  CHIP-8 pixel 5x5) on ESP32, the largest integer scale of the TFT panel on ESP32-S3. The border shows the buzzer, like
  Octo.
*/


#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#include "fabgl.h"
#include "emudevs/CHIP8.h"
#include "emudevs/graphicsadapter.h"
#include "emudevs/machinelauncher.h"
#include "devdrivers/gamecontroller.h"

#include "programs.h"


using fabgl::InputBox;
using fabgl::InputResult;
using fabgl::FileBrowser;
using fabgl::SoundGenerator;
using fabgl::VirtualKey;
using fabgl::VirtualKeyItem;
using fabgl::Preferences;
using fabgl::RGB888;
using fabgl::CHIP8Platform;
using fabgl::CHIP8Quirks;
using fabgl::CHIP8State;


#define SD_MOUNT_PATH        "/SD"
#define CONF_FILENAME        "chip8confs.txt"

// user interface (launcher and menu). VGA: 16 colors need 96 KB of RAM for the frame buffer, freed while the program
// runs. TFT: the whole panel, frame buffer in PSRAM
#define UI_WIDTH             512
#define UI_HEIGHT            384
#define UI_COLORS            16
#define MENU_COLORS          4      // the program menu, while the CHIP-8 memory is allocated (VGA only)

static constexpr char const * Title   = "CHIP-8 Emulator";
static constexpr char const * Credits = "www.fabgl.com - Fabrizio Di Vittorio";


Preferences            preferences;
InputBox               ibox;
fabgl::uiDarkTheme     theme(fabgl::uiThemeAccent::Orange);
fabgl::GraphicsAdapter graphicsAdapter;
fabgl::CHIP8           chip8;
fabgl::CHIP8Sound      chip8Sound;
SoundGenerator *       soundGenerator;
#if !FABGL_HAS_VGA
static fabgl::TFT16Controller tft;
#endif

static bool SDCardMounted = false;



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// configurations of the programs: the included programs (programs.h) and the ones added on the SD card
//
// One program per line, "tag value" pairs (a value with spaces between double quotes):
//   desc    title shown in the list
//   group   arcade, action, puzzle, story, music, demo, tool, user (default)
//   rom     the program file, relative to the SD card root (.ch8, .sc8, .xo8...)
//   prog    name of an included program, used when rom is missing
//   plat    chip8 (default), schip, xochip
//   ipf     speed: instructions per frame, 60 frames per second (default: 15 CHIP-8, 30 SUPER-CHIP, 1000 XO-CHIP)
//   quirks  letters of the interpreter behaviors that are on (default: the ones of the platform, "-" = none):
//           v = VF reset by 8XY1/2/3, s = shifts on VX, l = FX55/FX65 leave I, j = BXNN, c = clip sprites, w = wait vblank
//   colors  six hex RGB colors: background, plane 1, plane 2, both planes, border, border while the buzzer sounds
//   pad     hex keypad keys of the cursor keys / gamepad: up, down, left, right, A, B, X, Y (default 5,8,7,9,6,4,1,C)
//   author, year, event, info, howto    shown in the details
//
// Example (SD card):
//   desc "My Game" rom games/mygame.ch8 plat schip ipf 30 pad 5,8,7,9,6,4,1,C


static const fabgl::MachineConfField ConfFields[] = {
  { "desc",   "Title",    fabgl::MachineConfFieldType::Text },
  { "rom",    "Program",  fabgl::MachineConfFieldType::File, nullptr, nullptr, nullptr, "Program file on the SD card (.ch8), empty in the copy of an included program" },
  { "group",  "Group",    fabgl::MachineConfFieldType::Choice,
    "user=My Programs;arcade=Arcade;action=Action & Adventure;puzzle=Puzzles & Strategy;story=Stories & RPG;"
    "music=Music & Rhythm;demo=Demos & Toys;tool=Tools & Languages", "user", nullptr, nullptr, 190 },
  { "plat",   "Platform", fabgl::MachineConfFieldType::Choice, "chip8=CHIP-8;schip=SUPER-CHIP;xochip=XO-CHIP", "chip8", nullptr, nullptr, 0, true },
  { "ipf",    "Speed",    fabgl::MachineConfFieldType::Text, nullptr, nullptr, nullptr, "Instructions per frame (60 per second), empty = default", 70 },
  { "quirks", "Quirks",   fabgl::MachineConfFieldType::Text, nullptr, nullptr, nullptr, "v s l j c w (see README), empty = platform default", 90, true },
  { "pad",    "Cursor keys", fabgl::MachineConfFieldType::Text, nullptr, nullptr, nullptr, "Keypad keys (hex) of cursor/D-pad up, down, left, right, buttons A, B, X, Y" },
  { "colors", "Colors",   fabgl::MachineConfFieldType::Text, nullptr, nullptr, nullptr, "Hex RGB: background, plane 1, plane 2, both, border, buzzer" },
  { "prog" },
  { "author" },
  { "year" },
  { "event" },
  { "info" },
  { "howto" },
};


static char const * PlatformNames[] = { "CHIP-8", "SUPER-CHIP", "XO-CHIP" };

// default speed (instructions per frame) of each platform
static const int DefaultIPF[] = { 15, 30, 1000 };

// Octo colors: background, plane 1, plane 2, both planes, border, border while the buzzer sounds
static const RGB888 DefaultColors[6] = {
  RGB888(0x99, 0x66, 0x00), RGB888(0xff, 0xcc, 0x00), RGB888(0xff, 0x66, 0x00), RGB888(0x66, 0x22, 0x00),
  RGB888(0x00, 0x00, 0x00), RGB888(0xff, 0xaa, 0x00),
};

static const uint8_t DefaultPad[8] = { 0x5, 0x8, 0x7, 0x9, 0x6, 0x4, 0x1, 0xC };


// settings of the running program
struct ProgramSettings {
  CHIP8Platform platform;
  CHIP8Quirks   quirks;
  int           ipf;
  RGB888        colors[6];
  uint8_t       pad[8];
};


static IncludedProgram const * findIncluded(char const * name)
{
  for (int i = 0; name && i < IncludedProgramsCount; ++i)
    if (strcmp(IncludedPrograms[i].name, name) == 0)
      return &IncludedPrograms[i];
  return nullptr;
}


static bool parseColors(char const * text, RGB888 * colors)
{
  for (int i = 0; i < 6; ++i)
    colors[i] = DefaultColors[i];
  for (int i = 0; text && *text && i < 6; ++i) {
    char * end;
    long v = strtol(text, &end, 16);
    if (end == text)
      return false;
    colors[i] = RGB888((v >> 16) & 0xff, (v >> 8) & 0xff, v & 0xff);
    text = *end == ',' ? end + 1 : end;
  }
  return true;
}


static void parsePad(char const * text, uint8_t * pad)
{
  memcpy(pad, DefaultPad, 8);
  for (int i = 0; text && *text && i < 8; ++i) {
    char * end;
    long v = strtol(text, &end, 16);
    if (end == text)
      break;
    pad[i] = v & 15;
    text = *end == ',' ? end + 1 : end;
  }
}


static void getSettings(fabgl::MachineConfItem * conf, ProgramSettings * s)
{
  s->platform = (CHIP8Platform) conf->choice("plat");
  auto quirks = conf->get("quirks");
  s->quirks = quirks ? CHIP8Quirks::fromLetters(quirks) : CHIP8Quirks::platformDefaults(s->platform);
  s->ipf = conf->getInt("ipf", DefaultIPF[(int) s->platform]);
  parseColors(conf->get("colors"), s->colors);
  parsePad(conf->get("pad"), s->pad);
}


// "5 8 7 9" from the pad keys
static void padKeysText(uint8_t const * pad, int first, int count, char * text, size_t size)
{
  text[0] = 0;
  for (int i = first; i < first + count; ++i) {
    char k[4];
    snprintf(k, sizeof(k), "%s%X", i > first ? " " : "", pad[i]);
    strlcat(text, k, size);
  }
}


// what the launcher shows of a program
static void describeProgram(fabgl::MachineLauncherItem * item)
{
  auto conf = item->conf;
  ProgramSettings s;
  getSettings(conf, &s);

  item->icon = fabgl::LauncherIcon::None;

  char text[160];
  auto author = conf->get("author");
  snprintf(text, sizeof(text), "%s%s%s", PlatformNames[(int) s.platform], author ? ", " : "", author ? author : "");
  static const fabgl::LauncherColor platformColor[] = { fabgl::LauncherColor::Good, fabgl::LauncherColor::Accent, fabgl::LauncherColor::Warning };
  item->setState(platformColor[(int) s.platform], text);

  item->addField("Platform", PlatformNames[(int) s.platform]);
  if (author)
    item->addField("Author", author);
  auto year  = conf->get("year");
  auto event = conf->get("event");
  if (year || event) {
    snprintf(text, sizeof(text), "%s%s%s", year ? year : "", year && event ? ", " : "", event ? event : "");
    item->addField("Released", text);
  }
  snprintf(text, sizeof(text), "%d per frame", s.ipf);
  item->addField("Speed", text);
  // the cursor keys and buttons are translated to keypad keys: show the PC keys first
  char dirs[16];
  padKeysText(s.pad, 0, 4, dirs, sizeof(dirs));
  snprintf(text, sizeof(text), "Cursor keys (%s)", dirs);
  item->addField("Move", text);
  snprintf(text, sizeof(text), "Space = %X, Ctrl = %X", s.pad[4], s.pad[5]);
  item->addField("Buttons", text);

  if (conf->get("prog") && !conf->get("rom")) {
    if (!findIncluded(conf->get("prog")))
      item->setCannotRun("This included program doesn't exist");
  } else if (item->addImage("ROM", true, conf->get("rom")) != fabgl::MachineImageState::Ready)
    item->setCannotRun("The program file is not on the SD card");

  // notes: description and how to play
  auto info  = conf->get("info");
  auto howto = conf->get("howto");
  if (info || howto) {
    char notes[530];
    snprintf(notes, sizeof(notes), "%s%s%s", info ? info : "", info && howto ? "\n" : "", howto ? howto : "");
    item->setNotes(notes);
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// user interface


static void beginUI(int colors = UI_COLORS)
{
#if FABGL_HAS_VGA
  ibox.begin(VGA_640x480_60Hz, UI_WIDTH, UI_HEIGHT, colors);
  if (colors == 16 && ibox.getDisplayController()->getViewPortHeight() < UI_HEIGHT) {
    // not enough internal RAM for every line (Bluetooth splits it in small blocks): 4 colors (half the memory)
    ibox.end();
    colors = 4;
    ibox.begin(VGA_640x480_60Hz, UI_WIDTH, UI_HEIGHT, colors);
  }
  if (colors == 16)
    theme.setupPalette(static_cast<fabgl::VGA16Controller *>(ibox.getDisplayController()));
  else
    theme.setupPalette(static_cast<fabgl::VGA4Controller *>(ibox.getDisplayController()));
#else
  // the panel shows the frame buffer of the controller again (not the CHIP-8 screen)
  tft.setExternalFrame(nullptr);
  ibox.begin(&tft);
  theme.setupPalette(&tft);
#endif
  ibox.setBackgroundColor(theme.ink(fabgl::uiThemeInk::Desktop));
  // every dialog gets the theme, with the header on top
  theme.apply(&ibox, Title, Credits);
  auto keyboard = fabgl::PS2Controller::keyboard();
  if (keyboard)
    keyboard->enableVirtualKeys(true, true);
}


static void showKeys()
{
  ibox.menu("Keys", "PC keyboard and gamepad",
            "Keypad 1 2 3 C = keys 1 2 3 4;"
            "Keypad 4 5 6 D = keys Q W E R;"
            "Keypad 7 8 9 E = keys A S D F;"
            "Keypad A 0 B F = keys Z X C V;"
            "Cursor keys, gamepad D-pad = move (usually keypad 5 8 7 9);"
            "SPACE, gamepad A = button A (usually keypad 6);"
            "CTRL or ALT, gamepad B = button B (usually keypad 4);"
            "ENTER, gamepad X = button X;"
            "F11 = restart the program;"
            "F12 or ESC = menu");
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// input


// keypad key of each PS/2 scancode (set 2, by position: layout independent), -1 = none
static int keypadKey(int scancode)
{
  switch (scancode) {
    case 0x16: return 0x1;   // 1
    case 0x1E: return 0x2;   // 2
    case 0x26: return 0x3;   // 3
    case 0x25: return 0xC;   // 4
    case 0x15: return 0x4;   // Q
    case 0x1D: return 0x5;   // W
    case 0x24: return 0x6;   // E
    case 0x2D: return 0xD;   // R
    case 0x1C: return 0x7;   // A
    case 0x1B: return 0x8;   // S
    case 0x23: return 0x9;   // D
    case 0x2B: return 0xE;   // F
    case 0x1A: return 0xA;   // Z
    case 0x22: return 0x0;   // X
    case 0x21: return 0xB;   // C
    case 0x2A: return 0xF;   // V
    default:   return -1;
  }
}


enum PadBits : uint8_t {
  PAD_UP    = 0x01,
  PAD_DOWN  = 0x02,
  PAD_LEFT  = 0x04,
  PAD_RIGHT = 0x08,
  PAD_A     = 0x10,
  PAD_B     = 0x20,
  PAD_X     = 0x40,
  PAD_Y     = 0x80,
};


// pad button of each PS/2 scancode (0xe0 prefix in bit 8)
static uint8_t padBit(int id)
{
  switch (id) {
    case 0x175: return PAD_UP;
    case 0x172: return PAD_DOWN;
    case 0x16B: return PAD_LEFT;
    case 0x174: return PAD_RIGHT;
    case 0x029: return PAD_A;       // SPACE
    case 0x014: case 0x114:         // CTRL
    case 0x011: case 0x111:         // ALT
                return PAD_B;
    case 0x05A: case 0x15A:         // ENTER
                return PAD_X;
    default:    return 0;
  }
}


static uint16_t keypadDown = 0;      // keypad keys held on the keyboard
static uint8_t  padKeyboard = 0;     // pad buttons held on the keyboard
static uint8_t  padGamepad  = 0;     // pad buttons held on the gamepad

enum class Request { None, Menu, Restart };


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


static Request processKeyboard()
{
  Request request = Request::None;
  auto keyboard = fabgl::PS2Controller::keyboard();
  if (!keyboard || !keyboard->isKeyboardAvailable())
    return request;
  VirtualKeyItem item;
  while (keyboard->getNextVirtualKey(&item, 0)) {
    if (item.vk == fabgl::VK_F12 || item.vk == fabgl::VK_ESCAPE) {
      if (!item.down)
        request = Request::Menu;
      continue;
    }
    if (item.vk == fabgl::VK_F11) {
      if (!item.down)
        request = Request::Restart;
      continue;
    }
    bool down;
    int id = scancodeId(item, &down);
    int key = id < 0x100 ? keypadKey(id) : -1;
    if (key >= 0) {
      if (down)
        keypadDown |= 1 << key;
      else
        keypadDown &= ~(1 << key);
    } else if (auto bit = padBit(id)) {
      if (down)
        padKeyboard |= bit;
      else
        padKeyboard &= ~bit;
    }
  }
  return request;
}


#if CONFIG_BT_NIMBLE_ENABLED

static fabgl::GameControllerBLE * gamepad;

static void processGamepad()
{
  if (!gamepad)
    gamepad = new fabgl::GameControllerBLE;
  gamepad->update();
  uint8_t bits = 0;
  if (gamepad->isUp())
    bits |= PAD_UP;
  if (gamepad->isDown())
    bits |= PAD_DOWN;
  if (gamepad->isLeft())
    bits |= PAD_LEFT;
  if (gamepad->isRight())
    bits |= PAD_RIGHT;
  if (gamepad->isButtonA())
    bits |= PAD_A;
  if (gamepad->isButtonB())
    bits |= PAD_B;
  // X and Y: buttons 3 and 4 on most gamepads (4 and 5 on the Xbox controllers)
  if (gamepad->isButton(3) || gamepad->isButton(4))
    bits |= PAD_X;
  if (gamepad->isButton(5))
    bits |= PAD_Y;
  padGamepad = bits;
}

#else

static void processGamepad()
{
}

#endif


static void releaseInput()
{
  keypadDown  = 0;
  padKeyboard = 0;
  padGamepad  = 0;
  chip8.releaseAllKeys();
}


// the keypad of the CHIP-8 from the keyboard and the gamepad
static void updateKeypad(uint8_t const * pad)
{
  uint16_t keys = keypadDown;
  uint8_t  bits = padKeyboard | padGamepad;
  for (int i = 0; i < 8; ++i)
    if (bits & (1 << i))
      keys |= 1 << pad[i];
  for (int k = 0; k < 16; ++k)
    chip8.setKey(k, keys & (1 << k));
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// emulation


static void enableVideo(ProgramSettings const & s)
{
  ibox.end();
#if !FABGL_HAS_VGA
  graphicsAdapter.setDisplay(&tft);
#endif
  graphicsAdapter.setCHIP8Colors(s.colors);
  graphicsAdapter.setCHIP8Border(s.colors[4]);
  graphicsAdapter.setEmulation(fabgl::GraphicsAdapter::Emulation::CHIP8);
  graphicsAdapter.setVideoBuffer(chip8.screen());
  graphicsAdapter.enableVideo(true);
  auto keyboard = fabgl::PS2Controller::keyboard();
  if (keyboard)
    keyboard->enableVirtualKeys(true, true);
}


static void disableVideo()
{
  chip8Sound.silence();
  graphicsAdapter.enableVideo(false);
}


enum class MenuResult { Continue, Back };


// the menu (F12, ESC, end of the program). Returns Back to go back to the programs
static MenuResult programMenu(fabgl::MachineConfItem * conf, ProgramSettings * s, char const * message)
{
  disableVideo();
  // 4 colors on VGA: the 16 color frame buffer doesn't fit next to the CHIP-8 memory and Bluetooth
  beginUI(MENU_COLORS);

  if (message)
    ibox.message(conf->desc(), message);

  MenuResult result = MenuResult::Continue;
  bool done = false;
  while (!done) {
    char items[300];
    snprintf(items, sizeof(items),
             "Continue;"
             "Restart Program (F11);"
             "Speed: %d instructions per frame;"
             "Keys;"
             "Back to the Programs;"
             "Restart Emulator",
             s->ipf);
    int sel = ibox.menu(conf->desc(), PlatformNames[(int) s->platform], items);
    switch (sel) {
      case 1:
        chip8.reset();
        done = true;
        break;
      case 2:
      {
        char value[8];
        snprintf(value, sizeof(value), "%d", s->ipf);
        if (ibox.textInput("Speed", "Instructions per frame (60 frames per second)", value, sizeof(value) - 1) == InputResult::Enter && atoi(value) > 0) {
          s->ipf = atoi(value);
          chip8.setInstructionsPerFrame(s->ipf);
        }
        break;
      }
      case 3:
        showKeys();
        break;
      case 4:
        result = MenuResult::Back;
        done = true;
        break;
      case 5:
        esp_restart();
        break;
      default:
        // Continue (or ESC): a program that ended starts again
        if (chip8.state() != CHIP8State::Running)
          chip8.reset();
        done = true;
        break;
    }
  }

  releaseInput();
  if (result == MenuResult::Continue)
    enableVideo(*s);
  return result;
}


// runs a program until the user goes back to the programs. The user interface is active when it returns
static void runProgram(fabgl::MachineConfItem * conf)
{
  ProgramSettings s;
  getSettings(conf, &s);

  // the program: included (flash) or from the SD card
  void const * data = nullptr;
  int          size = 0;
  uint8_t *    buffer = nullptr;
  if (auto prog = conf->get("rom") ? nullptr : findIncluded(conf->get("prog"))) {
    data = prog->data;
    size = prog->size;
  } else if (auto rom = conf->get("rom")) {
    char path[300];
    conf->conf()->fullPath(rom, path, sizeof(path));
    if (auto f = fopen(path, "rb")) {
      fseek(f, 0, SEEK_END);
      size = ftell(f);
      fseek(f, 0, SEEK_SET);
      if (size > 0 && size <= fabgl::CHIP8::MemorySize - fabgl::CHIP8::ProgramAddress) {
        buffer = (uint8_t *) malloc(size);
        if (buffer && fread(buffer, 1, size, f) == (size_t) size)
          data = buffer;
      }
      fclose(f);
    }
  }

  // the CHIP-8 memory exists only while a program runs: first the user interface frees its frame buffer
  ibox.end();
  char const * error = nullptr;
  chip8.setPlatform(s.platform);   // before begin(): the memory size depends on it
  if (!chip8.begin()) {
    error = "Not enough memory";
  } else {
    chip8.setQuirks(s.quirks);
    chip8.setInstructionsPerFrame(s.ipf);
    if (!data)
      error = "Unable to read the program";
    else if (!chip8.load(data, size))
      error = "The program is too big for the platform";
  }
  if (error) {
    chip8.end();
    free(buffer);
    beginUI();
    ibox.message("Error", error);
    return;
  }

  printf("%s: %s, %d bytes, %d instructions per frame. Free internal RAM %d bytes (largest block %d)\n",
         conf->desc(), PlatformNames[(int) s.platform], size, s.ipf,
         heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL), heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));

  releaseInput();
  enableVideo(s);

  constexpr int64_t FRAME_US = 1000000 / 60;
  int64_t nextFrame = esp_timer_get_time();
  int64_t statTime  = nextFrame;
  int64_t busyTime  = 0;
  int     frames    = 0;
  bool    buzz      = false;

  while (true) {

    int64_t t0 = esp_timer_get_time();

    Request request = processKeyboard();
    processGamepad();
    updateKeypad(s.pad);

    chip8.runFrame();
    chip8Sound.update(&chip8);

    // border: buzzer on / off
    if (chip8.isSoundOn() != buzz) {
      buzz = chip8.isSoundOn();
      graphicsAdapter.setCHIP8Border(s.colors[buzz ? 5 : 4]);
    }

    int64_t now = esp_timer_get_time();
    busyTime += now - t0;
    ++frames;
    if (now - statTime >= 5000000) {
      printf("%d frames/s, emulation %d%% of the time\n", (int) (frames * 1000000LL / (now - statTime)), (int) (busyTime * 100 / (now - statTime)));
      statTime = now;
      busyTime = 0;
      frames   = 0;
    }

    if (request == Request::Restart) {
      chip8.reset();
      releaseInput();
    }

    char message[80] = "";
    if (chip8.state() == CHIP8State::Exited)
      strcpy(message, "The program ended");
    else if (chip8.state() == CHIP8State::Error)
      snprintf(message, sizeof(message), "Invalid instruction %04X at %04X", chip8.errorOpcode(), chip8.errorAddress());
    else if (chip8.state() == CHIP8State::OutOfMemory)
      strcpy(message, "Out of memory");
    if (message[0])
      printf("%s: %s\n", conf->desc(), message);
    if (request == Request::Menu || message[0]) {
      buzz = false;
      if (programMenu(conf, &s, message[0] ? message : nullptr) == MenuResult::Back)
        break;
      nextFrame = esp_timer_get_time();
      continue;
    }

    // 60 frames per second
    nextFrame += FRAME_US;
    now = esp_timer_get_time();
    if (nextFrame > now) {
      int ms = (int) ((nextFrame - now) / 1000);
      if (ms > 0)
        vTaskDelay(pdMS_TO_TICKS(ms));
    } else if (now - nextFrame > 100000)
      nextFrame = now;   // too late: don't try to catch up
  }

  disableVideo();
  free(buffer);
  chip8.end();

  // back to the 16 color user interface of the launcher (the menu used fewer colors)
  ibox.end();
  beginUI();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////


extern "C" void app_main()
{
  preferences.begin("CHIP8", false);

  // ESP32: PS/2 keyboard (Bluetooth LE when no PS/2 device answers). ESP32-S3: Bluetooth LE. Gamepads: Bluetooth LE
#if CONFIG_BT_NIMBLE_ENABLED
  fabgl::BLEHIDHost::setGamepadEnabled(true);
#endif
  fabgl::PS2Controller::setBluetoothFallback(true);
  fabgl::PS2Controller::begin(fabgl::PS2Preset::KeyboardPort0_MousePort1, fabgl::KbdMode::CreateVirtualKeysQueue);

#if !FABGL_HAS_VGA
  // the whole panel: 480x320 (FNK0104) or 800x480 (FNK0115), frame buffer in PSRAM
  tft.setFrameBufferCaps(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  fabgl::beginDisplay16(&tft, nullptr);
#endif

  SDCardMounted = FileBrowser::mountSDCard(false, SD_MOUNT_PATH, 4);
  if (!SDCardMounted)
    printf("No SD card\n");


  // DAC on ESP32, the codec or amplifier of the board on ESP32-S3
  soundGenerator = new SoundGenerator(16000);
  soundGenerator->attach(&chip8Sound);
  chip8Sound.setVolume(60);
  chip8Sound.enable(true);
  soundGenerator->play(true);

  beginUI();

  fabgl::MachineConf mconf(ConfFields, sizeof(ConfFields) / sizeof(ConfFields[0]), SD_MOUNT_PATH, CONF_FILENAME);
  mconf.setBuiltIn(IncludedConfs);
  fabgl::MachineLauncher launcher(&ibox, &theme, &mconf, Title, Credits);
  launcher.onLoadItem = describeProgram;
  launcher.setListTitle("Programs");
  launcher.setGroupTag("group");
  launcher.addCommand("Keys", VirtualKey::VK_F4, "F4", [&]() { showKeys(); });
  launcher.setHints("Enter run  F2 edit  Ins new  F5 clone  Del remove  F3 files  F4 keys");
  launcher.setStatusText(SDCardMounted ? "SD card: mounted" : "SD card: none");

  int selected = preferences.getInt("dconf", 0);
  while (true) {
    auto conf = launcher.run(selected);
    selected = launcher.selectedIndex();
    preferences.putInt("dconf", selected);
    runProgram(conf);
  }
}
