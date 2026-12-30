/*
  Freedoom for FabGL2 - PrBoom platform layer (video, input, sound, time)

  Based on the platform layer of prboom-go (Retro-Go, Copyright (c) 2019 ducalex, GPL).

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
  See the GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */


#include <string.h>
#include <stdio.h>

#include "doomtype.h"
#include "doomstat.h"
#include "doomdef.h"
#include "d_main.h"
#include "d_event.h"
#include "g_game.h"
#include "i_system.h"
#include "i_video.h"
#include "i_sound.h"
#include "i_main.h"
#include "m_argv.h"
#include "s_sound.h"
#include "sounds.h"
#include "v_video.h"
#include "w_wad.h"
#include "z_zone.h"
#include "lprintf.h"
#include "st_stuff.h"
#include "r_fps.h"
#include "r_main.h"
#include "r_draw.h"
#include "r_state.h"
#include "mus2mid.h"
#include "oplplayer.h"

#include "doomfabgl.h"



// expected by PrBoom
int snd_card      = 1;
int mus_card      = 1;
int snd_samplerate = 11025;

static int current_palette = 0;


// DMX sound lump
typedef struct {
  uint16_t format;
  uint16_t sampleRate;
  uint32_t length;
  uint8_t  samples[];
} __attribute__((packed)) doom_sfx_t;


// read by the configuration (use_mouse): the mouse is used when connected
int usemouse = 1;

// music player (OPL2 emulation)
static const music_player_t * music_player = &opl_synth_player;
static bool s_musicReady = false;

// sound effect playing on each channel (-1 = none)
static int s_channelSfx[FG_SFX_CHANNELS];
// lump locked in the cache while the channel plays it (-1 = none): unlocked lumps can be freed by the zone allocator,
// sounds locked forever fragmented the PSRAM (out of memory loading a big level)
static int s_channelLump[FG_SFX_CHANNELS];


static void releaseChannel(int channel)
{
  fg_sfxStop(channel);
  if (s_channelLump[channel] >= 0) {
    W_UnlockLumpNum(s_channelLump[channel]);
    s_channelLump[channel] = -1;
  }
  s_channelSfx[channel] = -1;
}


// unlocks the lumps of the channels that finished playing
static void releaseFinishedChannels(void)
{
  for (int i = 0; i < FG_SFX_CHANNELS; ++i)
    if (s_channelLump[i] >= 0 && !fg_sfxPlaying(i))
      releaseChannel(i);
}



////////////////////////////////////////////////////////////////////////////////////////////////
// video


void I_StartFrame(void)
{
}


void I_UpdateNoBlit(void)
{
}


#ifdef FG_TRUECOLOR
// set by D_Display()
bool I_ViewRedrawn;
#endif


void I_FinishUpdate(void)
{
#ifdef FG_TRUECOLOR
  // when the whole player view was drawn again the buffers are swapped: only the rows below it are copied
  fg_present(I_ViewRedrawn ? viewheight : 0);
  I_ViewRedrawn = false;
  if (screens[0].data != fg_frameBuffer()) {
    screens[0].data = fg_frameBuffer();
    R_InitBuffer(scaledviewwidth, viewheight);
  }
#else
  fg_present(0);
#endif
}


bool I_StartDisplay(void)
{
  return true;
}


void I_EndDisplay(void)
{
}


void I_SetPalette(int pal)
{
#ifndef FG_TRUECOLOR   // the 16 bit pixels are already colors
  uint8_t * palette = V_BuildPalette(pal, 24);
  fg_setPalette(palette);
  Z_Free(palette);
#endif
  current_palette = pal;
}


void I_InitGraphics(void)
{
  for (int i = 0; i < 3; i++) {
    screens[i].width      = SCREENWIDTH;
    screens[i].height     = SCREENHEIGHT;
    screens[i].byte_pitch = SCREENWIDTH * V_GetPixelDepth();
    screens[i].short_pitch = SCREENWIDTH;
  }

  // the main screen is in internal RAM (PSRAM with 16 bit pixels)
  screens[0].data        = fg_frameBuffer();
  screens[0].not_on_heap = true;

  // status bar
  screens[4].width      = SCREENWIDTH;
  screens[4].height     = ST_SCALED_HEIGHT + 1;
  screens[4].byte_pitch = SCREENWIDTH * V_GetPixelDepth();
  screens[4].short_pitch = SCREENWIDTH;
}



