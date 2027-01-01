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


// Tour of FabTouch, the touch user interface of FabGL: all its controls, in seven pages that adapt to the display.
// The pages are in demopage.h. Here: start, theme kept in the flash memory, a task that changes the values shown.
// Every 5 seconds the measurements are printed on the serial port

#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"

#include "preferences.h"

#include "demopage.h"


using fabgl::touch::App;
using fabgl::touch::Themes;


static App app;


static unsigned freeKB()
{
  return heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) / 1024;
}


static void statsTask(void *)
{
  while (true) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    // another task: the clock on the page follows
    int seconds = demoValues.seconds + 1;
    demoValues.seconds = seconds;
    if (seconds % 5)
      continue;
    // in the task of the interface: nobody is changing the counters
    app.post([] {
      auto s = app.stats();
      app.resetStats();
      if (s.frames == 0)
        return;
      unsigned screen = app.width() * app.height();
      printf("%u frames, %u%% of the screen, draw %u us, send %u us, max %u us, latency %u us (max %u), internal RAM free %u KB\n",
             (unsigned) s.frames, (unsigned) ((uint64_t) s.pixels * 100 / s.frames / screen), (unsigned) (s.drawUS / s.frames),
             (unsigned) (s.sendUS / s.frames), (unsigned) s.maxFrameUS, (unsigned) (s.inputs ? s.latencyUS / s.inputs : 0),
             (unsigned) s.maxLatencyUS, freeKB());
    });
  }
}


extern "C" void app_main()
{
  unsigned before = freeKB();
  if (!app.begin()) {
    printf("Not enough memory\n");
    return;
  }
  unsigned display = freeKB();

  // the theme chosen the last time
  static fabgl::Preferences preferences;
  preferences.begin("touchui");
  int theme = preferences.getInt("theme", 0);
  demoValues.theme = theme >= 0 && theme < Themes::Count ? theme : 0;
  app.setTheme(Themes::get(demoValues.theme));

  buildDemoPage(app);
  demoValues.theme.onChange([] (int value) { preferences.putInt("theme", value); });

  printf("TouchUI %dx%d: internal RAM free %u KB, %u after the display and the input devices, %u after the page\n",
         app.width(), app.height(), before, display, freeKB());
  xTaskCreate(statsTask, "stats", 3072, nullptr, 1, nullptr);
  app.run();
}
