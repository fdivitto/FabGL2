// Host test of fabgl::DrumMachine: see run.sh

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <vector>
#include "drummachine.h"
#include "kit.h"
#include "patterns.h"
using namespace fabgl;

static void writeWAV(const char * name, std::vector<int8_t> const & s, int sr)
{
  FILE * f = fopen(name, "wb");
  int n = s.size();
  int32_t v; int16_t w;
  fwrite("RIFF", 1, 4, f); v = 36 + n; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
  v = 16; fwrite(&v, 4, 1, f); w = 1; fwrite(&w, 2, 1, f); w = 1; fwrite(&w, 2, 1, f);
  v = sr; fwrite(&v, 4, 1, f); fwrite(&v, 4, 1, f); w = 1; fwrite(&w, 2, 1, f); w = 8; fwrite(&w, 2, 1, f);
  fwrite("data", 1, 4, f); v = n; fwrite(&v, 4, 1, f);
  for (auto x : s) { uint8_t u = x + 128; fwrite(&u, 1, 1, f); }
  fclose(f);
}

static void loadPattern(DrumPattern & p, int index)
{
  auto const & f = FactoryPatterns[index];
  p.clear(); p.setName(f.name); p.tempo = f.tempo; p.swing = f.swing; p.length = f.length;
  for (auto row = f.rows; row->instrument >= 0; ++row) p.setRow(row->instrument, row->steps);
}

