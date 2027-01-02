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
 * SoundScope: spectrum analyzer, tuner and waveform display of the sound heard by the microphone.
 *
 * ESP32-S3 boards with a touch screen (tested on Freenove FNK0104) and FabGL Emulator, that uses the microphone of the
 * computer and the mouse in place of the finger.
 *
 *   pages.h      pages of the user interface, made with FabTouch
 *   views.h      controls made for this application: spectrum, tuner, waveform
 *   options.h    options
 *   texts.h      languages of the interface
 *   heard.h      results of the analysis
 *   listener.h   microphone and analysis tasks
 *   dsp.h        FFT, spectrum, pitch detection
 */


#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "fabgl.h"

#include "listener.h"
#include "pages.h"


static const char * TAG = "SoundScope";


Options options;

static ft::App  app;
static Listener listener;
static Pages    pages(listener);


struct OptionKey { char const * key; int Options::* value; int min; int max; };

static OptionKey const OptionKeys[] = {
  { "language",   &Options::language,   0,   LANGUAGES - 1 },
  { "italian",    &Options::italian,    0,   1 },
  { "gain",       &Options::gain,       0,   4 },
  { "response",   &Options::response,   0,   2 },
  { "resolution", &Options::resolution, 0,   2 },
  { "octave",     &Options::octave,     0,   3 },
  { "weighting",  &Options::weighting,  0,   2 },
  { "peakhold",   &Options::peakHold,   0,   1 },
  { "range",      &Options::range,      0,   2 },
  { "fixedtop",   &Options::fixedTop,   0,   1 },
  { "reference",  &Options::reference,  415, 466 },
  { "spectrum",   &Options::spectrum,   0,   SpectrumModes - 1 },
  { "tuner",      &Options::tuner,      0,   TunerModes - 1 },
  { "wave",       &Options::wave,       0,   WaveModes - 1 },
  { "timediv",    &Options::timeDiv,    0,   7 },
  { "seconds",    &Options::seconds,    0,   3 },
  { "linear",     &Options::linear,     0,   1 },
  { "delay",      &Options::delay,      0,   3 },
  { "wavegain",   &Options::waveGain,   0,   8 },
};


static void loadOptions()
{
  fabgl::Preferences prefs;
  if (prefs.begin("soundscope", true))
    for (auto & k : OptionKeys)
      options.*k.value = fabgl::iclamp(prefs.getInt(k.key, options.*k.value), k.min, k.max);
}


static void saveOptions()
{
  fabgl::Preferences prefs;
  if (prefs.begin("soundscope"))
    for (auto & k : OptionKeys)
      if (prefs.getInt(k.key, -1) != options.*k.value)
        prefs.putInt(k.key, options.*k.value);
}


static void optionsToListener()
{
  listener.setGain(options.gain);
  listener.setFFTSize(FFTSizes[options.resolution]);
  listener.setBands(PerOctave[options.octave]);
  listener.setResponse(Responses[options.response]);
  listener.setWeighting((Weighting) options.weighting);
}


// written to the flash memory a while after the last change
static void optionsChanged()
{
  static int timer = 0;
  optionsToListener();
  app.stop(timer);
  timer = app.after(1500, saveOptions);
}


extern "C" void app_main()
{
  loadOptions();

  if (!app.begin()) {
    ESP_LOGE(TAG, "not enough memory");
    return;
  }
  Pages::setTheme(app);
  Pages::showSplash(app);
  app.frame(esp_timer_get_time() / 1000);

  listener.begin();
  optionsToListener();
  vTaskDelay(pdMS_TO_TICKS(1000));       // time to read the first page

  app.page().setJustify(ft::Justify::Start);
  pages.build(app);
  pages.onOptions = optionsChanged;
  app.every(40, [] { pages.update(); });

  ESP_LOGI(TAG, "%dx%d, free internal memory %d KB", app.width(), app.height(),
           (int) heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024);
  app.run();
}
