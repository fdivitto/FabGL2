#pragma once
#include "fabutils.h"
namespace fabgl {
class WaveformGenerator {
public:
  virtual ~WaveformGenerator() { }
  virtual void setFrequency(int) = 0;
  virtual int  getSample() = 0;
  virtual int  getSample16()     { return getSample() << 8; }
  void setVolume(int value)      { m_volume = value; }
  int  volume()                  { return m_volume; }
  void enable(bool value)        { m_enabled = value; }
  bool enabled()                 { return m_enabled; }
  int  sampleRate()              { return 22050; }
  uint32_t duration()            { return -1; }
  void decDuration()             { }
private:
  int  m_volume  = 100;
  bool m_enabled = false;
};
struct SoundGenerator {
  SoundGenerator(int) { }
  void setOversampling(int) { }
  void setVolume(int) { }
  void attach(WaveformGenerator *) { }
  void play(bool) { }
};
}
