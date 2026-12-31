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


/*
 * SongPlayer: MIDI file and MOD player, with a mixer and a page for the live performances.
 *
 * VGA boards with PSRAM (keyboard and mouse), ESP32-S3 boards with a touch screen, FabGL Emulator.
 *
 *   engine.h     loaded song, synthesizer, sound task
 *   songs.h      songs and sounds included in the firmware
 *   surface.h    antialiased drawing
 *   widgets.h    generic controls
 *   views.h      controls of this application
 */


#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <algorithm>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "fabgl.h"
#include "fabui.h"

#include "engine.h"
#include "songs.h"
#include "views.h"

using fabgl::uiEvent;
using fabgl::uiPageSet;
using fabgl::VirtualKey;


static char const * TAG = "SongPlayer";

static char const * SDPath      = "/SD";
static char const * SetListFile = "/SD/SongPlayer/setlist.txt";
static char const * Credits     = "SongPlayer · © 2026 Fabrizio Di Vittorio · FabGL2 · www.fabglib.org";


fabgl::PS2Controller        PS2Controller;
fabgl::Display16Controller  DisplayController;


////////////////////////////////////////////////////////////////////////////////////////////////////
// Options


struct Options {
  int         atEnd     = (int) AtEnd::Next;
  int         countIn   = 0;
  int         metronome = 0;
  int         reverb    = 100;
  int         chorus    = 100;
  int         master    = 75;
  std::string bank;
  std::string song;

  void load()
  {
    fabgl::Preferences p;
    p.begin("songplayer", true);
    atEnd     = iclamp(p.getInt("atend", atEnd), 0, 3);
    countIn   = iclamp(p.getInt("countin", countIn), 0, 2);
    metronome = p.getInt("click", metronome) != 0;
    reverb    = iclamp(p.getInt("reverb", reverb), 0, 200);
    chorus    = iclamp(p.getInt("chorus", chorus), 0, 200);
    master    = iclamp(p.getInt("master", master), 10, 100);
    char txt[256] = "";
    if (p.getString("bank", txt, sizeof(txt)))
      bank = txt;
    txt[0] = 0;
    if (p.getString("song", txt, sizeof(txt)))
      song = txt;
  }

  void save()
  {
    fabgl::Preferences p;
    p.begin("songplayer");
    p.putInt("atend",   atEnd);
    p.putInt("countin", countIn);
    p.putInt("click",   metronome);
    p.putInt("reverb",  reverb);
    p.putInt("chorus",  chorus);
    p.putInt("master",  master);
    p.putString("bank", bank.c_str());
    p.putString("song", song.c_str());
  }
};

static Options options;


////////////////////////////////////////////////////////////////////////////////////////////////////
// SD card


static bool mountSD()
{
  return fabgl::FileBrowser::mountedSDCard() || fabgl::FileBrowser::mountSDCard(false, SDPath, 6);
}


struct DirEntry {
  std::string name;
  bool        folder;
};


// folders and files with one of the extensions, sorted
static std::vector<DirEntry> readFolder(std::string const & path, char const * extensions, bool folders)
{
  std::vector<DirEntry> r;
  auto dir = opendir(path.c_str());
  if (!dir)
    return r;
  while (auto e = readdir(dir)) {
    if (e->d_name[0] == '.' || r.size() >= 1000)
      continue;
    bool folder = e->d_type == DT_DIR;
    if (folder ? folders && strcasecmp(e->d_name, "System Volume Information") != 0 : fabgl::FileBrowser::hasExtension(e->d_name, extensions))
      r.push_back({ e->d_name, folder });
  }
  closedir(dir);
  std::sort(r.begin(), r.end(), [](DirEntry const & a, DirEntry const & b) {
    return a.folder != b.folder ? a.folder : strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
  });
  return r;
}


static char const * SongExtensions = "mid;midi;kar;rmi;mod";


////////////////////////////////////////////////////////////////////////////////////////////////////
// Set list: a text file with a path for each line (it can be written on a computer), or the NVS without SD card


class SetList {

public:

  std::vector<std::string> songs;

  void load()
  {
    songs.clear();
    if (auto f = fabgl::FileBrowser::mountedSDCard() ? fopen(SetListFile, "r") : nullptr) {
      char line[300];
      while (fgets(line, sizeof(line), f))
        add(line);
      fclose(f);
      return;
    }
    fabgl::Preferences p;
    p.begin("songplayer", true);
    std::vector<char> txt(3000, 0);
    if (p.getString("setlist", txt.data(), txt.size()))
      for (auto s = strtok(txt.data(), "\n"); s; s = strtok(nullptr, "\n"))
        add(s);
  }

  bool save()
  {
    std::string all;
    for (auto & s : songs)
      all += s + "\n";
    if (fabgl::FileBrowser::mountedSDCard()) {
      mkdir("/SD/SongPlayer", 0777);
      auto f = fopen(SetListFile, "w");
      if (!f)
        return false;
      bool ok = fwrite(all.data(), 1, all.size(), f) == all.size();
      return fclose(f) == 0 && ok;
    }
    fabgl::Preferences p;
    p.begin("songplayer");
    return all.size() < 3000 && p.putString("setlist", all.c_str());
  }

  int find(std::string const & path) const
  {
    auto i = std::find(songs.begin(), songs.end(), path);
    return i == songs.end() ? -1 : i - songs.begin();
  }

private:

  void add(char const * line)
  {
    std::string s = line;
    while (!s.empty() && (uint8_t) s.back() <= ' ')
      s.pop_back();
    if (s.empty() || s[0] == '#')
      return;
    if (s[0] != '/' && s[0] != '@')
      s = std::string(SDPath) + "/" + s;        // relative to the root of the card
    songs.push_back(s);
  }
};

static SetList setList;


////////////////////////////////////////////////////////////////////////////////////////////////////
// Main frame


enum Page { PageSongs, PagePlayer, PageMixer, PageLive, PageSettings, PageInstrument, PageBank, PageSamples, PageEffects };

enum Source { SourceIncluded, SourceSD, SourceSetList };

struct SongRow {
  std::string path;
  std::string title;
  bool        folder;
};


class MainFrame : public fabgl::uiFrame {

public:

  MainFrame(fabgl::uiWindow * parent, fabgl::Size const & size)
    : uiFrame(parent, "", fabgl::Point(0, 0), size, false),
      m_pages(this)
  {
    frameProps().resizeable = false;
    frameProps().moveable   = false;
    windowStyle().borderSize     = 0;
    frameStyle().backgroundColor = Surface::canvasColor(Background);

    W     = size.width;
    H     = size.height;
    big   = H >= 400;
    m     = big ? 10 : 5;
    rail  = big ? 74 : 50;
    headH = big ? 50 : 34;
    barH  = big ? 66 : 50;
    rowH  = big ? 48 : 38;
    X     = rail + m;
    PW    = W - X - m;
    Y     = headH + 2;
    PH    = H - headH - barH - 4;

    m_header = new Header(this, rail, 0, W - rail, headH);
    createSongs();
    createPlayer();
    createMixer();
    createLive();
    createSettings();
    createInstrument();
    createBank();
    createSamples();
    createEffects();
    createTransport();

    m_rail = new Rail(this, 0, 0, rail, H);
    m_rail->onSelect = [this](int page) { showPage(page); };

    engine.onProgress = [this](int percent) { showProgress(percent); };

    onKeyDown = [this](fabgl::uiKeyEventInfo const & key) { keyDown(key); };
    onTimer   = [this](fabgl::uiTimerHandle) { tick(); };

    setSource(SourceIncluded);
    if (!options.song.empty())
      openFirst(options.song);
    if (!engine.loaded())
      openFirst(songPath(IncludedSongs[0]));
    showPage(PageSongs);
  }

