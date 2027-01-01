/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
  All rights reserved.


* Please contact fdivitto2013@gmail.com if you need a commercial license.


* This library and related software is available under GPL v3.

  FabGL is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  FabGL is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with FabGL.  If not, see <http://www.gnu.org/licenses/>.
 */


#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "pages.h"


using ft::Align;
using ft::Icon;
using ft::Key;
using ft::Role;
using ft::TextStyle;


// dark blue and orange
static ft::Theme const Theme = { "SongPlayer",
  { { 0x0a0d14, 0x181d29, 0x2a3143, 0xf6f8fc, 0xacb6c8, 0xff981e, 0xffc04d, 0x0a0d14, 0x2a3143, 0xf6f8fc, 0x3edc88, 0xffb84d, 0xff5054 } },
  { { 0x000000, 0x000055, 0x555555, 0xffffff, 0xaaaaaa, 0xffaa00, 0xffaa55, 0x000000, 0x555555, 0xffffff, 0x55ff55, 0xffaa00, 0xff5555 } },
  10, 0, 0, { 0, 0, 0, false, 0 } };


void Pages::setTheme(ft::App & app)
{
  app.setTheme(Theme);
  app.setExtraColors(extraColors());
}


void Pages::showSplash(ft::App & app)
{
  auto & page = app.page();
  page.setJustify(ft::Justify::Center);
  page.add<ft::Label>("SongPlayer", TextStyle::Title, Align::Center);
  page.add<ft::Label>("FabGL2", TextStyle::Body, Align::Center);
  page.add<ft::Label>("\u00a9 2026 Fabrizio Di Vittorio", TextStyle::Small, Align::Center);
}


void Pages::build(ft::App & app)
{
  m_app = &app;
  auto & page = app.page();
  page.clear();
  page.setJustify(ft::Justify::Start);
  page.setPadding(0);
  page.setGap(0);

  auto & all = page.add<ft::Row>();
  all.setGrow(1);
  all.setGap(0);
  m_rail = &all.add<Rail>();
  m_rail->onSelect = [this] (int tab) { showPage(tab); };
  auto & main = all.add<ft::Column>();
  main.setGrow(1);
  main.setPadding(4);
  main.setGap(4);
  m_header = &main.add<Header>();
  auto & stack = main.add<ft::Stack>();
  stack.setGrow(1);
  for (auto & p : m_pages) {
    p = &stack.add<ft::Column>();
    p->setGap(4);
    p->setVisible(false);
  }
  buildSongs(*m_pages[Songs]);
  buildPlayer(*m_pages[Player]);
  buildMixer(*m_pages[Mixer]);
  buildInstrument(*m_pages[Instrument]);
  buildEffects(*m_pages[Effects]);
  buildSamples(*m_pages[Samples]);
  buildLive(*m_pages[Live]);
  buildSetup(*m_pages[Setup]);
  buildBank(*m_pages[Bank]);
  buildTransport(main.add<ft::Row>());

  app.onKey([this] (ft::KeyPress const & press) { return key(press); });
  engine.onProgress = [this] (int percent) { m_percent = percent; };

  m_tab = Songs;
  m_pages[m_tab]->setVisible(true);
  m_sources->setIndex(Included, false);
  setSource(Included);
  applyOptions();
  m_saveIn = 0;
  openFirst(m_options.song.empty() ? songPath(IncludedSongs[0]) : m_options.song);
}


