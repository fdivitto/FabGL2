// FabGL Emulator - I2S peripherals.
//
// Both I2S modules are emulated at DMA level: a device thread walks the lldesc_t chain written in I2S.out_link
// at the rate given by the clock registers, raises the out_eof interrupt after every descriptor with "eof" set
// (out_eof_des_addr = descriptor) and sends the data to its output:
//
//   I2S1 (LCD mode, 8 bit)  -> VGA monitor: every byte drives the GPIOs routed from I2S1O_DATA_OUT0..7, the monitor
//                              is wired like the TTGO VGA32 board (R 22/21, G 19/18, B 5/4, HSync 23, VSync 15),
//                              finds the lines and the frames from the sync pulses and shows the visible area;
//   I2S0 (DAC, 16 bit)      -> speaker: the high byte of every sample is the 8 bit DAC value, resampled to 48 kHz.
//                              The direct (oneshot) output of the DAC is mixed with it.
//
// The library code (display controllers, sound generator) runs unchanged: it writes the registers and serves the
// interrupts as on the ESP32.

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <zlib.h>

#include <thread>
#include <atomic>
#include <chrono>
#include <mutex>
#include <algorithm>
#include <vector>

#include "freertos/FreeRTOS.h"
#include "emu_idf.h"
#include "emu_internal.h"

#include "dispdrivers/vgabasecontroller.h"


using Clock = std::chrono::steady_clock;


///////////////////////////////////////////////////////////////////////////////////////////////////
// common device logic

struct I2SDevice {
  int                  index;
  i2s_dev_t *          regs;
  int                  intrSource;
  std::atomic<int>     runningGeneration { -1 };   // generation of the module while walking a chain, -1 = idle
};

static I2SDevice s_dev[2] = {
  { 0, &I2S0, ETS_I2S0_INTR_SOURCE },
  { 1, &I2S1, ETS_I2S1_INTR_SOURCE },
};


// the module has been disabled or reset: wait until its device thread leaves the DMA chain (the caller may free it)
void emu_i2sModuleChanged(int i2s)
{
  auto & dev = s_dev[i2s & 1];
  if (emu_inISR())
    return;
  auto deadline = Clock::now() + std::chrono::milliseconds(300);
  while (dev.runningGeneration.load() != -1 && dev.runningGeneration.load() != emu_i2sModuleGeneration(i2s) && Clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::microseconds(200));
}


static double clockRate(i2s_dev_t * regs)
{
  double src = regs->clkm_conf.clka_en ? emu_apllFrequency() : 80000000.0;
  double div = regs->clkm_conf.clkm_div_num + (regs->clkm_conf.clkm_div_a ? (double) regs->clkm_conf.clkm_div_b / regs->clkm_conf.clkm_div_a : 0.0);
  if (div < 1)
    div = 1;
  int bck = std::max<int>(regs->sample_rate_conf.tx_bck_div_num, 1);
  return src / div / bck;
}


