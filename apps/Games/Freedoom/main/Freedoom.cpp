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


#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_psram.h"
#include "rom/ets_sys.h"

#include "fabgl.h"

#include "doomfabgl.h"


extern "C" void doom_main(char const * iwad);


// Doom 320x200 is shown inside a 320x240 screen, each Doom pixel is drawn as two VGA pixels (640x240): the two pixels
// get different colors when the Doom color is between two RGB222 levels (horizontal dithering)
// 640x480 timing (accepted by every monitor), each line shown twice
#define DOOM_MODELINE "\"640x240@60Hz\" 25.175 640 656 752 800 240 245 246 262 -HSync -VSync DoubleScan"

#define SCREEN_LINES  240
#define TOP_LINE      ((SCREEN_LINES - FG_SCREEN_HEIGHT) / 2)

// prboom-go runs with 8 KB of stack in Retro-Go
#define DOOM_TASK_STACK  12288


fabgl::VGADirectController DisplayController;
fabgl::PS2Controller       PS2Controller;
fabgl::SoundGenerator      SoundGenerator;



////////////////////////////////////////////////////////////////////////////////////////////////
// video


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


// CPU time used by the music rendering (microseconds since the last statistics)
static volatile uint32_t  s_musicTimeUS;


uint8_t * fg_frameBuffer()
{
  return s_drawBuffer;
}


void fg_present()
{
  for (int i = 0; i < SHOW_CHUNKS; ++i)
    memcpy(s_showChunks[i], s_drawBuffer + i * SHOW_CHUNK_LINES * FG_SCREEN_WIDTH, SHOW_CHUNK_LINES * FG_SCREEN_WIDTH);

  // statistics on the serial console every 5 seconds
  static int64_t  statStart  = 0;
  static int      statFrames = 0;
  int64_t now = esp_timer_get_time();
  ++statFrames;
  if (statStart == 0) {
    statStart  = now;
    statFrames = 0;
  } else if (now - statStart >= 5000000) {
    printf("Freedoom: %.1f fps, music %.1f%% of core 1, internal free %d KB (largest %d KB), PSRAM free %d KB\n",
           statFrames * 1000000.0 / (now - statStart),
           s_musicTimeUS * 100.0 / (now - statStart),
           (int)(heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) / 1024),
           (int)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) / 1024),
           (int)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    statStart  = now;
    statFrames = 0;
    s_musicTimeUS = 0;
  }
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


// draws a text in the shown frame buffer (before Doom starts or on fatal errors)
static void drawText(int x, int y, char const * text, uint8_t color)
{
  auto font = &fabgl::FONT_8x8;
  for (; *text; ++text, x += 8) {
    if (*text == '\n') {
      x = -8;
      y += 10;
      continue;
    }
    uint8_t const * glyph = font->data + (uint8_t)(*text) * 8;
    for (int gy = 0; gy < 8; ++gy)
      for (int gx = 0; gx < 8; ++gx)
        if (x + gx >= 0 && x + gx < FG_SCREEN_WIDTH && y + gy >= 0 && y + gy < FG_SCREEN_HEIGHT)
          s_showRows[y + gy][x + gx] = (glyph[gy] & (0x80 >> gx)) ? color : 0;
  }
}


static void showMessage(char const * text)
{
  // gray scale palette: 255 = white
  uint8_t pal[768];
  for (int i = 0; i < 256; ++i)
    pal[i * 3] = pal[i * 3 + 1] = pal[i * 3 + 2] = i;
  fg_setPalette(pal);
  for (int i = 0; i < SHOW_CHUNKS; ++i)
    memset(s_showChunks[i], 0, SHOW_CHUNK_LINES * FG_SCREEN_WIDTH);
  drawText(8, 8, text, 255);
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


// music samples (8 bit) rendered by musicTask (producer) and read by DoomSfxGenerator::getSample() (consumer)
#define MUSIC_RING_SIZE   2048    // power of 2, 128 ms at 16 KHz
static int8_t             s_musicRing[MUSIC_RING_SIZE];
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

  int getSample() {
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
    // two full volume sounds reach full scale
    sum >>= 8;
    // music (16 bit, rendered by musicTask)
    uint32_t tail = s_musicTail;
    if (tail != s_musicHead) {
      sum += s_musicRing[tail];
      s_musicTail = (tail + 1) & (MUSIC_RING_SIZE - 1);
    }
    sum = sum * volume() / 127;
    return sum < -128 ? -128 : (sum > 127 ? 127 : sum);
  }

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


// renders the music into the ring buffer, on core 1 (core 0 runs Doom)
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
      s_musicRing[head] = (stereo[i * 2] + stereo[i * 2 + 1]) >> 9;   // mono, 8 bit
      head = (head + 1) & (MUSIC_RING_SIZE - 1);
    }
    s_musicHead = head;
    s_musicTimeUS += (uint32_t)(esp_timer_get_time() - t0);
  }
}


void fg_musicStart()
{
  xTaskCreatePinnedToCore(musicTask, "music", 4096, nullptr, 3, nullptr, 1);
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
// memory


void * fg_zoneMalloc(size_t size)
{
  return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}


void fg_zoneFree(void * ptr)
{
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


static char s_iwad[64];


static void doomTask(void * arg)
{
  doom_main(s_iwad);
  fg_fatal("Doom exited");
}


extern "C" void app_main()
{
  PS2Controller.begin(fabgl::PS2Preset::KeyboardPort0_MousePort1, fabgl::KbdMode::CreateVirtualKeysQueue);

  bool sdOK = fabgl::FileBrowser::mountSDCard(false, "/SD", 8);

  initVideo();

  if (!sdOK)
    fg_fatal("Freedoom\n\nSD card not found.\n\nInsert an SD card with\n" FG_DOOM_DIR "/" FG_IWAD_NAME);

  snprintf(s_iwad, sizeof(s_iwad), "%s/%s", FG_DOOM_DIR, FG_IWAD_NAME);
  struct stat st;
  if (stat(s_iwad, &st) != 0)
    fg_fatal("Freedoom\n\nIWAD not found.\n\nCopy freedoom1.wad into the\nfolder \"freedoom\" of the SD card.");

  initSound();

  printf("Freedoom: PSRAM %d KB, internal RAM free %d KB (largest block %d KB)\n",
         (int)(esp_psram_get_size() / 1024),
         (int)(heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) / 1024),
         (int)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) / 1024));

  // from now on every allocation goes to PSRAM first: Doom fills the heap with its lump cache
  heap_caps_malloc_extmem_enable(0);

  // Doom runs on core 0: core 1 has the VGA interrupt
  if (xTaskCreatePinnedToCore(doomTask, "doom", DOOM_TASK_STACK, nullptr, 1, nullptr, 0) != pdPASS)
    fg_fatal("Freedoom\n\nNot enough memory.");

  vTaskDelete(nullptr);
}
