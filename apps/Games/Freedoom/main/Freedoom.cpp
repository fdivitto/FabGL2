/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - www.fabgl.com
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
  All rights reserved.

  This file is part of FabGL Library.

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


// Freedoom: the PrBoom engine (prboom-go of Retro-Go, main/src) playing the Freedoom IWAD from the SD card.
// This file connects PrBoom to FabGL: VGA output, PS/2 keyboard and mouse, sound effects, SD card.
// ESP32-S3 (FG_TRUECOLOR): TFT output with 65536 colors, Bluetooth LE keyboard and mouse, I2S sound.


#include <stdio.h>
#include <algorithm>
#include <string.h>
#include <sys/stat.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_psram.h"
#if !FABGL_EMULATED
#include "multi_heap.h"
#else
// FabGL Emulator: no separate area (the host heap is not limited)
typedef void * multi_heap_handle_t;
static multi_heap_handle_t multi_heap_register(void *, size_t) { return nullptr; }
static void * multi_heap_malloc(multi_heap_handle_t, size_t) { return nullptr; }
static void multi_heap_free(multi_heap_handle_t, void *) { }
#endif
#include "esp_system.h"
#include "rom/ets_sys.h"

#include "fabgl.h"
#include "network/downloader.h"

#include "doomfabgl.h"


extern "C" void doom_main(char const * iwad);


#ifndef FG_TRUECOLOR
#define FG_TRUECOLOR 0
#endif


// prboom-go runs with 8 KB of stack in Retro-Go. The clipping arrays on the stack grow with the screen width
#if FG_TRUECOLOR
#define DOOM_TASK_STACK  16384
#else
#define DOOM_TASK_STACK  12288
#endif

// core of the Doom task. ESP32: core 1 has the VGA interrupt. ESP32-S3: core 0 has the display and Bluetooth tasks
#define DOOM_CORE   (FG_TRUECOLOR ? 1 : 0)
#define MUSIC_CORE  (DOOM_CORE ^ 1)


#if !FG_TRUECOLOR

// Doom 320x200 is shown inside a 320x240 screen, each Doom pixel is drawn as two VGA pixels (640x240): the two pixels
// get different colors when the Doom color is between two RGB222 levels (horizontal dithering)
// 640x480 timing (accepted by every monitor), each line shown twice
#define DOOM_MODELINE "\"640x240@60Hz\" 25.175 640 656 752 800 240 245 246 262 -HSync -VSync DoubleScan"

#define SCREEN_LINES  240
#define TOP_LINE      ((SCREEN_LINES - FG_SCREEN_HEIGHT) / 2)

fabgl::VGADirectController DisplayController;

#else

fabgl::Display16Controller DisplayController;

#endif

fabgl::PS2Controller       PS2Controller;
fabgl::SoundGenerator      SoundGenerator;



////////////////////////////////////////////////////////////////////////////////////////////////
// video


#if !FG_TRUECOLOR


int fg_screenWidth()    { return FG_SCREEN_WIDTH; }
int fg_screenHeight()   { return FG_SCREEN_HEIGHT; }

void * fg_lightTableMalloc(size_t size)   { return nullptr; }


// frame buffer Doom draws into
static uint8_t *            s_drawBuffer;
// frame buffer shown by the VGA interrupt, allocated in SHOW_CHUNKS blocks (internal RAM has no room for two 64 KB blocks)
#define SHOW_CHUNKS         4
#define SHOW_CHUNK_LINES    (FG_SCREEN_HEIGHT / SHOW_CHUNKS)
static uint8_t *            s_showChunks[SHOW_CHUNKS];
static uint8_t *            s_showRows[FG_SCREEN_HEIGHT];
// Doom color -> two raw VGA pixels (low byte = left pixel), [0] = even Doom lines, [1] = odd lines (pixels swapped)
static uint16_t             s_colorPairs[2][256];
// raw black pixels
static uint32_t             s_black4;


// VGA lines filled by each call of drawScanlines() (more lines = fewer interrupts, 1280 bytes of DMA buffers per line)
#define LINES_PER_CALLBACK  1


// fills LINES_PER_CALLBACK VGA lines (640 raw pixels each, consecutive in memory).
// Raw pixels are stored with the pixel at x in byte x ^ 2
static void IRAM_ATTR drawScanlines(void * arg, uint8_t * dest, int scanLine)
{
  uint32_t * d = (uint32_t *) dest;
  for (int l = 0; l < LINES_PER_CALLBACK; ++l) {
    int y = scanLine + l - TOP_LINE;
    if (y < 0 || y >= FG_SCREEN_HEIGHT) {
      for (int i = 0; i < 640 / 4; ++i)
        *d++ = s_black4;
      continue;
    }
    uint16_t const * pairs = s_colorPairs[y & 1];
    uint32_t const * src   = (uint32_t const *) s_showRows[y];
    for (int i = 0; i < FG_SCREEN_WIDTH / 4; ++i) {
      uint32_t s = *src++;
      // Doom pixels A B C D -> raw words (B | A << 16), (D | C << 16)
      *d++ = pairs[(s >> 8) & 0xff]  | (pairs[s & 0xff] << 16);
      *d++ = pairs[s >> 24]          | (pairs[(s >> 16) & 0xff] << 16);
    }
  }
}


uint8_t * fg_frameBuffer()
{
  return s_drawBuffer;
}


