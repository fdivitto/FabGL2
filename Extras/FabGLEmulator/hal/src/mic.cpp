// FabGL Emulator - microphone (fabgl::Microphone).
//
// The board hears the default sound input of the Mac (AudioQueue). macOS asks for the permission the first time an app
// uses it; without it the queue delivers silence.
// FABGL_EMU_MIC=<sound file> (tests, demos): the board hears this file, in real time, then silence.

#include <AudioToolbox/AudioToolbox.h>

#include <stdlib.h>
#include <string.h>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <vector>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "emu_idf.h"


using Clock = std::chrono::steady_clock;

static std::mutex              s_mutex;
static std::deque<int16_t>     s_samples;
static AudioQueueRef           s_queue;
static int                     s_rate;

// sound file
static std::vector<int16_t>    s_file;
static bool                    s_useFile;
static Clock::time_point       s_fileStart;
static int64_t                 s_fileRead;


static AudioStreamBasicDescription monoFormat(int sampleRate)
{
  AudioStreamBasicDescription f = { };
  f.mSampleRate       = sampleRate;
  f.mFormatID         = kAudioFormatLinearPCM;
  f.mFormatFlags      = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
  f.mBytesPerPacket   = 2;
  f.mFramesPerPacket  = 1;
  f.mBytesPerFrame    = 2;
  f.mChannelsPerFrame = 1;
  f.mBitsPerChannel   = 16;
  return f;
}


static bool loadFile(char const * path, int sampleRate)
{
  CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, (UInt8 const *) path, strlen(path), false);
  ExtAudioFileRef file = nullptr;
  auto err = ExtAudioFileOpenURL(url, &file);
  CFRelease(url);
  if (err) {
    fprintf(stderr, "FABGL_EMU_MIC: unable to open %s\n", path);
    return false;
  }
  auto fmt = monoFormat(sampleRate);
  ExtAudioFileSetProperty(file, kExtAudioFileProperty_ClientDataFormat, sizeof(fmt), &fmt);
  s_file.clear();
  int16_t buf[4096];
  while (true) {
    AudioBufferList list;
    list.mNumberBuffers = 1;
    list.mBuffers[0]    = { 1, sizeof(buf), buf };
    UInt32 frames = 4096;
    if (ExtAudioFileRead(file, &frames, &list) || frames == 0)
      break;
    s_file.insert(s_file.end(), buf, buf + frames);
  }
  ExtAudioFileDispose(file);
  return true;
}


static void inputCallback(void * user, AudioQueueRef queue, AudioQueueBufferRef buffer, AudioTimeStamp const * time,
                          UInt32 packets, AudioStreamPacketDescription const * desc)
{
  {
    std::lock_guard<std::mutex> lock(s_mutex);
    auto src = (int16_t const *) buffer->mAudioData;
    s_samples.insert(s_samples.end(), src, src + buffer->mAudioDataByteSize / 2);
    // the board is not reading: keep half a second
    while ((int) s_samples.size() > s_rate / 2)
      s_samples.pop_front();
  }
  AudioQueueEnqueueBuffer(queue, buffer, 0, nullptr);
}


void emu_micEnd()
{
  if (s_queue) {
    AudioQueueStop(s_queue, true);
    AudioQueueDispose(s_queue, true);
    s_queue = nullptr;
  }
  s_samples.clear();
}


bool emu_micBegin(int sampleRate)
{
  emu_micEnd();
  s_rate = sampleRate;

  char const * path = getenv("FABGL_EMU_MIC");
  s_useFile = path && path[0];
  if (s_useFile) {
    s_fileStart = Clock::now();
    s_fileRead  = 0;
    return loadFile(path, sampleRate);
  }

  auto fmt = monoFormat(sampleRate);
  if (AudioQueueNewInput(&fmt, inputCallback, nullptr, nullptr, nullptr, 0, &s_queue)) {
    s_queue = nullptr;
    return false;
  }
  for (int i = 0; i < 4; ++i) {
    AudioQueueBufferRef buffer;
    AudioQueueAllocateBuffer(s_queue, sampleRate / 50 * 2, &buffer);   // 20 ms
    AudioQueueEnqueueBuffer(s_queue, buffer, 0, nullptr);
  }
  if (AudioQueueStart(s_queue, nullptr)) {
    emu_micEnd();
    return false;
  }
  return true;
}


int emu_micRead(int16_t * samples, int count, int timeoutMS)
{
  auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMS);
  int  done     = 0;
  while (done < count) {
    if (s_useFile) {
      int64_t due = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - s_fileStart).count() * s_rate / 1000000;
      while (done < count && s_fileRead < due) {
        samples[done++] = s_fileRead < (int64_t) s_file.size() ? s_file[s_fileRead] : 0;
        ++s_fileRead;
      }
    } else {
      std::lock_guard<std::mutex> lock(s_mutex);
      while (done < count && !s_samples.empty()) {
        samples[done++] = s_samples.front();
        s_samples.pop_front();
      }
    }
    if (done < count) {
      if (Clock::now() >= deadline)
        break;
      vTaskDelay(2);
    }
  }
  return done;
}