  void processEvent(uiEvent * event) override
  {
    if (event->id == fabgl::UIEVT_PAINT && Widget::frozen)
      return;
    uiFrame::processEvent(event);
    if (event->id == fabgl::UIEVT_USER) {
      if (event->params.user.code == 0)
        postUser(1);
      else {
        Widget::frozen = false;
        repaint();
      }
    }
  }

  // uiPageSet repaints for every control shown or hidden: here the page is painted once, after those events.
  // Two steps: showing and hiding are events (before the first step) that ask for paint events (before the second one)
  void showPage(int page)
  {
    Widget::frozen = true;
    m_pages.showPage(page);
    m_page = page;
    m_rail->select(page == PageInstrument || page == PageSamples || page == PageEffects ? PageMixer : (page == PageBank ? PageSettings : page));
    if (page == PageMixer)
      updateStrips();
    postUser(0);
  }

private:

  void postUser(int code)
  {
    uiEvent evt(this, fabgl::UIEVT_USER);
    evt.params.user.code = code;
    app()->postEvent(&evt);
  }

  //// transport ////

  void createTransport()
  {
    int y = H - barH + (big ? 4 : 3), h = barH - (big ? 10 : 7);
    int w = big ? 58 : 42, g = big ? 6 : 4, x = X;
    auto add = [&](Icon icon, int width) {
      auto b = new Button(this, x, y, width, h, icon);
      x += width + g;
      return b;
    };
    add(Icon::Previous, w)->onTap = [this] { previous(); };
    m_play = add(Icon::Play, w * 3 / 2);
    m_play->onDown = true;
    m_play->onTap  = [this] { togglePlay(); };
    auto stop = add(Icon::Stop, w);
    stop->onDown = true;
    stop->onTap  = [this] { engine.stop(); };
    add(Icon::Next, w)->onTap = [this] { next(); };
    m_timeline = new Timeline(this, x + g, y, W - m - x - g, h);
  }

  void togglePlay()
  {
    if (engine.isPlaying())
      engine.pause();
    else
      engine.play();
    updateTransport();
  }

  void updateTransport()
  {
    bool on = engine.isPlaying();
    m_play->set("", on ? Icon::Pause : Icon::Play, on ? Green : Accent, Background);
  }

  // the first touch goes back to the start of the song, the second one to the previous song
  void previous()
  {
    if (engine.position() > 2 || m_index <= 0) {
      bool playing = engine.isPlaying();
      engine.stop();
      if (playing)
        engine.play();
    } else
      move(-1);
  }

  void next() { move(1); }

  void move(int d)
  {
    int i = m_index + d;
    if (i >= 0 && i < (int) m_queue.size())
      openSong(m_queue[i], engine.isPlaying(), i);
  }

  //// song ////

  // index = position in m_queue
  void openSong(std::string const & path, bool play, int index = -1)
  {
    bool ok = engine.load(path);
    if (index < 0) {
      auto i = std::find(m_queue.begin(), m_queue.end(), path);
      index  = i == m_queue.end() ? -1 : i - m_queue.begin();
    }
    m_index = index;
    m_message = ok ? engine.error() : std::string(engine.error()) + ": " + songTitle(path);
    m_loopA = -1;
    m_first = 0;
    if (ok) {
      engine.setRepeat((AtEnd) options.atEnd == AtEnd::Repeat);
      options.song = path;
      m_saveIn = 50;
      if (play)
        engine.play();
    }
    songChanged();
  }

  // at the start: the other songs are the included ones, or the ones of the same folder
  void openFirst(std::string const & path)
  {
    m_queue.clear();
    if (includedSong(path))
      for (int i = 0; i < IncludedSongsCount; ++i)
        m_queue.push_back(songPath(IncludedSongs[i]));
    else if (fabgl::FileBrowser::mountedSDCard()) {
      m_folder = path.substr(0, path.rfind('/'));
      for (auto & e : readFolder(m_folder, SongExtensions, false))
        m_queue.push_back(m_folder + "/" + e.name);
    }
    openSong(path, false);
  }

  void songChanged()
  {
    // the tracks and the samples are other ones
    if (m_page == PageInstrument || m_page == PageSamples || m_page == PageEffects)
      showPage(PageMixer);
    m_view->songChanged();
    m_header->setMessage(m_message);
    m_header->setPlace(m_index, m_queue.size());
    m_header->refresh();
    m_timeline->refresh();
    updateStrips();
    updateTransport();
    updateLoop();
    updateClick();
    m_tempo->refresh();
    m_transpose->refresh();
    int n = m_index + 1;
    m_words->setNext(m_index >= 0 && n < (int) m_queue.size() ? songTitle(m_queue[n]) : "");
    m_words->refresh();
    m_beat->refresh();
    m_pads->songChanged();
    m_songs->refresh();
  }

  void songEnded()
  {
    int  i    = m_index + 1;
    bool more = m_index >= 0 && i < (int) m_queue.size();
    switch ((AtEnd) options.atEnd) {
      case AtEnd::Repeat:
        engine.play();
        break;
      case AtEnd::Next:
        if (more)
          openSong(m_queue[i], true, i);
        else
          engine.stop();
        break;
      case AtEnd::Cue:
        if (more)
          openSong(m_queue[i], false, i);
        else
          engine.stop();
        break;
      default:
        engine.stop();
        break;
    }
  }

  void showProgress(int percent)
  {
    if (percent == m_percent)
      return;
    m_percent = percent;
    int  w = 300, h = 70;
    auto canvas = app()->canvas();
    canvas->setOrigin((W - w) / 2, (H - h) / 2);
    canvas->setClippingRect(fabgl::Rect(0, 0, w - 1, h - 1));
    Surface s(0, 0, w, h);
    s.fill(Line);
    s.rect(2, 2, w - 4, h - 4, Card);
    s.textInRect(0, 6, w, 30, "Loading the sounds", UI18, Text, Card);
    s.rect(20, 44, w - 40, 10, Raised);
    s.rect(20, 44, (w - 40) * percent / 100, 10, Accent);
    s.show(canvas);
    if (percent >= 100)
      repaint();
  }

  //// page: songs ////

  void createSongs()
  {
    m_pages.beginPage();
    int editW = big ? 100 : 72;
    m_source = new Segments(this, X, Y, PW - editW - m, rowH, { "Included", "SD card", "Set list" });
    m_source->onChange = [this](int v) { setSource(v); };
    m_edit = new Button(this, W - m - editW, Y, editW, rowH, Icon::None, "Edit");
    m_edit->onTap = [this] {
      if (m_source->value() == SourceSetList) {
        m_editing = !m_editing;
        updateEdit();
        m_songs->refresh();
      } else if (m_source->value() == SourceSD)
        folderUp();
    };
    int y = Y + rowH + m;
    m_songs = new ListView(this, X, y, PW, Y + PH - y, big ? 52 : 42);
    m_songs->count    = [this] { return (int) m_rows.size(); };
    m_songs->paintRow = [this](Surface & s, int i, int x, int y, int w, int h) { paintSongRow(s, i, x, y, w, h); };
    m_songs->onTap    = [this](int i, int x) { tapSong(i, x); };
    m_pages.endPage();
  }