static void showFrame(int redrawnRows)
{
  for (int i = 0; i < SHOW_CHUNKS; ++i)
    memcpy(s_showChunks[i], s_drawBuffer + i * SHOW_CHUNK_LINES * FG_SCREEN_WIDTH, SHOW_CHUNK_LINES * FG_SCREEN_WIDTH);
}


// 0..255 -> two RGB222 levels (0..3): equal when the value is near a level, else the two nearest levels
static void splitLevel(int value, int * a, int * b)
{
  int x    = value * 3;
  int lo   = x / 255;
  int frac = x % 255;
  if (frac < 64) {
    *a = *b = lo;
  } else if (frac > 191) {
    *a = *b = lo + 1;
  } else {
    *a = lo;
    *b = lo + 1;
  }
}


void fg_setPalette(uint8_t const * rgb)
{
  for (int i = 0; i < 256; ++i, rgb += 3) {
    int r1, r2, g1, g2, b1, b2;
    splitLevel(rgb[0], &r1, &r2);
    splitLevel(rgb[1], &g1, &g2);
    splitLevel(rgb[2], &b1, &b2);
    uint16_t p1 = DisplayController.createRawPixel(RGB222(r1, g1, b1));
    uint16_t p2 = DisplayController.createRawPixel(RGB222(r2, g2, b2));
    s_colorPairs[0][i] = p1 | (p2 << 8);
    s_colorPairs[1][i] = p2 | (p1 << 8);
  }
}


static void initVideo()
{
  // frame buffers in internal RAM: the VGA interrupt reads one of them, Doom draws into the other
  printf("Freedoom: internal RAM free %d KB (largest block %d KB)\n",
         (int)(heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) / 1024),
         (int)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) / 1024));
  s_drawBuffer = (uint8_t *) heap_caps_malloc(FG_SCREEN_WIDTH * FG_SCREEN_HEIGHT, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!s_drawBuffer) {
    printf("Freedoom: not enough internal RAM for the frame buffer\n");
    abort();
  }
  memset(s_drawBuffer, 0, FG_SCREEN_WIDTH * FG_SCREEN_HEIGHT);
  for (int i = 0; i < SHOW_CHUNKS; ++i) {
    s_showChunks[i] = (uint8_t *) heap_caps_calloc(1, SHOW_CHUNK_LINES * FG_SCREEN_WIDTH, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!s_showChunks[i]) {
      printf("Freedoom: not enough internal RAM for the frame buffer\n");
      abort();
    }
    for (int j = 0; j < SHOW_CHUNK_LINES; ++j)
      s_showRows[i * SHOW_CHUNK_LINES + j] = s_showChunks[i] + j * FG_SCREEN_WIDTH;
  }

  DisplayController.setDrawScanlineCallback(drawScanlines);
  DisplayController.setScanlinesPerCallBack(LINES_PER_CALLBACK);
  DisplayController.begin();
  DisplayController.setResolution(DOOM_MODELINE);

  uint8_t black = DisplayController.createRawPixel(RGB222(0, 0, 0));
  s_black4 = black | (black << 8) | (black << 16) | (black << 24);

  // gray scale palette until Doom sets its own
  uint8_t pal[768];
  for (int i = 0; i < 256; ++i)
    pal[i * 3] = pal[i * 3 + 1] = pal[i * 3 + 2] = i;
  fg_setPalette(pal);
}


static void clearScreen()
{
  // gray scale palette: 255 = white
  uint8_t pal[768];
  for (int i = 0; i < 256; ++i)
    pal[i * 3] = pal[i * 3 + 1] = pal[i * 3 + 2] = i;
  fg_setPalette(pal);
  for (int i = 0; i < SHOW_CHUNKS; ++i)
    memset(s_showChunks[i], 0, SHOW_CHUNK_LINES * FG_SCREEN_WIDTH);
}


static inline void setPixel(int x, int y, bool on)
{
  s_showRows[y][x] = on ? 255 : 0;
}


static void messageDrawn() { }


#else  // FG_TRUECOLOR


// RGB565 frame buffers in PSRAM: Doom draws into the first, the display shows the second (they may be swapped)
static uint16_t *    s_drawBuffer;
static uint16_t *    s_showBuffer;
static uint8_t * *   s_showRows;      // for each display row the row of s_showBuffer
static int           s_width;         // resolution of Doom
static int           s_height;
static int           s_scale;         // display pixels for each Doom pixel


int fg_screenWidth()    { return s_width; }
int fg_screenHeight()   { return s_height; }


uint8_t * fg_frameBuffer()
{
  return (uint8_t *) s_drawBuffer;
}


// RGB565 light tables: the most accessed memory of the renderer. Taken at the start, later there is no internal block so big
#define LIGHT_TABLE_SIZE  ((32 * 2 + 1) * 256 * sizeof(uint16_t))    // LIGHTROWS (r_main.h) rows of 256 colors
static void * s_lightTable;


void * fg_lightTableMalloc(size_t size)
{
  if (s_lightTable && size <= LIGHT_TABLE_SIZE)
    return s_lightTable;
  void * ptr = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!ptr)
    ptr = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!ptr)
    fg_fatal("Not enough memory");
  return ptr;
}


