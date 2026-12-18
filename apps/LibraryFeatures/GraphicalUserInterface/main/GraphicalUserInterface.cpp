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

#include "esp_random.h"
#include "esp_heap_caps.h"
#include "fabgl.h"


// random integer in the range [0, max)
static inline int randomInt(int max) { return max > 0 ? (int) (esp_random() % (uint32_t) max) : 0; }
// random integer in the range [min, max)
static inline int randomInt(int min, int max) { return max > min ? min + (int) (esp_random() % (uint32_t) (max - min)) : min; }

#include "fabui.h"

#include "Theme.h"
#include "App.h"



fabgl::Display16Controller DisplayController;   // VGA (ESP32) or TFT (ESP32-S3: 480x320 or 800x480)
fabgl::PS2Controller   PS2Controller;



void setup()
{
  // ESP32: PS/2 keyboard and mouse, Bluetooth LE ones when no PS/2 device answers. ESP32-S3: always Bluetooth LE
  PS2Controller.setBluetoothFallback(true);
  PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1, KbdMode::GenerateVirtualKeys);

  // SD card for the file browser and the file dialogs (optional). Mounted before the video: with the frame buffer
  // in PSRAM long flash/SD accesses at boot make the picture flicker
  bool sd = fabgl::FileBrowser::mountSDCard(false, "/SD");

  #if !FABGL_DISPLAY16_IS_TFT
  // VGA: frame buffer in PSRAM when the board has it, so the internal RAM is left to Bluetooth
  DisplayController.setFrameBufferCaps(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  #endif
  // ESP32: 640x480. ESP32-S3: the whole panel (FNK0104 480x320, FNK0115 800x480)
  fabgl::beginDisplay16(&DisplayController, FABGL_DISPLAY16_IS_TFT ? nullptr : VGA_640x480_60Hz);
  printf("SD card: %s\n", sd ? "mounted on /SD" : "not found");
  printf("Input: %s, frame buffer %dx%d in %s, internal RAM free %u (largest %u)\n",
         PS2Controller.bluetoothInput() ? "Bluetooth" : "PS/2",
         DisplayController.getViewPortWidth(), DisplayController.getViewPortHeight(),
         #if FABGL_DISPLAY16_IS_TFT
         DisplayController.isRGBPanel() ? "PSRAM" : "RAM",
         #else
         DisplayController.isFrameBufferInPSRAM() ? "PSRAM" : "internal RAM",
         #endif
         heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
         heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
  theme.setupPalette(&DisplayController);   // theme colors (see Theme.h)
}


void loop()
{
  MyApp().runAsync(&DisplayController, 3500).joinAsyncRun();  // why this? Just to use a larger stack!
}


extern "C" void app_main()
{
  setup();
  while (true)
    loop();
}