  void updateEdit()
  {
    switch (m_source->value()) {
      case SourceSetList:
        m_edit->set(m_editing ? "Done" : "Edit", Icon::None, m_editing ? Accent : Raised, m_editing ? Background : Text);
        break;
      case SourceSD:
        m_edit->set(m_folder.size() > strlen(SDPath) ? "Up" : "", Icon::Up, Raised, m_folder.size() > strlen(SDPath) ? Text : Line);
        break;
      default:
        m_edit->set("", Icon::None, Background, Background);
        break;
    }
  }

  void setSource(int source)
  {
    m_source->setValue(source);
    m_editing = false;
    m_confirm = -1;
    if (source == SourceSD && !mountSD())
      m_rows.clear();
    else
      fillRows();
    m_songs->emptyText = source == SourceSetList ? "Add songs with the \"+\" of the other lists" :
                         (fabgl::FileBrowser::mountedSDCard() ? "No songs in this folder (.mid, .kar, .mod)" : "SD card not found");
    m_songs->scrollTop();
    updateEdit();
    showCurrentRow();
  }

  void fillRows()
  {
    m_rows.clear();
    switch (m_source->value()) {
      case SourceIncluded:
        for (int i = 0; i < IncludedSongsCount; ++i)
          m_rows.push_back({ songPath(IncludedSongs[i]), IncludedSongs[i].title, false });
        break;
      case SourceSD:
        for (auto & e : readFolder(m_folder, SongExtensions, true))
          m_rows.push_back({ m_folder + "/" + e.name, e.folder ? cleanText(e.name.c_str()) : songTitle(e.name), e.folder });
        break;
      case SourceSetList:
        for (auto & s : setList.songs)
          m_rows.push_back({ s, songTitle(s), false });
        break;
    }
    m_songs->changed();
  }

  void folderUp()
  {
    if (m_folder.size() <= strlen(SDPath))
      return;
    auto name = m_folder;
    m_folder.resize(m_folder.rfind('/'));
    setSource(SourceSD);
    for (int i = 0; i < (int) m_rows.size(); ++i)
      if (m_rows[i].path == name)
        m_songs->selected = i;
    m_songs->showRow(m_songs->selected);
  }

  void showCurrentRow()
  {
    m_songs->selected = -1;
    if (m_source->value() == SourceSetList && m_queue == setList.songs)
      m_songs->selected = m_index;
    else
      for (int i = 0; i < (int) m_rows.size(); ++i)
        if (m_rows[i].path == engine.path())
          m_songs->selected = i;
    m_songs->showRow(m_songs->selected);
  }

  int zoneW() const { return big ? 52 : 42; }        // buttons at the right of a row

  void paintSongRow(Surface & s, int i, int x, int y, int w, int h)
  {
    auto & row  = m_rows[i];
    bool list   = m_source->value() == SourceSetList;
    bool now    = !row.folder && row.path == engine.path() && (!list || m_queue != setList.songs || i == m_index);
    bool sel    = i == m_songs->selected;
    Ink  back   = now ? AccentDark : (sel ? Raised : Card);
    s.roundRect(x, y, w, h, 8, back, Background);
    int z = zoneW(), right = w;
    if (list && m_editing) {
      drawIcon(s, Icon::Up,    x + w - z * 5 / 2, y + h / 2, 18, i > 0 ? Text : Line, back);
      drawIcon(s, Icon::Down,  x + w - z * 3 / 2, y + h / 2, 18, i + 1 < (int) m_rows.size() ? Text : Line, back);
      drawIcon(s, Icon::Cross, x + w - z / 2,     y + h / 2, 18, Red, back);
      right -= 3 * z;
    } else if (!list && !row.folder) {
      bool in = setList.find(row.path) >= 0;
      drawIcon(s, in ? Icon::Check : Icon::Plus, x + w - z / 2, y + h / 2, 18, in ? Green : Soft, back);
      right -= z;
    }
    int tx = x + (big ? 14 : 10);
    if (list) {
      char n[16];
      snprintf(n, sizeof(n), "%d", i + 1);
      s.text(tx + 12, middle(y, h, fontAt(UI18)), n, fontAt(UI18), now ? Accent : Dim, back, Align::Center);
      tx += 34;
    } else {
      drawIcon(s, row.folder ? Icon::List : (now ? Icon::Play : Icon::Roll), tx + 9, y + h / 2, 18, row.folder ? Blue : (now ? Accent : Dim), back);
      tx += 32;
    }
    auto inc  = includedSong(row.path);
    auto kind = row.folder ? "" : (isModule(row.path) ? "MOD" : "MIDI");
    int  kw   = Surface::textWidth(kind, fontAt(UI15)) + 12;
    s.text(right - 8, middle(y, h, fontAt(UI15)), kind, fontAt(UI15), Dim, back, Align::Right);
    if (i == m_confirm) {
      s.text(tx, middle(y, h, fontAt(UI18)), "Touch again to change song", fontAt(UI18), Yellow, back);
      return;
    }
    auto title = fitText(row.title, right - kw - tx, fontAt(big ? UI22 : UI18));
    if (inc) {
      s.text(tx, y + h * 46 / 100, title.c_str(), fontAt(UI18), Text, back);
      s.text(tx, y + h * 86 / 100, inc->author, fontAt(UI15), Soft, back);
    } else
      s.text(tx, middle(y, h, fontAt(big ? UI22 : UI18)), title.c_str(), fontAt(big ? UI22 : UI18), Text, back);
  }

  void tapSong(int i, int x)
  {
    auto row  = m_rows[i];
    bool list = m_source->value() == SourceSetList;
    int  zone = (m_songs->rowWidth() - x) / zoneW();      // from the right
    m_songs->selected = i;
    if (row.folder) {
      m_folder = row.path;
      setSource(SourceSD);
      return;
    }
    if (!list && zone == 0) {
      int k = setList.find(row.path);
      if (k >= 0)
        setList.songs.erase(setList.songs.begin() + k);
      else
        setList.songs.push_back(row.path);
      setListChanged();
      return;
    }
    if (list && m_editing) {
      auto & l = setList.songs;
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
      m_confirmIn = 75;
      m_songs->refresh();
      return;
    }
    m_confirm = -1;
    m_queue.clear();
    int index = 0;
    for (int k = 0; k < (int) m_rows.size(); ++k)
      if (!m_rows[k].folder) {
        if (k == i)
          index = m_queue.size();
        m_queue.push_back(m_rows[k].path);
      }
    openSong(row.path, !list, index);
    if (list)
      showPage(PageLive);
  }

  void setListChanged()
  {
    if (!setList.save())
      m_header->setMessage("The set list can't be saved");
    // the songs of the list being played follow its changes
    if (m_queueIsList()) {
      m_queue = setList.songs;
      m_index = setList.find(engine.path());
    }
    if (m_source->value() == SourceSetList)
      fillRows();
    m_songs->refresh();
    songChanged();
  }

  bool m_queueIsList() const
  {
    // same songs, apart from the last change
    int common = 0;
    for (auto & s : m_queue)
      common += setList.find(s) >= 0;
    return !m_queue.empty() && !includedQueue() && common + 1 >= (int) m_queue.size();
  }

  bool includedQueue() const
  {
    return (int) m_queue.size() == IncludedSongsCount && m_queue[0] == songPath(IncludedSongs[0]);
  }

