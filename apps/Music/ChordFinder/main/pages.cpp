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
#include <stdlib.h>

#include <algorithm>

#include "pages.h"


using ft::Align;
using ft::Place;
using ft::TextStyle;


// dark blue and orange
static ft::Theme const Theme = { "ChordFinder",
  { { 0x0a0d14, 0x181d29, 0x2a3143, 0xf6f8fc, 0xacb6c8, 0xff981e, 0xffc04d, 0x0a0d14, 0x2a3143, 0xf6f8fc, 0x3edc88, 0xffb84d, 0xff5054 } },
  { { 0x000000, 0x000055, 0x555555, 0xffffff, 0xaaaaaa, 0xffaa00, 0xffaa55, 0x000000, 0x555555, 0xffffff, 0x55ff55, 0xffaa00, 0xff5555 } },
  12, 0, 0, { 0, 0, 0, false, 0 } };


void Pages::setTheme(ft::App & app)
{
  app.setTheme(Theme);
  // the violet of the lowest key and of the count-in
  app.setExtraColors({ 0xaa55ff, 0xaaaaff });
}


void Pages::showSplash(ft::App & app)
{
  auto & page = app.page();
  page.setJustify(ft::Justify::Center);
  page.add<ft::Label>("FabGL ChordFinder", TextStyle::Title, Align::Center);
  page.add<ft::Label>("FabGL2", TextStyle::Body, Align::Center);
  page.add<ft::Label>("\u00a9 2026 Fabrizio Di Vittorio", TextStyle::Small, Align::Center);
}


void Pages::build(ft::App & app, Tab tab)
{
  m_app = &app;
  auto & page = app.page();
  page.clear();
  page.setPadding(0);
  page.setGap(0);
  m_view = &page.add<ft::NavView>();
  buildLive(m_view->addPage(tr(T::TabLive), ft::Icon::Microphone));
  buildRecord(m_view->addPage(tr(T::TabRecord), ft::Icon::Record));
  buildSongs(m_view->addPage(tr(T::TabSongs), ft::Icon::Music));
  buildSettings(m_view->addPage(tr(T::TabOptions), ft::Icon::Sliders));
  buildRecording(page);
  // the first time the page doesn't slide
  m_view->pager().setIndex(tab, false);
  m_view->bar().setIndex(tab, false);
  m_view->setIndex(tab);
}


void Pages::buildLive(ft::Page & page)
{
  page.setPadding(6);
  page.setGap(6);
  m_status  = &page.add<StatusBar>();
  m_card    = &page.add<ChordCard>();
  m_card->setGrow(1);
  m_history = &page.add<History>(m_chords);
  m_notes   = &page.add<NotesView>();
  m_card->set(shown(m_current), false);
}


// tempo, time signature, metronome. Below it, hidden: the last recording
void Pages::buildRecord(ft::Page & page)
{
  page.setPadding(6);
  m_setup = &page.add<ft::Column>();
  m_setup->setGrow(1);
  m_setup->setGap(10);

  auto & top = m_setup->add<ft::Row>();
  top.setGrow(1);
  auto & left = top.add<ft::Column>();
  left.setGrow(1);
  m_tempo = &left.add<TempoView>(options.bpm);
  m_tempo->setGrow(1);
  m_tempo->onChange([this] (int value) { options.bpm = value; changed(); });
  auto & tap = left.add<ft::Button>(tr(T::Tap), ft::ButtonStyle::Tonal);
  tap.setSize(0, 46);
  tap.onClick([this] { tapTempo(); });
  auto & play = top.add<BigButton>(tr(T::Play), ft::Icon::Play);
  play.setGrow(1);
  play.onClick([this] { startRecording(); });

  auto & meter = m_setup->add<ft::Segmented>(std::initializer_list<char const *> { "2/4", "3/4", "4/4", "5/4", "6/8", "7/8", "12/8" });
  meter.setIndex(options.meter, false);
  meter.onChange([this] (int i) { options.meter = i; changed(); });

  auto & row = m_setup->add<ft::Row>();
  row.add<ft::Label>(tr(T::Metronome)).setPlace(Place::Start, Place::Center);
  auto & volume = row.add<ft::Slider>(0, 4, options.volume);
  volume.setGrow(1);
  volume.onChange([this] (int value) {
    options.volume = value;
    changed();
    m_player.click();
  });
  row.add<ft::Label>(tr(T::CountIn)).setPlace(Place::Start, Place::Center);
  auto & countIn = row.add<ft::Switch>(options.countIn);
  countIn.setPlace(Place::Start, Place::Center);
  countIn.onChange([this] (bool on) { options.countIn = on; changed(); });

  buildScore(page, m_recorded);
  showRecord();
}


