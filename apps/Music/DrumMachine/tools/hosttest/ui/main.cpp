// The user interface of DrumMachine on the Mac, with the real drum machine: pictures at the sizes of the boards, checks and random
// touches. See run.sh

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <filesystem>

#define private public
#define protected public
#include "pages.h"
#undef private
#undef protected

using namespace fabgl::touch;
using fabgl::DrumPattern;

#include "memoryoutput.h"


static constexpr int SampleRate = 22050;


struct TestStore : Store {
  Studio * studio = nullptr;
  std::map<int, DrumPattern> saved;
  SongData song { };
  KitSettings kit { };
  int kitNumber = -1, songs = 0, kits = 0, cleared = 0;
  std::string paths[Instruments];
  bool savePattern(int i) override { saved[i] = studio->patterns[i]; return true; }
  void restorePattern(int i) override { if (saved.count(i)) studio->patterns[i] = saved[i]; else Studio::loadFactoryPattern(studio->patterns[i], i); }
  bool saveSong(SongData const & s) override { song = s; ++songs; return true; }
  bool saveKit(KitSettings const & k, int n, std::string const * p) override { kit = k; kitNumber = n; ++kits; for (int i = 0; i < Instruments; ++i) paths[i] = p[i]; return true; }
  void clear() override { saved.clear(); ++cleared; }
};


// loudness of the next milliseconds
static float play(fabgl::DrumMachine & d, int ms)
{
  double sum = 0;
  int const n = std::max(SampleRate * ms / 1000, 1);
  for (int i = 0; i < n; ++i) { float v = d.m_channel.getSample16(); sum += v * v; }
  return sqrt(sum / n);
}


