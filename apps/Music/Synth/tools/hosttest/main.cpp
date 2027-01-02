// The user interface of the Synth on the Mac, with the real synthesizer: pictures at the sizes of the boards, checks and random
// touches. See run.sh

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


struct TestBank : Bank {
  int saved = 0;
  TestBank() { std::copy(FactoryPresets, FactoryPresets + PRESETS_COUNT, items); }
  bool save(int) override { ++saved; return true; }
};


// PolySynth::begin() without the sound generator
static constexpr int SampleRate = 16000;

static void startSynth(fabgl::PolySynth & s)
{
  s.m_envelope.setSampleRate(SampleRate);
  s.m_filterEnvelope.setSampleRate(SampleRate);
  s.m_filter.setSampleRate(SampleRate);
  s.m_lfo.setSampleRate(SampleRate);
  s.m_arpeggiator.setSampleRate(SampleRate);
  for (int i = 0; i < s.m_voicesCount; ++i)
    s.m_voices[i].setSampleRate(SampleRate);
  for (int n = 0; n < 128; ++n)
    s.m_noteInc[n] = fabgl::SynthVoice::phaseIncrement(440.0f * powf(2.0f, (n - 69) / 12.0f), SampleRate);
}


// loudness of the next milliseconds
static float play(fabgl::PolySynth & s, int ms)
{
  double sum = 0;
  int const n = SampleRate * ms / 1000;
  for (int i = 0; i < n; ++i) { float v = s.m_channel.getSample16(); sum += v * v; }
  return sqrt(sum / n);
}


