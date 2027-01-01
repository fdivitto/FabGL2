// The user interface of SongPlayer on the Mac, with the real engine: pictures at the sizes of the boards, commands, random
// touches. See run.sh

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>
#include <algorithm>
#include <atomic>
#include <functional>
#include <map>
#include <mutex>

#define private public
#define protected public
#include "pages.h"
#undef private
#undef protected

#include "fabgl.h"

using namespace fabgl::touch;
using fabgl::Preferences;
using fabgl::FileBrowser;
namespace fs = std::filesystem;

#include "memoryoutput.h"


// what is on the screen must be the same as a complete drawing
static void checkScreen(MemoryOutput & out, App & app, int line)
{
  settle(app);
  auto before = out.picture();
  auto last   = out.screen;
  app.page().invalidate();
  app.frame(now += 1);
  if (auto after = out.picture(); before != after) {
    // bytes: a point has two of them, or is half of one
    size_t n = 0, first = 0;
    for (size_t i = 0; i < after.size(); ++i)
      if (before[i] != after[i] && !n++)
        first = out.isVGA() ? i * 2 : i / 2;
    ++errors, printf("  FAILED line %d: the screen is different from a complete drawing: %d bytes, the first point is %d,%d\n", line, (int) n,
                     (int) (first % app.width()), (int) (first / app.width()));
    if (!out.isVGA()) {
      auto name = "different_" + std::to_string(line);
      out.save(name + "_after");
      std::swap(last, out.screen);
      out.save(name + "_before");
      std::swap(last, out.screen);
    }
  }
}


struct Test {
  MemoryOutput & out;
  App &          app;
  Options &      options;
  SetList &      list;
  Pages &        pages;
  std::string    name;

  // plays the sound and runs the timer
  void run(int ms)
  {
    static float frames = 0;
    for (int t = 0; t < ms; t += Pages::TickMS) {
      if (!pages.m_loading) {
        int16_t block[fabgl::SampleSynth::BLOCK];
        for (frames += 22050 * Pages::TickMS / 1000.0f; frames >= fabgl::SampleSynth::BLOCK; frames -= fabgl::SampleSynth::BLOCK)
          if (engine.m_song)
            engine.m_song->render(block);
          else
            engine.m_synth.render(block);
      } else
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
      pages.tick();
      app.frame(now += Pages::TickMS);
    }
  }

  void tapAt(int x, int y)
  {
    app.touch(0, TouchAction::Down, x, y, now);
    app.frame(now += 50);
    app.touch(0, TouchAction::Up, x, y, now);
    settle(app);
  }

  void tap(Widget * w, float x = .5f)
  {
    auto a = w->screenArea();
    tapAt(a.x + (int) (a.w * x), a.y + a.h / 2);
  }

  // zone = button at the right of the row, -1 = the song
  void tapRow(int row, int zone = -1)
  {
    pages.m_songs->showRow(row, false);
    settle(app);
    auto a = pages.m_songs->screenArea();
    int  h = app.dp(SongList::RowHeight);
    tapAt(zone < 0 ? a.x + a.w / 3 : a.right() - app.dp(8) - app.dp(42) * zone - app.dp(21), a.y + row * h - pages.m_songs->position() + h / 2);
  }

  bool key(Key k, char const * text = "", bool ctrl = false, bool repeated = false)
  {
    KeyPress p { k };
    strcpy(p.text, text);
    p.ctrl     = ctrl;
    p.repeated = repeated;
    bool r = app.shortcut(p);
    settle(app);
    return r;
  }

  void save(char const * what)
  {
    settle(app);
    out.save(name + "_" + what);
  }

  void check(int line) { checkScreen(out, app, line); }
};


// every text fits in its control
static void checkTexts(Widget * w)
{
  auto & app = *App::instance();
  auto width = [&] (TextStyle style, char const * text) { return app.font(style).textWidth(text); };
  for (; w; w = w->m_next) {
    if (!w->m_visible)
      continue;
    if (auto b = dynamic_cast<Button *>(w)) {
      if (width(TextStyle::Strong, b->m_text.c_str()) + (b->m_icon != Icon::None ? app.dp(28) : 0) > w->m_area.w - app.dp(6))
        ++errors, printf("  FAILED text too long: %s\n", b->m_text.c_str());
    } else if (auto s = dynamic_cast<ValueStepper *>(w)) {
      int room = w->m_area.w - 2 * (w->m_area.w * 3 / 10);
      if (width(TextStyle::Strong, s->m_text.c_str()) > room || width(TextStyle::Small, s->m_name) > room)
        ++errors, printf("  FAILED text too long: %s %s\n", s->m_name, s->m_text.c_str());
    } else if (auto c = dynamic_cast<Choice *>(w))
      for (int i = 0; i < c->count(); ++i)
        if (width(TextStyle::Strong, c->m_items[i].text.c_str()) > c->itemArea(i).w - 8)
          ++errors, printf("  FAILED item too long: %s\n", c->m_items[i].text.c_str());
    checkTexts(w->m_child);
  }
}


