// The pages of ChordFinder on the Mac: pictures at the sizes of the boards, in every language, and random touches. See run.sh

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <algorithm>

#define private public
#define protected public
#include "pages.h"
#undef private
#undef protected

using namespace fabgl::touch;
using fabgl::Chord;
using fabgl::ChordType;
using Tone = fabgl::ChordRecognizer;

#include "memoryoutput.h"

Options options;


// songs in memory instead of the flash memory

static std::map<int, std::string> files;
static std::string exported;
static bool full = false, card = true;

static std::string written(Song const & song)
{
  char * data; size_t size;
  auto f = open_memstream(&data, &size);
  song.write(f);
  fclose(f);
  std::string r(data, size);
  free(data);
  return r;
}

void Storage::begin() { m_songs.clear(); for (auto & f : files) m_songs.insert(m_songs.begin(), f.first); }

bool Storage::save(Song & song)
{
  if (full) return false;
  if (!song.number) { song.number = m_songs.empty() ? 1 : m_songs.front() + 1; m_songs.insert(m_songs.begin(), song.number); }
  files[song.number] = written(song);
  return true;
}

bool Storage::load(int number, Song & song)
{
  auto & t = files[number];
  auto f = fmemopen(t.data(), t.size(), "r");
  bool ok = song.read(f);
  fclose(f);
  song.number = number;
  return ok;
}

bool Storage::remove(int number) { files.erase(number); m_songs.erase(std::remove(m_songs.begin(), m_songs.end(), number), m_songs.end()); return true; }

ExportResult Storage::exportSong(Song const & song, char const * title, bool, bool useCard)
{
  exported = std::string(title) + "\n" + written(song);
  return useCard && card ? ExportResult::Done : ExportResult::NoCard;
}


struct TestPlayer : Player {
  bool    running = false;
  int     bpm     = 0, clicks = 0;
  int64_t start   = 0;
  void startMetronome(int b, Meter const &) override { running = true; bpm = b; start = now() + 264000; }
  void    stopMetronome() override  { running = false; }
  void    click() override          { ++clicks; }
  int     beats() override          { return now() < start ? 0 : (now() - start) * bpm / 60000000 + 1; }
  int64_t startTime() override      { return start; }
  int64_t now() override            { return ::now * 1000ll; }
  bool    cardFree() override       { return true; }
};


static Chord chord(int root, int type, int bass = -1)
{
  Chord c;
  c.root = root;
  c.bass = bass < 0 ? root : bass;
  c.type = (ChordType) type;
  return c;
}


static Heard heard(Chord const & c, int64_t time, bool sounding = true)
{
  Heard h = { };
  if (sounding)
    h.chord = c;
  h.chordTime = time;
  h.level     = sounding ? 70 : 10;
  h.active    = sounding;
  h.tuning    = 7;
  if (sounding && c.valid())
    for (int i = 0; i < 24; ++i)
      if ((Tone::intervals(c.type) >> i) & 1)
        h.notes |= 1ull << ((c.root - Tone::FIRST_NOTE % 12 + 12) % 12 + 12 + i);
  return h;
}