////////////////////////////////////////////////////////////////////////////////////////////////
// time and system


int I_GetTimeMS(void)
{
  return fg_timeMS();
}


int I_GetTime(void)
{
  return (int)((int64_t)I_GetTimeMS() * TICRATE * realtic_clock_rate / 100000);
}


void I_uSleep(unsigned long usecs)
{
  fg_sleepUS(usecs);
}


void I_SafeExit(int rc)
{
  fg_fatal("Doom exited");
}


const char * I_DoomExeDir(void)
{
  return FG_DOOM_DIR;
}


void I_Init(void)
{
  snd_channels    = FG_SFX_CHANNELS;
  snd_samplerate  = 11025;
  snd_MusicVolume = 15;
  snd_SfxVolume   = 15;
}



////////////////////////////////////////////////////////////////////////////////////////////////
// sound effects


void I_InitSound(void)
{
  for (int i = 0; i < FG_SFX_CHANNELS; ++i) {
    s_channelSfx[i]  = -1;
    s_channelLump[i] = -1;
  }

  // music: OPL2 emulation (instruments from the GENMIDI lump) rendered by a task of Freedoom.cpp
  s_musicReady = music_player->init(fg_musicSampleRate());
  if (s_musicReady) {
    music_player->setvolume(snd_MusicVolume);
    fg_musicStart();
  } else
    lprintf(LO_WARN, "I_InitSound: no music\n");
}


void I_ShutdownSound(void)
{
  for (int i = 0; i < FG_SFX_CHANNELS; ++i)
    releaseChannel(i);
}


static int sfxVolume(int vol)
{
  // vol: 0..127, snd_SfxVolume: 0..15
  return vol * snd_SfxVolume / 15;
}


int I_StartSound(int sfxid, int channel, int vol, int sep, int pitch, int priority)
{
  if (sfxid <= 0 || sfxid >= NUMSFX || S_sfx[sfxid].lumpnum < 0 || channel < 0 || channel >= FG_SFX_CHANNELS)
    return -1;

  // these sounds play only once at a time
  if (sfxid == sfx_sawup || sfxid == sfx_sawidl || sfxid == sfx_sawful || sfxid == sfx_sawhit || sfxid == sfx_stnmov || sfxid == sfx_pistol) {
    for (int i = 0; i < FG_SFX_CHANNELS; ++i)
      if (s_channelSfx[i] == sfxid)
        releaseChannel(i);
  }
  releaseChannel(channel);

  int lump = S_sfx[sfxid].lumpnum;
  int lumpLength = W_LumpLength(lump);
  doom_sfx_t const * sfx = (doom_sfx_t const *) W_CacheLumpNum(lump);   // locked until the sound ends
  if (sfx->format != 3 || lumpLength <= 8) {
    W_UnlockLumpNum(lump);
    return -1;
  }

  // DMX sounds have 16 padding bytes at the start and at the end
  int length = sfx->length;
  if (length > lumpLength - 8)
    length = lumpLength - 8;
  uint8_t const * samples = sfx->samples;
  if (length > 32) {
    samples += 16;
    length  -= 32;
  }

  s_channelSfx[channel]  = sfxid;
  s_channelLump[channel] = lump;
  fg_sfxStart(channel, samples, length, sfx->sampleRate, sfxVolume(vol));

  return channel;
}


void I_StopSound(int handle)
{
  if (handle >= 0 && handle < FG_SFX_CHANNELS)
    releaseChannel(handle);
}


bool I_SoundIsPlaying(int handle)
{
  return handle >= 0 && handle < FG_SFX_CHANNELS && fg_sfxPlaying(handle);
}


bool I_AnySoundStillPlaying(void)
{
  for (int i = 0; i < FG_SFX_CHANNELS; ++i)
    if (fg_sfxPlaying(i))
      return true;
  return false;
}