static void testTransport(Test & t)
{
  auto & pages = t.pages;
  auto & app   = t.app;
  CHECK(engine.loaded() && pages.m_index == 0 && pages.m_queue.size() == (size_t) IncludedSongsCount && !engine.isPlaying());
  auto play = pages.m_play;
  // at the touch, not at the release
  auto a = play->screenArea();
  app.touch(0, TouchAction::Down, a.x + 20, a.y + 20, now);
  CHECK(engine.isPlaying() && play->m_icon == Icon::Pause && play->role() == Role::Ok);
  app.touch(0, TouchAction::Up, a.x + 20, a.y + 20, now);
  t.run(3000);
  CHECK(engine.isPlaying() && engine.position() > 2.5f);
  t.save("playing");
  t.tap(play);
  CHECK(!engine.isPlaying());
  float at = engine.position();
  t.run(400);
  CHECK(engine.position() == at);
  t.check(__LINE__);

  // timeline
  auto l = pages.m_timeline->screenArea();
  app.touch(0, TouchAction::Down, l.x + l.w / 4, l.y + l.h * 7 / 10, now);
  app.frame(now += 20);
  app.touch(0, TouchAction::Move, l.x + l.w / 2, l.y + 4, now);
  app.frame(now += 20);
  CHECK(engine.position() == at);
  t.save("timeline");
  app.touch(0, TouchAction::Up, l.x + l.w / 2, l.y + 4, now);
  t.run(80);
  CHECK(fabs(engine.position() - engine.duration() / 2) < 1);
  t.check(__LINE__);

  // next, previous
  auto first = play->m_parent->m_child;
  auto next  = play->m_next->m_next;
  t.tap(next);                 CHECK(pages.m_index == 1 && !engine.isPlaying());
  t.tap(play); t.run(3000);    CHECK(engine.isPlaying());
  t.tap(first);                CHECK(pages.m_index == 1 && engine.isPlaying() && engine.position() < 1);
  t.tap(first);                CHECK(pages.m_index == 0 && engine.isPlaying());
  t.tap(play->m_next);         CHECK(!engine.isPlaying() && engine.position() == 0);
  for (int i = 0; i < 12; ++i)
    t.tap(next);
  CHECK(pages.m_index == IncludedSongsCount - 1);
  t.check(__LINE__);

  // the end of a song
  for (auto end : { AtEnd::Stop, AtEnd::Cue, AtEnd::Next, AtEnd::Repeat }) {
    t.options.atEnd = (int) end;
    pages.openSong(pages.m_queue[3], true, 3);
    pages.applyOptions();
    engine.seek(engine.duration() - 1);
    t.run(6000);
    CHECK(pages.m_index == (end == AtEnd::Cue || end == AtEnd::Next ? 4 : 3));
    CHECK(engine.isPlaying() == (end == AtEnd::Next || end == AtEnd::Repeat));
    if (end == AtEnd::Repeat)
      CHECK(engine.position() < 8);
  }
  // after the last one
  t.options.atEnd = (int) AtEnd::Next;
  pages.openSong(pages.m_queue.back(), true);
  CHECK(pages.m_index == IncludedSongsCount - 1);
  engine.seek(engine.duration() - 1);
  t.run(8000);
  CHECK(!engine.isPlaying() && engine.position() == 0 && pages.m_index == IncludedSongsCount - 1);
  // saved when it doesn't play
  CHECK(Preferences::data["songplayer/song"] == pages.m_queue.back());
}