// SPI panels (big endian pixels), one Doom pixel = one display pixel
static void IRAM_ATTR convertRowSwap(void * context, uint8_t const * row, int x1, int x2, uint16_t * dest)
{
  uint16_t const * src = (uint16_t const *) row + x1;
  int count = x2 - x1 + 1;
  if (((uintptr_t) src & 2) && count) {
    *dest++ = __builtin_bswap16(*src++);
    --count;
  }
  for (; count >= 2; count -= 2, src += 2, dest += 2) {
    uint32_t v = *(uint32_t const *) src;
    dest[0] = __builtin_bswap16(v);
    dest[1] = __builtin_bswap16(v >> 16);
  }
  if (count)
    *dest = __builtin_bswap16(*src);
}


// RGB panels, one Doom pixel = two display pixels (called by the LCD interrupt)
static void IRAM_ATTR convertRowDouble(void * context, uint8_t const * row, int x1, int x2, uint16_t * dest)
{
  uint16_t const * src = (uint16_t const *) row;
  for (int x = x1; x <= x2; ++x)
    *dest++ = src[x >> 1];
}


static void setShownRows()
{
  for (int y = 0; y < s_height * s_scale; ++y)
    s_showRows[y] = (uint8_t *) (s_showBuffer + y / s_scale * s_width);
}


static void showFrame(int redrawnRows)
{
  // the previous frame must be completely sent, Doom draws while it is transferred
  DisplayController.waitUpdate();
  if (redrawnRows > 0) {
    std::swap(s_drawBuffer, s_showBuffer);
    setShownRows();
    int offset = redrawnRows * s_width;
    memcpy(s_drawBuffer + offset, s_showBuffer + offset, (s_height - redrawnRows) * s_width * sizeof(uint16_t));
  } else
    memcpy(s_showBuffer, s_drawBuffer, s_width * s_height * sizeof(uint16_t));
  // marks the whole screen as changed and wakes up the display task at once (markAllDirty() is seen within 10 ms)
  fabgl::Primitive p(fabgl::PrimitiveCmd::Refresh, fabgl::Rect(0, 0, s_width * s_scale - 1, s_height * s_scale - 1));
  DisplayController.addPrimitive(p);
}


static void initVideo()
{
  // 480x320: one Doom pixel for each display pixel. 800x480: 400x240, doubled
  s_scale  = DisplayController.isRGBPanel() ? 2 : 1;
  s_width  = DisplayController.getViewPortWidth()  / s_scale;
  s_height = DisplayController.getViewPortHeight() / s_scale;

  size_t size  = s_width * s_height * sizeof(uint16_t);
  s_drawBuffer = (uint16_t *) heap_caps_aligned_calloc(64, 1, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  s_showBuffer = (uint16_t *) heap_caps_aligned_calloc(64, 1, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  // read by the LCD interrupt
  s_showRows   = (uint8_t * *) heap_caps_malloc(s_height * s_scale * sizeof(uint8_t *), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!s_drawBuffer || !s_showBuffer || !s_showRows) {
    printf("Freedoom: not enough memory for the frame buffers\n");
    abort();
  }
  setShownRows();

  DisplayController.setExternalFrame(s_showRows, s_scale == 1 ? convertRowSwap : convertRowDouble, nullptr);
  printf("Freedoom: %d x %d, 65536 colors\n", s_width, s_height);
}


static void clearScreen()
{
  memset(s_showBuffer, 0, s_width * s_height * sizeof(uint16_t));
}


static inline void setPixel(int x, int y, bool on)
{
  s_showBuffer[y * s_width + x] = on ? 0xffff : 0;
}


static void messageDrawn()
{
  DisplayController.markAllDirty();
}


#endif  // FG_TRUECOLOR


// draws a text in the shown frame buffer (before Doom starts or on fatal errors)
// long lines are wrapped at the spaces (the screen has room for 40 characters)
static void drawText(int x, int y, char const * text)
{
  auto font = &fabgl::FONT_8x8;
  int const left = x;
  for (; *text; ++text, x += 8) {
    if (*text == ' ' && x > left) {
      int wordLen = strcspn(text + 1, " \n");
      if (x + 8 + wordLen * 8 > fg_screenWidth() - left) {
        x = left - 8;
        y += 10;
        continue;
      }
    }
    if (*text == '\n') {
      x = left - 8;
      y += 10;
      continue;
    }
    uint8_t const * glyph = font->data + (uint8_t)(*text) * 8;
    for (int gy = 0; gy < 8; ++gy)
      for (int gx = 0; gx < 8; ++gx)
        if (x + gx >= 0 && x + gx < fg_screenWidth() && y + gy >= 0 && y + gy < fg_screenHeight())
          setPixel(x + gx, y + gy, glyph[gy] & (0x80 >> gx));
  }
}


static void showMessage(char const * text)
{
  clearScreen();
  drawText(8, 8, text);
  messageDrawn();
}


// CPU time used by the music rendering (microseconds since the last statistics)
static volatile uint32_t  s_musicTimeUS;

static void printStaticAreaInfo();


void fg_present(int redrawnRows)
{
  showFrame(redrawnRows);

  // statistics on the serial console every 5 seconds
  static int64_t  statStart  = 0;
  static int      statFrames = 0;
  int64_t now = esp_timer_get_time();
  ++statFrames;
  if (statStart == 0) {
    statStart  = now;
    statFrames = 0;
  } else if (now - statStart >= 5000000) {
    printf("Freedoom: %.1f fps, music %.1f%% of core %d, internal free %d KB (largest %d KB), PSRAM free %d KB (largest %d KB)\n",
           statFrames * 1000000.0 / (now - statStart),
           s_musicTimeUS * 100.0 / (now - statStart), MUSIC_CORE,
           (int)(heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) / 1024),
           (int)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) / 1024),
           (int)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
           (int)(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) / 1024));
    printStaticAreaInfo();
    statStart  = now;
    statFrames = 0;
    s_musicTimeUS = 0;
  }
}