void I_UpdateSoundParams(int handle, int vol, int sep, int pitch)
{
  if (handle >= 0 && handle < FG_SFX_CHANNELS)
    fg_sfxSetVolume(handle, sfxVolume(vol));
}



////////////////////////////////////////////////////////////////////////////////////////////////
// music


// registered songs (handles are indexes + 1: player handles are pointers, Doom handles are int)
#define MAX_SONGS 4
static const void * s_songs[MAX_SONGS];


// called by the music task of Freedoom.cpp: 16 bit stereo samples
void doom_musicRender(int16_t * dest, int frames)
{
  fg_musicLock();
  music_player->render(dest, frames);
  fg_musicUnlock();
}


static const void * songHandle(int handle)
{
  return (handle >= 1 && handle <= MAX_SONGS) ? s_songs[handle - 1] : NULL;
}


void I_InitMusic(void)
{
}


void I_ShutdownMusic(void)
{
}


void I_UpdateMusic(void)
{
}


void I_SetMusicVolume(int volume)
{
  if (!s_musicReady)
    return;
  fg_musicLock();
  music_player->setvolume(volume);
  fg_musicUnlock();
}


void I_PauseSong(int handle)
{
  if (!s_musicReady)
    return;
  fg_musicLock();
  music_player->pause();
  fg_musicUnlock();
}


void I_ResumeSong(int handle)
{
  if (!s_musicReady)
    return;
  fg_musicLock();
  music_player->resume();
  fg_musicUnlock();
}


int I_RegisterSong(const void * data, size_t len)
{
  if (!s_musicReady)
    return 0;
  int slot = -1;
  for (int i = 0; i < MAX_SONGS; ++i)
    if (!s_songs[i]) {
      slot = i;
      break;
    }
  if (slot < 0)
    return 0;
  uint8_t * mid = NULL;
  size_t midlen;
  const void * song;
  fg_musicLock();
  if (mus2mid(data, len, &mid, &midlen, 64) == 0)
    song = music_player->registersong(mid, midlen);
  else
    song = music_player->registersong(data, len);   // already MIDI
  fg_musicUnlock();
  free(mid);
  if (!song)
    return 0;
  s_songs[slot] = song;
  return slot + 1;
}


void I_PlaySong(int handle, int looping)
{
  const void * song = songHandle(handle);
  if (!song)
    return;
  fg_musicLock();
  music_player->play(song, looping);
  fg_musicUnlock();
}


void I_StopSong(int handle)
{
  if (!s_musicReady)
    return;
  fg_musicLock();
  music_player->stop();
  fg_musicUnlock();
}


void I_UnRegisterSong(int handle)
{
  const void * song = songHandle(handle);
  if (!song)
    return;
  fg_musicLock();
  music_player->unregistersong(song);
  fg_musicUnlock();
  s_songs[handle - 1] = NULL;
}



////////////////////////////////////////////////////////////////////////////////////////////////
// input


void I_StartTic(void)
{
  releaseFinishedChannels();

  fg_event_t e;
  while (fg_nextEvent(&e)) {
    event_t event = { 0 };
    switch (e.type) {
      case FG_EVENT_KEYDOWN:
        event.type = ev_keydown;
        break;
      case FG_EVENT_KEYUP:
        event.type = ev_keyup;
        break;
      case FG_EVENT_MOUSE:
        event.type = ev_mouse;
        event.data2 = e.data2;
        event.data3 = e.data3;
        break;
      default:
        continue;
    }
    event.data1 = e.data1;
    D_PostEvent(&event);
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////
// entry point, called by Freedoom.cpp in the Doom task


static const char * s_argv[8];


void doom_main(char const * iwad)
{
  myargv = s_argv;
  myargc = 0;
  s_argv[myargc++] = "doom";
  s_argv[myargc++] = "-save";
  s_argv[myargc++] = FG_DOOM_DIR;
  s_argv[myargc++] = "-iwad";
  s_argv[myargc++] = iwad;
  s_argv[myargc]   = NULL;

  SCREENWIDTH  = fg_screenWidth();
  SCREENHEIGHT = fg_screenHeight();

  Z_Init();
  D_DoomMain();
}
