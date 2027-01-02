// The pages of SoundScope on the Mac: pictures at the sizes of the boards, in every language, and random touches. See run.sh

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>

#define private public
#define protected public
#include "pages.h"
#undef private
#undef protected

using namespace fabgl::touch;

#include "memoryoutput.h"

Options options;


// synthesized sound, analyzed by the code used on the boards
struct TestSound : Sound {
  bool  microphone = true, hold_ = false;
  float frequency = 220, amplitude = .4f, brightness = 1, vibrato = 0;     // amplitude 0 = silence
  Analysis analysis = Analysis::Idle;
  int   columns = 0, analyses = 0;
  Heard result = { };
  RealFFT fft;
  ::Spectrum spectrum;
  PitchDetector pitch;
  std::vector<float> work = std::vector<float>(::Spectrum::FASTSIZE);
  std::vector<int16_t> buffer = std::vector<int16_t>(65536);
  std::vector<Envelope> env = std::vector<Envelope>(ENVELOPE_SIZE);
  double phase = 0;
  int    time = 0;

  TestSound() {
    fft.begin(::Spectrum::FASTSIZE, true);
    spectrum.begin(&fft, work.data(), SAMPLERATE);
    pitch.begin(&fft, work.data(), SAMPLERATE);
  }

  // 40 ms of sound
  void advance() {
    if (hold_) return;
    int const n = SAMPLERATE / 25;
    std::move(buffer.begin() + n, buffer.end(), buffer.begin());
    std::move(env.begin() + 4, env.end(), env.begin());
    for (int i = 0; i < n; ++i, ++time) {
      float t = (float) time / SAMPLERATE, v = (rand() % 2000 - 1000) * 1e-7f;
      phase += frequency * exp2f(vibrato * sinf(t * 30) / 1200) / SAMPLERATE;
      phase -= floor(phase);
      for (int h = 1; h <= 12 && amplitude > 0; ++h) v += amplitude * (.6f + .4f * sinf(t * 2)) * sinf(2 * M_PI * phase * h) / powf(h, 2 - brightness);
      buffer[buffer.size() - n + i] = std::clamp(v, -1.f, 1.f) * 32000;
    }
    for (int k = 0; k < 4; ++k) {
      float peak = 0, sum = 0;
      for (int i = 0; i < n / 4; ++i) { float v = buffer[buffer.size() - n + k * n / 4 + i]; peak = std::max(peak, fabsf(v)); sum += v * v; }
      env[env.size() - 4 + k] = { (uint16_t) peak, (uint16_t) sqrtf(sum / (n / 4)) };
    }
  }

  bool ready() const override { return microphone; }
  void setAnalysis(Analysis a, int c) override { analysis = a; columns = c; }
  void hold(bool v) override { hold_ = v; }
  bool held() const override { return hold_; }
  void samples(int16_t * d, int n) const override { memcpy(d, &buffer[buffer.size() - n], n * 2); }
  void envelope(Envelope * d, int n) const override { memcpy(d, &env[env.size() - n], n * sizeof(Envelope)); }
  int  level() override { return amplitude * 20000; }

  Heard const * heard() override {
    if (!microphone || analysis == Analysis::Idle) return nullptr;
    ++analyses;
    ++result.serial;
    if (analysis != Analysis::Curve) {
      std::vector<int16_t> s(buffer.end() - PitchDetector::PREROLL - PitchDetector::WINDOW, buffer.end());
      float clarity, f = pitch.detect(s.data(), &clarity);
      result.pitch = clarity > .88f && f >= 25 ? f : 0;
    }
    if (analysis != Analysis::Pitch) {
      spectrum.setSize(FFTSizes[options.resolution]);
      spectrum.setWeighting((Weighting) options.weighting);
      spectrum.add(&buffer[buffer.size() - spectrum.size()], .4f);
    }
    if (analysis == Analysis::Curve) {
      if (columns > 1) spectrum.curve(result.curve, columns);
      result.columns   = columns;
      result.perOctave = PerOctave[options.octave];
      result.bands     = spectrum.bands(result.band, result.perOctave);
      for (int i = 0; i < columns; ++i) result.curveHold[i] = std::max(result.curve[i], result.curveHold[i] - 1);
      for (int i = 0; i < result.bands; ++i) result.bandHold[i] = std::max(result.band[i], result.bandHold[i] - 1);
      spectrum.peak(&result.peakFrequency, &result.peakLevel);
    } else if (analysis == Analysis::Harmonics && result.pitch > 0)
      result.distortion = spectrum.harmonics(result.pitch, result.harmonics, ::Spectrum::HARMONICS);
    return &result;
  }
};