void fg_fatal(char const * message)
{
  printf("Freedoom: %s\n", message);
  showMessage(message);
  while (true)
    vTaskDelay(1000);
}



////////////////////////////////////////////////////////////////////////////////////////////////
// input


// Doom key codes (doomdef.h)
enum {
  KEYD_RIGHTARROW = 0xae,
  KEYD_LEFTARROW  = 0xac,
  KEYD_UPARROW    = 0xad,
  KEYD_DOWNARROW  = 0xaf,
  KEYD_ESCAPE     = 27,
  KEYD_ENTER      = 13,
  KEYD_TAB        = 9,
  KEYD_F1         = 0x80 + 0x3b,
  KEYD_F11        = 0x80 + 0x57,
  KEYD_F12        = 0x80 + 0x58,
  KEYD_BACKSPACE  = 127,
  KEYD_PAUSE      = 0xff,
  KEYD_RSHIFT     = 0x80 + 0x36,
  KEYD_RCTRL      = 0x80 + 0x1d,
  KEYD_RALT       = 0x80 + 0x38,
  KEYD_CAPSLOCK   = 0xba,
  KEYD_INSERT     = 0xd2,
  KEYD_HOME       = 0xc7,
  KEYD_PAGEUP     = 0xc9,
  KEYD_PAGEDOWN   = 0xd1,
  KEYD_DEL        = 0xc8,
  KEYD_END        = 0xcf,
};


static int doomKey(fabgl::VirtualKey vk)
{
  using namespace fabgl;
  if (vk >= VK_a && vk <= VK_z)
    return 'a' + (vk - VK_a);
  if (vk >= VK_A && vk <= VK_Z)
    return 'a' + (vk - VK_A);
  if (vk >= VK_0 && vk <= VK_9)
    return '0' + (vk - VK_0);
  if (vk >= VK_F1 && vk <= VK_F10)
    return KEYD_F1 + (vk - VK_F1);
  switch (vk) {
    case VK_UP:          case VK_KP_UP:       return KEYD_UPARROW;
    case VK_DOWN:        case VK_KP_DOWN:     return KEYD_DOWNARROW;
    case VK_LEFT:        case VK_KP_LEFT:     return KEYD_LEFTARROW;
    case VK_RIGHT:       case VK_KP_RIGHT:    return KEYD_RIGHTARROW;
    case VK_ESCAPE:                           return KEYD_ESCAPE;
    case VK_RETURN:      case VK_KP_ENTER:    return KEYD_ENTER;
    case VK_TAB:                              return KEYD_TAB;
    case VK_BACKSPACE:                        return KEYD_BACKSPACE;
    case VK_SPACE:                            return ' ';
    case VK_LCTRL:       case VK_RCTRL:       return KEYD_RCTRL;
    case VK_LSHIFT:      case VK_RSHIFT:      return KEYD_RSHIFT;
    case VK_LALT:        case VK_RALT:        return KEYD_RALT;
    case VK_F11:                              return KEYD_F11;
    case VK_F12:                              return KEYD_F12;
    case VK_PAUSE:                            return KEYD_PAUSE;
    case VK_CAPSLOCK:                         return KEYD_CAPSLOCK;
    case VK_INSERT:      case VK_KP_INSERT:   return KEYD_INSERT;
    case VK_DELETE:      case VK_KP_DELETE:   return KEYD_DEL;
    case VK_HOME:        case VK_KP_HOME:     return KEYD_HOME;
    case VK_END:         case VK_KP_END:      return KEYD_END;
    case VK_PAGEUP:      case VK_KP_PAGEUP:   return KEYD_PAGEUP;
    case VK_PAGEDOWN:    case VK_KP_PAGEDOWN: return KEYD_PAGEDOWN;
    case VK_EQUALS:      case VK_PLUS:        case VK_KP_PLUS:  return '=';
    case VK_MINUS:       case VK_UNDERSCORE:  case VK_KP_MINUS: return '-';
    case VK_COMMA:       case VK_LESS:        return ',';
    case VK_PERIOD:      case VK_GREATER:     return '.';
    case VK_SLASH:       case VK_QUESTION:    return '/';
    case VK_SEMICOLON:   case VK_COLON:       return ';';
    case VK_QUOTE:       case VK_QUOTEDBL:    return '\'';
    case VK_LEFTBRACKET:                      return '[';
    case VK_RIGHTBRACKET:                     return ']';
    case VK_BACKSLASH:                        return '\\';
    case VK_GRAVEACCENT: case VK_TILDE:       return '`';
    // shifted digits (US layout): weapons can be selected while running
    case VK_EXCLAIM:                          return '1';
    case VK_AT:                               return '2';
    case VK_HASH:                             return '3';
    case VK_DOLLAR:                           return '4';
    case VK_PERCENT:                          return '5';
    case VK_CARET:                            return '6';
    case VK_AMPERSAND:                        return '7';
    case VK_ASTERISK:                         return '8';
    case VK_LEFTPAREN:                        return '9';
    case VK_RIGHTPAREN:                       return '0';
    default:                                  return 0;
  }
}