static void testPlayer(Test & t)
{
  auto & pages = t.pages;
  auto & app   = t.app;
  pages.openSong(songPath(IncludedSongs[0]), false);
  t.tapAt(app.dp(25), app.height() * 3 / 10);
  CHECK(pages.m_tab == Pages::Player && pages.m_pages[Pages::Player]->visible() && !pages.m_pages[Pages::Songs]->visible());
  engine.seek(40);
  t.run(80);
  t.save("player_midi");
  checkTexts(&app.page());
  t.check(__LINE__);
  CHECK(pages.m_view->m_notes.size() > 10);

  // the window follows the song, drawn in pieces
  engine.play();
  for (int i = 0; i < 60; ++i) {
    t.run(120);
    t.check(__LINE__);
  }
  engine.pause();

  // tempo and key
  float tempo = engine.tempo();
  t.tap(pages.m_tempo, .9f);
  CHECK(engine.speedPercent() == 101);
  t.tap(pages.m_tempo, .1f);
  t.tap(pages.m_tempo, .1f);
  CHECK(engine.speedPercent() == 99 && engine.tempo() < tempo);
  t.tap(pages.m_tempo, .5f);
  CHECK(engine.speedPercent() == 100);
  auto a = pages.m_tempo->screenArea();
  app.touch(0, TouchAction::Down, a.right() - 8, a.y + 10, now);
  for (int i = 0; i < 40; ++i)
    app.frame(now += 40);
  app.touch(0, TouchAction::Up, a.right() - 8, a.y + 10, now);
  CHECK(engine.speedPercent() > 108 && engine.speedPercent() < 125);
  t.check(__LINE__);
  t.tap(pages.m_tempo, .5f);
  t.tap(pages.m_key, .9f);     CHECK(engine.transpose() == 1);
  t.tap(pages.m_key, .5f);     CHECK(engine.transpose() == 0);

  // repeated part
  auto bar = [] (int i) { return engine.file().barTick(i); };
  engine.seekTick(bar(4)); t.run(40);
  t.tap(pages.m_loop);
  CHECK(pages.m_loopA == 4);
  t.save("player_loop_start");
  engine.seekTick(bar(6)); t.run(40);
  t.tap(pages.m_loop);
  CHECK(engine.loopStart() == bar(4) && engine.loopEnd() == bar(7));
  checkTexts(&app.page());
  t.save("player_loop");
  t.check(__LINE__);
  engine.play();
  for (int i = 0; i < 20; ++i) {
    t.run(1000);
    CHECK(engine.tick() >= engine.loopStart() && engine.tick() < engine.loopEnd());
  }
  engine.pause();
  t.tap(pages.m_loop);         CHECK(engine.loopEnd() == 0);
  t.tap(pages.m_click[0]);        CHECK(t.options.metronome && pages.m_click[0]->checked());
  t.tap(pages.m_click[0]);        CHECK(!t.options.metronome && !pages.m_click[0]->checked());

  // a touch on a bar
  engine.seekTick(bar(8)); t.run(40);
  t.tap(pages.m_view, .9f);
  CHECK(engine.tick() == bar(8 + pages.m_view->m_bars - 1));

  // keyboard
  CHECK(t.key(Key::Space) && engine.isPlaying() && t.key(Key::Space, "", false, true) && engine.isPlaying());
  CHECK(t.key(Key::PageUp) && !engine.isPlaying());
  CHECK(t.key(Key::Character, "1") && engine.strip(0).mute);
  t.save("player_mute");
  t.check(__LINE__);
  CHECK(t.key(Key::Character, "1") && !engine.strip(0).mute);
  CHECK(t.key(Key::Character, "2", true) && engine.strip(1).solo && !engine.strip(0).solo);
  CHECK(t.key(Key::Character, "2", true) && !engine.anyMuteOrSolo());
  CHECK(t.key(Key::Character, "+") && engine.speedPercent() == 101 && t.key(Key::Character, "-") && engine.speedPercent() == 100);
  CHECK(t.key(Key::Character, "]") && engine.transpose() == 1 && t.key(Key::Character, "[") && engine.transpose() == 0);
  CHECK(t.key(Key::Character, "l") && engine.loopEnd() && t.key(Key::Character, "L") && !engine.loopEnd());
  uint32_t tick = engine.tick();
  CHECK(t.key(Key::Right) && engine.tick() > tick && t.key(Key::Left) && engine.tick() <= tick);
  CHECK(t.key(Key::Home) && engine.tick() == 0);
  CHECK(t.key(Key::PageDown) && pages.m_index == 1);
  CHECK(!t.key(Key::Character, "x") && !t.key(Key::Character, "a", true));
  // with the focus of TAB the arrows are for the control
  app.key(Key::Tab, true); app.key(Key::Tab, false); settle(app);
  CHECK(app.focus() && !t.key(Key::Right) && !t.key(Key::Enter) && !t.key(Key::Escape));
  app.key(Key::Escape, true); app.key(Key::Escape, false); settle(app);
  CHECK(!app.focus());

  // module
  pages.openSong(songPath(IncludedSongs[2]), true);
  CHECK(engine.isMOD() && !pages.m_loop->enabled() && !pages.m_click[0]->enabled());
  for (int i = 0; i < 40; ++i) {
    t.run(120);
    t.check(__LINE__);
  }
  auto v = pages.m_view->screenArea();
  t.tapAt(v.x + app.dp(32) + 20, v.y + 8);
  CHECK(engine.strip(0).mute);
  t.save("player_mod");
  t.check(__LINE__);
  t.tapAt(v.x + app.dp(32) + 20, v.y + 8);
  CHECK(!engine.strip(0).mute);
  pages.stop();
  for (int tab = 0; tab < Pages::TabsCount; ++tab) {
    CHECK(t.key((Key) ((int) Key::F1 + tab)) && pages.m_tab == tab);
    t.check(__LINE__);
  }
  t.key(Key::F1);
}