  //// page: player ////

  void createPlayer()
  {
    m_pages.beginPage();
    m_view = new SongView(this, X, Y, PW, PH - rowH - m);
    int y = Y + PH - rowH, g = big ? 8 : 4;
    int w = (PW - 3 * g) / 4;
    m_tempo = new Stepper(this, X, y, w, rowH, "Tempo");
    m_tempo->text = [] {
      char t[24];
      snprintf(t, sizeof(t), "%.0f", engine.tempo());
      return std::string(t);
    };
    m_tempo->onStep  = [](int d) { engine.setSpeedPercent(engine.speedPercent() + d); };
    m_tempo->onReset = [] { engine.setSpeedPercent(100); };
    m_transpose = new Stepper(this, X + w + g, y, w, rowH, "Key");
    m_transpose->text = [] {
      char t[16];
      snprintf(t, sizeof(t), engine.transpose() ? "%+d" : "0", engine.transpose());
      return std::string(t);
    };
    m_transpose->repeat  = false;
    m_transpose->onStep  = [](int d) { engine.setTranspose(engine.transpose() + d); };
    m_transpose->onReset = [] { engine.setTranspose(0); };
    m_loop = new Button(this, X + 2 * (w + g), y, w, rowH, Icon::None, "Loop A-B");
    m_loop->onDown = true;
    m_loop->onTap  = [this] { stepLoop(); };
    m_click[0] = new Button(this, X + 3 * (w + g), y, w, rowH, Icon::None, "Click");
    m_click[0]->onTap = [this] { toggleClick(); };
    m_pages.endPage();
  }