// the whole screen, while the metronome plays
void Pages::buildRecording(ft::Page & page)
{
  m_recordingPage = &page.add<ft::Column>();
  m_recordingPage->setGrow(1);
  m_recordingPage->setPadding(6);
  m_recordingPage->setGap(6);
  m_recordingPage->setVisible(false);
  m_beats = &m_recordingPage->add<BeatBar>();
  auto & row = m_recordingPage->add<ft::Row>();
  m_recordingCard = &row.add<ChordCard>(true);
  m_recordingCard->setGrow(3);
  auto & stop = row.add<BigButton>(tr(T::Stop), ft::Icon::Stop);
  stop.setGrow(1);
  stop.setRole(ft::Role::Danger);
  stop.onClick([this] { stopRecording(); });
  m_recordingView = &m_recordingPage->add<ScoreView>();
  m_recordingView->setGrow(1);
}


void Pages::buildSongs(ft::Page & page)
{
  page.setPadding(6);
  m_list = &page.add<SongList>(m_songs);
  m_list->setGrow(1);
  m_list->setSelectable(true);
  m_list->onSelect([this] (int i) { openSong(i); });
  buildScore(page, m_opened);
  showSongs();
}


void Pages::buildScore(ft::Page & page, ScorePage & s)
{
  bool const recorded = &s == &m_recorded;
  s.box = &page.add<ft::Column>();
  s.box->setGrow(1);
  s.box->setGap(6);

  auto & top = s.box->add<ft::Row>();
  top.setSize(0, 38);
  if (!recorded)
    top.add<ft::Button>(ft::Icon::Back).onClick([this] {
      m_opened.song.clear();
      showSongs();
    });
  s.title = &top.add<ft::Label>("", TextStyle::Title);
  s.title->setPlace(Place::Start, Place::Center);
  s.details = &top.add<ft::Label>("", TextStyle::Body, Align::Right);
  s.details->setPlace(Place::Fill, Place::Center);
  s.details->setGrow(1);

  s.score = &s.box->add<ScoreView>();
  s.score->setGrow(1);

  auto & row    = s.box->add<ft::Row>();
  auto  command = [&] (T text, ft::ButtonStyle style, std::function<void()> function) -> ft::Button & {
    auto & b = row.add<ft::Button>(tr(text), style);
    b.setGrow(1);
    b.onClick(std::move(function));
    return b;
  };
  if (recorded)
    s.save = &command(T::Save, ft::ButtonStyle::Filled, [this, &s] { saveSong(s); });
  command(T::Export, ft::ButtonStyle::Tonal, [this, &s] { exportSong(s); });
  command(T::Delete, ft::ButtonStyle::Tonal, [this, &s] { deleteSong(s); });
  if (recorded)
    command(T::New, ft::ButtonStyle::Tonal, [this] { newRecording(); });
}


void Pages::buildSettings(ft::Page & page)
{
  page.setPadding(8);
  page.setGap(6);

  auto row = [&] (T text) -> ft::Row & {
    auto & r = page.add<ft::Row>();
    r.add<ft::Label>(tr(text)).setSize(148, 0);
    return r;
  };
  auto choice = [&] (T text, std::initializer_list<char const *> items, int * value, std::function<void()> then = nullptr) {
    auto & c = row(text).add<ft::Segmented>(items);
    c.setGrow(1);
    c.setIndex(*value, false);
    c.onChange([this, value, then] (int i) {
      *value = i;
      changed();
      if (then)
        then();
    });
  };
  auto chords = [this] { updateChords(); };

  // every text changes: the pages are made again, after this callback
  choice(T::Language, { LanguageNames[0], LanguageNames[1], LanguageNames[2], LanguageNames[3] }, &options.language,
         [this] { m_app->after(1, [this] { build(*m_app, Settings); }); });
  choice(T::Source, { tr(T::Instrument), tr(T::WholeSong) }, &options.source);
  choice(T::Notes, { "C D E F G", "DO RE MI FA" }, &options.italian, chords);
  choice(T::Chords, { tr(T::Complete), tr(T::Simplified) }, &options.simplified, chords);

  auto & key = row(T::FollowKey).add<ft::Switch>(options.followKey);
  key.setPlace(Place::Start, Place::Center);
  key.onChange([this] (bool on) { options.followKey = on; changed(); });

  auto & symbols = row(T::Symbols).add<SymbolsChoice>();
  symbols.setGrow(1);
  symbols.setIndex(options.symbols, false);
  symbols.onChange([this] (int i) { options.symbols = i; changed(); updateChords(); });

  auto & sensitivity = row(T::Sensitivity).add<ft::Slider>(0, 4, options.sensitivity);
  sensitivity.setGrow(1);
  sensitivity.onChange([this] (int value) { options.sensitivity = value; changed(); });

  page.add<ft::Label>("ChordFinder \u00b7 \u00a9 2026 Fabrizio Di Vittorio \u00b7 FabGL2 \u00b7 www.fabglib.org", TextStyle::Small, Align::Center);
}