// mouse counts -> Doom units (the menu sensitivity sliders scale them again, 10 = 1x)
#define MOUSE_TURN_SCALE  32    // like PrBoom on SDL (relative motion << 5)
#define MOUSE_MOVE_SCALE  4


bool fg_nextEvent(fg_event_t * event)
{
  auto keyboard = PS2Controller.keyboard();
  if (keyboard && keyboard->isKeyboardAvailable()) {
    fabgl::VirtualKeyItem item;
    while (keyboard->virtualKeyAvailable()) {
      if (!keyboard->getNextVirtualKey(&item, 0))
        break;
      int key = doomKey(item.vk);
      if (key) {
        event->type  = item.down ? FG_EVENT_KEYDOWN : FG_EVENT_KEYUP;
        event->data1 = key;
        return true;
      }
    }
  }
  auto mouse = PS2Controller.mouse();
  if (mouse && mouse->isMouseAvailable() && mouse->deltaAvailable()) {
    fabgl::MouseDelta delta;
    if (mouse->getNextDelta(&delta, 0)) {
      event->type  = FG_EVENT_MOUSE;
      event->data1 = (delta.buttons.left ? 1 : 0) | (delta.buttons.right ? 2 : 0) | (delta.buttons.middle ? 4 : 0);
      // turning needs more than walking (Doom: 640 angle units per tic with the keys, 50 move units at full speed)
      event->data2 = delta.deltaX * MOUSE_TURN_SCALE;
      event->data3 = delta.deltaY * MOUSE_MOVE_SCALE;
      return true;
    }
  }
  return false;
}



////////////////////////////////////////////////////////////////////////////////////////////////
// sound effects


// music samples (8 bit, 16 bit with the I2S output) rendered by musicTask (producer) and read by DoomSfxGenerator (consumer)
#define MUSIC_RING_SIZE   2048    // power of 2, 128 ms at 16 KHz
#if FG_TRUECOLOR
typedef int16_t MusicSample;
#else
typedef int8_t  MusicSample;
#endif
static MusicSample        s_musicRing[MUSIC_RING_SIZE];
static volatile uint32_t  s_musicHead;
static volatile uint32_t  s_musicTail;


// mixes up to FG_SFX_CHANNELS Doom sound effects (unsigned 8 bit) and the music, called by the SoundGenerator interrupt
class DoomSfxGenerator : public fabgl::WaveformGenerator {

public:

  struct Channel {
    uint8_t const * volatile data;   // nullptr = not playing
    uint32_t                 length;
    uint32_t                 pos;    // 16.16
    uint32_t                 step;   // 16.16
    volatile int             volume; // 0..127
  };

  Channel channels[FG_SFX_CHANNELS];

  DoomSfxGenerator() {
    memset(channels, 0, sizeof(channels));
  }

  void setFrequency(int value) { }

  // sum of the sound effects, 16 bit
  int mixEffects() {
    int sum = 0;
    for (int i = 0; i < FG_SFX_CHANNELS; ++i) {
      Channel & c = channels[i];
      uint8_t const * data = c.data;
      if (data) {
        uint32_t idx = c.pos >> 16;
        if (idx >= c.length) {
          c.data = nullptr;
          continue;
        }
        sum += ((int)data[idx] - 128) * c.volume;
        c.pos += c.step;
      }
    }
    return sum;
  }

  // next sample of the music, rendered by musicTask
  int nextMusicSample() {
    uint32_t tail = s_musicTail;
    if (tail == s_musicHead)
      return 0;
    int value = s_musicRing[tail];
    s_musicTail = (tail + 1) & (MUSIC_RING_SIZE - 1);
    return value;
  }

#if FG_TRUECOLOR

  int getSample16() {
    int sum = (mixEffects() + nextMusicSample()) * volume() / 127;
    return sum < -32767 ? -32767 : (sum > 32767 ? 32767 : sum);
  }

  int getSample() {
    return getSample16() >> 8;
  }

#else

  int getSample() {
    // two full volume sounds reach full scale
    int sum = (mixEffects() >> 8) + nextMusicSample();
    sum = sum * volume() / 127;
    return sum < -128 ? -128 : (sum > 127 ? 127 : sum);
  }

#endif

};


static DoomSfxGenerator s_sfxGenerator;


void fg_sfxStart(int channel, uint8_t const * data, int length, int sampleRate, int volume)
{
  auto & c = s_sfxGenerator.channels[channel];
  c.data   = nullptr;
  c.length = length;
  c.pos    = 0;
  c.step   = ((uint32_t)sampleRate << 16) / SoundGenerator.sampleRate();
  c.volume = volume;
  __sync_synchronize();
  c.data   = data;
}


void fg_sfxStop(int channel)
{
  s_sfxGenerator.channels[channel].data = nullptr;
}


void fg_sfxSetVolume(int channel, int volume)
{
  s_sfxGenerator.channels[channel].volume = volume;
}


bool fg_sfxPlaying(int channel)
{
  return s_sfxGenerator.channels[channel].data != nullptr;
}


////////////////////////////////////////////////////////////////////////////////////////////////
// music


#define MUSIC_BLOCK  128