static void hear(App & app, Pages & pages, Heard const & h)
{
  for (int i = 0; i < 4; ++i) {
    pages.update(h, true);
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
        if (f.textWidth(choice->m_items[i].text.c_str()) > choice->itemArea(i).w - 8)
          ++errors, printf("  FAILED item too long, language %d: %s\n", options.language, choice->m_items[i].text.c_str());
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


// a visible button by its text or its icon
static Button * findButton(Widget * w, char const * text, Icon icon = Icon::None)
{
  for (; w; w = w->m_next)
    if (w->m_visible) {
      if (auto b = dynamic_cast<Button *>(w))
        if (text ? b->m_text == text : b->m_text.empty() && b->m_icon == icon)
          return b;
      if (auto b = findButton(w->m_child, text, icon))
        return b;
    }
  return nullptr;
}


static void tapAt(App & app, int x, int y)
{
  app.touch(0, TouchAction::Down, x, y, now);
  app.frame(now += 50);
  app.touch(0, TouchAction::Up, x, y, now);
  settle(app);
}


static void tapOn(App & app, Widget * w, int line, float x = .5f)
{
  if (!w) {
    ++errors, printf("  FAILED line %d: no button\n", line);
    return;
  }
  auto a = w->screenArea();
  tapAt(app, a.x + a.w * x, a.y + a.h / 2);
}


// a bar after the other, a chord every "every" beats: the chords are heard 130 ms after their attack
static void record(App & app, Pages & pages, TestPlayer & player, int bars, int every, int type, MemoryOutput * out = nullptr)
{
  int const beats = Meters[options.meter].beats, before = options.countIn ? beats : 0;
  int64_t const beat = 60000000 / options.bpm;
  for (int i = -before; i < bars * beats; ++i) {
    int64_t at = player.start + (i + before) * beat + (i % 2 ? 40000 : -40000);
    while (player.now() < at + 130000) {
      pages.update(heard(pages.current(), pages.m_currentTime, i > 0), true);
      app.frame(now += 40);
    }
    if (i >= 0 && i % every == 0)
      pages.update(heard(chord(i * 5 % 12, type < 0 ? i * 7 % 36 : type), at), true);
    if (out && i % 7 == 0)
      checkScreen(*out, app, __LINE__);
  }
  app.frame(now += 40);
}


static void testSongs(MemoryOutput & out, App & app, Pages & pages, TestPlayer & player, Storage & storage, std::string const & name)
{
  auto button = [&] (char const * text, Icon icon = Icon::None) {
    auto modal = app.topModal();
    return findButton(modal ? modal->m_child : app.page().m_child, text, icon);
  };
  // the page on the screen
  auto inPage = [&] (char const * text, Icon icon = Icon::None) {
    auto p = pages.m_view->pager().m_child;
    for (int i = pages.view().index(); i; --i) p = p->m_next;
    return findButton(p->m_child, text, icon);
  };
  auto wait = [&] (int ms) { for (int i = 0; i < ms; i += 40) app.frame(now += 40); settle(app); };

  options = Options();
  pages.build(app, Pages::Record);
  settle(app);

  // tempo: buttons, finger, taps
  auto t = pages.m_tempo->screenArea();
  tapAt(app, t.right() - 20, t.y + t.h / 2);  CHECK(options.bpm == 91);
  tapAt(app, t.x + 20, t.y + t.h / 2);        CHECK(options.bpm == 90);
  app.touch(0, TouchAction::Down, t.right() - 20, t.y + t.h / 2, now);
  for (int i = 0; i < 25; ++i) app.frame(now += 40);
  app.touch(0, TouchAction::Up, t.right() - 20, t.y + t.h / 2, now);
  settle(app);
  CHECK(options.bpm > 92 && options.bpm < 105);
  drag(app, 0, t.x + t.w / 2, t.y + t.h / 2, t.x + t.w / 2 + app.dp(50), t.y + t.h / 2, 10);
  settle(app);
  CHECK(options.bpm > 102 && options.bpm < 116 && pages.view().index() == Pages::Record);
  auto tap = button(tr(T::Tap))->screenArea();
  for (int i = 0; i < 5; ++i) {
    uint32_t at = now;
    app.touch(0, TouchAction::Down, tap.x + 30, tap.y + 20, now); app.frame(now += 30);
    app.touch(0, TouchAction::Up, tap.x + 30, tap.y + 20, now);
    while (now < at + 500) app.frame(now += 10);
  }
  CHECK(options.bpm == 120);
  CHECK(pages.m_tempo->value() == 120);
  checkScreen(out, app, __LINE__);

  // without a microphone
  pages.update(Heard(), false);
  tapOn(app, button(tr(T::Play)), __LINE__);
  CHECK(!pages.recording() && !player.running);
  pages.update(Heard(), true);
  wait(4000);

  // nothing recognized
  tapOn(app, button(tr(T::Play)), __LINE__);
  CHECK(pages.recording() && player.running && player.bpm == 120);
  wait(3000);
  out.save(name + "_recording_empty");
  tapOn(app, button(tr(T::Stop)), __LINE__);
  CHECK(!pages.recording() && !player.running && pages.m_recorded.song.bars == 0 && pages.m_setup->visible());
  out.save(name + "_no_chords");
  wait(4000);
  checkScreen(out, app, __LINE__);

  // one chord per bar
  tapOn(app, button(tr(T::Play)), __LINE__);
  record(app, pages, player, 18, 4, 0, &out);
  out.save(name + "_recording");
  tapOn(app, button(tr(T::Stop)), __LINE__);
  auto & song = pages.m_recorded.song;
  CHECK(song.bars == 18 && song.chords.size() == 18 && !song.number && song.bpm == 120);
  for (size_t i = 0; i < song.chords.size(); ++i)
    CHECK(song.chords[i].beat == (int) i * 4 && song.chords[i].chord.root == (int) i * 20 % 12);
  CHECK(pages.m_recorded.box->visible() && !pages.m_setup->visible());
  out.save(name + "_score_new");
  checkScreen(out, app, __LINE__);
  auto first = written(song);

  // unable to save, then saved
  full = true;
  tapOn(app, button(tr(T::Save)), __LINE__);
  CHECK(files.empty() && !song.number);
  full = false;
  tapOn(app, button(tr(T::Save)), __LINE__);
  CHECK(files.size() == 1 && files[1] == first && song.number == 1);
  out.save(name + "_saved");
  tapOn(app, button(tr(T::Export)), __LINE__);
  out.save(name + "_exporting");
  wait(1000);
  CHECK(exported == "Song 1\n" + first);
  out.save(name + "_exported");
  wait(4000);
  checkScreen(out, app, __LINE__);

  // another one, with more chords, exported without saving it before
  tapOn(app, button(tr(T::New)), __LINE__);
  CHECK(pages.m_setup->visible());
  options.meter = 1;
  options.countIn = 0;
  tapOn(app, button(tr(T::Play)), __LINE__);
  record(app, pages, player, 30, 1, -1);
  out.save(name + "_recording_full");
  tapOn(app, button(tr(T::Stop)), __LINE__);
  CHECK(song.bars == 30 && song.chords.size() == 90);
  out.save(name + "_score_full");
  card = false;
  tapOn(app, button(tr(T::Export)), __LINE__);
  wait(5000);
  card = true;
  CHECK(files.size() == 2 && exported == "Song 2\n" + files[2]);

  // not saved: New and Delete ask
  tapOn(app, button(tr(T::New)), __LINE__);
  tapOn(app, button(tr(T::Play)), __LINE__);
  record(app, pages, player, 5, 3, 5);
  tapOn(app, button(tr(T::Stop)), __LINE__);
  tapOn(app, button(tr(T::New)), __LINE__);
  CHECK(app.isModal());
  out.save(name + "_lose");
  checkTexts(app.m_layers.back().layer->m_child);
  tapOn(app, button(tr(T::Cancel)), __LINE__);
  CHECK(!app.isModal() && song.bars == 5);
  tapOn(app, button(tr(T::Delete)), __LINE__);
  tapOn(app, button(tr(T::Delete)), __LINE__);
  CHECK(!app.isModal() && song.bars == 0 && pages.m_setup->visible() && files.size() == 2);

  // list
  for (int i = 3; i < 15; ++i) {
    Song s;
    s.meter = i % MetersCount; s.bpm = 60 + i * 9; s.bars = i * 3;
    for (int k = 0; k < i * 3; ++k) s.add(k * s.beatsPerBar(), chord((k * i) % 12, (k * i) % 36));
    storage.save(s);
  }
  pages.loadSongs();
  pages.build(app, Pages::Songs);
  settle(app);
  CHECK(pages.m_songs.size() == 14 && pages.m_list->count() == 14);
  out.save(name + "_songs");
  checkScreen(out, app, __LINE__);
  auto l = pages.m_list->screenArea();
  drag(app, 0, l.w / 2, l.bottom() - 30, l.w / 2, l.y + 20, 12);
  settle(app);
  CHECK(pages.m_list->position() > 0);
  checkScreen(out, app, __LINE__);
  pages.m_list->scrollTo(0, false);
  settle(app);
  tapAt(app, l.w / 2, l.y + 20);
  CHECK(pages.m_opened.song.number == 14 && pages.m_opened.box->visible());
  out.save(name + "_score_opened");
  auto v = pages.m_opened.score->screenArea();
  drag(app, 0, v.w / 2, v.bottom() - 20, v.w / 2, v.y + 20, 12);
  settle(app);
  CHECK(pages.m_opened.score->position() > 0);
  checkScreen(out, app, __LINE__);
  // the options change what is open
  options.simplified = options.italian = 1;
  pages.updateChords();
  settle(app);
  checkScreen(out, app, __LINE__);
  out.save(name + "_score_simplified");
  options.simplified = options.italian = 0;
  pages.updateChords();
  tapOn(app, inPage(tr(T::Delete)), __LINE__);
  out.save(name + "_delete");
  tapOn(app, button(tr(T::Delete)), __LINE__);
  CHECK(files.size() == 13 && !files.count(14) && pages.m_list->visible() && pages.m_list->count() == 13);
  tapAt(app, l.w / 2, l.y + 20);
  CHECK(pages.m_opened.song.number == 13);
  tapOn(app, inPage(nullptr, Icon::Back), __LINE__);
  CHECK(pages.m_list->visible() && pages.m_list->selection() == -1);
  checkScreen(out, app, __LINE__);

  // the longest song
  Song s;
  for (int k = 0; k < Song::MAXCHORDS; ++k) s.add(k, chord(k % 12, k % 36));
  s.bars = 250;
  storage.save(s);
  pages.loadSongs();
  pages.m_list->update();
  settle(app);
  tapAt(app, l.w / 2, l.y + 20);
  CHECK(pages.m_opened.song.chords.size() == 1000);
  pages.m_opened.score->scrollTo(1000000, false);
  settle(app);
  out.save(name + "_score_long");
  checkScreen(out, app, __LINE__);

  // in every language
  for (int i = 0; i < LANGUAGES; ++i) {
    options.language = i;
    pages.m_recorded.song = s;
    pages.m_recorded.song.number = i & 1;
    for (int tab : { Pages::Record, Pages::Songs }) {
      pages.build(app, (Pages::Tab) tab);
      settle(app);
      checkTexts(&app.page());
      out.save(name + (tab == Pages::Songs ? "_song_" : "_score_") + std::to_string(i));
    }
    for (auto text : { T::DeleteSong, T::LoseSong, T::NoMicrophone, T::NoChords, T::Saved, T::SaveError, T::Exporting, T::Exported, T::NoSDCard, T::ExportError })
      CHECK(app.font(TextStyle::Body).textWidth(tr(text)) < app.width() - app.dp(60));
  }
  // the longest names of the notes
  options.language = 1;
  options.italian  = 1;
  pages.build(app, Pages::Songs);
  settle(app);
  checkScreen(out, app, __LINE__);
  out.save(name + "_score_italian");
  // no name goes out of its bar or over the next one
  {
    auto & score = *pages.m_opened.score;
    Area row(0, 0, score.m_area.w - app.dp(8), app.dp(54));
    for (int r = 0; r < score.count(); ++r)
      for (auto & b : score.arranged(r, row).bars)
        for (size_t i = 0; i < b.names.size(); ++i)
          CHECK(b.places[i] + b.names[i].width() <= (i + 1 < b.names.size() ? b.places[i + 1] : b.x + b.w));
  }
  options.italian = 0;
  options.language = 0;
  pages.m_recorded.song.clear();
  pages.m_opened.song.clear();
  pages.build(app, Pages::Record);
  settle(app);
}


static void test(std::string const & name, int w, int h, float scale, Kind kind)
{
  printf("%s\n", name.c_str());
  now = 1000;
  options = Options();
  MemoryOutput out(w, h, scale, kind, w * 12);
  App app;
  app.setOutput(&out);
  Pages::setTheme(app);
  Pages::showSplash(app);
  app.frame(now);
  out.save(name + "_splash");
  app.page().setJustify(Justify::Start);
  files.clear();
  full = false;
  Storage storage;
  TestPlayer player;
  Pages pages(storage, player);
  int saved = 0;
  pages.onOptions = [&] { ++saved; };
  pages.build(app);
  settle(app);

  // every page in every language
  for (int l = 0; l < LANGUAGES; ++l) {
    options.language = l;
    options.italian  = l != 0;
    pages.build(app);
    settle(app);
    auto suffix = "_" + std::to_string(l);
    if (!pages.current().valid())
      out.save(name + "_empty");
    checkTexts(&app.page());
    int64_t time = 1000000 * (l + 1);
    for (int i = 0; i < 9; ++i)
      hear(app, pages, heard(chord(i * 5 % 12, (i * 7 + l * 9) % 36, i % 3 ? -1 : 7), time += 200000));
    out.save(name + "_live" + suffix);
    CHECK(pages.m_history->m_items.size() >= 3);
    checkScreen(out, app, __LINE__);
    hear(app, pages, heard(Chord(), time, false));
    checkScreen(out, app, __LINE__);
    pages.view().setIndex(Pages::Settings);
    settle(app);
    checkTexts(&app.page());
    checkScreen(out, app, __LINE__);
    out.save(name + "_options" + suffix);
    pages.view().setIndex(Pages::Record);
    settle(app);
    checkTexts(&app.page());
    checkScreen(out, app, __LINE__);
    out.save(name + "_record" + suffix);
    pages.view().setIndex(Pages::Songs);
    settle(app);
    checkTexts(&app.page());
    out.save(name + "_songs_empty" + suffix);
  }

  // every option with the finger
  pages.view().setIndex(Pages::Settings);
  settle(app);
  auto settingsPage = [&] { return (Page *) pages.m_view->pager().m_child->m_next->m_next->m_next; };
  auto & page = *settingsPage();
  auto tap = [&] (Widget & t, float x) {
    page.reveal(t);
    settle(app);
    auto a = t.screenArea();
    app.touch(0, TouchAction::Down, a.x + a.w * x, a.y + a.h / 2, now);
    app.frame(now += 50);
    app.touch(0, TouchAction::Up, a.x + a.w * x, a.y + a.h / 2, now);
    settle(app);
  };
  auto control = [&] (int row) -> Widget & {
    auto r = settingsPage()->m_child;
    while (row--)
      r = r->m_next;
    return *r->m_child->m_next;
  };
  CHECK(options.language == 3);
  tap(control(1), .75f);  CHECK(options.source == 1);
  tap(control(2), .25f);  CHECK(options.italian == 0);
  tap(control(3), .75f);  CHECK(options.simplified == 1);
  tap(control(4), .5f);   CHECK(options.followKey == 1);
  tap(control(5), .75f);  CHECK(options.symbols == 1);
  tap(control(6), .05f);  CHECK(options.sensitivity == 0);
  CHECK(saved == 6);
  CHECK(pages.view().index() == Pages::Settings);
  out.save(name + "_options_end");
  page.scrollTo(0, false); settle(app);
  tap(control(0), .1f);
  for (int i = 0; i < 5; ++i) app.frame(now += 16);
  settle(app);
  CHECK(options.language == 0 && pages.view().index() == Pages::Settings);
  checkScreen(out, app, __LINE__);
  pages.view().setIndex(Pages::Live);
  settle(app);
  hear(app, pages, heard(chord(1, 9), 99000000));
  out.save(name + "_live_symbols");
  checkScreen(out, app, __LINE__);

  testSongs(out, app, pages, player, storage, name);

  // random touches and chords
  srand(1);
  int starts = 0;
  int64_t time = 100000000;
  for (int n = 0; n < 4000; ++n) {
    static int x, y;
    int r = rand() % 10;
    if (r < 3) { x = rand() % w; y = rand() % h; app.touch(0, TouchAction::Down, x, y, now); }
    else if (r < 7) { x = std::clamp(x + rand() % 81 - 40, 0, w - 1); y = std::clamp(y + rand() % 81 - 40, 0, h - 1); app.touch(0, TouchAction::Move, x, y, now); }
    else app.touch(0, TouchAction::Up, x, y, now);
    if (n % 3 == 0) {
      auto c = chord(rand() % 12, rand() % 36, rand() % 3 ? -1 : rand() % 12);
      time = std::max<int64_t>(time + rand() % 120000, now * 1000ll);
      pages.update(heard(c, time, rand() % 4), rand() % 50);
    }
    static bool was = false;
    starts += pages.recording() && !was;
    was = pages.recording();
    app.frame(now += 16 + rand() % 30);
    if (n % 25 == 0)
      checkScreen(out, app, __LINE__);
  }
  app.touch(0, TouchAction::Up, 0, 0, now);
  settle(app);
  checkScreen(out, app, __LINE__);
  printf("  random touches: %d recordings, %d songs saved\n", starts, (int) files.size());
}


int main(int argc, char * * argv)
{
  std::string b = argc > 1 ? argv[1] : "fnk0104";
  if (b == "fnk0104")
    test(b, 480, 320, 1, Kind::SPI);
  else if (b == "fnk0115")
    test(b, 800, 480, 1.42f, Kind::RGB);
  else
    test(b, 640, 480, 1.3f, Kind::VGA);
  printf(errors ? "%d errors\n" : "OK\n", errors);
  return errors != 0;
}
