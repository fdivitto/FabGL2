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
 *   options.h    options, files of the SD card, set list
 *   pages.h      user interface
 *   views.h      controls of this application
 */


#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "fabgl.h"

#include "engine.h"
#include "options.h"
#include "pages.h"


static char const * TAG = "SongPlayer";


static ft::App app;
static Options options;
static SetList setList;
static Pages   pages(options, setList);


// the core of the sound: the other one draws
static bool runInBackground(std::function<void()> function)
{
  auto f = new std::function<void()>(std::move(function));
  auto task = [] (void * arg) {
    auto f = (std::function<void()> *) arg;
    (*f)();
    delete f;
    vTaskDelete(nullptr);
  };
  if (xTaskCreatePinnedToCore(task, "loader", 8192, f, 3, nullptr, fabgl::CoreUsage::quietCore()) == pdPASS)
    return true;
  delete f;
  return false;
}


extern "C" void app_main()
{
  options.load();

  if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) == 0) {
    ESP_LOGE(TAG, "this application needs PSRAM");
    return;
  }

  // before the video: with the frame buffer in PSRAM a long access to the card would disturb the picture
  mountSD();
  setList.load();

  if (!app.begin()) {
    ESP_LOGE(TAG, "not enough memory");
    return;
  }
  Pages::setTheme(app);
  Pages::showSplash(app);
  app.frame(esp_timer_get_time() / 1000);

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

  pages.background = runInBackground;
  pages.freeMemory = [] { return (int) heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024; };
  pages.build(app);
  app.every(Pages::TickMS, [] { pages.tick(); });

  ESP_LOGI(TAG, "%dx%d, free internal memory %d KB, PSRAM %d KB", app.width(), app.height(),
           (int) heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024, (int) heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024);
  app.run();
}