void Pages::changed()
{
  if (onOptions)
    onOptions();
}


// how the chords are written has changed
void Pages::updateChords()
{
  m_card->set(shown(m_current), false);
  m_card->update();
  m_history->update();
  m_status->invalidate();
  m_recorded.score->update();
  m_opened.score->update();
  m_list->update();
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Recording


// mean of the last taps
void Pages::tapTempo()
{
  int64_t now = m_player.now();
  if (!m_taps.empty() && now - m_taps.back() > 2200000)
    m_taps.clear();
  m_taps.push_back(now);
  if (m_taps.size() > 5)
    m_taps.erase(m_taps.begin());
  if (m_taps.size() < 2 || now == m_taps.front())
    return;
  int bpm = std::clamp((int) lround(60e6 * (m_taps.size() - 1) / (now - m_taps.front())), 30, 240);
  if (bpm != options.bpm) {
    options.bpm = bpm;
    m_tempo->setValue(bpm, false);
    changed();
  }
}


void Pages::startRecording()
{
  if (!m_ready) {
    // the metronome works anyway, but there is nothing to write
    m_app->toast(tr(T::NoMicrophone));
    return;
  }
  auto & song = m_recorded.song;
  song.clear();
  song.bpm    = options.bpm;
  song.meter  = options.meter;
  m_countIn   = options.countIn ? song.beatsPerBar() : 0;
  m_lastBeat  = -1000;
  m_recording = true;
  m_recordingCard->set(fabgl::Chord(), false);
  m_beats->set(-1, 0);
  m_recordingView->setSong(&song, true);
  m_view->setVisible(false);
  m_recordingPage->setVisible(true);
  m_player.startMetronome(options.bpm, Meters[options.meter]);
}


void Pages::stopRecording()
{
  if (!m_recording)
    return;
  m_player.stopMetronome();
  m_recording = false;
  auto & song = m_recorded.song;
  song.close(m_lastBeat);
  m_recordingView->setSong(nullptr);
  m_recordingPage->setVisible(false);
  m_view->setVisible(true);
  if (song.chords.empty()) {
    song.clear();
    m_app->toast(tr(T::NoChords));
  }
  showRecord();
}


void Pages::recordingTick(Heard const & h, bool begins)
{
  if (m_player.beats() == 0)
    return;
  auto &  song    = m_recorded.song;
  double  beatLen = 60e6 / song.bpm;
  int64_t start   = m_player.startTime();
  int     beats   = song.beatsPerBar();
  int     beat    = (int) floor((m_player.now() - start) / beatLen) - m_countIn;
  if (beat < -m_countIn)
    return;
  if (beat != m_lastBeat) {
    m_lastBeat = beat;
    m_beats->set((beat + m_countIn) % beats, beat < 0 ? 0 : beat / beats + 1);
    if (beat >= 0)
      m_recordingView->setBeat(beat);
  }
  if (begins) {
    // written on the nearest beat. A chord recognized better a moment later has the same attack: it replaces itself
    double pos = (h.chordTime - start) / beatLen - m_countIn;
    if (pos > -0.5) {
      int b = std::max(0, (int) lround(pos));
      song.add(b, h.chord);
      m_recordingView->update(b);
    }
  }
  m_recordingCard->set(shown(m_current), h.chord.valid());
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Songs


void Pages::loadSongs()
{
  m_songs.clear();
  for (int number : m_storage.songs()) {
    Song song;
    if (m_storage.load(number, song))
      m_songs.emplace_back(song);
  }
}


void Pages::showRecord()
{
  bool any = m_recorded.song.bars > 0;
  m_setup->setVisible(!any);
  m_recorded.box->setVisible(any);
  showScore(m_recorded);
}


void Pages::showSongs()
{
  bool any = m_opened.song.bars > 0;
  m_list->setVisible(!any);
  m_opened.box->setVisible(any);
  if (!any)
    m_list->setSelection(-1);
  showScore(m_opened);
}


void Pages::showScore(ScorePage & s)
{
  s.score->setSong(s.song.bars > 0 ? &s.song : nullptr);
  updateTitle(s);
}


static std::string titleOf(Song const & song)
{
  std::string title = tr(T::SongName);
  if (song.number)
    title += " " + std::to_string(song.number);
  return title;
}


void Pages::updateTitle(ScorePage & s)
{
  s.title->setText(titleOf(s.song).c_str());
  s.details->setText(songDetails(s.song.meter, s.song.bpm, s.song.bars).c_str());
  if (s.save) {
    s.save->setText(tr(s.song.number ? T::Saved : T::Save));
    s.save->setEnabled(!s.song.number);
  }
}


void Pages::openSong(int index)
{
  if (m_storage.load(m_songs[index].number, m_opened.song))
    showSongs();
  else {
    m_opened.song.clear();
    m_list->setSelection(-1);
  }
}


bool Pages::saveSong(ScorePage & s)
{
  if (s.song.number)
    return true;
  if (!m_storage.save(s.song)) {
    m_app->toast(tr(T::SaveError));
    return false;
  }
  m_songs.insert(m_songs.begin(), SongInfo(s.song));
  m_list->update();
  updateTitle(s);
  return true;
}


void Pages::exportSong(ScorePage & s)
{
  // the files have the number of the song
  if (!saveSong(s))
    return;
  m_app->toast(tr(T::Exporting), 60000);
  // the card may need more than a second: the message is shown before
  m_app->after(300, [this, song = shown(s.song)] {
    auto result = m_storage.exportSong(song, titleOf(song).c_str(), options.italian, m_player.cardFree());
    m_app->toast(tr(result == ExportResult::Done ? T::Exported : result == ExportResult::NoCard ? T::NoSDCard : T::ExportError));
  });
}


void Pages::deleteSong(ScorePage & s)
{
  auto & dialog = m_app->show<ft::Dialog>(tr(T::DeleteSong), s.song.number ? "" : tr(T::LoseSong));
  dialog.addButton(tr(T::Cancel), nullptr, ft::ButtonStyle::Tonal);
  dialog.addButton(tr(T::Delete), [this, &s] { removeSong(s); }).setRole(ft::Role::Danger);
}


void Pages::removeSong(ScorePage & s)
{
  int number = s.song.number;
  if (number) {
    m_storage.remove(number);
    m_songs.erase(std::remove_if(m_songs.begin(), m_songs.end(), [=] (SongInfo const & i) { return i.number == number; }), m_songs.end());
    m_list->update();
  }
  // the same song may be open in both the pages
  for (auto p : { &m_recorded, &m_opened })
    if (p == &s || (number && p->song.number == number))
      p->song.clear();
  showRecord();
  showSongs();
}


void Pages::newRecording()
{
  if (!m_recorded.song.number) {
    // it would be lost
    deleteSong(m_recorded);
    return;
  }
  m_recorded.song.clear();
  showRecord();
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////


bool Pages::update(Heard const & h, bool ready)
{
  m_ready = ready;
  // the time of the same attack moves by some microseconds
  bool sameAttack = llabs(h.chordTime - m_currentTime) < 60000;
  bool different  = h.chord != m_current;
  bool begins     = h.chord.valid() && (different || !sameAttack);
  if (begins) {
    m_current     = h.chord;
    m_currentTime = h.chordTime;
    if (different) {
      // the same attack, recognized better
      if (sameAttack && !m_chords.empty())
        m_chords.pop_back();
      m_chords.push_back(h.chord);
      if (m_chords.size() > 12)
        m_chords.erase(m_chords.begin());
      m_history->update();
    }
  }
  m_card->set(shown(m_current), h.chord.valid());
  m_notes->set(h.notes, h.chord.valid() ? h.chord.bass : -1);
  if (++m_statusCount >= 3) {
    m_statusCount = 0;
    m_status->update(ready, h.level, h.active, h.tuning);
  }
  if (m_recording)
    recordingTick(h, begins);
  return begins && different;
}
