#pragma once
#include <stdint.h>
#include <stdlib.h>
namespace fabgl {
template <typename T> constexpr T tmin(T a, T b) { return a < b ? a : b; }
template <typename T> constexpr T tmax(T a, T b) { return a > b ? a : b; }
template <typename T> constexpr T tclamp(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }
constexpr auto imin = tmin<int>;
constexpr auto imax = tmax<int>;
constexpr auto iclamp = tclamp<int>;
#define FABGL_SOUNDGEN_DEFAULT_SAMPLE_RATE 16384
class WaveformGenerator {
public:
  WaveformGenerator() : m_volume(100), m_enabled(false) {}
  virtual ~WaveformGenerator() {}
  virtual void setFrequency(int value) = 0;
  virtual int getSample() = 0;
  virtual int getSample16() { return getSample() << 8; }
  void setVolume(int v) { m_volume = v; }
  int volume() { return m_volume; }
  void enable(bool v) { m_enabled = v; }
  bool enabled() { return m_enabled; }
private:
  int m_volume; bool m_enabled;
};
class SoundGenerator {
public:
  SoundGenerator(int sr) : m_sr(sr) {}
  void attach(WaveformGenerator * g) { m_gen = g; }
  void detach(WaveformGenerator *) { m_gen = nullptr; }
  bool play(bool) { return false; }
  bool playing() { return false; }
  int sampleRate() { return m_sr; }
  void setOversampling(int f) { m_os = f; }
  int oversampling() { return m_os; }
  int m_os = 1;
  WaveformGenerator * m_gen = nullptr;
  int m_sr;
};
}