static void hear(App & app, Pages & pages, TestSound & sound, int ms)
{
  for (int i = 0; i < ms; i += 40) {
    sound.advance();
    pages.update();
    app.frame(now += 40);
  }
}


// every text fits in its control
static void checkTexts(Widget * w)
{
  for (; w; w = w->m_next) {
    if (!w->m_visible)
      continue;
    if (auto label = dynamic_cast<Label *>(w)) {
      if (label->font().textWidth(label->text()) > w->m_area.w)
        ++errors, printf("  FAILED text too long, language %d: %s (%d > %d)\n", options.language, label->text(), label->font().textWidth(label->text()), w->m_area.w);
    } else if (auto choice = dynamic_cast<Choice *>(w)) {
      auto & f = App::instance()->font(dynamic_cast<NavBar *>(w) ? TextStyle::Small : TextStyle::Strong);
      for (int i = 0; i < choice->count(); ++i)
        if (f.textWidth(choice->m_items[i].text.c_str()) > choice->itemArea(i).w - 6)
          ++errors, printf("  FAILED item too long, language %d: %s (%d > %d)\n", options.language, choice->m_items[i].text.c_str(), f.textWidth(choice->m_items[i].text.c_str()), choice->itemArea(i).w - 6);
    } else if (auto stepper = dynamic_cast<Stepper *>(w)) {
      auto & f = App::instance()->font(TextStyle::Strong);
      int side = std::min(w->m_area.h, w->m_area.w / 3);
      for (int i = stepper->m_min; i <= stepper->m_max && stepper->m_onText; ++i)
        if (f.textWidth(stepper->m_onText(i).c_str()) > w->m_area.w - 2 * side)
          ++errors, printf("  FAILED value too long, language %d: %s\n", options.language, stepper->m_onText(i).c_str());
    }
    checkTexts(w->m_child);
  }
}


// what is on the screen must be the same as a complete drawing
static void checkScreen(MemoryOutput & out, App & app, int line)
{
  settle(app);
  auto before = out.picture();
  app.page().invalidate();
  app.frame(now += 1);
  if (before != out.picture())
    ++errors, printf("  FAILED line %d: the screen is different from a complete drawing\n", line);
}


static void tapAt(App & app, int x, int y)
{
  app.touch(0, TouchAction::Down, x, y, now);
  app.frame(now += 50);
  app.touch(0, TouchAction::Up, x, y, now);
  settle(app);
}


static void tapOn(App & app, Widget * w, float x = .5f)
{
  auto a = w->screenArea();
  tapAt(app, a.x + a.w * x, a.y + a.h / 2);
}