static void testSongs(Test & t)
{
  auto & pages = t.pages;
  auto & songs = *pages.m_songs;
  auto & app   = t.app;
  auto source = [&] (int i) {
    t.tap(pages.m_sources, (i * 2 + 1) / 6.0f);
    CHECK(pages.m_sources->index() == i);
  };
  auto path = [] (int i) { return songPath(IncludedSongs[i]); };

  CHECK(songs.rows.size() == (size_t) IncludedSongsCount);
  checkTexts(&app.page());
  t.tapRow(1);
  CHECK(engine.path() == path(1) && engine.isPlaying() && songs.state.playing == 1 && pages.m_tab == Pages::Songs);
  pages.stop();
  t.check(__LINE__);

  // keys
  t.key(Key::Down);
  t.key(Key::Down);
  CHECK(songs.selection() == 3 && engine.path() == path(1));
  t.save("songs");
  t.check(__LINE__);
  t.key(Key::Enter);
  CHECK(engine.path() == path(3));
  pages.stop();

  // set list, without card
  source(Pages::List);
  CHECK(songs.rows.empty());
  t.save("setlist_empty");
  t.check(__LINE__);
  source(Pages::Included);
  for (int i : { 0, 2, 4, 5 })
    t.tapRow(i, 0);
  CHECK(t.list.songs.size() == 4 && songs.state.inList[2] && !songs.state.inList[1] && engine.path() == path(3));
  t.tapRow(5, 0);
  CHECK(t.list.songs.size() == 3 && !Preferences::data["songplayer/setlist"].empty());
  t.save("songs_added");
  source(Pages::List);
  CHECK(songs.rows.size() == 3 && songs.state.numbered);
  t.tapRow(1);
  CHECK(engine.path() == path(2) && !engine.isPlaying() && pages.m_tab == Pages::Live && pages.m_queue == t.list.songs);
  t.key(Key::F1);
  t.key(Key::Space);
  // another song while playing: two touches
  t.tapRow(0);
  CHECK(pages.m_confirm == 0 && engine.isPlaying() && engine.path() == path(2));
  t.save("setlist_confirm");
  t.run(3200);
  CHECK(pages.m_confirm == -1);
  t.check(__LINE__);
  t.tapRow(0);
  t.tapRow(0);
  CHECK(!engine.isPlaying() && engine.path() == path(0) && pages.m_index == 0);
  t.key(Key::F1);
  t.tap(pages.m_edit);
  CHECK(pages.m_editing);
  t.save("setlist_edit");
  checkTexts(&app.page());
  t.check(__LINE__);
  t.tapRow(0, 1);  CHECK(t.list.songs[1] == path(0) && pages.m_index == 1 && songs.state.playing == 1);
  t.tapRow(1, 2);  CHECK(t.list.songs[0] == path(0) && pages.m_index == 0);
  t.tapRow(0, 2);  CHECK(t.list.songs[0] == path(0));
  t.tapRow(2, 1);  CHECK(t.list.songs.size() == 3);
  t.tapRow(2, 0);  CHECK(t.list.songs.size() == 2 && pages.m_queue.size() == 2);
  t.tapRow(1);     CHECK(engine.path() == path(0));
  t.check(__LINE__);
  t.tap(pages.m_edit);
  CHECK(!pages.m_editing);

  // no card, then a card
  source(Pages::Card);
  CHECK(songs.rows.empty() && songs.emptyText == "SD card not found");
  t.save("no_card");
  fs::create_directories(sdFolder + "/Jazz/Old");
  fs::create_directories(sdFolder + "/System Volume Information");
  for (auto f : { "pineapple_rag.mid", "mountain_king.mid", "copper_sky.mod" })
    fs::copy_file(f, sdFolder + "/Jazz/" + f);
  fs::copy_file("night_drive.mid", sdFolder + "/A_song with a very long name, that does not fit in the row of the list at all.MID");
  fclose(fopen("/SD/broken.mid", "w"));
  fclose(fopen("/SD/notes.txt", "w"));
  FileBrowser::card = true;
  source(Pages::Included);
  source(Pages::Card);
  CHECK(songs.rows.size() == 3 && songs.rows[0].folder && !pages.m_edit->enabled());
  t.save("card");
  checkTexts(&app.page());
  t.tapRow(2);
  CHECK(!engine.loaded() && pages.m_message == "Not a valid MIDI file: broken");
  t.save("broken");
  t.check(__LINE__);
  // every command without a song
  for (auto k : { Key::Space, Key::Left, Key::Home, Key::F2 })
    t.key(k);
  for (auto c : { "1", "l", "+", "]", "c", "p" })
    t.key(Key::Character, c);
  t.run(200);
  for (auto w : std::initializer_list<Widget *> { pages.m_loop, pages.m_tempo, pages.m_key, pages.m_view, pages.m_timeline, pages.m_play })
    t.tap(w, .9f);
  t.key(Key::Character, "c");
  t.save("no_song");
  t.key(Key::F1);
  t.tapRow(1);
  CHECK(engine.loaded() && pages.m_message.empty() && engine.isPlaying());
  pages.stop();
  t.tapRow(0);
  CHECK(songs.rows.size() == 4 && songs.rows[0].title == "Old" && pages.m_edit->enabled());
  t.tapRow(2);
  CHECK(engine.path() == "/SD/Jazz/mountain_king.mid" && pages.m_queue.size() == 3 && pages.m_index == 1);
  pages.stop();
  t.tapRow(1, 0);
  CHECK(t.list.songs.back() == "/SD/Jazz/copper_sky.mod" && fs::exists(sdFolder + "/SongPlayer/setlist.txt"));
  t.tap(pages.m_edit);
  CHECK(pages.m_folder == "/SD" && songs.selection() == 0);
  t.tapRow(0);
  t.key(Key::Escape);
  CHECK(pages.m_folder == "/SD");
  // the list is read back
  SetList again;
  again.load();
  CHECK(again.songs == t.list.songs && again.songs.size() == 3);

  // long list
  for (int i = 0; i < 200; ++i)
    fs::copy_file("sheep_may_safely_graze.mid", sdFolder + "/Jazz/Old/" + std::to_string(1000 + i) + ".mid");
  pages.m_folder = "/SD/Jazz/Old";
  pages.setSource(Pages::Card);
  CHECK(songs.rows.size() == 200);
  settle(app);
  auto a = songs.screenArea();
  drag(app, 0, a.x + 50, a.bottom() - 20, a.x + 50, a.y + 10, 10);
  app.frame(now += 30);
  t.save("long_list");
  CHECK(songs.position() > 0);
  t.check(__LINE__);

  // sounds on the SD card: loaded by another task
  fs::copy_file("gm_small.sf2", sdFolder + "/Bank.sf2");
  CHECK(engine.setBank("/SD/Bank.sf2"));
  pages.m_folder = "/SD/Jazz";
  pages.setSource(Pages::Card);
  std::thread thread;
  std::atomic<bool> go = false;
  int started = 0;
  pages.background = [&] (std::function<void()> f) {
    if (thread.joinable())
      thread.join();
    ++started;
    thread = std::thread([&go, f] { while (!go) std::this_thread::yield(); f(); });
    return true;
  };
  t.tapRow(3);
  CHECK(pages.m_loading && app.isModal());
  t.run(400);
  t.save("loading");
  // the other controls don't answer
  t.tap(pages.m_play);
  t.tapAt(5, app.height() / 2);
  t.key(Key::F2);
  app.key(Key::Escape, true); app.key(Key::Escape, false);
  CHECK(app.isModal() && pages.m_tab == Pages::Songs);
  go = true;
  for (int i = 0; i < 2000 && pages.m_loading; ++i) {
    app.page().invalidate();
    t.run(40);
  }
  settle(app);
  CHECK(started == 1 && !pages.m_loading && !app.isModal() && engine.isPlaying() && engine.path() == "/SD/Jazz/pineapple_rag.mid");
  t.run(1000);
  t.check(__LINE__);
  // a module doesn't need them
  t.tapRow(1);
  CHECK(started == 1 && engine.isMOD());
  // no memory for the task
  pages.background = [] (std::function<void()>) { return false; };
  t.tapRow(2);
  CHECK(!pages.m_loading && !app.isModal() && engine.path() == "/SD/Jazz/mountain_king.mid");
  thread.join();
  pages.background = nullptr;
  engine.setBank("");
  pages.songChanged();

  // the last song again at the start, then a missing one
  pages.stop();
  t.run(4000);
  CHECK(Preferences::data["songplayer/song"] == "/SD/Jazz/mountain_king.mid");
  pages.build(app);
  settle(app);
  CHECK(engine.path() == "/SD/Jazz/mountain_king.mid" && pages.m_folder == "/SD/Jazz" && pages.m_queue.size() == 3);
  t.options.song = "/SD/Gone/x.mid";
  pages.build(app);
  CHECK(engine.path() == path(0) && pages.m_queue.size() == (size_t) IncludedSongsCount);
  t.check(__LINE__);
}