void Pages::showPage(int tab)
{
  if (tab == m_tab)
    return;
  m_pages[m_tab]->setVisible(false);
  m_tab = tab;
  m_pages[m_tab]->setVisible(true);
  m_rail->select(tab < TabsCount ? tab : (tab == Bank ? Setup : Mixer));
  if (m_loading)
    return;
  // what has not been followed while it was hidden
  if (tab == Player)
    m_view->tick();
  else if (tab == Mixer)
    for (auto s : m_strips)
      s->tick();
  else if (tab == Live) {
    m_beat->tick();
    m_words->tick();
    m_pads->tick();
  } else if (tab == Setup)
    updateState();
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// transport


void Pages::buildTransport(ft::Row & row)
{
  row.setGap(4);
  auto button = [&] (Icon icon, int width) -> StateButton & {
    auto & b = row.add<StateButton>("", icon);
    b.setSize(width, 42);
    return b;
  };
  button(Icon::Previous, 42).onClick([this] { previous(); });
  m_play = &button(Icon::Play, 62);
  m_play->set("", true);
  m_play->onPress([this] { togglePlay(); });
  button(Icon::Stop, 42).onPress([this] { stop(); });
  button(Icon::Next, 42).onClick([this] { next(); });
  m_timeline = &row.add<Timeline>();
  m_timeline->setGrow(1);
  m_timeline->onSeek = [] (float seconds) { engine.seek(seconds); };
}


void Pages::togglePlay()
{
  if (engine.isPlaying())
    engine.pause();
  else
    engine.play();
  updateTransport();
}


void Pages::stop()
{
  engine.stop();
  updateTransport();
}


void Pages::updateTransport()
{
  // orange = touch to play, green = it is playing
  auto role = engine.isPlaying() ? Role::Ok : Role::Accent;
  if (role != m_play->role()) {
    m_play->setRole(role);
    m_play->setIcon(engine.isPlaying() ? Icon::Pause : Icon::Play);
  }
}


void Pages::updatePosition()
{
  m_timeline->setPosition(engine.position());
  char t[48] = "";
  if (engine.isMIDI()) {
    int bar, beat;
    engine.file().barAt(engine.tick(), &bar, &beat);
    snprintf(t, sizeof(t), "%.0f BPM  %d.%d", engine.tempo(), bar + 1, beat + 1);
  } else if (engine.isMOD())
    snprintf(t, sizeof(t), "%.0f BPM  %d:%02d", engine.tempo(), engine.mod().order() + 1, engine.mod().row());
  m_header->setInfo(t);
}


// the first touch goes back to the start of the song, the second one to the previous song
void Pages::previous()
{
  if (engine.position() > 2 || m_index <= 0) {
    bool playing = engine.isPlaying();
    engine.stop();
    if (playing)
      engine.play();
  } else
    move(-1);
}


void Pages::move(int step)
{
  int i = m_index + step;
  if (i >= 0 && i < (int) m_queue.size())
    openSong(m_queue[i], engine.isPlaying(), i);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// song


void Pages::openSong(std::string const & path, bool play, int index)
{
  if (m_loading)
    return;
  m_nextPath = path;         // path may belong to m_queue
  m_nextPlay = play;
  if (index < 0) {
    auto i = std::find(m_queue.begin(), m_queue.end(), m_nextPath);
    index  = i == m_queue.end() ? -1 : i - m_queue.begin();
  }
  m_index = index;

  // sounds on the SD card: up to some seconds
  load(!engine.bankPath().empty() && !isModule(m_nextPath), [this] { return engine.load(m_nextPath); }, [this] (bool ok) { songOpened(ok); });
}


// slow = in another task, with a dialog. Meanwhile nobody reads the engine
void Pages::load(bool slow, std::function<bool()> work, std::function<void(bool)> done)
{
  if (slow && background) {
    m_loading = true;
    m_percent = 0;
    m_loaded  = 0;
    m_work    = std::move(work);
    m_done    = std::move(done);
    m_view->clear();
    m_dialog = &m_app->show<ft::Dialog>("Loading the sounds");
    m_dialog->setDismissable(false);
    m_progress = &m_dialog->add<ft::Progress>();
    if (background([this] { m_loaded = m_work() ? 1 : -1; }))
      return;
    m_loading = false;
    m_dialog->close();
    work = std::move(m_work);
    done = std::move(m_done);
  }
  done(work());
}


void Pages::songOpened(bool ok)
{
  m_message = ok ? engine.error() : std::string(engine.error()) + ": " + songTitle(m_nextPath);
  m_loopA   = -1;
  if (ok) {
    engine.setRepeat((AtEnd) m_options.atEnd == AtEnd::Repeat);
    if (m_options.song != m_nextPath) {
      m_options.song = m_nextPath;
      saveLater();
    }
    if (m_nextPlay)
      engine.play();
  }
  songChanged();
}


// at the start: the other songs are the included ones, or the ones of the same folder
void Pages::openFirst(std::string const & path)
{
  m_queue.clear();
  auto first = path;
  if (!includedSong(path) && fabgl::FileBrowser::mountedSDCard()) {
    auto folder = path.substr(0, path.rfind('/'));
    for (auto & e : readFolder(folder, SongExtensions, false))
      m_queue.push_back(folder + "/" + e.name);
    if (std::find(m_queue.begin(), m_queue.end(), path) != m_queue.end())
      m_folder = folder;
    else
      m_queue.clear();
  }
  if (m_queue.empty()) {
    // the file isn't there any more
    if (!includedSong(path))
      first = songPath(IncludedSongs[0]);
    for (int i = 0; i < IncludedSongsCount; ++i)
      m_queue.push_back(songPath(IncludedSongs[i]));
  }
  openSong(first, false);
}


void Pages::songChanged()
{
  m_track = m_first = 0;
  m_view->songChanged();
  std::vector<float> marks;
  if (engine.isMIDI())
    for (auto & s : engine.sections())
      marks.push_back(engine.file().seconds(s.tick));
  m_timeline->setSong(engine.duration(), marks);
  updateHeader();
  updatePosition();
  updateTransport();
  updateLoop();
  updateClick();
  updateSteppers();
  updateRows();
  updateStrips();
  int n = m_index + 1;
  m_words->songChanged(m_index >= 0 && n < (int) m_queue.size() ? songTitle(m_queue[n]) : "");
  m_beat->tick();
  m_pads->songChanged();
  // the tracks and the samples are other ones
  if (m_tab == Instrument || m_tab == Effects || m_tab == Samples)
    showPage(Mixer);
}


void Pages::updateHeader()
{
  auto details = engine.details();
  if (m_index >= 0 && m_queue.size() > 1)
    details = std::to_string(m_index + 1) + "/" + std::to_string(m_queue.size()) + (details.empty() ? "" : " \u00b7 " + details);
  m_header->setSong(engine.loaded() ? engine.title() : "No song", details);
  m_header->setMessage(m_message);
}


void Pages::songEnded()
{
  int  i    = m_index + 1;
  bool more = m_index >= 0 && i < (int) m_queue.size();
  auto end  = (AtEnd) m_options.atEnd;
  if (end == AtEnd::Repeat)
    engine.play();
  else if (more && (end == AtEnd::Next || end == AtEnd::Cue))
    openSong(m_queue[i], end == AtEnd::Next, i);
  else
    engine.stop();
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// page: songs


void Pages::buildSongs(ft::Column & page)
{
  auto & top = page.add<ft::Row>();
  top.setGap(4);
  m_sources = &top.add<ft::Segmented>(std::initializer_list<char const *> { "Included", "SD card", "Set list" });
  m_sources->setGrow(1);
  m_sources->onChange([this] (int source) { setSource(source); });
  // the room of the button is always there
  auto & room = top.add<ft::Stack>();
  room.setSize(80, 38);
  m_edit = &room.add<StateButton>("Edit");
  m_edit->onClick([this] {
    if (m_sources->index() == Card)
      folderUp();
    else {
      m_editing = !m_editing;
      updateEdit();
      updateRows();
    }
  });
  m_songs = &page.add<SongList>();
  m_songs->setGrow(1);
  m_songs->onRow = [this] (int row, int zone) { tapSong(row, zone); };
}


void Pages::updateEdit()
{
  int source = m_sources->index();
  m_edit->setVisible(source != Included);
  m_edit->setIcon(source == Card ? Icon::Up : Icon::None);
  m_edit->set(source == Card ? "Up" : (m_editing ? "Done" : "Edit"), source == List && m_editing);
  m_edit->setEnabled(source != Card || m_folder.size() > strlen(SDPath));
}


void Pages::setSource(int source)
{
  m_editing = false;
  m_confirm = -1;
  bool card = source != Card || mountSD();
  m_songs->emptyText = source == List ? "Add songs with the \"+\" of the other lists" :
                       (card ? "No songs in this folder (.mid, .kar, .mod)" : "SD card not found");
  if (card)
    fillRows();
  else {
    m_songs->rows.clear();
    updateRows();
  }
  m_songs->scrollTo(0, false);
  updateEdit();
  showCurrentRow();
}


void Pages::fillRows()
{
  auto & rows = m_songs->rows;
  rows.clear();
  switch (m_sources->index()) {
    case Included:
      for (int i = 0; i < IncludedSongsCount; ++i)
        rows.push_back({ songPath(IncludedSongs[i]), IncludedSongs[i].title, false });
      break;
    case Card:
      for (auto & e : readFolder(m_folder, SongExtensions, true))
        rows.push_back({ m_folder + "/" + e.name, e.folder ? cleanText(e.name.c_str()) : songTitle(e.name), e.folder });
      break;
    case List:
      for (auto & s : m_setList.songs)
        rows.push_back({ s, songTitle(s), false });
      break;
  }
  updateRows();
}


// what the rows show. Not while loading: the path of the song is being changed
void Pages::updateRows()
{
  auto & rows  = m_songs->rows;
  auto & state = m_songs->state;
  bool list = m_sources->index() == List;
  state.numbered = list;
  state.editing  = m_editing;
  state.confirm  = m_confirm;
  state.playing  = -1;
  if (list && m_queue == m_setList.songs)
    state.playing = m_index;        // a song may be there twice
  else if (engine.loaded())
    for (int i = 0; i < (int) rows.size() && state.playing < 0; ++i)
      if (!rows[i].folder && rows[i].path == engine.path())
        state.playing = i;
  state.inList.assign(list ? 0 : rows.size(), false);
  for (size_t i = 0; i < state.inList.size(); ++i)
    state.inList[i] = m_setList.find(rows[i].path) >= 0;
  m_songs->update();
}


void Pages::folderUp()
{
  if (m_folder.size() <= strlen(SDPath))
    return;
  auto name = m_folder;
  m_folder.resize(m_folder.rfind('/'));
  setSource(Card);
  for (int i = 0; i < (int) m_songs->rows.size(); ++i)
    if (m_songs->rows[i].path == name) {
      m_songs->setSelection(i);
      m_songs->showRow(i, false);
    }
}


void Pages::showCurrentRow()
{
  int i = m_songs->state.playing;
  m_songs->setSelection(i);
  if (i >= 0)
    m_songs->showRow(i, false);
}


void Pages::tapSong(int i, int zone)
{
  if (i < 0 || i >= (int) m_songs->rows.size())
    return;
  auto row  = m_songs->rows[i];
  bool list = m_sources->index() == List;
  if (row.folder) {
    m_folder = row.path;
    setSource(Card);
    return;
  }
  m_songs->setSelection(i);
  if (!list && zone == 0) {
    int k = m_setList.find(row.path);
    if (k >= 0)
      m_setList.songs.erase(m_setList.songs.begin() + k);
    else
      m_setList.songs.push_back(row.path);
    setListChanged();
    return;
  }
  if (list && m_editing) {
    auto & l = m_setList.songs;
    if (zone == 0)
      l.erase(l.begin() + i);
    else if (zone == 1 && i + 1 < (int) l.size())
      std::swap(l[i], l[i + 1]);
    else if (zone == 2 && i > 0)
      std::swap(l[i], l[i - 1]);
    else
      return;
    setListChanged();
    return;
  }
  // on stage a wrong touch must not stop the song
  if (list && engine.isPlaying() && m_confirm != i) {
    m_confirm   = i;
    m_confirmIn = 3000 / TickMS;
    updateRows();
    return;
  }
  m_confirm = -1;
  m_queue.clear();
  int index = 0;
  for (int k = 0; k < (int) m_songs->rows.size(); ++k)
    if (!m_songs->rows[k].folder) {
      if (k == i)
        index = m_queue.size();
      m_queue.push_back(m_songs->rows[k].path);
    }
  openSong(row.path, !list, index);
  if (list)
    showPage(Live);
}


void Pages::setListChanged()
{
  m_message = m_setList.save() ? "" : "The set list can't be saved";
  // the songs of the list being played follow its changes
  if (queueIsList()) {
    m_queue = m_setList.songs;
    m_index = m_setList.find(engine.path());
  }
  if (m_sources->index() == List)
    fillRows();
  else
    updateRows();
  updateHeader();
}


bool Pages::queueIsList() const
{
  // same songs, apart from the last change
  int common = 0;
  for (auto & s : m_queue)
    common += m_setList.find(s) >= 0;
  return !m_queue.empty() && !includedQueue() && common + 1 >= (int) m_queue.size();
}


bool Pages::includedQueue() const
{
  return (int) m_queue.size() == IncludedSongsCount && m_queue[0] == songPath(IncludedSongs[0]);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// page: player


void Pages::buildPlayer(ft::Column & page)
{
  m_view = &page.add<SongView>();
  m_view->setGrow(1);
  m_view->onMute = [this] (int track) { toggleTrack(track, false); };

  auto & row = page.add<ft::Row>();
  row.setGap(4);
  m_tempo = &row.add<ValueStepper>("Tempo");
  m_tempo->onStep = [this] (int d) {
    engine.setSpeedPercent(engine.speedPercent() + d);
    updateSteppers();
  };
  m_tempo->onReset = [this] {
    engine.setSpeedPercent(100);
    updateSteppers();
  };
  m_key = &row.add<ValueStepper>("Key", false);
  m_key->onStep = [this] (int d) {
    engine.setTranspose(engine.transpose() + d);
    updateSteppers();
  };
  m_key->onReset = [this] {
    engine.setTranspose(0);
    updateSteppers();
  };
  m_loop = &row.add<StateButton>("Loop A-B");
  m_loop->onPress([this] { stepLoop(); });
  m_click[0] = &row.add<StateButton>("Click");
  m_click[0]->onClick([this] { toggleClick(); });
  for (auto w : std::initializer_list<ft::Widget *> { m_tempo, m_key, m_loop, m_click[0] })
    w->setGrow(1);
}


void Pages::updateSteppers()
{
  char t[16];
  snprintf(t, sizeof(t), "%.0f", engine.tempo());
  m_tempo->setText(t);
  snprintf(t, sizeof(t), engine.transpose() ? "%+d" : "0", engine.transpose());
  m_key->setText(t);
}


// first touch: start of the part (this bar), second: end, third: no repetition
void Pages::stepLoop()
{
  if (!engine.isMIDI())
    return;
  int bar, beat;
  engine.file().barAt(engine.tick(), &bar, &beat);
  if (engine.loopEnd())
    engine.setLoop(0, 0);
  else if (m_loopA < 0)
    m_loopA = bar;
  else {
    int a = std::min(m_loopA, bar), b = std::max(m_loopA, bar);
    m_loopA = -1;
    engine.setLoop(engine.file().barTick(a), engine.file().barTick(b + 1));
  }
  updateLoop();
}


void Pages::loopSection()
{
  if (!engine.isMIDI())
    return;
  int i = engine.currentSection();
  auto & l = engine.sections();
  if (engine.loopEnd() || i < 0)
    engine.setLoop(0, 0);
  else
    engine.setLoop(l[i].tick, i + 1 < (int) l.size() ? l[i + 1].tick : engine.file().lastTick());
  m_loopA = -1;
  updateLoop();
}


void Pages::updateLoop()
{
  char t[40] = "Loop A-B";
  m_loopWas = engine.isMIDI() ? engine.loopEnd() : 0;
  bool on = m_loopWas != 0;
  if (on) {
    int a, b, beat;
    auto & file = engine.file();
    file.barAt(engine.loopStart(), &a, &beat);
    file.barAt(engine.loopEnd() - 1, &b, &beat);
    snprintf(t, sizeof(t), "Loop %d-%d", a + 1, b + 1);
    m_timeline->setLoop(file.seconds(engine.loopStart()), file.seconds(engine.loopEnd()));
  } else {
    if (m_loopA >= 0)
      snprintf(t, sizeof(t), "A %d - B?", m_loopA + 1);
    m_timeline->setLoop(0, 0);
  }
  m_loop->set(t, on || m_loopA >= 0, on ? Role::Accent : Role::Accent2);
  m_loop->setEnabled(engine.isMIDI());
  m_loopPart->set("Loop part", on);
  m_loopPart->setEnabled(engine.isMIDI());
  m_view->update();
}


void Pages::updateClick()
{
  // a module has no bars: no metronome
  for (auto c : m_click) {
    c->set("Click", m_options.metronome && !engine.isMOD());
    c->setEnabled(!engine.isMOD());
  }
}


void Pages::toggleClick()
{
  m_options.metronome = !m_options.metronome;
  applyOptions();
}


void Pages::applyOptions()
{
  engine.setReverb(m_options.reverb);
  engine.setChorus(m_options.chorus);
  engine.setMetronome(m_options.metronome);
  engine.setCountIn(m_options.countIn);
  engine.setRepeat((AtEnd) m_options.atEnd == AtEnd::Repeat);
  updateClick();
  updateSetup();
  saveLater();
}


void Pages::toggleTrack(int track, bool solo)
{
  if (!engine.loaded() || track >= (int) engine.tracks().size())
    return;
  if (solo)
    engine.toggleSolo(track);
  else
    engine.toggleMute(track);
  m_view->tick();
  updateAllOn();
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// page: mixer


void Pages::buildMixer(ft::Column & page)
{
  auto & strips = page.add<ft::Row>();
  strips.setGrow(1);
  strips.setGap(4);
  // at least 66 pixels for each one
  int n = fabgl::iclamp((m_app->width() - m_app->dp(56)) / 70, 6, 9);
  m_strips.clear();
  for (int i = 0; i < n; ++i) {
    auto & s = strips.add<Strip>();
    s.setGrow(1);
    s.onInstrument = [this] (int track) { chooseInstrument(track); };
    s.onEffects    = [this] (int track) { showEffects(track); };
    s.onChange     = [this] { updateAllOn(); };
    s.onMaster     = [this] {
      m_options.master = engine.masterFader();
      saveLater();
    };
    m_strips.push_back(&s);
  }
  m_strips.back()->setTrack(Strip::Master);

  auto & row = page.add<ft::Row>();
  row.setGap(4);
  for (int i = 0; i < 2; ++i) {
    m_move[i] = &row.add<StateButton>("", i ? Icon::Next : Icon::Previous);
    m_move[i]->onClick([this, i] { moveStrips(i ? 1 : -1); });
  }
  m_allOn = &row.add<StateButton>("All on");
  m_allOn->onClick([this] {
    if (engine.loaded())
      engine.clearMuteAndSolo();
    updateAllOn();
  });
  auto & reset = row.add<StateButton>("Reset mix");
  reset.onClick([this] { confirmReset(); });
  for (auto w : { m_move[0], m_move[1], m_allOn, &reset })
    w->setGrow(1);
}


void Pages::moveStrips(int step)
{
  int shown = m_strips.size() - 1, first = m_first + step * shown;
  if (first >= 0 && first < (int) engine.tracks().size()) {
    m_first = first;
    updateStrips();
  }
}


void Pages::updateStrips()
{
  int n = engine.loaded() ? engine.tracks().size() : 0, shown = m_strips.size() - 1, last = std::min(m_first + shown, n);
  for (int i = 0; i < shown; ++i)
    m_strips[i]->setTrack(m_first + i < n ? m_first + i : (int) Strip::Empty);
  char t[32] = "";
  if (m_first > 0)
    snprintf(t, sizeof(t), "%d-%d", m_first - shown + 1, m_first);
  m_move[0]->set(t, false);
  m_move[0]->setEnabled(m_first > 0);
  t[0] = 0;
  if (last < n)
    snprintf(t, sizeof(t), last + 1 < n ? "%d-%d" : "%d", last + 1, std::min(last + shown, n));
  m_move[1]->set(t, false);
  m_move[1]->setEnabled(last < n);
  updateAllOn();
}


void Pages::updateAllOn()
{
  bool any = engine.loaded() && engine.anyMuteOrSolo();
  m_allOn->set("All on", any, Role::Warning);
  m_allOn->setEnabled(any);
}


void Pages::confirmReset()
{
  if (!engine.loaded())
    return;
  auto & dialog = m_app->show<ft::Dialog>("Reset mix?", "Volumes, instruments, effects, tempo and key go back to the ones of the song.");
  dialog.addButton("Cancel", nullptr, ft::ButtonStyle::Tonal);
  dialog.addButton("Reset", [this] {
    if (engine.loaded())
      engine.resetMix();
    updateSteppers();
    updateStrips();
  }).setRole(Role::Danger);
}


// number and name of a track
std::string Pages::trackTitle(int track) const
{
  auto & t    = engine.tracks()[track];
  auto   name = t.name.empty() ? engine.instrumentName(track) : t.name;
  return std::to_string(t.index + 1) + (name.empty() ? "" : " \u00b7 " + name);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// page: instrument


// first row of the pages opened by other ones
static ft::Row & addTitle(ft::Column & page, std::function<void()> back)
{
  auto & row = page.add<ft::Row>();
  row.setGap(4);
  auto & ok = row.add<StateButton>("OK", Icon::Check);
  ok.setSize(80, 38);
  ok.onClick(std::move(back));
  return row;
}


void Pages::buildInstrument(ft::Column & page)
{
  auto & top = addTitle(page, [this] { showPage(Mixer); });
  m_trackName = &top.add<ft::Label>("", TextStyle::Strong, Align::Center);
  m_trackName->setGrow(1);
  m_original = &top.add<StateButton>("Original");
  m_original->setSize(80, 38);
  m_original->onClick([this] { setInstrument(-1); });

  auto & lists = page.add<ft::Row>();
  lists.setGrow(1);
  lists.setGap(4);
  m_families = &lists.add<ChoiceList>(false);
  m_families->setGrow(4);
  m_families->onChoose = [this] (int i) {
    m_family = i;
    fillPrograms();
  };
  m_programs = &lists.add<ChoiceList>();
  m_programs->setGrow(5);
  m_programs->onChoose = [this] (int i) { setInstrument(m_programList[i]); };
}


void Pages::chooseInstrument(int track)
{
  if (track >= (int) engine.tracks().size())
    return;
  if (engine.isMOD())
    chooseSamples(track);
  if (!engine.isMIDI())
    return;
  m_track  = track;
  m_family = engine.isDrums(track) ? 0 : fabgl::iclamp(engine.currentProgram(track) / 8, 0, 15);
  if (engine.isDrums(track))
    m_families->rows = { "Drum kits" };
  else
    m_families->rows = { "Piano", "Chromatic percussion", "Organ", "Guitar", "Bass", "Strings", "Ensemble", "Brass",
                         "Reed", "Pipe", "Synth lead", "Synth pad", "Synth effects", "Ethnic", "Percussive", "Sound effects" };
  showPage(Instrument);
  fillPrograms();
  m_families->showRow(m_family, false);
}


void Pages::fillPrograms()
{
  m_programList.clear();
  m_programs->rows.clear();
  bool drums = engine.isDrums(m_track);
  int  first = drums ? 0 : m_family * 8;
  for (int p = first; p < (drums ? 128 : first + 8); ++p)
    if (auto name = engine.programName(drums, p); !name.empty()) {
      m_programList.push_back(p);
      m_programs->rows.push_back(name);
    }
  m_programs->scrollTo(0, false);
  m_families->chosen = m_family;
  m_families->update();
  updateInstrument();
}


void Pages::setInstrument(int program)
{
  if (!engine.isMIDI() || !hasTrack())
    return;
  engine.setInstrument(m_track, program);
  updateInstrument();
}


void Pages::updateInstrument()
{
  auto i = std::find(m_programList.begin(), m_programList.end(), engine.currentProgram(m_track));
  m_programs->chosen = i == m_programList.end() ? -1 : i - m_programList.begin();
  m_programs->update();
  m_trackName->setText(trackTitle(m_track).c_str());
  m_original->set("Original", engine.instrument(m_track) < 0);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// page: effects of a track


static constexpr int DefaultCutoff[3] = { 50, 60, 30 };       // 1.4 kHz, 264 Hz


void Pages::buildEffects(ft::Column & page)
{
  auto & top = addTitle(page, [this] { showPage(Mixer); });
  for (int i = 0; i < 2; ++i) {
    if (i) {
      m_fxName = &top.add<ft::Label>("", TextStyle::Strong, Align::Center);
      m_fxName->setGrow(1);
    }
    m_fxMove[i] = &top.add<StateButton>("", i ? Icon::Next : Icon::Previous);
    m_fxMove[i]->setSize(42, 38);
    m_fxMove[i]->onClick([this, i] { showEffects(m_track + (i ? 1 : -1)); });
  }
  m_fxOriginal = &top.add<StateButton>("Original");
  m_fxOriginal->setSize(80, 38);
  m_fxOriginal->onClick([this] { changeEffects(TrackEffects()); });

  // change = writes a value in the effects of the track
  auto slider = [&] (char const * name, std::function<void(TrackEffects &, int)> change, std::function<int()> original) {
    auto & s = page.add<NamedSlider>(name);
    s.setGrow(1);
    s.onChange = [this, change] (int v) {
      if (hasTrack()) {
        auto e = engine.effects(m_track);
        change(e, v);
        changeEffects(e);
      }
    };
    s.onReset = [f = s.onChange, original] { f(original()); };
    return &s;
  };
  m_reverb = slider("Reverb", [] (TrackEffects & e, int v) { e.reverb = v; }, [] { return -1; });
  m_chorus = slider("Chorus", [] (TrackEffects & e, int v) { e.chorus = v; }, [] { return -1; });
  m_filter = &page.add<ft::Segmented>(std::initializer_list<char const *> { "No filter", "Low pass", "High pass" });
  m_filter->setGrow(1);
  m_filter->onChange([this] (int v) {
    if (!hasTrack())
      return;
    auto e = engine.effects(m_track);
    // a value that can be heard, when the kind of filter changes
    if (v && (e.cutoff > 100 || (e.filter && e.filter != v)))
      e.cutoff = DefaultCutoff[v];
    e.filter = v;
    changeEffects(e);
  });
  m_cutoff = slider("Frequency", [] (TrackEffects & e, int v) { e.cutoff = v; },
                    [this] { return hasTrack() ? DefaultCutoff[engine.effects(m_track).filter] : 50; });
  m_resonance = slider("Resonance", [] (TrackEffects & e, int v) { e.resonance = v; }, [] { return 0; });
}


void Pages::showEffects(int track)
{
  if (track < 0 || track >= (int) engine.tracks().size())
    return;
  m_track = track;
  m_fxName->setText(trackTitle(track).c_str());
  m_fxMove[0]->setEnabled(track > 0);
  m_fxMove[1]->setEnabled(track + 1 < (int) engine.tracks().size());
  // back to the mixer: the strip of this track is there
  int shown = m_strips.size() - 1, first = track / shown * shown;
  if (first != m_first) {
    m_first = first;
    updateStrips();
  }
  updateEffects();
  showPage(Effects);
}


void Pages::changeEffects(TrackEffects const & value)
{
  if (hasTrack()) {
    engine.setEffects(m_track, value);
    updateEffects();
  }
}


// called by the timer too: the song can change the amounts
void Pages::updateEffects()
{
  if (!hasTrack())
    return;
  auto & e = engine.effects(m_track);
  auto percent = [] (int value, bool own) { return (own || !engine.isMIDI() ? "" : "song ") + std::to_string(value) + "%"; };
  int reverb = engine.reverbSend(m_track), chorus = engine.chorusSend(m_track);
  m_reverb->set(reverb, percent(reverb, e.reverb >= 0), e.reverb >= 0);
  m_chorus->set(chorus, percent(chorus, e.chorus >= 0), e.chorus >= 0);
  if (m_filter->index() != e.filter)
    m_filter->setIndex(e.filter);
  int   cutoff = e.cutoff > 100 ? 50 : e.cutoff;
  float f      = Engine::cutoffFrequency(cutoff);
  char  t[24];
  snprintf(t, sizeof(t), f < 1000 ? "%.0f Hz" : "%.1f kHz", f < 1000 ? f : f / 1000);
  m_cutoff->set(cutoff, t);
  m_resonance->set(e.resonance, std::to_string(e.resonance) + "%");
  for (auto s : { m_cutoff, m_resonance })
    if (s->enabled() != (e.filter != 0))
      s->setEnabled(e.filter != 0);
  if (m_fxOriginal->checked() == engine.ownEffects(m_track))
    m_fxOriginal->set("Original", !engine.ownEffects(m_track));
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// page: samples of a module, to choose the drums


void Pages::buildSamples(ft::Column & page)
{
  auto & top = addTitle(page, [this] { showPage(Mixer); });
  auto & text = top.add<ft::Label>("Drums don't follow the key", TextStyle::Body, Align::Center);
  text.setGrow(1);
  m_autoDrums = &top.add<StateButton>("Auto");
  m_autoDrums->setSize(80, 38);
  m_autoDrums->onClick([this] {
    if (engine.isMOD())
      engine.setAutomaticDrums();
    updateSamples();
  });
  m_samples = &page.add<SampleList>();
  m_samples->setGrow(1);
  m_samples->onChoose = [this] (int i) {
    if (engine.isMOD())
      engine.toggleDrumSample(m_samples->rows[i].sample);
    updateSamples();
  };
}


void Pages::chooseSamples(int track)
{
  auto & mod  = engine.module();
  auto & rows = m_samples->rows;
  rows.clear();
  int current = mod.channelSample(engine.tracks()[track].index), row = 0;
  for (int i = 0; i < mod.samplesCount(); ++i)
    if (mod.isSampleUsed(i)) {
      if (i == current)
        row = rows.size();
      rows.push_back({ i, cleanText(mod.sampleName(i)), false });
    }
  updateSamples();
  showPage(Samples);
  m_samples->showRow(row, false);
}


void Pages::updateSamples()
{
  if (!engine.isMOD())
    return;
  for (auto & r : m_samples->rows)
    r.drum = engine.isDrumSample(r.sample);
  m_samples->update();
  m_autoDrums->set("Auto", engine.automaticDrums());
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// page: live


void Pages::buildLive(ft::Column & page)
{
  // in units: there is more room on the larger displays
  bool tall = m_app->height() >= m_app->dp(330);
  auto & top = page.add<ft::Row>();
  top.setGap(4);
  m_beat = &top.add<BeatView>();
  m_beat->setSize(tall ? 165 : 150, tall ? 88 : 72);
  m_words = &top.add<WordsView>();
  m_words->setSize(0, tall ? 88 : 72);
  m_words->setGrow(1);
  m_pads = &page.add<PadsView>(tall ? 3 : 2);
  m_pads->setGrow(1);

  auto & row = page.add<ft::Row>();
  row.setGap(4);
  m_loopPart = &row.add<StateButton>("Loop part");
  m_loopPart->onPress([this] { loopSection(); });
  m_click[1] = &row.add<StateButton>("Click");
  m_click[1]->onClick([this] { toggleClick(); });
  m_countIn = &row.add<StateButton>("Count-in off");
  m_countIn->onClick([this] {
    m_options.countIn = (m_options.countIn + 1) % 3;
    applyOptions();
  });
  auto & silence = row.add<StateButton>("Silence");
  silence.set("Silence", true, Role::Danger);
  silence.onPress([] { engine.panic(); });
  for (auto w : { m_loopPart, m_click[1], m_countIn, &silence })
    w->setGrow(1);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// page: setup


void Pages::buildSetup(ft::Column & page)
{
  auto line = [&] (char const * name) -> ft::Row & {
    auto & row = page.add<ft::Row>();
    row.setGap(4);
    row.add<ft::Label>(name).setSize(84, 38);
    return row;
  };

  m_bankName = &line("Sounds").add<StateButton>("", Icon::List);
  m_bankName->setGrow(1);
  m_bankName->onClick([this] { chooseBank(); });

  m_atEnd = &line("At the end").add<ft::Segmented>(std::initializer_list<char const *> { "Stop", "Cue next", "Play next", "Repeat" });
  m_atEnd->setGrow(1);
  m_atEnd->onChange([this] (int v) {
    m_options.atEnd = v;
    applyOptions();
  });

  m_countBars = &line("Count-in").add<ft::Segmented>(std::initializer_list<char const *> { "Off", "1 bar", "2 bars" });
  m_countBars->setGrow(1);
  m_countBars->onChange([this] (int v) {
    m_options.countIn = v;
    applyOptions();
  });

  auto & effects = line("Effects");
  auto percent = [&] (char const * name, int * value) {
    auto & s = effects.add<ValueStepper>(name);
    s.setGrow(1);
    s.onStep = [this, value] (int d) {
      *value = fabgl::iclamp(*value + d * 5, 0, 200);
      applyOptions();
    };
    s.onReset = [this, value] {
      *value = 100;
      applyOptions();
    };
    return &s;
  };
  m_allReverb = percent("Reverb", &m_options.reverb);
  m_allChorus = percent("Chorus", &m_options.chorus);

  page.add<ft::Spacer>();
  m_state = &page.add<ft::Label>("", TextStyle::Small, Align::Center);
  page.add<ft::Label>("SongPlayer \u00b7 \u00a9 2026 Fabrizio Di Vittorio \u00b7 FabGL2 \u00b7 www.fabglib.org", TextStyle::Small, Align::Center);
}


void Pages::updateSetup()
{
  m_atEnd->setIndex(m_options.atEnd);
  m_countBars->setIndex(m_options.countIn);
  m_allReverb->setText(std::to_string(m_options.reverb) + "%");
  m_allChorus->setText(std::to_string(m_options.chorus) + "%");
  m_bankName->set(engine.bankName().c_str(), false);
  static char const * const Count[3] = { "Count-in off", "Count-in 1", "Count-in 2" };
  m_countIn->set(Count[m_options.countIn], m_options.countIn != 0);
}


void Pages::updateState()
{
  m_gaps += engine.takeUnderruns();
  char t[120];
  snprintf(t, sizeof(t), "%d %s \u00b7 sound %d%% of a core \u00b7 %d KB free \u00b7 %u gaps",
           engine.isMOD() ? (int) engine.tracks().size() : engine.voices(), engine.isMOD() ? "channels" : "voices", engine.load(), freeMemory ? freeMemory() : 0, (unsigned) m_gaps);
  m_state->setText(t);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// page: bank of sounds


void Pages::buildBank(ft::Column & page)
{
  auto & top = addTitle(page, [this] { showPage(Setup); });
  top.add<ft::Label>("SoundFont files (.sf2) of the SD card", TextStyle::Body, Align::Center).setGrow(1);
  m_banks = &page.add<ChoiceList>();
  m_banks->setGrow(1);
  m_banks->onChoose = [this] (int i) { setBank(m_bankList[i]); };
  page.add<ft::Label>("In the root or in the SoundFonts folder", TextStyle::Small, Align::Center);
}


void Pages::chooseBank()
{
  m_bankList   = { "" };
  m_banks->rows = { "MuseScore General (included, reduced)" };
  if (mountSD())
    for (std::string folder : { "/SD", "/SD/SoundFonts" })
      for (auto & e : readFolder(folder, "sf2", false)) {
        m_bankList.push_back(folder + "/" + e.name);
        m_banks->rows.push_back(songTitle(e.name));
      }
  auto i = std::find(m_bankList.begin(), m_bankList.end(), engine.bankPath());
  m_banks->chosen = i == m_bankList.end() ? -1 : i - m_bankList.begin();
  m_banks->update();
  showPage(Bank);
  m_banks->showRow(std::max(0, m_banks->chosen), false);
}


// the song is loaded again
void Pages::setBank(std::string const & path)
{
  if (m_loading || path == engine.bankPath())
    return;
  load(!path.empty(), [path] { return engine.setBank(path); }, [this] (bool) {
    m_options.bank = engine.bankPath();
    applyOptions();
    m_message = engine.error();
    m_loopA   = -1;
    songChanged();
    auto i = std::find(m_bankList.begin(), m_bankList.end(), engine.bankPath());
    m_banks->chosen = i == m_bankList.end() ? -1 : i - m_bankList.begin();
    m_banks->update();
  });
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// keyboard


bool Pages::key(ft::KeyPress const & k)
{
  if (m_loading)
    return true;
  if (k.alt)
    return false;
  // the arrows, Enter and ESC are for the control with the focus, when TAB has chosen one
  bool const focus = m_app->focus() != nullptr, first = !k.repeated;
  switch (k.key) {
    case Key::F1: case Key::F2: case Key::F3: case Key::F4: case Key::F5:
      showPage((int) k.key - (int) Key::F1);
      return true;
    // foot switches for page turners (Bluetooth keyboards) send Page Up / Page Down
    case Key::Space:
    case Key::PageUp:
      if (first)
        togglePlay();
      return true;
    case Key::PageDown:
      if (first)
        next();
      return true;
    case Key::Backspace:
    case Key::Home:
      stop();
      return true;
    case Key::Left:
    case Key::Right:
      if (focus)
        return false;
      engine.moveBars(k.key == Key::Left ? -1 : 1);
      return true;
    case Key::Up:
    case Key::Down:
      if (focus || m_tab != Songs || m_songs->rows.empty())
        return false;
      {
        int i = fabgl::iclamp(m_songs->selection() + (k.key == Key::Up ? -1 : 1), 0, (int) m_songs->rows.size() - 1);
        m_songs->setSelection(i);
        m_songs->showRow(i);
      }
      return true;
    case Key::Enter:
      if (focus || m_tab != Songs || m_songs->selection() < 0)
        return false;
      if (first && !(m_sources->index() == List && m_editing))
        tapSong(m_songs->selection(), -1);
      return true;
    case Key::Delete:
      if (focus || m_tab != Songs || m_sources->index() != List || !m_editing || m_songs->selection() < 0)
        return false;
      if (first)
        tapSong(m_songs->selection(), 0);
      return true;
    case Key::Escape:
      if (focus)
        return false;
      if (m_tab >= TabsCount)
        showPage(m_tab == Bank ? Setup : Mixer);
      else if (m_tab == Songs && m_sources->index() == Card)
        folderUp();
      else
        return false;
      return true;
    case Key::Character:
      break;
    default:
      return false;
  }
  // 1-9 = mute, with CTRL = solo
  if (k.text[0] >= '1' && k.text[0] <= '9') {
    if (first)
      toggleTrack(k.text[0] - '1', k.ctrl);
    return true;
  }
  if (k.ctrl)
    return false;
  switch (k.text[0]) {
    case '+': case '=': m_tempo->onStep(1);  return true;
    case '-':           m_tempo->onStep(-1); return true;
    case '[':           m_key->onStep(-1);   return true;
    case ']':           m_key->onStep(1);    return true;
    case 'l': case 'L': if (first) loopSection();  return true;
    case 'c': case 'C': if (first) toggleClick();  return true;
    case 'p': case 'P': if (first) engine.panic(); return true;
  }
  return false;
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// timer


void Pages::tick()
{
  if (m_loading) {
    if (m_loaded) {
      m_loading = false;
      m_dialog->close();
      auto done = std::move(m_done);
      done(m_loaded > 0);
    } else
      m_progress->setValue(m_percent);
    return;
  }

  ++m_ticks;
  updatePosition();
  updateTransport();
  updateSteppers();
  if (m_tab == Player)
    m_view->tick();
  else if (m_tab == Mixer)
    for (auto s : m_strips)
      s->tick();
  else if (m_tab == Effects)
    updateEffects();
  else if (m_tab == Live) {
    m_beat->tick();
    m_words->tick();
    m_pads->tick();
  } else if (m_tab == Setup && m_ticks % 25 == 0)
    updateState();
  // a jump to another part may end the repetition
  if (engine.isMIDI() && m_loopWas != engine.loopEnd())
    updateLoop();

  if (m_confirm >= 0 && --m_confirmIn <= 0) {
    m_confirm = -1;
    updateRows();
  }

  // time for the last sounds
  if (engine.state() == fabgl::SongState::Ended) {
    if (++m_endTicks > 45 || (engine.voices() == 0 && m_endTicks > 15)) {
      m_endTicks = 0;
      songEnded();
      return;
    }
  } else
    m_endTicks = 0;

  // writing in the flash stops the cache for a moment: not while playing
  if (m_saveIn > 0 && !engine.isPlaying() && --m_saveIn == 0) {
    m_options.save();
    engine.saveMix();
  }
  if (!engine.isPlaying() && m_ticks % 50 == 0)
    engine.saveMix();
}