static SemaphoreHandle_t  s_musicMutex;


int fg_musicSampleRate()
{
  return SoundGenerator.sampleRate();
}


void fg_musicLock()
{
  xSemaphoreTakeRecursive(s_musicMutex, portMAX_DELAY);
}


void fg_musicUnlock()
{
  xSemaphoreGiveRecursive(s_musicMutex);
}


// renders the music into the ring buffer, on the core not used by Doom
static void musicTask(void * arg)
{
  static int16_t stereo[MUSIC_BLOCK * 2];
  while (true) {
    uint32_t used = (s_musicHead - s_musicTail) & (MUSIC_RING_SIZE - 1);
    if (MUSIC_RING_SIZE - 1 - used < MUSIC_BLOCK) {
      vTaskDelay(pdMS_TO_TICKS(4));
      continue;
    }
    int64_t t0 = esp_timer_get_time();
    doom_musicRender(stereo, MUSIC_BLOCK);
    uint32_t head = s_musicHead;
    for (int i = 0; i < MUSIC_BLOCK; ++i) {
      s_musicRing[head] = (stereo[i * 2] + stereo[i * 2 + 1]) >> (17 - 8 * sizeof(MusicSample));   // mono
      head = (head + 1) & (MUSIC_RING_SIZE - 1);
    }
    s_musicHead = head;
    s_musicTimeUS += (uint32_t)(esp_timer_get_time() - t0);
  }
}


void fg_musicStart()
{
  xTaskCreatePinnedToCore(musicTask, "music", 4096, nullptr, 3, nullptr, MUSIC_CORE);
}


static void initSound()
{
  s_musicMutex = xSemaphoreCreateRecursiveMutex();

  SoundGenerator.attach(&s_sfxGenerator);
  s_sfxGenerator.setVolume(127);
  s_sfxGenerator.enable(true);
  SoundGenerator.setVolume(127);
  SoundGenerator.play(true);
}



////////////////////////////////////////////////////////////////////////////////////////////////
// second level lump cache


// The ESP32 maps only 4 MB of PSRAM: with 8 MB the upper half (himem, bank switched in 32 KB blocks) keeps a copy of
// the lumps read from the SD card. On the largest levels the zone cache is short and evicted lumps were read again
// and again from the SD card (500-900 KB every 5 s): from himem it's a copy. FIFO ring, the oldest lumps are
// overwritten. Converted patches are not kept here: every bank switch writes back and empties the whole PSRAM cache
// (esp_himem_unmap()), done for every patch it slowed down the game.

#if !FABGL_EMULATED && CONFIG_IDF_TARGET_ESP32

#include "esp32/himem.h"

#define CACHE_MAXITEM  (256 * 1024)   // larger lumps (demos, music) are not kept
#define CACHE_LOGSIZE  4096           // max lumps in the ring

struct CacheEntry {
  uint32_t offset;
  uint32_t size;
  uint16_t key;                           // lump
};

static esp_himem_handle_t      s_cacheMem;
static esp_himem_rangehandle_t s_cacheRange;
static uint32_t                s_cacheSize;         // 0 = no cache
static uint16_t *              s_cacheIndex;        // per lump: ring slot + 1, 0 = not cached
static size_t                  s_cacheKeys;
static CacheEntry *            s_cacheLog;          // ring of the cached lumps, oldest first
static int                     s_cacheLogHead;      // oldest
static int                     s_cacheLogCount;
static uint32_t                s_cacheWritePos;


static void initLumpCache()
{
  size_t size = esp_himem_get_free_size() & ~(ESP_HIMEM_BLKSZ - 1);
  if (size < 1024 * 1024)
    return;
  if (esp_himem_alloc(size, &s_cacheMem) != ESP_OK)
    return;
  if (esp_himem_alloc_map_range(ESP_HIMEM_BLKSZ, &s_cacheRange) != ESP_OK) {
    esp_himem_free(s_cacheMem);
    return;
  }
  s_cacheSize = size;
  printf("Freedoom: lump cache of %d KB in the upper PSRAM\n", (int)(size / 1024));
}


// copies through a window of one 32 KB block
static void cacheCopy(uint32_t offset, uint8_t * buf, uint32_t size, bool write)
{
  while (size) {
    uint32_t block = offset & ~(ESP_HIMEM_BLKSZ - 1);
    uint32_t pos   = offset - block;
    uint32_t len   = std::min<uint32_t>(size, ESP_HIMEM_BLKSZ - pos);
    void *   win;
    if (esp_himem_map(s_cacheMem, s_cacheRange, block, 0, ESP_HIMEM_BLKSZ, 0, &win) != ESP_OK)
      return;
    if (write)
      memcpy((uint8_t *) win + pos, buf, len);
    else
      memcpy(buf, (uint8_t *) win + pos, len);
    esp_himem_unmap(s_cacheRange, win, ESP_HIMEM_BLKSZ);
    offset += len;
    buf    += len;
    size   -= len;
  }
}


static void cacheEvictOldest()
{
  s_cacheIndex[s_cacheLog[s_cacheLogHead].key] = 0;
  s_cacheLogHead = (s_cacheLogHead + 1) % CACHE_LOGSIZE;
  --s_cacheLogCount;
}