int main()
{
  const int SR = KIT_SAMPLE_RATE;
  // mu-law roundtrip
  DrumSample::initDecodeTable();
  int maxErr = 0;
  for (int v = -32000; v <= 32000; v += 7) {
    int d = DrumSample::decode(DrumSample::encode(v));
    int err = abs(d - v), allowed = abs(v) / 16 + 40;
    if (err > allowed) { printf("mulaw error %d -> %d\n", v, d); return 1; }
    maxErr = err > maxErr ? err : maxErr;
  }
  printf("mu-law ok (max err %d)\n", maxErr);

  SoundGenerator sg(SR);
  DrumMachine dm;
  dm.begin(&sg);
  DrumSample * samples[16];
  for (int i = 0; i < 16; ++i) {
    samples[i] = new DrumSample(FactoryKits[0].sounds[i].data, FactoryKits[0].sounds[i].length, SR);
    dm.setSample(i, samples[i]);
  }
  dm.setChokeGroup(4, 1); dm.setChokeGroup(5, 1);

  // timing: ROCK 1 at 112 BPM: hits per step
  DrumPattern p;
  loadPattern(p, 0);
  dm.setPattern(&p);
  dm.play();
  std::vector<int8_t> out;
  int lastStep = -1, stepChanges = 0;
  std::vector<int> stepStart;
  int totalSamples = SR * 60 / 112 * 8;   // 2 bars
  for (int i = 0; i < totalSamples; ++i) {
    out.push_back((int8_t) dm.channel().getSample());
    if (dm.step() != lastStep) { lastStep = dm.step(); stepStart.push_back(i); ++stepChanges; }
  }
  double expected = SR * 60.0 / 112 / 4;
  printf("steps %d, step length expected %.1f, measured:", stepChanges, expected);
  for (int k = 1; k < 6; ++k) printf(" %d", stepStart[k] - stepStart[k - 1]);
  printf("\n  bar length %d (expected %.1f), loops %d\n", stepStart[16] - stepStart[0], expected * 16, dm.loops());
  int peak = 0; long clip = 0;
  for (auto x : out) { peak = abs(x) > peak ? abs(x) : peak; if (abs(x) >= 127) ++clip; }
  printf("  peak %d, clipped %ld\n", peak, clip);
  writeWAV("rock1.wav", out, SR);

  // swing 66
  p.swing = 66; dm.setSwing(66); dm.stop(); dm.play();
  stepStart.clear(); lastStep = -1;
  for (int i = 0; i < SR * 2; ++i) { dm.channel().getSample(); if (dm.step() != lastStep) { lastStep = dm.step(); stepStart.push_back(i); } }
  printf("swing 66: step lengths %d %d %d %d (pair %.1f)\n", stepStart[1]-stepStart[0], stepStart[2]-stepStart[1], stepStart[3]-stepStart[2], stepStart[4]-stepStart[3], expected * 2);

  // all factory patterns rendered, a song, peak stats
  DrumPattern pats[FACTORY_PATTERNS];
  for (int i = 0; i < FACTORY_PATTERNS; ++i) loadPattern(pats[i], i);
  out.clear();
  for (int i = 0; i < FACTORY_PATTERNS; ++i) {
    dm.stop();
    dm.setPattern(&pats[i]);
    dm.play();
    int n = (int) (SR * 60.0 / pats[i].tempo / 4 * pats[i].length * 2);
    int c = 0, pk = 0;
    for (int k = 0; k < n; ++k) { int8_t x = dm.channel().getSample(); out.push_back(x); if (abs(x) >= 126) ++c; pk = abs(x) > pk ? abs(x) : pk; }
    printf("  %-11s %3d BPM len %2d  peak %3d  near-clip %d\n", pats[i].name, pats[i].tempo, pats[i].length, pk, c);
  }
  writeWAV("allpatterns.wav", out, SR);

  // song mode with queue
  DrumPattern * song[] = { &pats[0], &pats[4], &pats[1] };
  dm.stop();
  dm.setSong(song, 3, false);
  dm.playSong(0);
  int lastPos = -2;
  for (int k = 0; k < SR * 12 && dm.playing(); ++k) {
    dm.channel().getSample();
    if (dm.songPosition() != lastPos) { lastPos = dm.songPosition(); printf("song pos %d at %d (pattern %s)\n", lastPos, k, dm.pattern()->name); }
  }
  printf("song ended: playing=%d\n", dm.playing());

  // queue in pattern mode
  dm.setPattern(&pats[0]); dm.play();
  for (int k = 0; k < SR; ++k) dm.channel().getSample();
  dm.queuePattern(&pats[1]);
  printf("queued: playing %s, next %s\n", dm.pattern()->name, dm.queuedPattern() ? dm.queuedPattern()->name : "-");
  for (int k = 0; k < SR * 3; ++k) dm.channel().getSample();
  printf("after: playing %s, next %s, step %d\n", dm.pattern()->name, dm.queuedPattern() ? dm.queuedPattern()->name : "-", dm.step());

  // record hit quantization
  DrumPattern rec; rec.tempo = 120; dm.stop(); dm.setPattern(&rec); dm.play();
  int stepLen = SR * 15 / 120;
  for (int k = 0; k < stepLen * 4 + stepLen / 4; ++k) dm.channel().getSample();   // 1/4 into step 4
  int s1 = dm.recordHit(1, 2);
  for (int k = 0; k < stepLen / 2; ++k) dm.channel().getSample();                  // 3/4 into step 4
  int s2 = dm.recordHit(0, 3);
  printf("record: step %d (expect 4) and %d (expect 5), pattern %d %d\n", s1, s2, rec.get(4, 1), rec.get(5, 0));
  for (int k = 0; k < 16; ++k) dm.channel().getSample();   // the live hit is played by the next block
  int hits0 = dm.hitCount(0);
  for (int k = 0; k < stepLen; ++k) dm.channel().getSample();
  printf("bass hits after step 5: %d (expect %d: no double hit)\n", dm.hitCount(0), hits0);

  // WAV loader: 16 bit mono 22050, and 44100 stereo 24 bit
  DrumSample ws;
  auto e = ws.loadWAV("kitwav/fd16/snare.wav", SR);
  printf("loadWAV snare: err %d len %d (expected %d)\n", (int) e, ws.length(), FactoryKits[0].sounds[1].length);
  e = ws.loadWAV("test44s24.wav", SR);
  printf("loadWAV 44.1k stereo 24 bit: err %d len %d (expected ~%d)\n", (int) e, ws.length(), SR / 2);
  e = ws.loadWAV("test11.wav", SR);
  printf("loadWAV 11025 mono 8 bit: err %d len %d (expected ~%d)\n", (int) e, ws.length(), SR / 2);
  e = ws.loadWAV("nofile.wav", SR);
  printf("missing: %d\n", (int) e);
  e = ws.loadWAV("test.cpp", SR);
  printf("not wav: %d\n", (int) e);
  // play loaded sample
  e = ws.loadWAV("test44s24.wav", SR);
  dm.stop(); dm.setSample(0, &ws); dm.trigger(0, 3);
  int pk = 0;
  for (int k = 0; k < SR / 2; ++k) { int x = abs(dm.channel().getSample()); pk = x > pk ? x : pk; }
  printf("loaded sample playback peak %d\n", pk);

  // noise gate: sound length (last non zero output sample) of normal hits at master volume 80%, gate off / on
  dm.setSample(0, samples[0]);
  dm.channel().setVolume(101);
  printf("noise gate (sound length in ms, gate off -> on):\n");
  for (int i = 0; i < 16; ++i) {
    int len[2];
    for (int gate = 0; gate < 2; ++gate) {
      dm.setNoiseGate(gate ? 3 : 0);
      for (int k = 0; k < SR / 10; ++k)   // silence: previous voices ended
        dm.channel().getSample();
      dm.trigger(i, 2);
      int last = 0;
      for (int k = 0; k < SR * 2; ++k)
        if (dm.channel().getSample())
          last = k;
      len[gate] = last * 1000 / SR;
    }
    printf("  %2d: %4d -> %4d\n", i, len[0], len[1]);
  }
  dm.setNoiseGate(3);

  // hits.wav: every instrument once (normal hit, level 80, master volume 80%), as the board outputs it (8 bit)
  {
    std::vector<int8_t> out;
    for (int i = 0; i < 16; ++i) {
      dm.setLevel(i, 80);
      dm.trigger(i, 2);
      for (int k = 0; k < (i == 6 || i == 7 ? 2 : 1) * SR; ++k)
        out.push_back(dm.channel().getSample());
    }
    writeWAV("hits.wav", out, SR);
    printf("hits.wav: every instrument once\n");
  }
  // hits16.wav: the same with 16 bit resolution (getSample16(), what the oversampled output of the sound generator
  // gets), no noise gate
  {
    dm.setNoiseGate(0);
    std::vector<int16_t> out;
    for (int i = 0; i < 16; ++i) {
      dm.trigger(i, 2);
      for (int k = 0; k < (i == 6 || i == 7 ? 2 : 1) * SR; ++k)
        out.push_back(dm.channel().getSample16());
    }
    FILE * f = fopen("hits16.wav", "wb");
    int n = out.size() * 2;
    int32_t v; int16_t w;
    fwrite("RIFF", 1, 4, f); v = 36 + n; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    v = 16; fwrite(&v, 4, 1, f); w = 1; fwrite(&w, 2, 1, f); w = 1; fwrite(&w, 2, 1, f);
    v = SR; fwrite(&v, 4, 1, f); v = SR * 2; fwrite(&v, 4, 1, f); w = 2; fwrite(&w, 2, 1, f); w = 16; fwrite(&w, 2, 1, f);
    fwrite("data", 1, 4, f); v = n; fwrite(&v, 4, 1, f);
    fwrite(out.data(), 2, out.size(), f);
    fclose(f);
    printf("hits16.wav: every instrument once, 16 bit\n");
  }
  return 0;
}
