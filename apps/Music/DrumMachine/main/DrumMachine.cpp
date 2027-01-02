/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2027 Fabrizio Di Vittorio.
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
 * FabGL Drum: a drum machine in the style of the early eighties ones. 16 instruments, 8 kits, a 32 step sequencer, 64 patterns
 * and a song. It is played with the touch screen, with the mouse and with a keyboard (PS/2, or Bluetooth on ESP32-S3).
 *
 * VGA boards (ESP32) and ESP32-S3 boards with a touch screen (Freenove FNK0104 and FNK0115).
 *
 *   pages.h     user interface, made with FabTouch
 *   views.h     controls made for this application: faders, name of the pattern, state
 *   studio.h    patterns, song, kits and recording, over fabgl::DrumMachine
 *   kit.h       the factory sounds, made by tools/make_kit.py
 *   patterns.h  the factory patterns
 */


#include <algorithm>
#include <dirent.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"

#include "fabgl.h"

#include "pages.h"


static char const * TAG = "DrumMachine";

static constexpr char CardPath[]   = "/sdcard";
static constexpr int  SampleRate   = 22050;            // of the kits


// patterns, kit and song in the flash memory (NVS)
class FlashStore : public Store {

public:

  // reads everything and starts the drum machine
  void start(Studio & studio)
  {
    m_studio = &studio;
    m_bank   = new fabgl::PresetBank("drums", Version, studio.patterns, sizeof(fabgl::DrumPattern), Patterns);
    m_bank->onFactory = [this] (int i) { Studio::loadFactoryPattern(m_studio->patterns[i], i); };
    m_bank->onLoad    = [this] (int i, int) { m_studio->patterns[i].name[fabgl::DrumPattern::NAME_LENGTH] = 0; };
    m_bank->load();

    auto        settings = Studio::defaultKit();
    int         kit      = 0;
    SongData    song;
    bool        hasSong  = false, hasSounds = false;
    std::string paths[Instruments];
    fabgl::Preferences prefs;
    if (prefs.begin("drums", true)) {
      if (prefs.getInt("version", 0) == Version) {
        KitSettings stored;
        if (prefs.getBytes("kit", &stored, sizeof(stored)) == sizeof(stored))
          settings = stored;
        kit     = prefs.getInt("kitno", 0);
        hasSong = prefs.getBytes("song", &song, sizeof(song)) == sizeof(song);
        for (int i = 0; i < Instruments; ++i) {
          char path[PathSize];
          if (prefs.getString(key(i).c_str(), path, sizeof(path)) > 0)
            paths[i] = path;
          hasSounds |= !paths[i].empty();
        }
      }
      prefs.end();
    }
    if (hasSounds)
      mountCard();
    studio.start(settings, kit, hasSong ? &song : nullptr, paths);
  }

  static bool mountCard()
  {
    return fabgl::FileBrowser::mountedSDCard() || fabgl::FileBrowser::mountSDCard(false, CardPath, 8);
  }

  bool savePattern(int index) override            { return m_bank->save(index); }
  void restorePattern(int index) override         { m_bank->restore(index); }
  void clear() override                           { m_bank->clear(); }        // kit and song too: the whole namespace

  bool saveSong(SongData const & song) override
  {
    return write([&] (fabgl::Preferences & p) { return p.putBytes("song", &song, sizeof(song)); });
  }

  bool saveKit(KitSettings const & settings, int kit, std::string const * paths) override
  {
    return write([&] (fabgl::Preferences & p) {
      bool ok = p.putBytes("kit", &settings, sizeof(settings));
      p.putInt("kitno", kit);
      for (int i = 0; i < Instruments; ++i)
        p.putString(key(i).c_str(), paths[i].c_str());
      return ok;
    });
  }

private:

  static constexpr int Version = 1;       // to be changed with DrumPattern, KitSettings or SongData

  static std::string key(int instrument)
  {
    char text[8];
    snprintf(text, sizeof(text), "s%02d", instrument);
    return text;
  }

  bool write(std::function<bool(fabgl::Preferences &)> function)
  {
    fabgl::Preferences prefs;
    if (!prefs.begin("drums"))
      return false;
    bool ok = function(prefs);
    prefs.putInt("version", Version);
    prefs.end();
    return ok;
  }

  Studio *            m_studio = nullptr;
  fabgl::PresetBank * m_bank   = nullptr;
};


#if FABGL_HAS_DAC
static fabgl::SoundGenerator soundGenerator(SampleRate, GPIO_AUTO, fabgl::SoundGenMethod::DAC);
#else
static fabgl::SoundGenerator soundGenerator(SampleRate);       // I2S output of the board
#endif
static fabgl::DrumMachine drums;

static ft::App app;


static std::vector<Pages::Entry> readFolder(std::string const & path)
{
  std::vector<Pages::Entry> r;
  auto dir = opendir(path.c_str());
  if (!dir)
    return r;
  while (auto e = readdir(dir)) {
    if (e->d_name[0] == '.' || r.size() >= 1000)
      continue;
    bool folder = e->d_type == DT_DIR;
    if (folder ? strcasecmp(e->d_name, "System Volume Information") != 0 : fabgl::FileBrowser::hasExtension(e->d_name, "wav"))
      r.push_back({ e->d_name, folder });
  }
  closedir(dir);
  std::sort(r.begin(), r.end(), [] (Pages::Entry const & a, Pages::Entry const & b) {
    return a.folder != b.folder ? a.folder : strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
  });
  return r;
}


extern "C" void app_main()
{
  static FlashStore store;
  static Studio     studio(drums, store);
  static Pages      pages(studio);

  // full scale. DAC at 352.8 KHz with noise shaping: the 16 bit mix keeps its resolution on the 8 bit DAC
  soundGenerator.setVolume(127);
  #if FABGL_HAS_DAC
  soundGenerator.setOversampling(16);
  #endif

  if (!app.begin()) {
    ESP_LOGE(TAG, "not enough memory");
    return;
  }

  drums.begin(&soundGenerator);
  store.start(studio);

  pages.onCard   = FlashStore::mountCard;
  pages.onFolder = readFolder;
  Pages::setTheme(app);
  pages.build(app);
  app.every(20, [] { pages.update(); });

  ESP_LOGI(TAG, "%dx%d, free internal memory %d KB", app.width(), app.height(),
           (int) heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024);
  app.run();
}