int fg_lumpCacheRead(int lump, void * dest, size_t size)
{
  if (!s_cacheIndex || lump < 0 || (size_t) lump >= s_cacheKeys || !s_cacheIndex[lump])
    return 0;
  CacheEntry const & e = s_cacheLog[s_cacheIndex[lump] - 1];
  if (size != e.size)
    return 0;
  cacheCopy(e.offset, (uint8_t *) dest, size, false);
  return 1;
}


void fg_lumpCacheStore(int lump, size_t lumpCount, void const * src, size_t size)
{
  if (!s_cacheSize || size == 0 || size > CACHE_MAXITEM)
    return;
  if (!s_cacheIndex) {
    s_cacheKeys  = std::min<size_t>(lumpCount, 65535);
    s_cacheIndex = (uint16_t *) heap_caps_calloc(s_cacheKeys, sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    s_cacheLog   = (CacheEntry *) heap_caps_malloc(CACHE_LOGSIZE * sizeof(CacheEntry), MALLOC_CAP_SPIRAM);
    if (!s_cacheIndex || !s_cacheLog) {
      free(s_cacheIndex);
      free(s_cacheLog);
      s_cacheIndex = nullptr;
      s_cacheSize  = 0;
      return;
    }
  }
  if (lump < 0 || (size_t) lump >= s_cacheKeys || s_cacheIndex[lump])
    return;
  uint32_t asize = (size + 15) & ~15;
  if (s_cacheWritePos + asize > s_cacheSize) {
    // wrap around: the lumps after the write position are the oldest ones
    while (s_cacheLogCount && s_cacheLog[s_cacheLogHead].offset >= s_cacheWritePos)
      cacheEvictOldest();
    s_cacheWritePos = 0;
  }
  // the oldest lumps start at the write position: drop those overwritten
  while (s_cacheLogCount && (s_cacheLogCount == CACHE_LOGSIZE ||
                             (s_cacheLog[s_cacheLogHead].offset >= s_cacheWritePos &&
                              s_cacheLog[s_cacheLogHead].offset < s_cacheWritePos + asize)))
    cacheEvictOldest();
  cacheCopy(s_cacheWritePos, (uint8_t *) src, size, true);
  int slot = (s_cacheLogHead + s_cacheLogCount++) % CACHE_LOGSIZE;
  CacheEntry & e = s_cacheLog[slot];
  e.offset = s_cacheWritePos;
  e.size   = size;
  e.key    = lump;
  s_cacheIndex[lump] = slot + 1;
  s_cacheWritePos += asize;
}


#else  // FabGL Emulator, and ESP32-S3: it maps the whole PSRAM (up to 32 MB)

static void initLumpCache() { }
int fg_lumpCacheRead(int, void *, size_t) { return 0; }
void fg_lumpCacheStore(int, size_t, void const *, size_t) { }

#endif


////////////////////////////////////////////////////////////////////////////////////////////////
// memory


// PSRAM left to the allocations outside the zone (music, C library): when PSRAM is full they fall back to the
// internal RAM, needed by the SD card driver
#define ZONE_PSRAM_RESERVE  (64 * 1024)

// Ownerless static zone blocks allocated while the game runs (visplanes, arrays grown by Z_Realloc) live in a separate
// area. In the main heap they ended up scattered among the cached lumps: at the next level the free PSRAM was split
// (a level needing a 491 KB block failed with 2.2 MB free). Blocks with an owner are lumps (static while locked, then
// cache): they stay in the main heap, where they are freed when a level is loaded.
#if FG_TRUECOLOR
#define STATIC_AREA_SIZE    (1536 * 1024)  // larger visplanes and wipe screens (480x320, 16 bit pixels)
#else
#define STATIC_AREA_SIZE    (768 * 1024)   // measured: up to 653 KB used in 8 levels of demos
#endif

// zone tags (z_zone.h)
enum { ZONE_TAG_STATIC = 1, ZONE_TAG_LEVEL = 4 };

static uint8_t *           s_staticArea;
static multi_heap_handle_t s_staticHeap;
static int                 s_staticFallbacks;    // static blocks that didn't fit the area


static void initZoneMemory()
{
  // reserved before Doom starts: one block at the start of the PSRAM heap
#if !FABGL_EMULATED
  s_staticArea = (uint8_t *) heap_caps_malloc(STATIC_AREA_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
}


static bool inStaticArea(void * ptr)
{
  return s_staticArea && (uint8_t *) ptr >= s_staticArea && (uint8_t *) ptr < s_staticArea + STATIC_AREA_SIZE;
}


static void printStaticAreaInfo()
{
#if !FABGL_EMULATED
  if (s_staticHeap) {
    multi_heap_info_t info;
    multi_heap_get_info(s_staticHeap, &info);
    printf("Freedoom: static area free %d KB (largest %d KB), %d blocks outside\n",
           (int)(info.total_free_bytes / 1024), (int)(info.largest_free_block / 1024), s_staticFallbacks);
  }
#endif
}


void * fg_zoneMalloc(size_t size, int tag, void ** user)
{
  // the first level block marks the end of the startup: from now on static blocks go to their area
  if (tag == ZONE_TAG_LEVEL && s_staticArea && !s_staticHeap)
    s_staticHeap = multi_heap_register(s_staticArea, STATIC_AREA_SIZE);

  if (s_staticHeap && tag < ZONE_TAG_LEVEL && !user) {
    void * ptr = multi_heap_malloc(s_staticHeap, size);
    if (ptr)
      return ptr;
    ++s_staticFallbacks;
  }
  // a failure makes Z_Malloc() free cached lumps and retry
  if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < size + ZONE_PSRAM_RESERVE)
    return nullptr;
  return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}


void fg_zoneFree(void * ptr)
{
  if (inStaticArea(ptr))
    multi_heap_free(s_staticHeap, ptr);
  else
    free(ptr);
}



////////////////////////////////////////////////////////////////////////////////////////////////
// time


uint32_t fg_timeMS()
{
  return (uint32_t)(esp_timer_get_time() / 1000);
}


void fg_sleepUS(uint32_t us)
{
  if (us >= 1000)
    vTaskDelay(pdMS_TO_TICKS(us / 1000));
  else
    ets_delay_us(us);
}



////////////////////////////////////////////////////////////////////////////////////////////////
// main


// path of the IWAD on the SD card
static char s_iwad[64];


static void doomTask(void * arg)
{
  doom_main(s_iwad);
  fg_fatal("Doom exited");
}


////////////////////////////////////////////////////////////////////////////////////////////////
// IWAD download


// the game data (Freedoom 0.13.0, Phase 1), downloaded to FG_DOOM_DIR when the SD card doesn't have it
#ifndef FG_IWAD_URL
#define FG_IWAD_URL "https://www.fabglib.org/downloads/freedoom/freedoom1.wad"
#endif


// the IWAD is missing: asks to download it (WiFi network chosen in a dialog, credentials kept in NVS). The download
// can be interrupted and resumed ("<name>.part"). After a complete download the board restarts: the WiFi memory goes
// back to the heap. Returns when the user cancels (or the download fails and is not retried)
static void downloadIWAD()
{
  fabgl::Preferences   preferences;
  preferences.begin("Freedoom", false);
  fabgl::WiFiManager   wifi(&preferences);
  fabgl::InputBox      ibox;
  fabgl::uiDarkTheme   theme(fabgl::uiThemeAccent::Orange);

#if FG_TRUECOLOR
  ibox.begin(&DisplayController);
  theme.setupPalette(&DisplayController);
#else
  // 4 colors: the frame buffer must leave enough internal RAM to WiFi and TLS
  ibox.begin(VGA_640x480_60Hz, 512, 384, 4);
  theme.setupPalette(static_cast<fabgl::VGA4Controller *>(ibox.getDisplayController()));
#endif
  ibox.setBackgroundColor(theme.ink(fabgl::uiThemeInk::Desktop));
  theme.apply(&ibox);

  while (ibox.message("Freedoom", "Game data not on the SD card: download " FG_IWAD_NAME " (28 MB)?", "Cancel", "Download")
         == fabgl::InputResult::Enter) {
    if (!wifi.check(&ibox))
      continue;
    mkdir(FG_DOOM_DIR, 0777);
    printf("Freedoom: download, internal RAM free %d KB (largest block %d KB)\n",
           (int)(heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) / 1024),
           (int)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) / 1024));
    fabgl::Downloader downloader;
    if (downloader.download(&ibox, FG_IWAD_URL, s_iwad) == fabgl::DownloadResult::OK) {   // shows the errors
      ibox.setAutoOK(2);
      ibox.message("Freedoom", "Download complete. Restarting...");
      esp_restart();
    }
    wifi.disconnect();
  }

  wifi.disconnect();
  ibox.end();
}