// waits for a DMA start; returns the first descriptor
static lldesc_t * waitStart(I2SDevice & dev)
{
  auto regs = dev.regs;
  while (true) {
    if (emu_i2sModuleEnabled(dev.index) && regs->out_link.start && regs->conf.tx_start && regs->out_link.addr) {
      // the CPU writes addr before start: let its stores settle
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      std::atomic_thread_fence(std::memory_order_acquire);
      regs->out_link.start = 0;
      return (lldesc_t *) regs->out_link.addr;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}


// true if the chain must be abandoned (module disabled/reset or restarted)
static inline bool mustStop(I2SDevice & dev, int generation)
{
  return emu_i2sModuleGeneration(dev.index) != generation || !emu_i2sModuleEnabled(dev.index) || dev.regs->out_link.start;
}


static void raiseEOF(I2SDevice & dev, lldesc_t * desc)
{
  auto regs = dev.regs;
  regs->out_eof_des_addr = (uintptr_t) desc;
  regs->int_raw.out_eof = 1;
  if (regs->int_ena.out_eof) {
    regs->int_st.out_eof = 1;
    regs->int_clr.val = 0;
    emu_raiseInterrupt(dev.intrSource);
    uint32_t clr = regs->int_clr.val;
    regs->int_clr.val = 0;
    regs->int_st.val  = regs->int_st.val & ~clr;
    regs->int_raw.val = regs->int_raw.val & ~clr;
  }
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// VGA monitor (I2S1)

static std::mutex            s_timingsMutex;
static fabgl::VGATimings     s_timings;
static std::atomic<int>      s_timingsVersion { 0 };


namespace fabgl {

void emu_setVGATimings(VGATimings const & timings)
{
  std::lock_guard<std::mutex> lock(s_timingsMutex);
  s_timings = timings;
  ++s_timingsVersion;
}

}


// physical wiring of the VGA connector of the TTGO VGA32 board
enum MonitorPin { PIN_R1 = 22, PIN_R0 = 21, PIN_G1 = 19, PIN_G0 = 18, PIN_B1 = 5, PIN_B0 = 4, PIN_HSYNC = 23, PIN_VSYNC = 15 };


struct Monitor {
  // decoding tables, rebuilt when the GPIO matrix or the timings change
  uint32_t  color[256];
  uint8_t   sync[256];          // bit 0 = HSync pulse active, bit 1 = VSync pulse active
  int       matrixVersion  = -1;
  int       timingsVersion = -1;

  fabgl::VGATimings timings;
  int       hVisibleStart;      // samples from the start of the HSync pulse
  int       hVisible;
  int       vVisibleStart;      // lines from the start of the VSync pulse
  int       vVisible;
  int       hTotal;
  bool      hasHSync;

  // beam
  int       x            = 0;
  int       y            = 0;
  bool      inHPulse     = false;
  bool      inVPulse     = false;
  uint32_t * line        = nullptr;
  int       writeIndex   = 0;
  uint32_t  frameSeq     = 0;
  int       linesInFrame = 0;
  uint64_t  frameStartSample = 0;
  double    refreshRate  = 0;
  Clock::time_point lastFrame;

  void setupTables()
  {
    int bitOf[40];
    for (int g = 0; g < 40; ++g) {
      int sig = emu_gpioOutSignal(g);
      bitOf[g] = (sig >= I2S1O_DATA_OUT0_IDX && sig < I2S1O_DATA_OUT0_IDX + 8) ? sig - I2S1O_DATA_OUT0_IDX : -1;
    }
    auto level = [&](int sample, int pin) { return bitOf[pin] >= 0 ? (sample >> bitOf[pin]) & 1 : 0; };
    bool hPos = timings.HSyncLogic == '+';
    bool vPos = timings.VSyncLogic == '+';
    hasHSync = bitOf[PIN_HSYNC] >= 0;
    for (int s = 0; s < 256; ++s) {
      int r = level(s, PIN_R1) * 2 + level(s, PIN_R0);
      int g = level(s, PIN_G1) * 2 + level(s, PIN_G0);
      int b = level(s, PIN_B1) * 2 + level(s, PIN_B0);
      color[s] = 0xff000000 | (r * 85 << 16) | (g * 85 << 8) | (b * 85);
      int h = level(s, PIN_HSYNC);
      int v = level(s, PIN_VSYNC);
      sync[s] = (hasHSync && (h == (hPos ? 1 : 0)) ? 1 : 0) | (bitOf[PIN_VSYNC] >= 0 && (v == (vPos ? 1 : 0)) ? 2 : 0);
    }
    matrixVersion = emu_gpioMatrixVersion();
  }

  void setupTimings()
  {
    {
      std::lock_guard<std::mutex> lock(s_timingsMutex);
      timings = s_timings;
      timingsVersion = s_timingsVersion;
    }
    if (timings.frequency == 0) {
      // no timings received: standard 640x480@60Hz
      timings = fabgl::VGATimings { "640x480@60Hz", 25175000, 640, 16, 96, 48, 480, 10, 2, 33, '-', '-', 1, 0, fabgl::VGAScanStart::FrontPorch };
    }
    int scan = std::max<int>(timings.scanCount, 1);
    hVisibleStart = timings.HSyncPulse + timings.HBackPorch;
    hVisible      = std::min<int>(timings.HVisibleArea, emulink::MAX_WIDTH);
    hTotal        = timings.HVisibleArea + timings.HFrontPorch + timings.HSyncPulse + timings.HBackPorch;
    vVisibleStart = (timings.VSyncPulse + timings.VBackPorch) * scan;
    vVisible      = std::min<int>(timings.VVisibleArea * scan, emulink::MAX_HEIGHT);
    setupTables();
  }

  void publishFrame(double rate, uint64_t sampleCount)
  {
    auto link = emu_link();
    auto & f = link->frames[writeIndex];
    f.width       = hVisible;
    f.height      = vVisible;
    f.seq         = ++frameSeq;
    if (frameStartSample && sampleCount > frameStartSample)
      refreshRate = rate / (double)(sampleCount - frameStartSample);
    frameStartSample = sampleCount;
    f.refreshRate = (float) refreshRate;
    f.pixelClock  = (float) (rate / 1000000.0);
    snprintf(f.modeName, sizeof(f.modeName), "%s", timings.label);
    link->frameLatest.store(writeIndex | (frameSeq << 2));
    link->videoSignal.store(1);
    lastFrame = Clock::now();
    // next buffer: neither the published one nor the one being read
    uint32_t reading = link->frameReading.load();
    for (int i = 0; i < 3; ++i)
      if (i != writeIndex && i != (int) reading) {
        writeIndex = i;
        break;
      }
  }

  // HSync pulse started (or a line wrapped without sync)
  void newLine(bool vPulse, double rate, uint64_t sampleCount)
  {
    if (vPulse && !inVPulse) {
      // VSync pulse started: the frame is complete
      if (linesInFrame > 0)
        publishFrame(rate, sampleCount);
      y = 0;
      linesInFrame = 0;
    } else
      ++y;
    inVPulse = vPulse;
    x = 0;
    int vy = y - vVisibleStart;
    if (vy >= 0 && vy < vVisible) {
      line = emu_link()->frames[writeIndex].pixels + (size_t) vy * emulink::MAX_WIDTH;
      ++linesInFrame;
    } else
      line = nullptr;
  }
};


static Monitor s_monitor;


static void videoDeviceThread()
{
  pthread_setname_np("emu I2S1 (VGA)");
  auto & dev = s_dev[1];
  auto & mon = s_monitor;
  auto link = emu_link();

  while (true) {
    // idle: no signal after a while
    lldesc_t * desc = nullptr;
    {
      auto idleStart = Clock::now();
      auto regs = dev.regs;
      while (true) {
        if (emu_i2sModuleEnabled(1) && regs->out_link.start && regs->conf.tx_start && regs->out_link.addr) {
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
          std::atomic_thread_fence(std::memory_order_acquire);
          regs->out_link.start = 0;
          desc = (lldesc_t *) regs->out_link.addr;
          break;
        }
        if (Clock::now() - idleStart > std::chrono::milliseconds(300))
          link->videoSignal.store(0);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
    }

    int generation = emu_i2sModuleGeneration(1);
    dev.runningGeneration = generation;
    double rate = clockRate(dev.regs);
    if (rate < 1000000)
      rate = 25175000;
    mon.setupTimings();
    mon.x = mon.y = 0;
    mon.line = nullptr;
    mon.linesInFrame = 0;
    mon.frameStartSample = 0;

    uint64_t sampleCount = 0;
    auto startTime = Clock::now();
    auto nextCheck = startTime;

    while (desc && !mustStop(dev, generation)) {

      if (!dev.regs->conf.tx_start) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        startTime = Clock::now() - std::chrono::nanoseconds((int64_t)(sampleCount * 1e9 / rate));
        continue;
      }

      if (mon.matrixVersion != emu_gpioMatrixVersion() || mon.timingsVersion != s_timingsVersion)
        mon.setupTimings();

      auto buf = (uint8_t const *) desc->buf;
      int  len = desc->length;
      if (buf && len > 0) {
        int const hStart = mon.hVisibleStart;
        int const hEnd   = mon.hVisibleStart + mon.hVisible;
        int const hTotal = mon.hTotal;
        int const lenAligned = len & ~3;
        for (int i = 0; i < len; ++i) {
          uint8_t s  = i < lenAligned ? buf[i ^ 2] : buf[i];
          uint8_t sy = mon.sync[s];
          bool hp = sy & 1;
          if (hp && !mon.inHPulse)
            mon.newLine(sy & 2, rate, sampleCount + i);
          else if (!mon.hasHSync && mon.x >= hTotal)
            mon.newLine(sy & 2, rate, sampleCount + i);
          mon.inHPulse = hp;
          int x = mon.x++;
          if (mon.line && x >= hStart && x < hEnd)
            mon.line[x - hStart] = mon.color[s];
        }
        sampleCount += len;
      }

      if (desc->eof)
        raiseEOF(dev, desc);

      desc = desc->qe.stqe_next;

      // real time pacing
      auto now = Clock::now();
      if (now >= nextCheck) {
        auto target = startTime + std::chrono::nanoseconds((int64_t)(sampleCount * 1e9 / rate));
        if (target > now + std::chrono::microseconds(1500))
          std::this_thread::sleep_until(target);
        else if (now > target + std::chrono::milliseconds(100))
          startTime = now - std::chrono::nanoseconds((int64_t)(sampleCount * 1e9 / rate));   // too late (debugger...): resync
        nextCheck = Clock::now() + std::chrono::microseconds(500);
      }
    }

    dev.runningGeneration = -1;
  }
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// DAC + speaker (I2S0)


// Direct output (oneshot driver): a program of the emulated computer writes the DAC and waits with software delays (SAY.COM
// of MultitaskingCPM). The Mac is far faster than an ESP32, so the time between two writes comes from the cycles of the
// emulated Z80, and the writer is suspended when it is ahead of the speaker.
struct DirectOutput {

  static constexpr int    SIZE     = 16384;    // samples (power of 2)
  static constexpr double CPU_RATE = 3579545;  // Z80 cycles per second: SAY.COM gives about 6200 samples per second,
                                               // close to the SAM speech synthesizer on a 1 MHz 6502 (estimate)
  static constexpr double LEAD     = 0.02;     // seconds between the first write and its sound
  static constexpr double MAXAHEAD = 0.06;     // seconds of sound written in advance
  static constexpr double MAXGAP   = 1.0;      // a longer pause (in Z80 time) starts a new sound

  // writer
  std::mutex            mutex;
  uint64_t              cycles  = 0;
  double                time    = -1;          // time of the last write (seconds of Clock)
  float                 level   = 0;
  double                acc     = 0;           // current output sample
  double                accTime = 0;

  // output samples
  float                 ring[SIZE];
  std::atomic<uint32_t> head { 0 };
  std::atomic<uint32_t> tail { 0 };

  // reader
  float                 last = 0;
  int                   tailCount = 0;         // samples to play after the last one (the DC blocker goes back to 0)

  bool active() { return head.load() != tail.load() || tailCount > 0; }

  float next()
  {
    uint32_t t = tail.load();
    if (head.load() != t) {
      last = ring[t & (SIZE - 1)];
      tail.store(t + 1);
      tailCount = emulink::AUDIO_RATE / 5;
    } else if (tailCount > 0)
      --tailCount;
    return last;
  }

  static double now() { return std::chrono::duration<double>(Clock::now().time_since_epoch()).count(); }

  // adds "seconds" of the current level
  void hold(double seconds)
  {
    double const period = 1.0 / emulink::AUDIO_RATE;
    while (seconds > 0) {
      double d = std::min(seconds, period - accTime);
      acc     += level * d;
      accTime += d;
      seconds -= d;
      if (accTime >= period * 0.999999) {
        uint32_t h = head.load();
        if (h - tail.load() < (uint32_t) SIZE) {
          ring[h & (SIZE - 1)] = (float) (acc / accTime);
          head.store(h + 1);
        }
        acc = accTime = 0;
      }
    }
  }

  void write(uint8_t value)
  {
    double ahead;
    {
      std::lock_guard<std::mutex> lock(mutex);
      double current = now();
      double elapsed = emu_cpuCycles > cycles ? (emu_cpuCycles - cycles) / CPU_RATE : MAXGAP;
      if (time < 0 || elapsed >= MAXGAP || time + elapsed < current) {
        // new sound
        time = current + LEAD;
        acc = accTime = 0;
      } else {
        hold(elapsed);
        time += elapsed;
      }
      cycles = emu_cpuCycles;
      level  = ((int) value - 128) / 128.0f;
      ahead  = time - current;
    }
    if (ahead > MAXAHEAD)
      std::this_thread::sleep_for(std::chrono::duration<double>(ahead - MAXAHEAD));
  }
};

static DirectOutput s_direct;

__thread uint64_t emu_cpuCycles = 0;

void emu_dacWrite(uint8_t value)
{
  s_direct.write(value);
}


struct Speaker {
  // resampler
  double   pos      = 0;      // position of the next output sample, in input samples (relative to prev)
  float    prev     = 0;
  float    acc      = 0;
  int      accCount = 0;
  // DC blocker (the coupling capacitor of the board)
  float    dcX = 0, dcY = 0;

  void push(float v)
  {
    auto link = emu_link();
    v += s_direct.next();
    // DC blocker
    float y = v - dcX + 0.9995f * dcY;
    dcX = v;
    dcY = y;
    int s = (int) lrintf(y * 24000.0f);
    s = std::clamp(s, -32767, 32767);
    uint32_t w = link->audioWrite.load();
    uint32_t r = link->audioRead.load();
    if (w - r < (uint32_t) emulink::AUDIO_RING_SIZE) {
      link->audio[w & (emulink::AUDIO_RING_SIZE - 1)] = (int16_t) s;
      link->audioWrite.store(w + 1);
    }
  }

  // plays only the direct output, for the time elapsed since the previous call
  void playDirect()
  {
    auto now = Clock::now();
    double elapsed = std::min(std::chrono::duration<double>(now - lastDirect).count(), 0.02);
    lastDirect = now;
    bool active = s_direct.active();
    if (active || directPlaying)
      emu_setStatus(emulink::STATUS_SOUND, active);
    directPlaying = active;
    if (!active) {
      directSamples = 0;
      return;
    }
    // keeps the ring around 50 ms
    auto link = emu_link();
    uint32_t fill = link->audioWrite.load() - link->audioRead.load();
    double adj = std::clamp((2400.0 - (double) fill) / 2400.0 * 0.01, -0.01, 0.01);
    for (directSamples += elapsed * emulink::AUDIO_RATE * (1.0 + adj); directSamples >= 1.0; directSamples -= 1.0)
      push(0);
  }

  Clock::time_point lastDirect;
  double            directSamples = 0;
  bool              directPlaying = false;
};


// the speaker is used by the I2S0 thread while the DMA is running, otherwise by the thread of the direct output
static Speaker    s_speaker;
static std::mutex s_speakerMutex;


static void directOutputThread()
{
  pthread_setname_np("emu DAC (direct)");
  while (true) {
    {
      std::lock_guard<std::mutex> lock(s_speakerMutex);
      s_speaker.playDirect();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
}


static void audioDeviceThread()
{
  pthread_setname_np("emu I2S0 (DAC)");
  auto & dev = s_dev[0];
  auto link = emu_link();
  Speaker & spk = s_speaker;

  while (true) {
    lldesc_t * desc = waitStart(dev);
    std::lock_guard<std::mutex> lock(s_speakerMutex);
    int generation = emu_i2sModuleGeneration(0);
    dev.runningGeneration = generation;
    double rate = clockRate(dev.regs);
    if (rate < 1000)
      rate = 16000;
    double const outRate = emulink::AUDIO_RATE;

    uint64_t sampleCount = 0;
    auto startTime = Clock::now();
    emu_setStatus(emulink::STATUS_SOUND, true);

    while (desc && !mustStop(dev, generation)) {

      if (!dev.regs->conf.tx_start) {
        emu_setStatus(emulink::STATUS_SOUND, false);
        spk.playDirect();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        startTime = Clock::now() - std::chrono::nanoseconds((int64_t)(sampleCount * 1e9 / rate));
        continue;
      }
      emu_setStatus(emulink::STATUS_SOUND, true);

      // keeps the ring around 50 ms: the frontend clock and the host clock drift
      uint32_t fill = link->audioWrite.load() - link->audioRead.load();
      double adj = std::clamp((2400.0 - (double) fill) / 2400.0 * 0.01, -0.01, 0.01);
      double step = rate / (outRate * (1.0 + adj));   // input samples per output sample

      auto buf = (uint16_t const *) desc->buf;
      int count = desc->length / 2;
      for (int i = 0; buf && i < count; ++i) {
        uint16_t w = (i ^ 1) < count ? buf[i ^ 1] : buf[i];
        float v = ((int)(w >> 8) - 128) / 128.0f;
        if (step >= 1.0) {
          // decimation: average of the input samples of every output period
          spk.acc += v;
          ++spk.accCount;
          spk.pos += 1.0;
          while (spk.pos >= step) {
            spk.push(spk.acc / spk.accCount);
            spk.acc = 0;
            spk.accCount = 0;
            spk.pos -= step;
          }
        } else {
          // interpolation between the previous and this input sample
          while (spk.pos < 1.0) {
            spk.push(spk.prev + (v - spk.prev) * (float) spk.pos);
            spk.pos += step;
          }
          spk.pos -= 1.0;
          spk.prev = v;
        }
      }
      sampleCount += count;

      if (desc->eof)
        raiseEOF(dev, desc);

      desc = desc->qe.stqe_next;

      auto now = Clock::now();
      auto target = startTime + std::chrono::nanoseconds((int64_t)(sampleCount * 1e9 / rate));
      if (target > now + std::chrono::microseconds(500))
        std::this_thread::sleep_until(target);
      else if (now > target + std::chrono::milliseconds(200))
        startTime = now - std::chrono::nanoseconds((int64_t)(sampleCount * 1e9 / rate));
    }

    emu_setStatus(emulink::STATUS_SOUND, false);
    dev.runningGeneration = -1;
  }
}


void emu_i2sInit()
{
  std::thread(videoDeviceThread).detach();
  std::thread(audioDeviceThread).detach();
  std::thread(directOutputThread).detach();
}


///////////////////////////////////////////////////////////////////////////////////////////////////
// screenshot (PNG of the last frame), used by the headless tests

static void pngChunk(FILE * f, char const * type, uint8_t const * data, uint32_t len)
{
  uint8_t hdr[8] = { (uint8_t)(len >> 24), (uint8_t)(len >> 16), (uint8_t)(len >> 8), (uint8_t) len,
                     (uint8_t) type[0], (uint8_t) type[1], (uint8_t) type[2], (uint8_t) type[3] };
  fwrite(hdr, 1, 8, f);
  if (len)
    fwrite(data, 1, len, f);
  uLong crc = crc32(0, (Bytef const *) type, 4);
  if (len)
    crc = crc32(crc, data, len);
  uint8_t c[4] = { (uint8_t)(crc >> 24), (uint8_t)(crc >> 16), (uint8_t)(crc >> 8), (uint8_t) crc };
  fwrite(c, 1, 4, f);
}


void emu_writeScreenshot(char const * path)
{
  auto link = emu_link();
  auto frame = emulink::beginRead(link);
  if (!frame) {
    fprintf(stderr, "FabGL Emulator: no picture to save\n");
    return;
  }
  int w = frame->width, h = frame->height;
  std::vector<uint8_t> raw((size_t)(w * 3 + 1) * h);
  for (int y = 0; y < h; ++y) {
    uint8_t * dst = raw.data() + (size_t) y * (w * 3 + 1);
    *dst++ = 0;
    uint32_t const * src = frame->pixels + (size_t) y * emulink::MAX_WIDTH;
    for (int x = 0; x < w; ++x) {
      *dst++ = src[x] >> 16;
      *dst++ = src[x] >> 8;
      *dst++ = src[x];
    }
  }
  emulink::endRead(link);
  uLongf zlen = compressBound(raw.size());
  std::vector<uint8_t> z(zlen);
  compress2(z.data(), &zlen, raw.data(), raw.size(), 6);
  FILE * f = fopen(path, "wb");
  if (!f)
    return;
  static uint8_t const sig[8] = { 0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a };
  fwrite(sig, 1, 8, f);
  uint8_t ihdr[13] = { (uint8_t)(w >> 24), (uint8_t)(w >> 16), (uint8_t)(w >> 8), (uint8_t) w,
                       (uint8_t)(h >> 24), (uint8_t)(h >> 16), (uint8_t)(h >> 8), (uint8_t) h, 8, 2, 0, 0, 0 };
  pngChunk(f, "IHDR", ihdr, 13);
  pngChunk(f, "IDAT", z.data(), (uint32_t) zlen);
  pngChunk(f, "IEND", nullptr, 0);
  fclose(f);
  fprintf(stderr, "FabGL Emulator: screenshot %dx%d saved to %s\n", w, h, path);
}