  // first touch: start of the part (this bar), second: end, third: no repetition
  void stepLoop()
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
      int a = imin(m_loopA, bar), b = imax(m_loopA, bar);
      m_loopA = -1;
      engine.setLoop(engine.file().barTick(a), engine.file().barTick(b + 1));
    }
    updateLoop();
  }

  void loopSection()
  {
    if (!engine.isMIDI())
      return;
    int  i = engine.currentSection();
    auto & l = engine.sections();
    if (engine.loopEnd() || i < 0)
      engine.setLoop(0, 0);
    else
      engine.setLoop(l[i].tick, i + 1 < (int) l.size() ? l[i + 1].tick : engine.file().lastTick());
    m_loopA = -1;
    updateLoop();
  }

  void updateLoop()
  {
    char t[40] = "Loop A-B";
    bool on = engine.loopEnd() != 0;
    if (on) {
      int a, b, beat;
      engine.file().barAt(engine.loopStart(), &a, &beat);
      engine.file().barAt(engine.loopEnd() - 1, &b, &beat);
      snprintf(t, sizeof(t), "Loop %d-%d", a + 1, b + 1);
    } else if (m_loopA >= 0)
      snprintf(t, sizeof(t), "A %d - B?", m_loopA + 1);
    bool midi = engine.isMIDI();
    m_loop->set(t, Icon::None, on ? Accent : (m_loopA >= 0 ? AccentDark : Raised), on ? Background : (midi ? Text : Dim));
    m_loopPart->set("Loop part", Icon::None, on ? Accent : Raised, on ? Background : (midi ? Text : Dim));
    m_view->refresh();
    m_timeline->refresh();
  }

  void updateClick()
  {
    // a module has no bars: no metronome
    bool on = options.metronome && !engine.isMOD();
    for (auto b : m_click)
      b->set("Click", Icon::None, on ? Accent : Raised, on ? Background : (engine.isMOD() ? Dim : Text));
  }

  void toggleClick()
  {
    options.metronome = !options.metronome;
    applyOptions();
  }

  //// page: mixer ////

  static constexpr int MAX_STRIPS = 9;

  void createMixer()
  {
    m_pages.beginPage();
    int g = big ? 6 : 4;
    m_shown = big ? (PW >= 660 ? 8 : 7) : 5;
    int w  = (PW + g) / (m_shown + 1) - g;
    int h  = PH - rowH - m;
    for (int i = 0; i <= m_shown; ++i) {
      m_strips[i] = new StripView(this, X + i * (w + g), Y, w, h, big);
      m_strips[i]->onInstrument = [this](int track) { chooseInstrument(track); };
      m_strips[i]->onEffects    = [this](int track) { showEffects(track); };
      m_strips[i]->onMaster     = [this] {
        options.master = engine.masterFader();
        m_saveIn       = 50;
      };
      m_strips[i]->onChange     = [this] { updateClear(); };
    }
    m_strips[m_shown]->setTrack(StripView::Master);
    int y = Y + PH - rowH, gg = big ? 8 : 4, bw = (PW - 3 * gg) / 4;
    m_bank[0] = new Button(this, X, y, bw, rowH, Icon::Previous);
    m_bank[1] = new Button(this, X + bw + gg, y, bw, rowH, Icon::Next);
    m_bank[0]->onTap = [this] { moveStrips(-m_shown); };
    m_bank[1]->onTap = [this] { moveStrips(m_shown); };
    m_clear = new Button(this, X + 2 * (bw + gg), y, bw, rowH, Icon::None, "All on");
    m_clear->onTap = [this] {
      if (engine.loaded())
        engine.clearMuteAndSolo();
      updateStrips();
    };
    m_reset = new Button(this, X + 3 * (bw + gg), y, bw, rowH, Icon::None, "Reset mix");
    m_reset->onTap = [this] {
      if (!m_resetIn) {
        m_resetIn = 75;
        m_reset->set("Sure?", Icon::None, Red, Background);
        return;
      }
      m_resetIn = 1;
      if (engine.loaded())
        engine.resetMix();
      m_tempo->refresh();
      m_transpose->refresh();
      updateStrips();
    };
    m_pages.endPage();
  }

  void moveStrips(int d)
  {
    int n = engine.tracks().size();
    if (m_first + d >= 0 && m_first + d < n) {
      m_first += d;
      updateStrips();
    }
  }

  void updateStrips()
  {
    int n = engine.tracks().size();
    for (int i = 0; i < m_shown; ++i)
      m_strips[i]->setTrack(m_first + i < n ? m_first + i : StripView::Empty);
    m_strips[m_shown]->refresh();
    char t[24];
    int  last = imin(m_first + m_shown, n);
    snprintf(t, sizeof(t), "%d-%d", imax(1, m_first - m_shown + 1), m_first);
    m_bank[0]->set(m_first > 0 ? t : "", Icon::Previous, m_first > 0 ? Raised : Card, m_first > 0 ? Text : Line);
    snprintf(t, sizeof(t), "%d-%d", last + 1, imin(last + m_shown, n));
    m_bank[1]->set(last < n ? t : "", Icon::Next, last < n ? Raised : Card, last < n ? Text : Line);
    updateClear();
  }

  void updateClear()
  {
    bool any = engine.loaded() && engine.anyMuteOrSolo();
    m_clear->set("All on", Icon::None, any ? Yellow : Raised, any ? Background : Line);
  }

  //// page: instrument ////

  void createInstrument()
  {
    m_pages.beginPage();
    int bw = big ? 110 : 80;
    auto back = new Button(this, X, Y, bw, rowH, Icon::Check, "OK");
    back->onTap = [this] { showPage(PageMixer); };
    m_instrument = new TextLine(this, X + bw + m, Y, PW - 2 * (bw + m), rowH);
    m_original = new Button(this, W - m - bw, Y, bw, rowH, Icon::None, "Original");
    m_original->onTap = [this] { setInstrument(-1); };
    int y = Y + rowH + m, w = PW * 42 / 100, h = Y + PH - y, r = big ? 46 : 38;
    m_families = new ListView(this, X, y, w, h, r);
    m_programs = new ListView(this, X + w + m, y, PW - w - m, h, r);
    m_families->count    = [this] { return engine.loaded() && engine.isDrums(m_track) ? 1 : 16; };
    m_families->paintRow = [this](Surface & s, int i, int x, int y, int w, int h) {
      static char const * const Families[16] = {
        "Piano", "Chromatic percussion", "Organ", "Guitar", "Bass", "Strings", "Ensemble", "Brass",
        "Reed", "Pipe", "Synth lead", "Synth pad", "Synth effects", "Ethnic", "Percussive", "Sound effects" };
      bool drums = engine.isDrums(m_track);
      paintChoice(s, x, y, w, h, drums ? "Drum kits" : Families[i], drums || i == m_family, false);
    };
    m_families->onTap = [this](int i, int) {
      m_family = i;
      fillPrograms();
      m_families->refresh();
    };
    m_programs->count    = [this] { return (int) m_programList.size(); };
    m_programs->paintRow = [this](Surface & s, int i, int x, int y, int w, int h) {
      int p = m_programList[i];
      paintChoice(s, x, y, w, h, engine.programName(engine.isDrums(m_track), p), engine.currentProgram(m_track) == p, true);
    };
    m_programs->onTap = [this](int i, int) { setInstrument(m_programList[i]); };
    m_pages.endPage();
  }

  static void paintChoice(Surface & s, int x, int y, int w, int h, std::string const & text, bool on, bool strong)
  {
    Ink back = on ? (strong ? Accent : Raised) : Card;
    s.roundRect(x, y, w, h, 8, back, Background);
    s.text(x + 12, middle(y, h, fontAt(UI18)), fitText(text, w - 20, fontAt(UI18)).c_str(), fontAt(UI18), on && strong ? Background : Text, back);
  }

  //// page: effects of a track ////

  void createEffects()
  {
    m_pages.beginPage();
    int bw = big ? 110 : 80, aw = big ? 60 : 44;
    auto back = new Button(this, X, Y, bw, rowH, Icon::Check, "OK");
    back->onTap = [this] { showPage(PageMixer); };
    for (int i = 0; i < 2; ++i) {
      m_fxTracks[i] = new Button(this, i ? W - 2 * m - bw - aw : X + bw + m, Y, aw, rowH, i ? Icon::Next : Icon::Previous);
      m_fxTracks[i]->onTap = [this, i] { selectEffects(m_fxTrack + (i ? 1 : -1)); };
    }
    m_fxTitle = new TextLine(this, X + bw + aw + 2 * m, Y, PW - 2 * (bw + aw + 2 * m), rowH);
    m_fxOriginal = new Button(this, W - m - bw, Y, bw, rowH, Icon::None, "Original");
    m_fxOriginal->onTap = [this] { changeEffects(TrackEffects()); };

    int g = big ? 8 : 4, y = Y + rowH + g, step = (Y + PH - y + g) / 5, h = imin(step - g, 54);
    auto slider = [&](char const * label) {
      auto s = new Slider(this, X, y, PW, h, label);
      y += step;
      return s;
    };
    auto percent = [this](int value, bool own) { return (own || !engine.isMIDI() ? "" : (big ? "song: " : "song ")) + std::to_string(value) + "%"; };

    m_sendReverb = slider("Reverb");
    m_sendReverb->value    = [this] { return hasTrack() ? engine.reverbSend(m_fxTrack) : 0; };
    m_sendReverb->own      = [this] { return hasTrack() && engine.effects(m_fxTrack).reverb >= 0; };
    m_sendReverb->text     = [this, percent] { return percent(m_sendReverb->value(), m_sendReverb->own()); };
    m_sendReverb->onChange = [this](int v) { auto e = engine.effects(m_fxTrack); e.reverb = v; changeEffects(e); };
    m_sendReverb->onReset  = [this] { m_sendReverb->onChange(-1); };

    m_sendChorus = slider("Chorus");
    m_sendChorus->value    = [this] { return hasTrack() ? engine.chorusSend(m_fxTrack) : 0; };
    m_sendChorus->own      = [this] { return hasTrack() && engine.effects(m_fxTrack).chorus >= 0; };
    m_sendChorus->text     = [this, percent] { return percent(m_sendChorus->value(), m_sendChorus->own()); };
    m_sendChorus->onChange = [this](int v) { auto e = engine.effects(m_fxTrack); e.chorus = v; changeEffects(e); };
    m_sendChorus->onReset  = [this] { m_sendChorus->onChange(-1); };

    m_filter = new Segments(this, X, y, PW, h, { "No filter", "Low pass", "High pass" });
    m_filter->onChange = [this](int v) {
      auto e = engine.effects(m_fxTrack);
      // a value that can be heard, when the kind of filter changes
      if (v && (e.cutoff > 100 || (e.filter && e.filter != v)))
        e.cutoff = DefaultCutoff[v];
      e.filter = v;
      changeEffects(e);
    };
    y += step;

    auto filterOn = [this] { return hasTrack() && engine.effects(m_fxTrack).filter != 0; };
    m_cutoff = slider("Frequency");
    m_cutoff->enabled  = filterOn;
    m_cutoff->value    = [this] { int v = hasTrack() ? engine.effects(m_fxTrack).cutoff : 50; return v > 100 ? 50 : v; };
    m_cutoff->text     = [this, filterOn] {
      char  t[16];
      float f = Engine::cutoffFrequency(m_cutoff->value());
      snprintf(t, sizeof(t), f < 1000 ? "%.0f Hz" : "%.1f kHz", f < 1000 ? f : f / 1000);
      return std::string(filterOn() ? t : "");
    };
    m_cutoff->onChange = [this](int v) { auto e = engine.effects(m_fxTrack); e.cutoff = v; changeEffects(e); };
    m_cutoff->onReset  = [this] { m_cutoff->onChange(DefaultCutoff[engine.effects(m_fxTrack).filter]); };

    m_resonance = slider("Resonance");
    m_resonance->enabled  = filterOn;
    m_resonance->value    = [this] { return hasTrack() ? engine.effects(m_fxTrack).resonance : 0; };
    m_resonance->text     = [this, filterOn] { return filterOn() ? std::to_string(m_resonance->value()) + "%" : std::string(); };
    m_resonance->onChange = [this](int v) { auto e = engine.effects(m_fxTrack); e.resonance = v; changeEffects(e); };
    m_resonance->onReset  = [this] { m_resonance->onChange(0); };
    m_pages.endPage();
  }

  static constexpr int DefaultCutoff[3] = { 50, 60, 30 };       // 1.4 kHz, 264 Hz

  bool hasTrack() const { return engine.loaded() && m_fxTrack < (int) engine.tracks().size(); }

  void showEffects(int track)
  {
    selectEffects(track);
    showPage(PageEffects);
  }

  void selectEffects(int track)
  {
    int n = engine.tracks().size();
    if (track < 0 || track >= n)
      return;
    m_fxTrack = track;
    // back to the mixer: the strip of this track is there
    m_first   = track / m_shown * m_shown;
    char t[16];
    snprintf(t, sizeof(t), "%d · ", engine.tracks()[track].index + 1);
    auto & name = engine.tracks()[track].name;
    auto   text = name.empty() ? engine.instrumentName(track) : name;
    m_fxTitle->set(t + (text.empty() ? "FX" : text));
    m_fxTracks[0]->set("", Icon::Previous, track > 0 ? Raised : Card, track > 0 ? Text : Line);
    m_fxTracks[1]->set("", Icon::Next, track + 1 < n ? Raised : Card, track + 1 < n ? Text : Line);
    m_sendReverb->refresh();
    m_sendChorus->refresh();
    updateEffects();
  }

  void changeEffects(TrackEffects const & value)
  {
    if (!hasTrack())
      return;
    auto old = engine.effects(m_fxTrack);
    engine.setEffects(m_fxTrack, value);
    if (old.reverb != value.reverb)
      m_sendReverb->refresh();
    if (old.chorus != value.chorus)
      m_sendChorus->refresh();
    if (old.filter != value.filter || old.cutoff != value.cutoff || old.resonance != value.resonance || !engine.ownEffects(m_fxTrack))
      updateEffects();
    updateOriginal();
  }

  void updateEffects()
  {
    m_filter->setValue(engine.effects(m_fxTrack).filter);
    m_cutoff->refresh();
    m_resonance->refresh();
    updateOriginal();
  }

  void updateOriginal()
  {
    bool own = engine.ownEffects(m_fxTrack);
    m_fxOriginal->set("Original", Icon::None, own ? Raised : Accent, own ? Text : Background);
  }

  //// page: samples of a module, to choose the drums ////

  void createSamples()
  {
    m_pages.beginPage();
    int bw = big ? 110 : 80;
    auto back = new Button(this, X, Y, bw, rowH, Icon::Check, "OK");
    back->onTap = [this] { showPage(PageMixer); };
    auto title = new TextLine(this, X + bw + m, Y, PW - 2 * (bw + m), rowH);
    title->set(big ? "Drums don't follow the key: touch to change" : "Drums don't follow the key");
    m_autoDrums = new Button(this, W - m - bw, Y, bw, rowH, Icon::None, "Auto");
    m_autoDrums->onTap = [this] {
      engine.setAutomaticDrums();
      updateSamples();
    };
    int y = Y + rowH + m;
    m_samples = new ListView(this, X, y, PW, Y + PH - y, big ? 46 : 38);
    m_samples->count    = [this] { return (int) m_sampleList.size(); };
    m_samples->paintRow = [this](Surface & s, int i, int x, int y, int w, int h) {
      int  n    = m_sampleList[i];
      bool drum = engine.isDrumSample(n);
      auto name = cleanText(engine.module().sampleName(n));
      char t[8];
      snprintf(t, sizeof(t), "%02d", (n + 1) & 31);
      int  right = big ? 130 : 100;
      s.roundRect(x, y, w, h, 8, Card, Background);
      s.text(x + 12, middle(y, h, fontAt(UI18)), t, fontAt(UI18), Soft, Card);
      s.text(x + 44, middle(y, h, fontAt(UI18)), fitText(name.empty() ? "(no name)" : name, w - 44 - right - 8, fontAt(UI18)).c_str(), fontAt(UI18), name.empty() ? Dim : Text, Card);
      s.roundRect(x + w - right, y + 4, right - 6, h - 8, 6, drum ? Accent : Raised, Card);
      s.textInRect(x + w - right, y + 4, right - 6, h - 8, drum ? "Drum" : "Notes", UI18, drum ? Background : Text, drum ? Accent : Raised);
    };
    m_samples->onTap = [this](int i, int) {
      engine.toggleDrumSample(m_sampleList[i]);
      updateSamples();
    };
    m_pages.endPage();
  }

  void chooseSamples(int track)
  {
    m_sampleList.clear();
    int current = engine.module().channelSample(engine.tracks()[track].index), row = 0;
    for (int i = 0; i < engine.module().samplesCount(); ++i)
      if (engine.module().isSampleUsed(i)) {
        if (i == current)
          row = m_sampleList.size();
        m_sampleList.push_back(i);
      }
    m_samples->scrollTop();
    m_samples->showRow(row);
    updateSamples();
    showPage(PageSamples);
  }

  void updateSamples()
  {
    bool on = engine.automaticDrums();
    m_autoDrums->set("Auto", Icon::None, on ? Accent : Raised, on ? Background : Text);
    m_samples->refresh();
  }

  void chooseInstrument(int track)
  {
    if (engine.isMOD())
      chooseSamples(track);
    if (!engine.isMIDI())
      return;
    m_track  = track;
    m_family = engine.currentProgram(track) / 8;
    fillPrograms();
    updateInstrument();
    showPage(PageInstrument);
    m_families->showRow(m_family);
  }

  void fillPrograms()
  {
    m_programList.clear();
    bool drums = engine.isDrums(m_track);
    int  first = drums ? 0 : m_family * 8;
    for (int p = first; p < (drums ? 128 : first + 8); ++p)
      if (!engine.programName(drums, p).empty())
        m_programList.push_back(p);
    m_programs->scrollTop();
    m_programs->changed();
  }

  void setInstrument(int program)
  {
    engine.setInstrument(m_track, program);
    m_programs->refresh();
    updateInstrument();
  }

  void updateInstrument()
  {
    char t[16];
    snprintf(t, sizeof(t), "%d · ", engine.tracks()[m_track].index + 1);
    auto & name = engine.tracks()[m_track].name;
    m_instrument->set(t + (name.empty() ? engine.instrumentName(m_track) : name));
    bool own = engine.instrument(m_track) < 0;
    m_original->set("Original", Icon::None, own ? Accent : Raised, own ? Background : Text);
  }

  //// page: live ////

  void createLive()
  {
    m_pages.beginPage();
    int g    = big ? 8 : 4;
    int nowH = big ? 126 : 72;
    int bw   = big ? 250 : 150;
    m_beat  = new BeatView(this, X, Y, bw, nowH);
    m_words = new WordsView(this, X + bw + g, Y, PW - bw - g, nowH);
    int y = Y + nowH + g;
    m_pads = new PadsView(this, X, y, PW, Y + PH - rowH - g - y, big ? 3 : 2);
    int w = (PW - 3 * g) / 4;
    y = Y + PH - rowH;
    m_loopPart = new Button(this, X, y, w, rowH, Icon::None, "Loop part");
    m_loopPart->onDown = true;
    m_loopPart->onTap  = [this] { loopSection(); };
    m_click[1] = new Button(this, X + w + g, y, w, rowH, Icon::None, "Click");
    m_click[1]->onTap = [this] { toggleClick(); };
    m_countIn = new Button(this, X + 2 * (w + g), y, w, rowH, Icon::None, "Count-in");
    m_countIn->onTap = [this] {
      options.countIn = (options.countIn + 1) % 3;
      applyOptions();
    };
    auto panic = new Button(this, X + 3 * (w + g), y, w, rowH, Icon::None, "Silence");
    panic->onDown = true;
    panic->set("Silence", Icon::None, Raised, Red);
    panic->onTap = [] { engine.panic(); };
    m_pages.endPage();
  }

  //// page: settings ////

  void createSettings()
  {
    m_pages.beginPage();
    int labelW = PW * 24 / 100, cx = X + labelW + m, cw = PW - labelW - m;
    int step   = (PH - (big ? 30 : 34)) / 5, h = imin(step - 4, rowH);
    int y      = Y;
    auto label = [&](char const * text) { new Label(this, X, y, labelW, h, text); };

    label("Sounds");
    m_bankName = new Button(this, cx, y, cw, h, Icon::List, "");
    m_bankName->onTap = [this] { chooseBank(); };
    y += step;
    label("At the end");
    m_atEnd = new Segments(this, cx, y, cw, h, { "Stop", "Cue next", "Play next", "Repeat" });
    m_atEnd->onChange = [this](int v) {
      options.atEnd = v;
      applyOptions();
    };
    y += step;
    label("Count-in");
    m_countBars = new Segments(this, cx, y, cw, h, { "Off", "1 bar", "2 bars" });
    m_countBars->onChange = [this](int v) {
      options.countIn = v;
      applyOptions();
    };
    y += step;
    label("Effects");
    int half = (cw - m) / 2;
    auto percent = [this](Stepper * s, int * value) {
      s->text    = [value] { return std::to_string(*value) + "%"; };
      s->onStep  = [this, value](int d) {
        *value = iclamp(*value + d * 5, 0, 200);
        applyOptions();
      };
      s->onReset = [this, value] {
        *value = 100;
        applyOptions();
      };
    };
    percent(m_reverb = new Stepper(this, cx, y, half, h, "Reverb"), &options.reverb);
    percent(m_chorus = new Stepper(this, cx + half + m, y, half, h, "Chorus"), &options.chorus);
    y += step;
    label("State");
    m_state = new TextLine(this, cx, y, cw, h);
    y += step;
    auto credits = new TextLine(this, X, Y + PH - 24, PW, 24);
    credits->set(Credits);
    m_pages.endPage();
  }

  void applyOptions()
  {
    engine.setReverb(options.reverb);
    engine.setChorus(options.chorus);
    engine.setMetronome(options.metronome);
    engine.setCountIn(options.countIn);
    engine.setRepeat((AtEnd) options.atEnd == AtEnd::Repeat);
    m_atEnd->setValue(options.atEnd);
    m_countBars->setValue(options.countIn);
    updateClick();
    static char const * const Count[3] = { "Count-in off", "Count-in 1", "Count-in 2" };
    m_countIn->set(Count[options.countIn], Icon::None, options.countIn ? Accent : Raised, options.countIn ? Background : Text);
    m_bankName->set(engine.bankName(), Icon::List, Raised, Text);
    m_saveIn = 50;
  }

  //// page: sound bank ////

  void createBank()
  {
    m_pages.beginPage();
    auto back = new Button(this, X, Y, big ? 110 : 80, rowH, Icon::Check, "OK");
    back->onTap = [this] { showPage(PageSettings); };
    auto title = new TextLine(this, X + (big ? 120 : 85), Y, PW - (big ? 120 : 85), rowH);
    title->set("SoundFont files (.sf2) of the SD card: root and SoundFonts folder");
    int y = Y + rowH + m;
    m_banks = new ListView(this, X, y, PW, Y + PH - y, big ? 50 : 42);
    m_banks->count    = [this] { return (int) m_bankList.size(); };
    m_banks->paintRow = [this](Surface & s, int i, int x, int y, int w, int h) {
      paintChoice(s, x, y, w, h, m_bankList[i].empty() ? "MuseScore General (included, reduced)" : songTitle(m_bankList[i]),
                  m_bankList[i] == engine.bankPath(), true);
    };
    m_banks->onTap = [this](int i, int) { setBank(m_bankList[i]); };
    m_pages.endPage();
  }

  void chooseBank()
  {
    m_bankList = { "" };
    if (mountSD())
      for (auto folder : { "/SD", "/SD/SoundFonts" })
        for (auto & e : readFolder(folder, "sf2", false))
          m_bankList.push_back(std::string(folder) + "/" + e.name);
    m_banks->scrollTop();
    showPage(PageBank);
  }

  void setBank(std::string const & path)
  {
    m_percent = -1;
    engine.setBank(path);
    options.bank = engine.bankPath();
    applyOptions();
    m_message = engine.error();
    songChanged();
    repaint();
  }

  //// keyboard ////

  void keyDown(fabgl::uiKeyEventInfo const & key)
  {
    int track = -1;
    switch (key.VK) {
      case VirtualKey::VK_F1: showPage(PageSongs);    break;
      case VirtualKey::VK_F2: showPage(PagePlayer);   break;
      case VirtualKey::VK_F3: showPage(PageMixer);    break;
      case VirtualKey::VK_F4: showPage(PageLive);     break;
      case VirtualKey::VK_F5: showPage(PageSettings); break;
      // foot switches for page turners (Bluetooth keyboards) send Page Up / Page Down
      case VirtualKey::VK_SPACE:
      case VirtualKey::VK_PAGEUP:
        togglePlay();
        break;
      case VirtualKey::VK_PAGEDOWN:
        next();
        break;
      case VirtualKey::VK_BACKSPACE:
      case VirtualKey::VK_HOME:
        engine.stop();
        break;
      case VirtualKey::VK_LEFT:  engine.moveBars(-1); break;
      case VirtualKey::VK_RIGHT: engine.moveBars(1);  break;
      case VirtualKey::VK_UP:
      case VirtualKey::VK_DOWN:
        if (m_page == PageSongs && !m_rows.empty()) {
          int d = key.VK == VirtualKey::VK_UP ? -1 : 1;
          m_songs->selected = iclamp(m_songs->selected + d, 0, (int) m_rows.size() - 1);
          m_songs->showRow(m_songs->selected);
        }
        break;
      case VirtualKey::VK_RETURN:
      case VirtualKey::VK_KP_ENTER:
        if (m_page == PageSongs && m_songs->selected >= 0 && m_songs->selected < (int) m_rows.size())
          tapSong(m_songs->selected, m_source->value() == SourceSetList && m_editing ? 10 : 40);
        break;
      case VirtualKey::VK_ESCAPE:
        if (m_page == PageInstrument || m_page == PageBank || m_page == PageSamples || m_page == PageEffects)
          showPage(m_page == PageBank ? PageSettings : PageMixer);
        else if (m_page == PageSongs && m_source->value() == SourceSD)
          folderUp();
        break;
      default:
        break;
    }
    switch (key.ASCII) {
      case '+': case '=': engine.setSpeedPercent(engine.speedPercent() + 1); m_tempo->refresh();     break;
      case '-':           engine.setSpeedPercent(engine.speedPercent() - 1); m_tempo->refresh();     break;
      case '[':           engine.setTranspose(engine.transpose() - 1);       m_transpose->refresh(); break;
      case ']':           engine.setTranspose(engine.transpose() + 1);       m_transpose->refresh(); break;
      case 'l': case 'L': loopSection();    break;
      case 'c': case 'C': toggleClick();    break;
      case 'p': case 'P': engine.panic();   break;
      default: break;
    }
    if (key.VK >= VirtualKey::VK_1 && key.VK <= VirtualKey::VK_9)
      track = (int) key.VK - (int) VirtualKey::VK_1;
    // 1-9 = mute, with CTRL = solo
    if (track >= 0 && engine.loaded() && track < (int) engine.tracks().size()) {
      if (key.CTRL)
        engine.toggleSolo(track);
      else
        engine.toggleMute(track);
      updateStrips();
    }
    updateTransport();
  }

  //// timer: 40 ms ////

  void tick()
  {
    ++Widget::time;
    if (Widget::frozen) {
      // the event that ends the change of page may be lost when the queue is full
      if (++m_frozenTicks < 10)
        return;
      Widget::frozen = false;
      repaint();
    }
    m_frozenTicks = 0;
    ++m_ticks;
    m_header->tick();
    m_timeline->tick();
    m_songs->tick();
    m_families->tick();
    m_programs->tick();
    m_samples->tick();
    m_banks->tick();
    m_tempo->tick();
    m_transpose->tick();
    m_reverb->tick();
    m_chorus->tick();
    switch (m_page) {
      case PagePlayer:
        m_view->tick();
        break;
      case PageMixer:
        for (int i = 0; i <= m_shown; ++i)
          m_strips[i]->tick();
        break;
      case PageEffects:
        m_sendReverb->tick();
        m_sendChorus->tick();
        break;
      case PageLive:
        m_beat->tick();
        m_words->tick();
        m_pads->tick();
        break;
      case PageSettings:
        if (m_ticks % 25 == 0) {
          m_underruns += engine.takeUnderruns();
          char t[120];
          snprintf(t, sizeof(t), "%d voices · sound %d%% of a core · %d KB free · %u gaps", engine.voices(), engine.load(),
                   (int) (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024), (unsigned) m_underruns);
          m_state->set(t);
        }
        break;
      default:
        break;
    }
    updateTransport();
    if (m_loopWas != engine.loopEnd()) {
      m_loopWas = engine.loopEnd();
      updateLoop();
    }

    if (m_confirm >= 0 && --m_confirmIn == 0) {
      m_confirm = -1;
      m_songs->refresh();
    }
    if (m_resetIn > 0 && --m_resetIn == 0)
      m_reset->set("Reset mix", Icon::None, Raised, Text);

    // time for the last sounds
    if (engine.state() == fabgl::SongState::Ended) {
      if (++m_endTicks > 45 || (engine.voices() == 0 && m_endTicks > 15)) {
        m_endTicks = 0;
        songEnded();
      }
    } else
      m_endTicks = 0;

    // writing in the flash stops the cache for a moment: not while playing
    if (m_saveIn > 0 && !engine.isPlaying() && --m_saveIn == 0) {
      options.save();
      engine.saveMix();
    }
    if (!engine.isPlaying() && m_ticks % 50 == 0)
      engine.saveMix();
  }

  uiPageSet    m_pages;
  int          W, H, X, Y, PW, PH;      // PW, PH = size of the page
  bool         big;
  int          m, rail, headH, barH, rowH;
  int          m_page     = 0;
  int          m_ticks    = 0;
  int          m_saveIn   = 0;
  int          m_percent  = -1;

  Header *     m_header;
  Rail *       m_rail;
  Button *     m_play;
  Timeline *   m_timeline;

  Segments *   m_source;
  Button *     m_edit;
  ListView *   m_songs;
  std::vector<SongRow> m_rows;
  std::string  m_folder    = SDPath;
  bool         m_editing   = false;
  int          m_confirm   = -1;
  int          m_confirmIn = 0;

  std::vector<std::string> m_queue;     // songs played one after the other
  int          m_index    = -1;
  int          m_endTicks = 0;
  std::string  m_message;

  SongView *   m_view;
  Stepper *    m_tempo;
  Stepper *    m_transpose;
  Button *     m_loop;
  Button *     m_click[2];
  int          m_loopA   = -1;
  uint32_t     m_loopWas = 0;

  StripView *  m_strips[MAX_STRIPS];
  int          m_shown;
  int          m_first   = 0;
  Button *     m_bank[2];
  Button *     m_clear;
  Button *     m_reset;
  int          m_resetIn = 0;

  int          m_fxTrack = 0;
  Button *     m_fxTracks[2];
  Button *     m_fxOriginal;
  TextLine *   m_fxTitle;
  Slider *     m_sendReverb;
  Slider *     m_sendChorus;
  Segments *   m_filter;
  Slider *     m_cutoff;
  Slider *     m_resonance;
  Button *     m_autoDrums;
  ListView *   m_samples;
  std::vector<int> m_sampleList;
  TextLine *   m_instrument;
  Button *     m_original;
  ListView *   m_families;
  ListView *   m_programs;
  std::vector<int> m_programList;
  int          m_track  = 0;
  int          m_family = 0;

  BeatView *   m_beat;
  WordsView *  m_words;
  PadsView *   m_pads;
  Button *     m_loopPart;
  Button *     m_countIn;

  Button *     m_bankName;
  int          m_frozenTicks = 0;
  Segments *   m_atEnd;
  Segments *   m_countBars;
  Stepper *    m_reverb;
  Stepper *    m_chorus;
  TextLine *   m_state;
  ListView *   m_banks;
  std::vector<std::string> m_bankList;
  uint32_t     m_underruns = 0;