static void testMixer(Test & t)
{
  auto & pages  = t.pages;
  auto & app    = t.app;
  auto & strips = pages.m_strips;
  auto path = [] (int i) { return songPath(IncludedSongs[i]); };
  auto at = [&] (Widget * w, int x, int y) { auto a = w->screenArea(); t.tapAt(a.x + x, a.y + y); };

  pages.openSong(path(0), false);
  t.key(Key::F3);
  int shown = strips.size() - 1, tracks = engine.tracks().size();
  CHECK(tracks == 8 && strips[0]->track() == 0 && strips[shown]->track() == Strip::Master && shown >= 5);
  engine.seek(40);
  engine.play();
  t.run(2000);
  t.save("mixer");
  checkTexts(&app.page());
  for (int i = 0; i < 40; ++i) {
    t.run(80);
    t.check(__LINE__);
  }

  // mute and solo, at the touch
  auto s = strips[1];
  auto a = s->screenArea();
  app.touch(0, TouchAction::Down, a.x + a.w / 4, a.y + s->m_buttonY + 8, now);
  CHECK(engine.strip(1).mute && pages.m_allOn->enabled());
  app.touch(0, TouchAction::Up, a.x + a.w / 4, a.y + s->m_buttonY + 8, now);
  at(strips[2], a.w * 3 / 4, s->m_buttonY + 8);
  CHECK(engine.strip(2).solo);
  t.key(Key::Character, "1");
  t.run(40);
  CHECK(strips[0]->m_mute);
  t.save("mixer_mute");
  t.check(__LINE__);
  t.tap(pages.m_allOn);
  CHECK(!engine.anyMuteOrSolo() && !pages.m_allOn->enabled());

  // two faders with two fingers, without jumps
  auto b = strips[3]->screenArea();
  int  y1 = a.y + s->m_faderY + 5, y2 = b.y + s->m_faderY + s->m_faderH - 5, v1 = engine.fader(1), v2 = engine.fader(3);
  app.touch(0, TouchAction::Down, a.x + 20, y1, now);
  app.touch(1, TouchAction::Down, b.x + 20, y2, now);
  app.frame(now += 20);
  CHECK(engine.fader(1) == v1 && engine.fader(3) == v2);
  for (int i = 1; i <= 10; ++i) {
    app.touch(0, TouchAction::Move, a.x + 20, y1 + i * 2, now);
    app.touch(1, TouchAction::Move, b.x + 20, y2 - i, now);
    app.frame(now += 20);
  }
  t.save("mixer_faders");
  CHECK(engine.fader(1) < v1 - 10 && engine.fader(3) > v2);
  t.check(__LINE__);
  app.touch(0, TouchAction::Up, a.x + 20, y1 + 20, now);
  app.touch(1, TouchAction::Up, b.x + 20, y2 - 10, now);
  t.check(__LINE__);
  // wheel, then double tap = 0 dB
  v1 = engine.fader(1);
  app.wheel(a.x + 20, y1, -1);
  CHECK(engine.fader(1) == v1 + 2);
  at(s, 20, s->m_faderY + 20);
  at(s, 20, s->m_faderY + 20);
  CHECK(engine.fader(1) == 75);
  // master
  auto m = strips[shown]->screenArea();
  drag(app, 0, m.x + 20, m.y + m.h / 2, m.x + 20, m.y + m.h / 2 + 20, 5);
  CHECK(engine.masterFader() < 75 && t.options.master == engine.masterFader());
  t.check(__LINE__);

  // the other tracks
  if (shown < tracks) {
    t.tap(pages.m_move[1]);
    CHECK(strips[0]->track() == shown && pages.m_move[0]->enabled() && !pages.m_move[1]->enabled());
    CHECK(shown * 2 <= tracks || strips[shown - 1]->track() == Strip::Empty);
    t.save("mixer_others");
    t.check(__LINE__);
    t.tap(pages.m_move[0]);
  }
  CHECK(strips[0]->track() == 0 && !pages.m_move[0]->enabled());

  // instrument
  at(strips[1], 20, 20);
  CHECK(pages.m_tab == Pages::Instrument && pages.m_track == 1 && pages.m_original->checked() && pages.m_programs->chosen >= 0);
  t.save("instrument");
  {
    // the family in use is on the screen, also the first time
    auto f = pages.m_families;
    int  y = pages.m_family * app.dp(42);
    CHECK(pages.m_family == 11 && y >= f->position() && y + app.dp(42) <= f->position() + f->viewHeight());
  }
  checkTexts(&app.page());
  t.check(__LINE__);
  auto list = [&] (Widget * l, int row) { auto r = l->screenArea(); t.tapAt(r.x + 30, r.y + app.dp(42) * row + 20); };
  pages.m_families->scrollTo(0, false);
  list(pages.m_families, 2);
  CHECK(pages.m_family == 2 && !pages.m_programs->rows.empty());
  list(pages.m_programs, 1);
  CHECK(engine.instrument(1) == pages.m_programList[1] && pages.m_programs->chosen == 1 && !pages.m_original->checked());
  t.save("instrument_changed");
  t.check(__LINE__);
  t.key(Key::Escape);
  CHECK(pages.m_tab == Pages::Mixer);
  t.run(80);
  t.save("mixer_changed");

  // effects
  at(strips[1], 20, s->m_effectsY + 10);
  CHECK(pages.m_tab == Pages::Effects && pages.m_track == 1 && pages.m_fxOriginal->checked() && !pages.m_cutoff->enabled());
  t.save("effects");
  checkTexts(&app.page());
  auto slide = [&] (Widget * w, int dx) { auto r = w->screenArea(); drag(app, 0, r.x + r.w / 2, r.y + r.h / 2, r.x + r.w / 2 + dx, r.y + r.h / 2, 6); t.check(__LINE__); };
  int reverb = engine.reverbSend(1);
  slide(pages.m_reverb, 30);
  CHECK(engine.effects(1).reverb > reverb && engine.ownEffects(1) && !pages.m_fxOriginal->checked());
  t.tap(pages.m_filter, .5f);
  CHECK(engine.effects(1).filter == 1 && engine.effects(1).cutoff == 60 && pages.m_cutoff->enabled());
  slide(pages.m_cutoff, -30);
  CHECK(engine.effects(1).cutoff < 60);
  slide(pages.m_resonance, 40);
  CHECK(engine.effects(1).resonance > 0);
  t.save("effects_changed");
  checkTexts(&app.page());
  t.tap(pages.m_cutoff);
  t.tap(pages.m_cutoff);
  CHECK(engine.effects(1).cutoff == 60);
  t.tap(pages.m_reverb);
  t.tap(pages.m_reverb);
  CHECK(engine.effects(1).reverb == -1);
  t.tap(pages.m_fxMove[1]);
  CHECK(pages.m_track == 2 && !engine.ownEffects(2) && pages.m_filter->index() == 0);
  t.check(__LINE__);
  for (int i = 0; i < 9; ++i)
    t.tap(pages.m_fxMove[1]);
  CHECK(pages.m_track == tracks - 1);
  t.key(Key::Escape);
  CHECK(pages.m_first == (tracks - 1) / shown * shown && pages.m_tab == Pages::Mixer);
  for (int i = 0; i < 9; ++i)
    t.tap(pages.m_move[0]);

  // saved and read back, with the song
  CHECK(engine.ownEffects(1));
  int program = engine.instrument(1);
  pages.stop();
  t.run(3000);
  pages.openSong(path(1), false);
  CHECK(engine.instrument(1) == -1 && !engine.ownEffects(1));
  pages.openSong(path(0), false);
  t.check(__LINE__);
  CHECK(engine.instrument(1) == program && engine.effects(1).filter == 1 && strips[1]->m_own);

  // reset
  t.tap(pages.m_allOn->next());
  CHECK(app.isModal());
  t.save("mixer_reset");
  app.key(Key::Escape, true); app.key(Key::Escape, false); settle(app);
  CHECK(!app.isModal() && engine.ownEffects(1));
  t.tap(pages.m_allOn->next());
  auto dialog = app.topModal();
  std::function<Button *(Widget *)> find = [&] (Widget * w) -> Button * {
    for (; w; w = w->m_next) {
      if (auto x = dynamic_cast<Button *>(w); x && x->m_text == "Reset")
        return x;
      if (auto x = find(w->m_child))
        return x;
    }
    return nullptr;
  };
  auto reset = dialog ? find(dialog->m_child) : nullptr;
  CHECK(reset);
  if (reset)
    t.tap(reset);
  CHECK(!engine.ownEffects(1) && engine.instrument(1) == -1 && !strips[1]->m_own);
  t.check(__LINE__);

  // the song changes while one of its pages is open
  pages.showEffects(1);
  t.key(Key::PageDown);
  CHECK(pages.m_tab == Pages::Mixer && pages.m_index == 1);

  // module: samples
  pages.openSong(path(2), true);
  t.run(3000);
  CHECK(strips[3]->track() == 3 && strips[4]->track() == Strip::Empty);
  t.save("mixer_mod");
  at(strips[0], 20, 20);
  CHECK(pages.m_tab == Pages::Samples && !pages.m_samples->rows.empty() && pages.m_autoDrums->checked());
  t.save("samples");
  checkTexts(&app.page());
  pages.m_samples->scrollTo(0, false);
  bool drum = pages.m_samples->rows[0].drum;
  list(pages.m_samples, 0);
  CHECK(pages.m_samples->rows[0].drum != drum && !pages.m_autoDrums->checked());
  t.check(__LINE__);
  t.tap(pages.m_autoDrums);
  CHECK(pages.m_samples->rows[0].drum == drum && pages.m_autoDrums->checked());
  t.key(Key::Escape);
  at(strips[0], 20, s->m_effectsY + 10);
  CHECK(pages.m_tab == Pages::Effects);
  t.save("effects_mod");
  pages.stop();
  t.key(Key::F1);
}