extern "C" void app_main()
{
#if FG_TRUECOLOR
  s_lightTable = heap_caps_malloc(LIGHT_TABLE_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#endif

  PS2Controller.begin(fabgl::PS2Preset::KeyboardPort0_MousePort1, fabgl::KbdMode::CreateVirtualKeysQueue);

#if FG_TRUECOLOR
  // whole panel. The frame buffer of the controller is used only by the download dialogs
  DisplayController.setFrameBufferCaps(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  fabgl::beginDisplay16(&DisplayController, nullptr);
#endif

  bool sdOK = fabgl::FileBrowser::mountSDCard(false, "/SD", 8);

  snprintf(s_iwad, sizeof(s_iwad), "%s/%s", FG_DOOM_DIR, FG_IWAD_NAME);
  struct stat st;
  if (sdOK && stat(s_iwad, &st) != 0)
    downloadIWAD();

  initVideo();

  if (!sdOK)
    fg_fatal("Freedoom\n\nSD card not found.\n\nInsert an SD card with\n" FG_DOOM_DIR "/" FG_IWAD_NAME);

  if (stat(s_iwad, &st) != 0)
    fg_fatal("Freedoom\n\nIWAD not found.\n\nCopy freedoom1.wad into the\nfolder \"freedoom\" of the SD card.");

  initSound();

  printf("Freedoom: PSRAM %d KB, internal RAM free %d KB (largest block %d KB)\n",
         (int)(esp_psram_get_size() / 1024),
         (int)(heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) / 1024),
         (int)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) / 1024));

  // from now on every allocation goes to PSRAM first: Doom fills the heap with its lump cache
  initZoneMemory();
  initLumpCache();

  heap_caps_malloc_extmem_enable(0);

  if (xTaskCreatePinnedToCore(doomTask, "doom", DOOM_TASK_STACK, nullptr, 1, nullptr, DOOM_CORE) != pdPASS)
    fg_fatal("Freedoom\n\nNot enough memory.");

  vTaskDelete(nullptr);
}