static void writeWAV(std::string const & path, int samples)
{
  auto f = fopen(path.c_str(), "wb");
  auto u32 = [&] (uint32_t v) { fwrite(&v, 4, 1, f); };
  auto u16 = [&] (uint16_t v) { fwrite(&v, 2, 1, f); };
  fwrite("RIFF", 4, 1, f); u32(36 + samples * 2); fwrite("WAVEfmt ", 8, 1, f); u32(16); u16(1); u16(1); u32(SampleRate); u32(SampleRate * 2); u16(2); u16(16);
  fwrite("data", 4, 1, f); u32(samples * 2);
  for (int i = 0; i < samples; ++i) u16((int16_t) (20000 * sin(i * .1)));
  fclose(f);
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


static void board(char const * name, int w, int h, float scale, Kind kind, int capacity)
{
  MemoryOutput out(w, h, scale, kind, capacity);
  App app;
  app.setOutput(&out);
  fabgl::DrumMachine drums;
  drums.m_sampleRate  = SampleRate;
  drums.m_clickLength = 100;
  drums.m_click       = (int16_t *) calloc(200, 2);
  TestStore store;
  Studio studio(drums, store);
  store.studio = &studio;
  studio.start(Studio::defaultKit(), 0, nullptr, nullptr);
  CHECK(studio.song().length == 12 && !studio.songMode() && drums.level(0) == 90 && drums.chokeGroup(4) == 1);
  Pages pages(studio);
  Pages::setTheme(app);
  pages.build(app);
  app.every(20, [&] { pages.update(); });
  // the music goes on with the time of the interface
  auto run = [&] (int ms) { for (int t = 0; t < ms; t += 10) { play(drums, 10); app.frame(now += 10); } };
  auto check = [&] (int line) { checkScreen(out, app, line); };
  settle(app);
  bool wide = app.wide();
  int  tabsCount = wide ? 5 : 7, grid = wide ? 0 : 1, mixer = wide ? 1 : 2, sound = wide ? 2 : 3, pattern = wide ? 2 : 4, song = tabsCount - 2, setup = tabsCount - 1;
  CHECK(pages.m_pages == tabsCount);
  auto picture = [&] (std::string const & n) { out.save(std::string(name) + "_" + n); };
  auto show = [&] (int i) { pages.m_page = i; settle(app); };
  auto press = [&] (char const * text, int digit = -1) { KeyPress k { Key::Character }; strcpy(k.text, text); k.digit = digit; return k; };
  auto special = [&] (Key k) { return app.shortcut(KeyPress { k }); };
  auto button = [&] (char const * text) { return find<Button>(app.inputRoot(), [&] (Button * b) { auto a = b->screenArea(); return b->m_text == text && a.x >= 0 && a.x < w; }); };
  auto knob = [&] (char const * text) { return find<Knob>(app.page().m_child, [&] (Knob * k) { auto a = k->screenArea(); return k->m_caption == text && a.x >= 0 && a.x < w; }); };
  auto cell = [&] (int i, int c) { auto r = pages.m_grid->screenArea(); auto a = pages.m_grid->cellArea(i, c); return Area(r.x + a.x + a.w / 2, r.y + a.y + a.h / 2, a.w, a.h); };

  // every page
  for (int i = 0; i < tabsCount; ++i) {
    show(i);
    checkTexts(app.page().m_child);
    check(__LINE__);
    picture("page" + std::to_string(i));
    auto p = find<Page>(find<Pager>(app.page().m_child)->m_child);
    while (p && p->screenArea().x != 0) p = dynamic_cast<Page *>(p->m_next);
    CHECK(p && p->maxPosition() == 0); if (p && p->maxPosition()) printf("page %d: %d\n", i, p->maxPosition());          // nothing to scroll
  }

  // nothing is drawn when nothing changes
  { auto before = app.stats().frames; run(1000); CHECK(app.stats().frames == before); pages.refresh(); run(100); CHECK(app.stats().frames == before); }

  // pads: each one plays its sound, two fingers together
  show(0);
  auto r = pages.m_pads->screenArea();
  for (int i = 0; i < Instruments; ++i) {
    auto a = pages.m_pads->padArea(i);
    int n = drums.hitCount(i);
    app.touch(0, TouchAction::Down, r.x + a.x + a.w / 2, r.y + a.y + a.h / 2, now);
    CHECK(play(drums, 30) > 20 && drums.hitCount(i) == (uint8_t) (n + 1) && studio.selected() == i);
    app.touch(0, TouchAction::Up, 0, 0, now);
  }
  {
    auto a = pages.m_pads->padArea(0), b = pages.m_pads->padArea(9);
    app.touch(0, TouchAction::Down, r.x + a.x + 5, r.y + a.y + 5, now); app.touch(1, TouchAction::Down, r.x + b.x + 5, r.y + b.y + 5, now);
    run(30); CHECK(pages.m_pads->isDown(0) && pages.m_pads->isDown(9) && studio.selected() == 9);
    picture("fingers");
    app.touch(0, TouchAction::Up, 0, 0, now); app.touch(1, TouchAction::Up, 0, 0, now);
    run(300); CHECK(!(pages.m_pads->m_pads[0].state & 1)); check(__LINE__);
  }

  // keys: digits also with SHIFT, and the velocities
  drums.m_hitsRead = drums.m_hitsWrite;
  auto lastHit = [&] { return drums.m_hits[(drums.m_hitsWrite + fabgl::DrumMachine::HIT_QUEUE_SIZE - 1) % fabgl::DrumMachine::HIT_QUEUE_SIZE]; };
  auto digit = press("1", 1); CHECK(app.shortcut(digit) && lastHit().instrument == 0 && lastHit().velocity == 2); int written = drums.m_hitsWrite;
  app.shortcut(digit); CHECK(drums.m_hitsWrite == written); app.keyUp(digit); CHECK(!pages.m_keys);
  digit = press("\"", 2); digit.shift = true; CHECK(app.shortcut(digit) && lastHit().instrument == 1 && lastHit().velocity == 3); app.keyUp(digit);
  auto letter = press("i"); letter.ctrl = true; CHECK(app.shortcut(letter) && lastHit().instrument == 15 && lastHit().velocity == 1); app.keyUp(letter);
  letter = press("Q"); CHECK(app.shortcut(letter) && lastHit().instrument == 8); app.keyUp(press("q"));
  CHECK(!app.shortcut(press("9", 9)) && !app.shortcut(press("a")));
  run(50);

  // grid
  show(grid);
  {
    auto g = pages.m_grid;
    CHECK(g->visibleRows() == (kind == Kind::VGA && wide ? 16 : 8));
    for (int i = 0; i < 16; ++i) CHECK(g->value(4, i) == studio.pattern().get(i, 4));
    auto c = cell(2, 3); tapAt(app, c.x, c.y); CHECK(studio.pattern().get(3, 2) == 2 && studio.modified(0) && pages.m_name->m_modified);
    tapAt(app, c.x, c.y); CHECK(studio.pattern().get(3, 2) == 0);
    auto e = cell(2, 7); drag(app, 0, c.x, c.y, e.x, e.y, 3); settle(app); for (int i = 3; i <= 7; ++i) CHECK(studio.pattern().get(i, 2) == 2);
    app.contextClick(c.x, c.y); CHECK(studio.pattern().get(3, 2) == 3); app.wheel(c.x, c.y, 2); CHECK(studio.pattern().get(3, 2) == 1);
    check(__LINE__); picture("grid");
    // names: select and hear, mute
    app.contextClick(g->screenArea().x + 9, c.y); CHECK(drums.mute(2)); settle(app); picture("muted"); app.contextClick(g->screenArea().x + 9, c.y); CHECK(!drums.mute(2));
    tapAt(app, g->screenArea().x + 9, c.y); CHECK(studio.selected() == 2 && !drums.mute(2));
    // 32 steps
    studio.setLength(20); pages.refresh(); settle(app); tapOn(app, pages.m_steps); CHECK(pages.m_stepsPage == 1 && g->activeColumns() == 4 && g->m_number == 17);
    c = cell(0, 2); tapAt(app, c.x, c.y); CHECK(studio.pattern().get(18, 0) == 2); check(__LINE__); picture("steps17");
    special(Key::Left); CHECK(pages.m_stepsPage == 0); special(Key::Right); CHECK(pages.m_stepsPage == 1);
    studio.setLength(16); pages.refresh(); CHECK(pages.m_stepsPage == 0 && g->activeColumns() == 16); special(Key::Right); CHECK(pages.m_stepsPage == 0);
    settle(app);
    for (int i = 0; i < 3; ++i) { tapOn(app, pages.m_rows); check(__LINE__); picture("rows" + std::to_string(i)); }
  }

  // mixer: the fader follows the finger, two together
  show(mixer);
  {
    auto m = pages.m_mixer; auto a = m->screenArea();
    auto x = [&] (int i) { auto s = m->stripArea(i); return a.x + s.x + s.w / 2; };
    int before = drums.level(3), y = a.y + m->top() + m->travel() / 2;
    app.touch(0, TouchAction::Down, x(3), y, now); CHECK(drums.level(3) == before);
    app.touch(1, TouchAction::Down, x(7), y, now);
    app.touch(0, TouchAction::Move, x(3), y + m->travel() / 4, now); app.touch(1, TouchAction::Move, x(7), y - 500, now);
    CHECK(abs(drums.level(3) - before + 25) < 3 && drums.level(7) == 100);
    app.frame(now += 10); picture("faders");
    app.touch(0, TouchAction::Up, 0, 0, now); app.touch(1, TouchAction::Up, 0, 0, now); check(__LINE__);
    app.wheel(x(3), y, 1); CHECK(drums.level(3) == m->level(3) && abs(drums.level(3) - before + 27) < 3);
    now += 1000;
    for (int i = 0; i < 2; ++i) { app.touch(0, TouchAction::Down, x(3), y, now); app.frame(now += 40); app.touch(0, TouchAction::Up, x(3), y, now); app.frame(now += 60); }
    CHECK(drums.level(3) == InstrumentList[3].level);
    { tapAt(app, x(5), a.bottom() - 5); CHECK(drums.mute(5)); check(__LINE__); picture("mixer_mute"); tapAt(app, x(5), a.bottom() - 5); CHECK(!drums.mute(5)); }
  }

  // sound
  show(sound);
  studio.select(6); pages.refresh(); settle(app);
  {
    struct { char const * name; std::function<int()> value; int initial; } const list[] = {
      { "Level", [&] { return drums.level(6); }, 75 }, { "Tune", [&] { return drums.tune(6) / 100; }, 0 }, { "Decay", [&] { return drums.decay(6); }, 100 } };
    for (auto & k : list) {
      auto a = knob(k.name)->screenArea(); int x = a.x + a.w / 2, y = a.y + a.h / 2, before = k.value();
      drag(app, 0, x, y, x, y + 50 * scale, 6); CHECK(k.value() < before); check(__LINE__); now += 1000;
      for (int i = 0; i < 2; ++i) { app.touch(0, TouchAction::Down, x, y, now); app.frame(now += 40); app.touch(0, TouchAction::Up, x, y, now); app.frame(now += 60); }
      CHECK(k.value() == k.initial); now += 1000;
    }
    tapOn(app, button("Mute")); CHECK(drums.mute(6)); settle(app); tapOn(app, button("Mute")); CHECK(!drums.mute(6));
    CHECK(!button("Kit sound")->active());
    for (int i = 1; i < Studio::kits(); ++i) { special(Key::F4); CHECK(studio.kit() == i && studio.soundName(6).find(Studio::kitName(i)) == 0); }
    special(Key::F4); CHECK(studio.kit() == 0);
  }

  // sounds of the SD card
  {
    std::filesystem::create_directories("sd/Kit one"); std::filesystem::create_directories("sd/empty");
    writeWAV("sd/boom.wav", 4000); writeWAV("sd/Kit one/kick.wav", 3000); writeWAV("sd/Kit one/cabasa.wav", 2000);
    fclose(fopen("sd/bad.wav", "w"));
    tapOn(app, button("Load WAV")); CHECK(!app.isModal());      // no card
    settle(app);
    pages.onCard = [] { return true; };
    pages.onFolder = [] (std::string const & f) { std::vector<Pages::Entry> r; for (bool d : { true, false }) { std::vector<Pages::Entry> part; for (auto & e : std::filesystem::directory_iterator("." + f)) if (e.is_directory() == d) part.push_back({ e.path().filename(), d }); std::sort(part.begin(), part.end(), [] (auto & a, auto & b) { return a.name < b.name; }); r.insert(r.end(), part.begin(), part.end()); } return r; };
    std::error_code ignored; std::filesystem::remove("sdcard", ignored); std::filesystem::create_directory_symlink("sd", "sdcard", ignored);
    // the paths of the application begin with /: here with the folder of the test
    pages.m_folder = Pages::CardPath;
    tapOn(app, button("Load WAV"));
    CHECK(app.isModal());
    auto list = find<ListView>(app.inputRoot());
    CHECK(list && list->count() == 4 && pages.m_entries[0].name == "Kit one" && pages.m_entries[3].name == "boom.wav");
    picture("sounds");
    list->choose(0); settle(app); CHECK(list->count() == 3 && pages.m_folder == "/sdcard/Kit one"); picture("folder");
    list->choose(0); settle(app); CHECK(list->count() == 4 && pages.m_folder == "/sdcard");
    list->choose(3); settle(app); CHECK(!studio.isUserSound(6));       // /sdcard doesn't exist on the Mac: error shown
    picture("sound_error");
    app.key(Key::Escape, true); settle(app); CHECK(!app.isModal() && store.kits == 1);
    CHECK(studio.loadSound(6, "./sd/bad.wav") != "" && !studio.isUserSound(6));
    CHECK(studio.loadSound(6, "./sd/boom.wav") == "" && studio.isUserSound(6) && studio.soundName(6) == "boom.wav  181 ms");
    studio.selectKit(2); CHECK(studio.isUserSound(6) && drums.sample(6)->length() == 4000 && drums.sample(5)->length() != 4000);
    CHECK(studio.loadKitFolder("./sd/Kit one") == "2 sounds loaded" && studio.isUserSound(0) && studio.isUserSound(15));
    CHECK(studio.loadKitFolder("./sd/empty").find("No files") == 0);
    pages.refresh(); settle(app); tapOn(app, button("Kit sound")); CHECK(!studio.isUserSound(6) && store.paths[6].empty() && store.paths[0] == "./sd/Kit one/kick.wav");
    // started again with the same data
    { fabgl::DrumMachine d2; d2.m_sampleRate = SampleRate; TestStore s2; Studio st(d2, s2); s2.studio = &st; st.start(store.kit, store.kitNumber, &store.song, store.paths);
      CHECK(st.kit() == 2 && st.isUserSound(0) && d2.sample(0)->length() == 3000 && d2.level(7) == drums.level(7)); }
    { fabgl::DrumMachine d2; d2.m_sampleRate = SampleRate; TestStore s2; Studio st(d2, s2); s2.studio = &st; std::string p[Instruments]; p[3] = "./sd/none.wav"; st.start(Studio::defaultKit(), 99, nullptr, p);
      CHECK(st.kit() == 7 && st.isUserSound(3) && st.soundName(3).find("file not found") == 0); st.saveKit(); CHECK(s2.paths[3] == "./sd/none.wav"); }
  }

  // pattern
  show(pattern);
  {
    int before = studio.pattern().tempo;
    auto a = knob("Tempo")->screenArea(); drag(app, 0, a.x + a.w / 2, a.y + a.h / 2, a.x + a.w / 2, a.y + a.h / 2 - 40 * scale, 6);
    CHECK(studio.pattern().tempo > before && pages.m_tempo->value() == studio.pattern().tempo);
    before = studio.pattern().tempo; app.shortcut(press("+")); app.shortcut(press("+")); app.shortcut(press("-")); CHECK(studio.pattern().tempo == before + 1);
    settle(app); auto p = studio.pattern();
    tapOn(app, button("Clear")); CHECK(studio.pattern().empty()); picture("cleared");
    for (auto & l : app.m_layers) if (auto b = find<Button>(l.layer, [] (Button * b) { return b->m_text == "Undo"; })) { tapOn(app, b); break; }
    CHECK(!studio.pattern().empty() && !memcmp(studio.pattern().steps, p.steps, sizeof(p.steps)));
    special(Key::F3); CHECK(drums.metronome()); special(Key::F3);
    run(5000);
    // save in another place: the original comes back
    tapOn(app, button("Save"));
    auto place = find<Stepper>(app.inputRoot()); auto field = find<TextField>(app.inputRoot());
    CHECK(place && field && field->text() == "ROCK 1");
    picture("save");
    while (place->value() < 40) place->changeByUser(place->value() + 1);
    field->setText("my beat  "); app.edit(nullptr); settle(app);
    tapOn(app, button("Save"));
    CHECK(studio.index() == 40 && !strcmp(studio.pattern().name, "MY BEAT") && store.saved.count(40) && !studio.modified(40) && !studio.modified(0) && studio.patterns[0].tempo == 112);
    run(4000);
  }

  // the list of the patterns
  tapOn(app, pages.m_name);
  {
    auto list = find<ListView>(app.inputRoot()); CHECK(list && list->count() == 64 && list->selection() == 40); picture("patterns");
    list->choose(1); settle(app); CHECK(studio.index() == 1); app.key(Key::Escape, true); settle(app); CHECK(!app.isModal());
  }

  // playing: lights, playhead, the next pattern waits for the end
  show(grid);
  tapOn(app, pages.m_play); CHECK(studio.playing());
  int most = 0; for (int i = 0; i < 100; ++i) { run(20); most = std::max(most, pages.m_grid->playhead()); CHECK(pages.m_status->m_step == drums.step()); }
  CHECK(most == 15); picture("playing"); check(__LINE__);
  special(Key::PageDown); CHECK(studio.index() == 2 && drums.pattern() == &studio.patterns[1]); run(40);
  CHECK(pages.m_status->m_text == "Next 03" && pages.m_grid->playhead() == -1); picture("next");
  run(2200); CHECK(drums.pattern() == &studio.patterns[2] && pages.m_grid->playhead() >= 0 && pages.m_status->m_text.empty());
  // recording, with the keys and the erase key
  special(Key::F1); CHECK(studio.record() && pages.m_rec->checked());
  studio.clearPattern(); auto u = press("u"); app.shortcut(u); app.keyUp(u); run(40);
  int recorded = 0; for (int s = 0; s < 16; ++s) recorded += studio.pattern().get(s, 14) == 2; CHECK(recorded == 1);
  for (int s = 0; s < 16; ++s) CHECK(pages.m_grid->value(14, s) == studio.pattern().get(s, 14));
  check(__LINE__); picture("recording");
  special(Key::Backspace); app.shortcut(u); CHECK(studio.erase() == 1u << 14); run(40); CHECK(pages.m_status->m_text == "Erase"); run(2300);
  for (int s = 0; s < 16; ++s) CHECK(!studio.pattern().get(s, 14) && !pages.m_grid->value(14, s));
  app.keyUp(u); CHECK(!studio.erase()); app.keyUp(KeyPress { Key::Backspace }); CHECK(!pages.m_eraseKey);
  special(Key::F1); special(Key::Space); CHECK(!studio.playing()); run(40); CHECK(pages.m_grid->playhead() == -1 && pages.m_status->m_step == -1);
  store.restorePattern(2); studio.m_modified[2] = false;

  // song
  show(song);
  {
    auto first = studio.song(); int n = first.length;
    pages.m_songPattern->setValue(9, false); pages.m_song->choose(2); settle(app);
    tapOn(app, button("Insert")); CHECK(studio.song().length == n + 1 && studio.song().steps[2] == 9 && pages.m_song->selection() == 3 && pages.m_song->count() == n + 2 && !store.songs);
    tapOn(app, button("Replace")); CHECK(studio.song().steps[3] == 9 && studio.song().length == n + 1);
    tapOn(app, button("Delete")); CHECK(studio.song().length == n); pages.m_song->choose(2); tapOn(app, button("Replace"));
    run(2500); CHECK(store.songs == 1 && store.song.length == n);
    check(__LINE__); picture("song");
    while (studio.song().length < 64) pages.m_studio.insertInSong(0, 1);
    pages.refreshSong(); settle(app); pages.m_song->choose(64); tapOn(app, button("Insert")); CHECK(studio.song().length == 64); run(3500);
    tapOn(app, button("Clear")); CHECK(app.isModal()); picture("clear_song"); tapOn(app, button("Clear")); CHECK(studio.song().length == 0 && pages.m_song->count() == 1);
    special(Key::F2); CHECK(!studio.songMode());
    for (int i : { 0, 3, 31 }) studio.insertInSong(99, i);
    pages.refreshSong(); settle(app);
    special(Key::F2); CHECK(studio.songMode()); special(Key::Space); run(100); CHECK(drums.songPosition() == 0 && pages.m_songShown == 0 && studio.index() == 0); picture("song_playing");
    run(3000); CHECK(drums.songPosition() == 1 && studio.index() == 3 && pages.m_name->m_index == 3); check(__LINE__);
    // while it plays it can be changed, but not made empty
    pages.m_studio.removeFromSong(2); for (int i = 0; i < 60 && drums.songPosition(); ++i) run(100); CHECK(drums.songPosition() == 0); studio.clearSong(); CHECK(!studio.playing() && !studio.songMode());
    pages.refresh(); pages.refreshSong(); run(2500);
  }

  // setup
  show(setup);
  tapOn(app, find<Slider>(app.page().m_child, [&] (Slider * s) { auto a = s->screenArea(); return a.x >= 0 && a.x < w; }), .5f); CHECK(studio.volume() > 40 && studio.volume() < 60);
  tapOn(app, button("Save kit")); CHECK(store.kit.volume == studio.volume()); run(4000);
  tapOn(app, button("Factory reset")); CHECK(app.isModal()); picture("reset"); tapOn(app, button("Erase"));
  CHECK(store.cleared == 1 && studio.volume() == 80 && studio.kit() == 0 && studio.song().length == 12 && !studio.isUserSound(0) && !strcmp(studio.patterns[40].name, "EMPTY") && studio.index() == 0 && pages.m_song->count() == 13);
  check(__LINE__);
  for (int i = 0; i < tabsCount; ++i) { special((Key) ((int) Key::F5 + i)); CHECK(pages.m_page == i); }
  CHECK(!special((Key) ((int) Key::F5 + tabsCount)));

  // random touches while it plays
  srand(5);
  for (int i = 0; i < 2500; ++i) {
    for (int f = 0; f < 2; ++f) app.touch(f, (TouchAction) (rand() % 3), rand() % w, rand() % h, now);
    if (i % 40 == 0) special((Key) ((int) Key::F1 + rand() % 11));
    if (i % 25 == 0) { auto k = press("e"); app.shortcut(k); if (rand() % 2) app.keyUp(k); }
    if (i % 90 == 0) { special(Key::Space); special(rand() % 2 ? Key::PageUp : Key::PageDown); }
    if (i % 200 == 0) app.key(Key::Escape, true);
    play(drums, 15);
    app.frame(now += 5 + rand() % 40);
    if (i % 100 == 99) {
      for (int f = 0; f < 2; ++f) app.touch(f, TouchAction::Up, 0, 0, now);
      app.keyUp(press("e"));
      bool was = studio.playing(); if (was) studio.stop(); run(300);
      check(__LINE__);
      for (int k = 0; k < Instruments; ++k) CHECK(pages.m_mixer->level(k) == drums.level(k) && !pages.m_pads->isDown(k));
      if (was) studio.play();
    }
  }
  free(drums.m_click); drums.m_click = nullptr;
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