static void testLive(Test & t)
{
  auto & pages = t.pages;
  auto & app   = t.app;
  auto path = [] (int i) { return songPath(IncludedSongs[i]); };
  pages.openSong(path(0), false);
  t.key(Key::F4);
  CHECK(pages.m_tab == Pages::Live && engine.sections().size() > 3);
  t.save("live");
  checkTexts(&app.page());
  t.check(__LINE__);

  // a part: at the next bar
  engine.play();
  t.run(1000);
  auto a = pages.m_pads->screenArea();
  auto p = pages.m_pads->pad(2);
  t.tapAt(a.x + p.x + 10, a.y + p.y + 10);
  CHECK(pages.m_pads->m_pending == 2);
  t.save("live_pending");
  t.check(__LINE__);
  for (int i = 0; i < 40; ++i) {
    t.run(120);
    t.check(__LINE__);
  }
  CHECK(pages.m_pads->m_current == 2 && pages.m_pads->m_pending == -1);
  // loop of the part
  t.tap(pages.m_loopPart);
  CHECK(engine.loopStart() == engine.sections()[2].tick && engine.loopEnd() == engine.sections()[3].tick && pages.m_loopPart->checked() && pages.m_loop->checked());
  t.save("live_loop");
  t.tap(pages.m_loopPart);
  CHECK(!engine.loopEnd() && !pages.m_loopPart->checked());
  // silence, at the touch
  auto silence = pages.m_countIn->next();
  auto q = silence->screenArea();
  app.touch(0, TouchAction::Down, q.x + 20, q.y + 20, now);
  app.touch(0, TouchAction::Up, q.x + 20, q.y + 20, now);
  CHECK(engine.isPlaying());
  // lyrics
  bool words = false;
  for (int i = 0; i < IncludedSongsCount && !words; ++i) {
    pages.openSong(path(i), false);
    if (!engine.lyrics().empty()) {
      words = true;
      engine.seekTick(engine.lyrics()[1].tick);
      engine.play();
      for (int k = 0; k < 60; ++k) {
        t.run(120);
        t.check(__LINE__);
        if (k == 8)
          t.save("live_words");
      }
      CHECK(pages.m_words->m_words && pages.m_words->m_line > 0);
    }
  }
  CHECK(words);

  // count-in
  t.tap(pages.m_countIn);
  CHECK(t.options.countIn == 1 && pages.m_countBars->index() == 1);
  pages.stop();
  engine.play();
  t.run(400);
  CHECK(engine.state() == fabgl::SongState::CountIn && pages.m_beat->m_bar == -1);
  t.save("live_countin");
  t.check(__LINE__);
  t.tap(pages.m_countIn);
  t.tap(pages.m_countIn);
  CHECK(t.options.countIn == 0);
  pages.stop();
  // many parts: pages
  auto names = pages.m_pads->m_names;
  while (pages.m_pads->m_names.size() < 20)
    pages.m_pads->m_names.push_back("A part with a long name " + std::to_string(pages.m_pads->m_names.size()));
  pages.m_pads->invalidate();
  auto last = pages.m_pads->pad(pages.m_pads->pads() - 1);
  t.tapAt(a.x + last.x + 10, a.y + last.y + 10);
  CHECK(pages.m_pads->m_page == 1);
  t.save("live_more");
  t.check(__LINE__);
  pages.songChanged();
  pages.openSong(path(2), true);
  t.run(2000);
  CHECK(!pages.m_loopPart->enabled());
  t.save("live_mod");
  t.check(__LINE__);
  pages.stop();
  t.key(Key::F1);
}


