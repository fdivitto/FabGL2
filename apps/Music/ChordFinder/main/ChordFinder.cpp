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
 * ChordFinder: shows the chord played near the microphone, and writes the chords of a song played on the metronome.
 *
 * ESP32-S3 boards with a touch screen (tested on Freenove FNK0104) and FabGL Emulator, that uses the microphone of the
 * computer and the mouse in place of the finger.
 *
 *   pages.h      pages of the user interface, made with FabTouch
 *   views.h      controls made for this application: chord, chart, list of the songs...
 *   chordtext.h  names of the chords
 *   options.h    options
 *   texts.h      languages of the interface
 *   listener.h   microphone, chord recognizer and metronome
 *   song.h       chords of a song and exports (text, MusicXML, PDF)
 *   storage.h    songs in the flash memory, exports to the SD card
 */


#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "fabgl.h"

#include "listener.h"
#include "storage.h"
#include "pages.h"


static const char * TAG = "ChordFinder";


Options options;

static ft::App  app;
static Listener listener;
static Storage  storage;


// the sound, as the pages see it
static struct : Player {
  void startMetronome(int bpm, Meter const & meter) override
  {
    listener.forgetKey();
    listener.metronome.start(bpm, meter.beats, meter.group);
  }
  void    stopMetronome() override  { listener.metronome.stop(); }
  void    click() override          { listener.metronome.click(); }
  int     beats() override          { return listener.metronome.beats(); }
  int64_t startTime() override      { return listener.metronome.startTime(); }
  int64_t now() override            { return esp_timer_get_time(); }
  bool    cardFree() override       { return !listener.usesCardPins(); }
} player;

static Pages pages(storage, player);


struct OptionKey { char const * key; int Options::* value; int min; int max; };

static OptionKey const OptionKeys[] = {
  { "language", &Options::language,    0,  LANGUAGES - 1 },
  { "italian",  &Options::italian,     0,  1 },
  { "source",   &Options::source,      0,  1 },
  { "simple",   &Options::simplified,  0,  1 },
  { "key",      &Options::followKey,   0,  1 },
  { "symbols",  &Options::symbols,     0,  1 },
  { "sens",     &Options::sensitivity, 0,  4 },
  { "volume",   &Options::volume,      0,  4 },
  { "countin",  &Options::countIn,     0,  1 },
  { "bpm",      &Options::bpm,         30, 240 },
  { "meter",    &Options::meter,       0,  MetersCount - 1 },
};


static void loadOptions()
{
  fabgl::Preferences prefs;
  if (prefs.begin("chordfinder", true))
    for (auto & k : OptionKeys)
      options.*k.value = fabgl::iclamp(prefs.getInt(k.key, options.*k.value), k.min, k.max);
}


static void saveOptions()
{
  fabgl::Preferences prefs;
  if (prefs.begin("chordfinder"))
    for (auto & k : OptionKeys)
      if (prefs.getInt(k.key, -1) != options.*k.value)
        prefs.putInt(k.key, options.*k.value);
}


static void optionsToListener()
{
  listener.setSource((fabgl::ChordSource) options.source);
  listener.setUseKey(options.followKey);
  listener.setSensitivity(options.sensitivity);
  listener.setMetronomeVolume(options.volume);
}


// written to the flash memory a while after the last change, not while recording
static void optionsChanged()
{
  static int timer = 0;
  app.stop(timer);
  timer = app.after(1500, [] {
    if (pages.recording())
      optionsChanged();
    else
      saveOptions();
  });
}


static void tick()
{
  auto h = listener.heard();
  if (pages.update(h, listener.ready())) {
    char name[32];
    ChordRecognizer::format(shown(h.chord), name, sizeof(name));
    ESP_LOGI(TAG, "%s  (%d%%)", name, h.confidence);
  }
}


extern "C" void app_main()
{
  loadOptions();

  if (!app.begin()) {
    ESP_LOGE(TAG, "not enough memory");
    return;
  }
  Pages::setTheme(app);

  // the first start formats the flash memory for the songs: some seconds
  Pages::showSplash(app);
  app.frame(esp_timer_get_time() / 1000);
  storage.begin();
  listener.begin();
  optionsToListener();

  app.page().setJustify(ft::Justify::Start);
  pages.loadSongs();
  pages.build(app);
  pages.onOptions = [] {
    optionsToListener();
    optionsChanged();
  };
  app.every(40, tick);

  ESP_LOGI(TAG, "%dx%d, free internal memory %d KB", app.width(), app.height(),
           (int) heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024);
  app.run();
}
