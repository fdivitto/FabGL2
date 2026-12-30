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
 * Optional SD Card connections:
 *   MISO => GPIO 16  (2 for PICO-D4)
 *   MOSI => GPIO 17  (12 for PICO-D4)
 *   CLK  => GPIO 14
 *   CS   => GPIO 13
 *
 * To change above assignment fill other paramaters of FileBrowser::mountSDCard().
 *
 * ESP32-S3 (Freenove ESP32-S3 Display): TFT display, Bluetooth LE keyboard and mouse, SD card slot of the board.
 */



#include <string>

#include "fabgl.h"


// UART0 (console) stream
fabgl::UARTStream Console;
#include "src/supervisor.h"
#include "src/programs.h"



// Flash and SDCard configuration
#define FORMAT_ON_FAIL     true
#define SPIFFS_MOUNT_PATH  "/flash"
#define SDCARD_MOUNT_PATH  "/SD"
#define MAXFILES           6     // SDCARD: each file takes about 4K of RAM! On ESP32 2.0.0 this may fail without PSRAM, so set to "4"


using std::string;


// globals

#if FABGL_HAS_VGA
fabgl::VGA16Controller   DisplayController; // unsupported on ESP32 core 2.0.0!!
//fabgl::VGATextController DisplayController;
#else
fabgl::TFTController     DisplayController; // 65536 colors
#endif
fabgl::PS2Controller     PS2Controller;

Supervisor supervisor(&DisplayController);



// base path (can be SPIFFS_MOUNT_PATH or SDCARD_MOUNT_PATH depending from what was successfully mounted first)
char const * basepath = nullptr;


string driveA_path;
string driveB_path;


// writes an included program. In the BASIC demos replaces the pins and the size of the screen (see programs.h)
void writeProgram(FILE * f, Program const & program)
{
  auto ext = strrchr(program.filename, '.');
  if (!ext || strcmp(ext, ".BAS") != 0) {
    fwrite(program.data, 1, program.size, f);
    return;
  }
  #if FABGL_HAS_VGA
  constexpr int pinOut = 12, pinIn = 36;
  #else
  // FNK0104: pins of the expansion header, FNK0115: pins of the SD card slot
  bool fnk0115 = fabgl::Board::model() == fabgl::BoardModel::FreenoveFNK0115;
  int pinOut = fnk0115 ? 12 : 2, pinIn = fnk0115 ? 10 : 3;
  #endif
  int width  = DisplayController.getViewPortWidth();
  int height = DisplayController.getViewPortHeight();
  for (int i = 0; i < program.size; ++i) {
    char c = program.data[i];
    switch (c) {
      case PINOUT[0]:
        fprintf(f, "%d", pinOut);
        break;
      case PININ[0]:
        fprintf(f, "%d", pinIn);
        break;
      case SCRWIDTH[0]:
        fprintf(f, "%d", width);
        break;
      case SCRHEIGHT[0]:
        fprintf(f, "%d", height);
        break;
      case SPRITEY0[0]:
        fprintf(f, "%d", height * 2 / 3);
        break;
      case SPRITEX1[0]:
        fprintf(f, "%d", width / 2);
        break;
      case SPRITEY1[0]:
        fprintf(f, "%d", height * 5 / 12);
        break;
      default:
        fputc(c, f);
        break;
    }
  }
}



void setup()
{
  Console.begin();



  #if FABGL_HAS_VGA
  // Reduces some defaults to save RAM...
  fabgl::VGAController::queueSize                    = 128;
  fabgl::Terminal::inputQueueSize                    = 32;
  fabgl::Terminal::inputConsumerTaskStackSize        = 1300;
  fabgl::Terminal::keyboardReaderTaskStackSize       = 800;
  fabgl::Keyboard::scancodeToVirtualKeyTaskStackSize = 1500;
  #endif

  // because mouse is optional, don't re-try if it is not found (to speed-up boot)
  fabgl::Mouse::quickCheckHardware();

  // keyboard configured on port 0, and optionally mouse on port 1
  PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1);

  // setup display

  DisplayController.begin();
  #if FABGL_HAS_VGA
  DisplayController.setResolution(VGA_640x480_60Hz);      // good when using VGA16Controller
  #else
  DisplayController.setResolution(nullptr);               // the whole panel
  #endif

  auto term = new fabgl::Terminal;
  Supervisor::beginTerminal(term, &DisplayController);
  term->connectLocally();      // to use Terminal.read(), available(), etc..
  term->clear();
  term->write("Initializing...\r");
  term->flush();

  // ESP32-S3: an SD card that can't be read is not formatted (the internal flash is used)
  if (FileBrowser::mountSDCard(FORMAT_ON_FAIL && !FABGL_HAS_SDMMC, SDCARD_MOUNT_PATH, MAXFILES))
    basepath = SDCARD_MOUNT_PATH;
  else if (FileBrowser::mountSPIFFS(FORMAT_ON_FAIL, SPIFFS_MOUNT_PATH, MAXFILES))
    basepath = SPIFFS_MOUNT_PATH;

  // uncomment to format SPIFFS or SD card
  //FileBrowser::format(fabgl::DriveType::SPIFFS, 0);
  //FileBrowser::format(fabgl::DriveType::SDCard, 0);

  FileBrowser fb(basepath);

  //driveA_path = string(basepath) + string("/driveA");
  //driveB_path = string(basepath) + string("/driveB");

  auto sz = fb.getFullPath("driveA", nullptr, 0);
  char pathA[sz];
  fb.getFullPath("driveA", pathA, sz);
  driveA_path = pathA;

  sz = fb.getFullPath("driveB", nullptr, 0);
  char pathB[sz];
  fb.getFullPath("driveB", pathB, sz);
  driveB_path = pathB;

  if (!fb.exists("driveA", false)) {

    fb.makeDirectory("driveA");

    // create default programs
    for (int i = 0; i < sizeof(programs) / sizeof(Program); ++i) {
      term->printf("Creating %s\\%s\r\n", programs[i].path, programs[i].filename);
      term->flush();
      // check directory
      fb.setDirectory(driveA_path.c_str());
      if (!fb.exists(programs[i].path, false))
        fb.makeDirectory(programs[i].path);
      fb.changeDirectory(programs[i].path);
      // copy file
      FILE * f = fb.openFile(programs[i].filename, "wb");
      if (f) {
        writeProgram(f, programs[i]);
        fclose(f);
      } else {
        term->write("  FAILED!\r\n");
      }
    }

  }

  fb.setDirectory(basepath);
  if (!fb.exists("driveB", false))
    fb.makeDirectory("driveB");

  delete term;

  supervisor.onNewSession = [&](HAL * hal) {

    hal->mountDrive(0, driveA_path.c_str());
    hal->mountDrive(1, driveB_path.c_str());

    // Serial (USB, console UART) ->  CP/M AUX1
    hal->setSerial(0, &Console);
  };

  // change terminal when pressing F1..F12
  PS2Controller.keyboard()->onVirtualKey = [&](VirtualKey * vk, bool keyDown) {
    if (*vk >= VirtualKey::VK_F1 && *vk <= VirtualKey::VK_F12) {
      if (keyDown) {
        supervisor.activateSession((int)*vk - VirtualKey::VK_F1);
      }
      *vk = VirtualKey::VK_NONE;
    }
  };



}


void loop()
{
  supervisor.activateSession(0);
  vTaskDelete(NULL);
}


extern "C" void app_main()
{
  setup();
  while (true)
    loop();
}