public:

  void start() { applyOptions(); }
};


////////////////////////////////////////////////////////////////////////////////////////////////////
// Application


class SongPlayerApp : public fabgl::uiApp {

  void init() override
  {
    rootWindow()->frameStyle().backgroundColor = Surface::canvasColor(Background);
    appProps().holdDrawingWhilePainting = true;

    auto frame = new MainFrame(rootWindow(), rootWindow()->size());
    frame->start();
    showWindow(frame, true);
    setActiveWindow(frame);
    setTimer(frame, 40);
  }

};


extern "C" void app_main()
{
  options.load();

  PS2Controller.begin(fabgl::PS2Preset::KeyboardPort0_MousePort1, fabgl::KbdMode::GenerateVirtualKeys);

  // before the video: with the frame buffer in PSRAM a long access to the card would disturb the picture
  mountSD();
  setList.load();

  #if FABGL_HAS_VGA
  if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) > 512 * 1024)
    DisplayController.setFrameBufferCaps(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  fabgl::beginDisplay16(&DisplayController, VGA_640x480_60Hz);
  #else
  DisplayController.setFrameBufferCaps(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  fabgl::beginDisplay16(&DisplayController, nullptr);     // the whole panel
  #endif
  int w = DisplayController.getViewPortWidth(), h = DisplayController.getViewPortHeight();
  Surface::setupPalette(&DisplayController);
  if (!Surface::allocate(w * h)) {
    ESP_LOGE(TAG, "this application needs PSRAM");
    return;
  }

  {
    fabgl::Canvas canvas(&DisplayController);
    canvas.setBrushColor(Surface::canvasColor(Background));
    canvas.clear();
    Surface splash(0, h / 2 - 32, w, 64);
    splash.fill(Background);
    splash.textInRect(0, h / 2 - 32, w, 22, "SongPlayer", UI28, Accent, Background);
    splash.textInRect(0, h / 2 - 8, w, 20, "FabGL2", UI18, Text, Background);
    splash.textInRect(0, h / 2 + 12, w, 20, "© 2026 Fabrizio Di Vittorio", UI15, Soft, Background);
    splash.show(&canvas);
  }

  #if FABGL_HAS_DAC
  bool ok = engine.begin(22050, 32);
  #else
  bool ok = engine.begin(32000, 48);
  #endif
  if (!ok) {
    ESP_LOGE(TAG, "not enough memory for the synthesizer");
    return;
  }
  engine.setMasterFader(options.master);
  if (!options.bank.empty())
    engine.setBank(options.bank);

  fabgl::beginTouchScreen(&DisplayController);

  ESP_LOGI(TAG, "%dx%d, free internal memory %d KB, PSRAM %d KB", w, h,
           (int) heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024, (int) heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024);

  static SongPlayerApp app;
  app.run(&DisplayController);
}