static void testSetup(Test & t)
{
  auto & pages = t.pages;
  auto & app   = t.app;
  pages.openSong(songPath(IncludedSongs[0]), false);
  t.key(Key::F5);
  t.run(1100);
  t.save("setup");
  checkTexts(&app.page());
  t.check(__LINE__);
  t.tap(pages.m_atEnd, .6f);
  CHECK(t.options.atEnd == (int) AtEnd::Next);
  t.tap(pages.m_countBars, .9f);
  CHECK(t.options.countIn == 2 && pages.m_countIn->m_text == "Count-in 2");
  t.tap(pages.m_countBars, .1f);
  t.tap(pages.m_allReverb, .9f);
  CHECK(t.options.reverb == 105);
  t.tap(pages.m_allReverb, .5f);
  CHECK(t.options.reverb == 100);
  t.tap(pages.m_allChorus, .1f);
  CHECK(t.options.chorus == 95);
  t.tap(pages.m_allChorus, .5f);
  t.run(3000);
  CHECK(Preferences::data["songplayer/atend"] == "2");

  // banks
  fs::create_directories(sdFolder + "/SoundFonts");
  fs::copy_file("gm_small.sf2", sdFolder + "/SoundFonts/Small_one.sf2");
  fclose(fopen("/SD/broken.sf2", "w"));
  FileBrowser::card = true;
  t.tap(pages.m_bankName);
  CHECK(pages.m_tab == Pages::Bank && pages.m_banks->rows.size() == 3 && pages.m_banks->chosen == 0);
  t.save("bank");
  checkTexts(&app.page());
  std::thread thread;
  pages.background = [&] (std::function<void()> f) {
    if (thread.joinable())
      thread.join();
    thread = std::thread(f);
    return true;
  };
  auto choose = [&] (int row) {
    auto a = pages.m_banks->screenArea();
    t.tapAt(a.x + 30, a.y + app.dp(42) * row + 20);
    for (int i = 0; i < 2000 && pages.m_loading; ++i) {
      app.page().invalidate();
      t.run(40);
    }
    settle(app);
  };
  choose(2);
  CHECK(engine.bankPath() == "/SD/SoundFonts/Small_one.sf2" && t.options.bank == engine.bankPath() && engine.loaded() && pages.m_banks->chosen == 2);
  t.save("bank_chosen");
  t.check(__LINE__);
  choose(1);
  CHECK(engine.bankPath().empty() && pages.m_message == "Not a valid SoundFont file" && pages.m_banks->chosen == 0 && engine.loaded());
  t.check(__LINE__);
  // a song loaded while the mixer is on the screen: it must not read the engine
  choose(2);
  t.key(Key::F3);
  for (int tab : { Pages::Mixer, Pages::Live, Pages::Effects, Pages::Instrument }) {
    if (tab == Pages::Effects)
      pages.showEffects(0);
    else if (tab == Pages::Instrument)
      pages.chooseInstrument(0);
    else
      pages.showPage(tab);
    pages.openSong(songPath(IncludedSongs[tab % 2 ? 1 : 4]), false);
    for (int i = 0; i < 2000 && pages.m_loading; ++i) {
      app.page().invalidate();
      t.run(40);
    }
    t.check(__LINE__);
  }
  thread.join();
  pages.background = nullptr;
  pages.showPage(Pages::Bank);
  choose(0);
  CHECK(engine.bankPath().empty() && pages.m_message.empty());
  t.key(Key::Escape);
  CHECK(pages.m_tab == Pages::Setup);
  fs::remove_all(sdFolder);
  fs::create_directories(sdFolder);
  FileBrowser::card = FileBrowser::mounted = false;
  t.key(Key::F1);
}


