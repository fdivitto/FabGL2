// Freedoom for FabGL2 - interface between the PrBoom platform layer (i_fabgl.c, C) and FabGL (Freedoom.cpp, C++)

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif


// Doom screen size (ESP32: 8 bit pixels. ESP32-S3, FG_TRUECOLOR: 16 bit pixels, see fg_screenWidth())
#define FG_SCREEN_WIDTH   320
#define FG_SCREEN_HEIGHT  200

// directory on the SD card holding the IWAD, the configuration and the saved games
#define FG_DOOM_DIR       "/SD/freedoom"
#define FG_IWAD_NAME      "freedoom1.wad"


// video

// size of the frame buffer: 320x200, or the resolution chosen for the display (FG_TRUECOLOR)
int fg_screenWidth(void);
int fg_screenHeight(void);

// frame buffer Doom draws into (8 bit palette indexes, or RGB565 with FG_TRUECOLOR)
uint8_t * fg_frameBuffer(void);

// shows the frame buffer.
// FG_TRUECOLOR: redrawnRows > 0 means that Doom draws again completely the first redrawnRows rows at the next frame: the
// frame buffer is not copied but swapped (fg_frameBuffer() changes)
void fg_present(int redrawnRows);

// sets the 256 colors palette (768 bytes, R G B)
void fg_setPalette(uint8_t const * rgb);


// input

enum {
  FG_EVENT_KEYDOWN,
  FG_EVENT_KEYUP,
  FG_EVENT_MOUSE,
};

typedef struct {
  int type;    // FG_EVENT_...
  int data1;   // KEYDOWN/KEYUP: Doom key code; MOUSE: buttons (bit 0 left, bit 1 right, bit 2 middle)
  int data2;   // MOUSE: horizontal movement
  int data3;   // MOUSE: vertical movement
} fg_event_t;

// gets the next input event, returns false when there are no more events
bool fg_nextEvent(fg_event_t * event);


// sound effects

#define FG_SFX_CHANNELS   8

// starts a sound effect on the specified channel. data = unsigned 8 bit samples, volume 0..127
void fg_sfxStart(int channel, uint8_t const * data, int length, int sampleRate, int volume);
void fg_sfxStop(int channel);
void fg_sfxSetVolume(int channel, int volume);
bool fg_sfxPlaying(int channel);


// music

// sample rate of the music (the SoundGenerator rate)
int fg_musicSampleRate(void);
// starts the task that renders the music (it calls doom_musicRender())
void fg_musicStart(void);
// the music player is not thread safe: every call goes through this lock
void fg_musicLock(void);
void fg_musicUnlock(void);
// implemented by i_fabgl.c: renders frames of 16 bit stereo samples
void doom_musicRender(int16_t * dest, int frames);


// time

uint32_t fg_timeMS(void);
void fg_sleepUS(uint32_t us);


// memory

// allocator of the Doom zone blocks (PSRAM)
void * fg_zoneMalloc(size_t size, int tag, void ** user);
void fg_zoneFree(void * ptr);

// memory of the RGB565 light tables (FG_TRUECOLOR): internal RAM when possible
void * fg_lightTableMalloc(size_t size);

// second level cache of the lumps read from the SD card (upper 4 MB of an 8 MB PSRAM, when present)
int fg_lumpCacheRead(int lump, void * dest, size_t size);
void fg_lumpCacheStore(int lump, size_t lumpCount, void const * src, size_t size);


// stops the program showing a message
void fg_fatal(char const * message);


#ifdef __cplusplus
}
#endif