// every text fits in its control
static void checkTexts(Widget * w)
{
  auto fail = [] (char const * text, int width, int room) { ++errors; printf("  FAILED text too long: %s (%d > %d)\n", text, width, room); };
  for (; w; w = w->m_next) {
    auto at = w->screenArea();
    if (!w->shown() || at.x < 0 || at.x >= App::instance()->width() || at.w == 0)
      continue;                                  // in another page
    if (auto label = dynamic_cast<Label *>(w)) {
      int n = label->font().textWidth(label->text());
      if (n > w->m_area.w) fail(label->text(), n, w->m_area.w);
    } else if (auto choice = dynamic_cast<Segmented *>(w)) {
      auto & f = App::instance()->font(TextStyle::Strong);
      for (int i = 0; i < choice->count(); ++i) {
        int n = f.textWidth(choice->m_items[i].text.c_str()), room = choice->itemArea(i).w - 6;
        if (n > room) fail(choice->m_items[i].text.c_str(), n, room);
      }
    } else if (auto button = dynamic_cast<Button *>(w)) {
      int n = App::instance()->font(TextStyle::Strong).textWidth(button->m_text.c_str()) + (button->m_icon != Icon::None ? App::instance()->dp(28) : 0);
      if (n > w->m_area.w) fail(button->m_text.c_str(), n, w->m_area.w);
    } else if (auto knob = dynamic_cast<Knob *>(w)) {
      auto & f = App::instance()->font(TextStyle::Small);
      int room = w->m_area.w + 2 * App::instance()->dp(4);
      if (f.textWidth(knob->m_caption.c_str()) > room) fail(knob->m_caption.c_str(), f.textWidth(knob->m_caption.c_str()), room);
      for (int i = knob->m_min; i <= knob->m_max; ++i)
        if (f.textWidth(knob->m_onText(i).c_str()) > room) { fail(knob->m_onText(i).c_str(), f.textWidth(knob->m_onText(i).c_str()), room); break; }
      int disk = std::min(knob->discArea().w, knob->discArea().h);
      if (disk < App::instance()->dp(32)) { ++errors; printf("  FAILED small knob: %s %d\n", knob->m_caption.c_str(), disk); }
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


// the first widget of a kind, accepted by a function
template <typename T> static T * find(Widget * w, std::function<bool(T *)> wanted = nullptr)
{
  for (; w; w = w->m_next) {
    auto t = dynamic_cast<T *>(w);
    if (t && t->shown() && (!wanted || wanted(t)))
      return t;
    if (auto r = find<T>(w->m_child, wanted))
      return r;
  }
  return nullptr;
}


static bool sameEnvelope(fabgl::ADSREnvelope & e, int a, int d, int s, int r)
{
  return e.attack() == a && e.decay() == d && e.sustain() == s && e.release() == r;
}


// the synthesizer has the sound of the pages
static bool inSynth(fabgl::PolySynth & s, Preset const & p)
{
  using F = fabgl::ResonantLowPassFilter;
  auto & a = s.arpeggiator();
  return (int) s.waveform() == p.wave && sameEnvelope(s.envelope(), p.attack, p.decay, p.sustain, p.release) &&
         sameEnvelope(s.filterEnvelope(), p.fAttack, p.fDecay, p.fSustain, p.fRelease) && s.filter().enabled() == p.filterOn &&
         s.filter().cutoff() == F::cutoffFromPosition(p.cutoff) && s.filter().resonance() == F::resonanceFromPosition(p.resonance) &&
         s.filter().envelopeAmount() == p.envAmount && (int) s.lfo().waveform() == p.lfoWave && s.lfo().rate() == fabgl::SynthLFO::rateFromPosition(p.lfoRate) &&
         s.lfo().cutoffDepth() == p.lfoCutoff && s.lfo().ampDepth() == p.lfoAmp && a.enabled() == p.arp.on && (int) a.mode() == p.arp.mode &&
         a.octaves() == p.arp.octaves && a.tempo() == p.arp.tempo && (int) a.division() == p.arp.division && a.gate() == p.arp.gate && a.latch() == p.arp.latch;
}


static void board(char const * name, int w, int h, float scale, Kind kind, int capacity)
{
  MemoryOutput out(w, h, scale, kind, capacity);
  App app;
  app.setOutput(&out);
  fabgl::PolySynth synth(8);
  startSynth(synth);
  TestBank bank;
  Player player(synth);
  Pages pages(player, bank);
  Pages::setTheme(app);
  pages.build(app);
  settle(app);
  int tabsCount = app.wide() ? 3 : 5;
  auto picture = [&] (std::string const & n) { out.save(std::string(name) + "_" + n); };
  auto show = [&] (int i) { pages.m_page = i; settle(app); };
  auto key = [&] (char const * text, bool down, bool shift = false) { KeyPress k { Key::Character }; strcpy(k.text, text); k.shift = shift; if (down) return app.shortcut(k); app.keyUp(k); return true; };
  auto special = [&] (Key k) { return app.shortcut(KeyPress { k }); };
  auto sounding = [&] { int n = 0; for (int i = 0; i < 8; ++i) n += player.voiceState(i) == 1; return n; };
  auto pagesArea = find<Pager>(app.page().m_child)->screenArea();
  printf("%s: pages %dx%d, piano %d high\n", name, pagesArea.w, pagesArea.h, pages.m_piano->area().h);

  // every page
  CHECK(pages.preset() == 0 && inSynth(synth, FactoryPresets[0]));
  for (int i = 0; i < tabsCount; ++i) {
    show(i);
    checkTexts(app.page().m_child);
    checkScreen(out, app, __LINE__);
    picture("page" + std::to_string(i));
    auto p = find<Page>(find<Pager>(app.page().m_child)->m_child);
    while (p && p->screenArea().x != 0) p = dynamic_cast<Page *>(p->m_next);
    CHECK(p && p->maxPosition() == 0);           // nothing to scroll
  }

  // every preset arrives to the synthesizer and to the controls
  for (int i = 1; i <= PRESETS_COUNT; ++i) {
    pages.selectPreset(i);
    auto & p = FactoryPresets[i % PRESETS_COUNT];
    CHECK(pages.preset() == i % PRESETS_COUNT && inSynth(synth, p) && !pages.m_name->m_modified);
    Preset before = pages.m_sound;
    for (auto & c : pages.m_controls) c();
    CHECK(before.sameSound(p));
    show(i % tabsCount);
    checkScreen(out, app, __LINE__);
  }
  pages.selectPreset(-1); CHECK(pages.preset() == 63);
  pages.selectPreset(0);

  // knobs: each one changes its parameter, two taps bring back the initial value
  int knobs = 0;
  for (int i = 0; i < tabsCount; ++i) {
    show(i);
    std::vector<Knob *> list;
    find<Knob>(app.page().m_child, [&] (Knob * k) { auto a = k->screenArea(); if (a.x >= 0 && a.x < w) list.push_back(k); return false; });
    for (auto k : list) {
      ++knobs;
      pages.selectPreset(20);
      auto a = k->screenArea();
      int x = a.x + a.w / 2, y = a.y + a.h / 2, v = k->value();
      int up = v < (k->m_min + k->m_max) / 2 ? -60 : 60;
      drag(app, 0, x, y, x, y + up * scale, 8);
      settle(app);
      CHECK(k->value() != v && pages.m_name->m_modified && inSynth(synth, pages.m_sound) && !pages.m_sound.sameSound(bank.items[20]));
      checkScreen(out, app, __LINE__);
      int moved = k->value();
      app.wheel(x, y, moved == k->m_min ? -1 : 1);
      CHECK(k->value() != moved && inSynth(synth, pages.m_sound));
      for (int i = 0; i < 2; ++i) { app.touch(0, TouchAction::Down, x, y, now); app.frame(now += 40); app.touch(0, TouchAction::Up, x, y, now); app.frame(now += 60); } settle(app);
      CHECK(k->value() == k->m_default && inSynth(synth, pages.m_sound));
      now += 1000;
    }
  }
  CHECK(knobs == 18);

  // graphs: the points follow the finger
  pages.selectPreset(18);
  show(1);
  if (app.wide()) show(0);
  {
    auto g = find<EnvelopeGraph>(app.page().m_child, [&] (EnvelopeGraph * g) { auto a = g->screenArea(); return a.x >= 0 && a.x < w; });
    auto a = g->screenArea();
    EnvelopeGraph::Point p[5];
    g->points(p);
    float ms = g->msToPixels();
    drag(app, 0, a.x + p[3].x, a.y + p[3].y, a.x + p[3].x - 800 * ms, a.y + a.h / 2, 10);
    CHECK(abs(pages.m_sound.release - 950) < 40 && abs(pages.m_sound.sustain - 50) < 8);
    g->points(p);
    drag(app, 0, a.x + p[2].x, a.y + p[2].y, a.x + p[2].x + 500 * ms, a.y + a.h + 50, 10);
    CHECK(abs(pages.m_sound.decay - 700) < 40 && pages.m_sound.sustain == 0);
    g->points(p);
    drag(app, 0, a.x + p[1].x, a.y + p[1].y, a.x + p[1].x + 300 * ms, a.y + p[1].y, 10);
    CHECK(abs(pages.m_sound.attack - 305) < 40 && inSynth(synth, pages.m_sound));
    checkScreen(out, app, __LINE__);
    picture("envelope");
  }
  show(app.wide() ? 0 : 2);
  {
    auto g = find<FilterGraph>(app.page().m_child);
    auto a = g->screenArea();
    int cutoff = pages.m_sound.cutoff, resonance = pages.m_sound.resonance;
    app.touch(0, TouchAction::Down, a.x + a.w / 2, a.y + a.h / 2, now);
    CHECK(pages.m_sound.cutoff == cutoff);
    for (int i = 1; i <= 10; ++i) { app.frame(now += 16); app.touch(0, TouchAction::Move, a.x + a.w / 2 - a.w * i / 50, a.y + a.h / 2 - a.h * i / 25, now); }
    app.frame(now += 16);
    picture("filter");
    app.touch(0, TouchAction::Up, 0, 0, now);
    CHECK(pages.m_sound.cutoff < cutoff && pages.m_sound.cutoff > cutoff - 40 && abs(pages.m_sound.resonance - resonance - 44) < 9 && inSynth(synth, pages.m_sound));
    checkScreen(out, app, __LINE__);
    tapOn(app, find<Switch>(app.page().m_child));
    CHECK(!synth.filter().enabled());
    checkScreen(out, app, __LINE__);
    picture("bypass");
  }

  // notes: two fingers, real keyboard, MIDI
  pages.selectPreset(18);
  auto piano = pages.m_piano;
  auto r = piano->screenArea();
  auto x = [&] (int n) { auto a = piano->keyArea(n - piano->note()); return r.x + a.x + a.w / 2; };
  int low = r.bottom() - 4;
  app.touch(0, TouchAction::Down, x(60), low, now);
  app.touch(1, TouchAction::Down, x(64), low, now);
  CHECK(sounding() == 2 && play(synth, 100) > 500);
  key("h", true); key("A", true, true);
  CHECK(sounding() == 3);          // C is already held by a finger
  pages.midiNote(67, true); pages.midiNote(100, true);
  CHECK(piano->isDown(67) && play(synth, 50) > 500);
  for (int i = 0; i < 8; ++i) pages.update(true);
  app.frame(now += 40);
  checkScreen(out, app, __LINE__);
  picture("chord");
  app.touch(0, TouchAction::Up, 0, 0, now); app.touch(1, TouchAction::Up, 0, 0, now);
  key("h", false); key("a", false); pages.midiNote(67, false); pages.midiNote(100, false);
  CHECK(sounding() == 0);
  play(synth, 1000);
  CHECK(play(synth, 100) < 20);
  // a note held on two keyboards ends with the last one
  key("s", true); pages.midiNote(62, true); key("s", false); CHECK(player.m_midi[62] && sounding() >= 1);
  pages.midiNote(62, false); CHECK(sounding() == 0);
  // another octave: the keys are released, the MIDI notes go on and are shown where they are
  key("d", true); pages.midiNote(72, true);
  key("x", true);
  CHECK(piano->note() == 72 && piano->isDown(72) && player.m_midi[72] && !player.m_keys[64] && sounding() == 1);
  checkScreen(out, app, __LINE__);
  key("d", false); pages.midiAllOff(); CHECK(sounding() == 0 && !piano->isDown(72));
  for (int i = 0; i < 9; ++i) key("x", true);
  CHECK(piano->note() == 84);
  for (int i = 0; i < 9; ++i) key("z", true);
  CHECK(piano->note() == 24);
  checkScreen(out, app, __LINE__);
  for (int i = 0; i < 3; ++i) key("x", true);
  // every key of the two layouts
  for (auto k : { "a", "w", "s", "e", "d", "f", "t", "g", "y", "h", "u", "j", "k", "o", "l", "p", ";", "'", "]", "\u00f2", "\u00e0", "+", "P", ":" }) {
    key(k, true); CHECK(sounding() == 1); key(k, false); CHECK(sounding() == 0); play(synth, 400);
  }
  // the others
  key("3", true); CHECK(synth.waveform() == fabgl::SynthWaveform::Pulse || pages.m_sound.wave == 2); CHECK(pages.m_name->m_modified);
  CHECK(special(Key::PageDown) && pages.preset() == 19 && special(Key::PageUp) && special(Key::PageUp) && pages.preset() == 17);
  CHECK(special(Key::F1) && synth.arpeggiator().enabled() && special(Key::F2) && synth.arpeggiator().latch() && !special(Key::F3) && !special(Key::Tab));
  show(app.wide() ? 1 : 3);
  // arpeggio with latch: it plays alone, until another preset
  for (auto k : { "a", "d", "g" }) key(k, true);
  for (auto k : { "a", "d", "g" }) key(k, false);
  CHECK(play(synth, 1000) > 200);
  pages.update(false);
  checkScreen(out, app, __LINE__);
  picture("arpeggio");
  pages.selectPreset(18); play(synth, 1500);
  CHECK(play(synth, 200) < 20);

  // list of the presets
  tapOn(app, pages.m_name);
  {
    auto list = find<ListView>(app.inputRoot());
    CHECK(list && list->count() == 71);
    picture("presets");
    int headers = 0, last = -1, total = 0;
    for (int i = 0; i < list->count(); ++i) {
      ListRow row; list->m_fill(i, row);
      if (row.header) ++headers;
      else { int n = atoi(row.text.c_str()); CHECK(n == last + 1 || last == -1); last = n; ++total; CHECK(row.text.find(FactoryPresets[n - 1].name) == 4); }
    }
    CHECK(headers == 7 && total == 64 && last == 64);
    ListRow row; list->m_fill(list->selection(), row); CHECK(atoi(row.text.c_str()) == 19);
    list->choose(3); settle(app);
    CHECK(pages.preset() == 2);
    // keys released while it is open
    key("a", true); CHECK(sounding() == 0);
    app.key(Key::Escape, true); settle(app);
    CHECK(app.inputRoot() == &app.page());
  }

  // save with another name, in another place
  show(tabsCount - 1);
  pages.m_sound.cutoff = 77; pages.changed();
  pages.showSave(); settle(app);
  {
    auto slot = find<Stepper>(app.inputRoot());
    auto field = find<TextField>(app.inputRoot());
    CHECK(slot && field && field->text() == "SOFT HORNS");
    tapOn(app, slot, .95f);
    tapOn(app, field);
    for (int i = 0; i < 40; ++i) app.frame(now += 16);
    picture("save");
    field->setText("my sound  ");
    app.edit(nullptr); settle(app);
    tapOn(app, find<Button>(app.inputRoot(), [] (Button * b) { return b->m_text == "Save"; }));
    CHECK(bank.saved == 1 && pages.preset() == 3 && !strcmp(bank.items[3].name, "MY SOUND") && bank.items[3].cutoff == 77 && !pages.m_name->m_modified);
  }
  settle(app);
  tapOn(app, find<Button>(app.page().m_child, [] (Button * b) { return b->m_text == "Factory sound"; }));
  CHECK(pages.m_name->m_modified && pages.m_sound.sameSound(FactoryPresets[3]));
  int volume = -1;
  pages.onVolume = [&] (int v) { volume = v; };
  tapOn(app, find<Slider>(app.page().m_child), .5f);
  CHECK(volume > 55 && volume < 72);
  checkScreen(out, app, __LINE__);

  // random touches and notes
  srand(7);
  for (int i = 0; i < 1500; ++i) {
    for (int f = 0; f < 2; ++f)
      app.touch(f, (TouchAction) (rand() % 3), rand() % w, rand() % 3 ? rand() % h : r.y + rand() % r.h, now);
    if (i % 20 == 0) pages.midiNote(rand() % 128, rand() % 2);
    if (i % 90 == 0) special(rand() % 2 ? Key::F1 : Key::PageDown);
    if (i % 3 == 0) pages.update(rand() % 2);
    play(synth, 2);
    app.frame(now += 5 + rand() % 40);
    if (i % 60 == 59) {
      for (int f = 0; f < 2; ++f) app.touch(f, TouchAction::Up, 0, 0, now);
      pages.midiAllOff();
      for (int n = 0; n < 128; ++n) CHECK(!player.m_keys[n]);
      checkScreen(out, app, __LINE__);
      CHECK(inSynth(synth, pages.m_sound));
    }
  }
}


int main(int argc, char * * argv)
{
  if (argc > 1 && !strcmp(argv[1], "fnk0104")) board("fnk0104", 480, 320, 1.0f, Kind::SPI, 480 * 12);
  if (argc > 1 && !strcmp(argv[1], "fnk0115")) board("fnk0115", 800, 480, 1.42f, Kind::RGB, 800 * 12);
  if (argc > 1 && !strcmp(argv[1], "vga"))     board("vga", 640, 480, 1.3f, Kind::VGA, 640 * 8);
  if (argc > 1 && !strcmp(argv[1], "vgasmall")) board("vgasmall", 480, 320, 1.0f, Kind::VGA, 640 * 8);       // without PSRAM
  printf(errors ? "%d ERRORS\n" : "OK\n", errors);
  return errors != 0;
}