static void testRandom(Test & t, int w, int h)
{
  srand(1);
  int songs = 0;
  std::string last;
  for (int n = 0; n < 8000; ++n) {
    static int x, y;
    int r = rand() % 10;
    if (r < 3) {
      x = rand() % w;
      y = rand() % h;
      t.app.touch(0, TouchAction::Down, x, y, now);
    } else if (r < 7) {
      x = std::clamp(x + rand() % 81 - 40, 0, w - 1);
      y = std::clamp(y + rand() % 81 - 40, 0, h - 1);
      t.app.touch(0, TouchAction::Move, x, y, now);
    } else
      t.app.touch(0, TouchAction::Up, x, y, now);
    if (rand() % 30 == 0) {
      KeyPress p { Key::Character };
      p.text[0] = "123456789+-[]lcp"[rand() % 16];
      p.ctrl    = rand() % 5 == 0;
      if (rand() % 3 == 0)
        p.key = (Key) (rand() % ((int) Key::F12 + 1));
      t.app.shortcut(p);
    }
    if (rand() % 200 == 0 && engine.loaded())
      engine.seek(engine.duration() - .5f);
    t.run(40);
    songs += engine.path() != last;
    last = engine.path();
    if (n % 25 == 0)
      t.check(__LINE__);
  }
  t.app.touch(0, TouchAction::Up, 0, 0, now);
  t.check(__LINE__);
  printf("  random touches: %d songs opened\n", songs);
}


static void test(std::string const & name, int w, int h, float scale, Kind kind)
{
  printf("%s\n", name.c_str());
  sdFolder = "sd_" + name;
  fs::remove_all(sdFolder);
  MemoryOutput out(w, h, scale, kind, w * 12);
  App app;
  app.setOutput(&out);
  Pages::setTheme(app);
  Pages::showSplash(app);
  app.frame(now);
  out.save(name + "_splash");
  CHECK(engine.begin(22050, 32));
  Options options;
  SetList list;
  Pages pages(options, list);
  pages.build(app);
  Test t { out, app, options, list, pages, name };
  t.check(__LINE__);
  testTransport(t);
  testPlayer(t);
  testMixer(t);
  testLive(t);
  testSetup(t);
  testSongs(t);
  testRandom(t, w, h);
  fs::remove_all(sdFolder);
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