static void board(char const * name, int w, int h, float scale, Kind kind, int capacity)
{
  MemoryOutput out(w, h, scale, kind, capacity);
  App app;
  app.setOutput(&out);
  Pages::setTheme(app);
  Pages::showSplash(app);
  settle(app);
  out.save(std::string(name) + "_splash");
  app.page().setJustify(Justify::Start);
  TestSound sound;
  Pages pages(sound);
  int changes = 0;
  pages.onOptions = [&] { ++changes; };
  pages.build(app);
  auto picture = [&] (std::string const & n) { out.save(std::string(name) + "_" + n); };
  auto modes = [&] (SoundView * view) { return dynamic_cast<Segmented *>(view->next()->m_child); };

  // spectrum: every mode, chosen with the finger
  static char const * const Modes[] = { "bars", "line", "both", "sonogram", "cascade", "harmonics" };
  hear(app, pages, sound, 200);
  CHECK(pages.m_spectrum->m_valid);
  for (int i = 0; i < SpectrumModes; ++i) {
    tapOn(app, modes(pages.m_spectrum), (i + .5f) / (int) SpectrumModes);
    CHECK(options.spectrum == i && (i == 0 || changes == i));
    for (int k = 0; k < 24; ++k) { sound.frequency = 220 * exp2f((k % 8) / 6.f); hear(app, pages, sound, k < 12 ? 120 : 200); }
    sound.frequency = 220;
    hear(app, pages, sound, 1000);
    CHECK(pages.m_spectrum->m_valid);
    if (i != ViewHarmonics) CHECK(fabsf(pages.m_spectrum->m_heard->peakFrequency - 220) < 3);
    else CHECK(fabsf(pages.m_spectrum->m_pitch - 220) < .5f);
    checkScreen(out, app, __LINE__);
    picture(Modes[i]);
    // the finger: the page doesn't change, the cursor leaves after a while
    auto g = pages.m_spectrum->screenArea();
    drag(app, 0, g.x + g.w / 4, g.y + g.h / 2, g.x + g.w * 2 / 3, g.y + g.h / 2, 6);
    settle(app);
    CHECK(pages.m_spectrum->m_cursor > 0 && pages.view().index() == Pages::Spectrum);
    hear(app, pages, sound, 200);
    checkScreen(out, app, __LINE__);
    picture(std::string(Modes[i]) + "_cursor");
    hear(app, pages, sound, 4200);
    CHECK(pages.m_spectrum->m_cursor == -1);
  }
  // held: another mode with the same sound
  tapOn(app, modes(pages.m_spectrum), .1f);
  hear(app, pages, sound, 400);
  tapOn(app, pages.m_hold);
  CHECK(sound.held());
  auto before = sound.buffer;
  tapOn(app, modes(pages.m_spectrum), 1.5f / (int) SpectrumModes);
  hear(app, pages, sound, 400);
  CHECK(before == sound.buffer && pages.m_spectrum->m_valid);
  checkScreen(out, app, __LINE__);
  picture("held");
  tapOn(app, pages.m_hold);
  CHECK(!sound.held());
  // silence: the scale goes down
  sound.amplitude = 0;
  hear(app, pages, sound, 9000);
  CHECK(pages.m_spectrum->m_top == -40);
  checkScreen(out, app, __LINE__);
  picture("silence");
  sound.amplitude = .4f;

  // tuner
  auto page = [&] (int i) { tapOn(app, &pages.view().bar(), (i + .5f) / 4); CHECK(pages.view().index() == i); };
  page(Pages::Tuner);
  picture("tuner_empty");
  sound.vibrato = 8;
  sound.frequency = 440;
  hear(app, pages, sound, 2500);
  CHECK(pages.m_tuner->m_target == 69 && pages.m_tuner->m_active && fabsf(pages.m_tuner->deviation()) < 9);
  checkScreen(out, app, __LINE__);
  picture("tuner_synth");
  for (int i = 0; i < 40; ++i) {
    // what is drawn in pieces is right at every moment
    sound.frequency = 440 * exp2f(i * 17 / 1200.f);
    hear(app, pages, sound, 120);
    checkScreen(out, app, __LINE__);
  }
  sound.vibrato = 0;
  sound.frequency = 440 * exp2f(1 / 12.f) * 1.005f;
  hear(app, pages, sound, 1500);
  CHECK(pages.m_tuner->m_target == 70);
  picture("tuner_sharp");
  tapOn(app, pages.m_reference, .95f);
  CHECK(options.reference == 441);
  tapOn(app, pages.m_reference, .05f);
  CHECK(options.reference == 440);
  sound.frequency = 110.05f;
  for (int i : { TunerGuitar, TunerBass }) {
    tapOn(app, modes(pages.m_tuner), (i + .5f) / (int) TunerModes);
    hear(app, pages, sound, 1000);
    CHECK(pages.m_tuner->m_target == (i == TunerGuitar ? 45 : 43));
    checkScreen(out, app, __LINE__);
    picture(i == TunerGuitar ? "tuner_guitar" : "tuner_bass");
  }
  tapOn(app, modes(pages.m_tuner), 1.5f / (int) TunerModes);
  auto t = pages.m_tuner->screenArea();
  auto string = [&] (int i) { tapAt(app, t.x + t.w * (i * 2 + 1) / 12, t.bottom() - app.dp(20)); };
  string(3);
  hear(app, pages, sound, 600);
  CHECK(pages.m_tuner->m_locked == 3 && pages.m_tuner->m_target == 55);
  checkScreen(out, app, __LINE__);
  picture("tuner_locked");
  string(3);
  hear(app, pages, sound, 600);
  CHECK(pages.m_tuner->m_locked == -1 && pages.m_tuner->m_target == 45);
  sound.amplitude = 0;
  hear(app, pages, sound, 1500);
  CHECK(!pages.m_tuner->m_active);
  checkScreen(out, app, __LINE__);
  sound.amplitude = .4f;
  // elsewhere the finger changes the page
  drag(app, 0, t.x + t.w * 3 / 4, t.y + 40, t.x + t.w / 8, t.y + 40, 6);
  settle(app);
  CHECK(pages.view().index() == Pages::Wave);

  // waveform
  sound.frequency = 196;
  static char const * const Waves[] = { "scope", "envelope", "phase" };
  for (int i = 0; i < WaveModes; ++i) {
    tapOn(app, modes(pages.m_wave), (i + .5f) / (int) WaveModes);
    CHECK(options.wave == i);
    hear(app, pages, sound, 1000);
    checkScreen(out, app, __LINE__);
    picture(Waves[i]);
  }
  tapOn(app, pages.m_time, .9f);
  CHECK(options.delay == 2);
  tapOn(app, modes(pages.m_wave), .5f);
  tapOn(app, pages.m_gain, .9f);
  CHECK(options.linear == 1);
  for (int i = 0; i < 4; ++i) { tapOn(app, pages.m_time, .1f); hear(app, pages, sound, 400); checkScreen(out, app, __LINE__); }
  CHECK(options.seconds == 0);
  picture("envelope_linear");
  tapOn(app, modes(pages.m_wave), .1f);
  // the wave doesn't move
  hear(app, pages, sound, 400);
  sound.amplitude = .4f;
  for (int i = 0; i < 8; ++i) { tapOn(app, pages.m_time, .1f); hear(app, pages, sound, 200); }
  CHECK(options.timeDiv == 0);
  picture("scope_fast");
  for (int i = 0; i < 8; ++i) { tapOn(app, pages.m_time, .9f); hear(app, pages, sound, 200); checkScreen(out, app, __LINE__); }
  CHECK(options.timeDiv == 7);
  picture("scope_slow");
  for (int i = 0; i < 9; ++i) { tapOn(app, pages.m_gain, .9f); hear(app, pages, sound, 120); checkScreen(out, app, __LINE__); }
  CHECK(options.waveGain == 8);

  // options
  page(Pages::Settings);
  CHECK(sound.analysis == Analysis::Idle);
  picture("options");

  // without microphone
  sound.microphone = false;
  for (int i : { Pages::Spectrum, Pages::Tuner, Pages::Wave }) {
    page(i);
    hear(app, pages, sound, 200);
    checkScreen(out, app, __LINE__);
  }
  picture("no_microphone");
  sound.microphone = true;

  // every language, the longest names of the notes
  options.italian = 1;
  sound.frequency = 440 * exp2f(-1 / 12.f);       // SOL#
  for (int i = 0; i < LANGUAGES; ++i) {
    options.language = i;
    for (int tab = 0; tab < 4; ++tab) {
      pages.build(app, (Pages::Tab) tab);
      settle(app);
      hear(app, pages, sound, 600);
      for (int k = 0; k < WaveModes && tab == Pages::Wave; ++k) { options.wave = k; pages.updateSteppers(); checkTexts(&app.page()); }
      options.wave = ViewScope;
      pages.updateSteppers();
      checkTexts(&app.page());
      pages.start();
      hear(app, pages, sound, 600);
      checkScreen(out, app, __LINE__);
      picture("lang" + std::to_string(i) + "_" + std::to_string(tab));
    }
    CHECK(app.font(TextStyle::Body).textWidth(tr(T::NoMicrophone)) <= app.dp(144));
  }
  // readouts of the two sides don't overlap
  {
    auto & f = app.font(TextStyle::Strong);
    CHECK(f.textWidth("12.345 kHz  SOL#9 -50") + f.textWidth("-100.0 dB (A)") + f.textWidth("Peak") + app.dp(50) < w);
    CHECK(f.textWidth("1.234 kHz  SOL#6 -50") + app.font(TextStyle::Body).textWidth("-10.0 dB   RMS -20.0   Crest 10.0") + app.dp(40) < w);
  }

  // random touches, with the sound
  srand(7);
  for (int i = 0; i < 700; ++i) {
    if (i % 50 == 0) { sound.frequency = 60 * exp2f(rand() % 50 / 10.f); sound.amplitude = rand() % 4 * .2f; }
    for (int f = 0; f < 2; ++f)
      app.touch(f, (TouchAction) (rand() % 3), rand() % w, rand() % h, now);
    if (i % 3 == 0) { sound.advance(); pages.update(); }
    app.frame(now += 5 + rand() % 40);
    if (i % 60 == 59) {
      for (int f = 0; f < 2; ++f) app.touch(f, TouchAction::Up, 0, 0, now);
      checkScreen(out, app, __LINE__);
    }
  }
}


int main(int argc, char * * argv)
{
  if (argc > 1 && !strcmp(argv[1], "fnk0104")) board("fnk0104", 480, 320, 1.0f, Kind::SPI, 480 * 12);
  if (argc > 1 && !strcmp(argv[1], "fnk0115")) board("fnk0115", 800, 480, 1.42f, Kind::RGB, 800 * 12);
  if (argc > 1 && !strcmp(argv[1], "vga"))     board("vga", 640, 480, 1.3f, Kind::VGA, 640 * 8);
  printf(errors ? "%d ERRORS\n" : "OK\n", errors);
  return errors != 0;
}
