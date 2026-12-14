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
 * TFTTest - test of the TFT display controller (fabgl::TFT16Controller) on the Freenove ESP32-S3 Display (FNK0104)
 *
 * Draws a test screen (orientation, colors, text), measures the display update speed, moves the mouse pointer
 * with a Bluetooth LE mouse (or the touchpad of a BLE keyboard). Commands from the serial console (USB).
 */


#include <stdarg.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"

#include <dirent.h>

#include "fabgl.h"


fabgl::UARTStream      Console;
fabgl::TFT16Controller DisplayController;
fabgl::PS2Controller   PS2Controller;


static const char * ColorNames[16] = { "Black", "Red", "Green", "Yellow", "Blue", "Magenta", "Cyan", "White",
                                       "BrBlack", "BrRed", "BrGreen", "BrYellow", "BrBlue", "BrMagenta", "BrCyan", "BrWhite" };


static void printInfo()
{
  auto s = DisplayController.stats();
  printf("Screen %dx%d, viewport %dx%d, orientation %d\r\n", DisplayController.getScreenWidth(), DisplayController.getScreenHeight(),
         DisplayController.getViewPortWidth(), DisplayController.getViewPortHeight(), (int)DisplayController.orientation());
  printf("Updates %u, pixels %u, send time %u ms, draw time %u ms\r\n", (unsigned)s.updates, (unsigned)s.pixels,
         (unsigned)(s.sendTimeUS / 1000), (unsigned)(s.drawTimeUS / 1000));
  printf("Free internal %u (largest %u), PSRAM %u\r\n",
         (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
         (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
         (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}


static void printHelp()
{
  printf("\r\nTFTTest - FabGL TFT display controller test\r\n");
  printf("Commands:\r\n");
  printf("  h = help        t = test screen    i = info and counters\r\n");
  printf("  f = full screen fill speed         r = rectangles speed (small updates)\r\n");
  printf("  a = animation (5 s)                u = upside down on/off\r\n");
  printf("  b = backlight 255/128/32/0         p = palette rotation (5 s)\r\n");
  printf("  s = scroll test                    x = text speed\r\n");
  printf("  o = touch test (draw with the finger, 30 s)\r\n");
  printf("  m = sound test (I2S codec or amplifier of the board)   d = SD card test\r\n");
  printf("Mouse: the pointer follows a Bluetooth mouse (or the touchpad of a BLE keyboard)\r\n\r\n");
}


static void drawTestScreen()
{
  fabgl::Canvas cv(&DisplayController);
  int W = cv.getWidth(), H = cv.getHeight();

  cv.setBrushColor(Color::Black);
  cv.clear();

  // frame: one pixel on the border of the screen
  cv.setPenColor(Color::BrightWhite);
  cv.drawRectangle(0, 0, W - 1, H - 1);

  cv.selectFont(&fabgl::FONT_8x16);
  cv.setGlyphOptions(GlyphOptions().FillBackground(true));

  // corner labels (orientation check)
  cv.setPenColor(Color::BrightYellow);
  cv.setBrushColor(Color::Black);
  cv.drawText(3, 3, "TOP-LEFT");
  cv.drawText(W - 3 - 9 * 8, 3, "TOP-RIGHT");
  cv.drawText(3, H - 3 - 16, "BOTTOM-LEFT");
  cv.drawText(W - 3 - 12 * 8, H - 3 - 16, "BOTTOM-RIGHT");

  // title
  cv.setPenColor(Color::BrightCyan);
  cv.drawTextFmt(W / 2 - 13 * 8 / 2, 24, "FabGL TFT %dx%d", W, H);

  // 16 color bars with their names
  cv.selectFont(&fabgl::FONT_6x8);
  int barW = (W - 8) / 8, barH = 40;
  for (int i = 0; i < 16; ++i) {
    int x = 4 + (i % 8) * barW;
    int y = 48 + (i / 8) * (barH + 12);
    cv.setBrushColor((Color)i);
    cv.fillRectangle(x, y, x + barW - 3, y + barH - 1);
    cv.setPenColor(Color::White);
    cv.setBrushColor(Color::Black);
    cv.drawText(x, y + barH + 1, ColorNames[i]);
  }

  // pure red, green, blue squares with labels (RGB/BGR check)
  int y0 = 48 + 2 * (barH + 12) + 6;
  cv.selectFont(&fabgl::FONT_8x16);
  RGB888 rgb[3] = { RGB888(255, 0, 0), RGB888(0, 255, 0), RGB888(0, 0, 255) };
  char const * rgbName[3] = { "RED", "GREEN", "BLUE" };
  for (int i = 0; i < 3; ++i) {
    int x = 8 + i * 70;
    cv.setBrushColor(rgb[i]);
    cv.fillRectangle(x, y0, x + 59, y0 + 39);
    cv.setPenColor(Color::White);
    cv.setBrushColor(Color::Black);
    cv.drawText(x, y0 + 42, rgbName[i]);
  }

  // lines and circles
  cv.setPenColor(Color::BrightGreen);
  int cx = W - 70, cy = y0 + 30;
  for (int r = 8; r <= 40; r += 8)
    cv.drawEllipse(cx, cy, r * 2, r * 2);
  cv.setPenColor(Color::BrightMagenta);
  for (int i = 0; i <= 10; ++i)
    cv.drawLine(220, y0, 220 + i * 10, y0 + 60);

  cv.waitCompletion();
}


// clears the whole screen N times, waiting each update
static void testFill()
{
  fabgl::Canvas cv(&DisplayController);
  const int N = 60;
  DisplayController.waitUpdate();
  DisplayController.resetStats();
  auto t0 = esp_timer_get_time();
  for (int i = 0; i < N; ++i) {
    cv.setBrushColor((Color)(i & 15));
    cv.clear();
    DisplayController.waitUpdate();
  }
  auto t = esp_timer_get_time() - t0;
  auto s = DisplayController.stats();
  printf("Full screen: %d clears in %d ms = %.1f fps (send %.1f ms per update, %u updates)\r\n", N, (int)(t / 1000),
         N * 1000000.0 / t, s.updates ? s.sendTimeUS / 1000.0 / s.updates : 0.0, (unsigned)s.updates);
}


// many small rectangles drawn without waiting: the background task merges them into fewer updates
static void testRects()
{
  fabgl::Canvas cv(&DisplayController);
  int W = cv.getWidth(), H = cv.getHeight();
  const int N = 3000;
  DisplayController.waitUpdate();
  DisplayController.resetStats();
  auto t0 = esp_timer_get_time();
  for (int i = 0; i < N; ++i) {
    int x = rand() % (W - 20), y = rand() % (H - 20);
    cv.setBrushColor((Color)(rand() & 15));
    cv.fillRectangle(x, y, x + 4 + rand() % 16, y + 4 + rand() % 16);
  }
  DisplayController.waitUpdate();
  auto t = esp_timer_get_time() - t0;
  auto s = DisplayController.stats();
  printf("Rectangles: %d in %d ms = %d per second, %u updates, %u windows, %u pixels sent\r\n", N, (int)(t / 1000),
         (int)(N * 1000000LL / t), (unsigned)s.updates, (unsigned)s.windows, (unsigned)s.pixels);
}


// text drawing speed
static void testText()
{
  fabgl::Canvas cv(&DisplayController);
  int W = cv.getWidth(), H = cv.getHeight();
  cv.setBrushColor(Color::Black);
  cv.clear();
  cv.selectFont(&fabgl::FONT_8x8);
  cv.setGlyphOptions(GlyphOptions().FillBackground(true));
  DisplayController.waitUpdate();
  DisplayController.resetStats();
  auto t0 = esp_timer_get_time();
  int chars = 0;
  for (int pass = 0; pass < 4; ++pass)
    for (int y = 0; y < H; y += 8) {
      char line[128];
      int n = W / 8;
      for (int i = 0; i < n; ++i)
        line[i] = 33 + (i + y / 8 + pass) % 90;
      line[n] = 0;
      cv.setPenColor((Color)(9 + (y / 8 + pass) % 7));
      cv.drawText(0, y, line);
      chars += n;
    }
  DisplayController.waitUpdate();
  auto t = esp_timer_get_time() - t0;
  printf("Text: %d characters in %d ms = %d chars/s\r\n", chars, (int)(t / 1000), (int)(chars * 1000000LL / t));
}


// bouncing balls for 5 seconds (no waiting: the display shows what is drawn at each update)
static void testAnimation()
{
  fabgl::Canvas cv(&DisplayController);
  int W = cv.getWidth(), H = cv.getHeight();
  cv.setBrushColor(Color::Black);
  cv.clear();
  struct Ball { int x, y, dx, dy; Color c; } balls[8];
  for (int i = 0; i < 8; ++i)
    balls[i] = { rand() % (W - 40) + 20, rand() % (H - 40) + 20, (rand() % 2) ? 3 : -3, (rand() % 2) ? 2 : -2, (Color)(9 + i % 7) };
  DisplayController.waitUpdate();
  DisplayController.resetStats();
  auto t0 = esp_timer_get_time();
  int frames = 0;
  while (esp_timer_get_time() - t0 < 5000000) {
    for (auto & b : balls) {
      cv.setBrushColor(Color::Black);
      cv.fillEllipse(b.x, b.y, 24, 24);
      b.x += b.dx;
      b.y += b.dy;
      if (b.x < 12 || b.x > W - 12) b.dx = -b.dx;
      if (b.y < 12 || b.y > H - 12) b.dy = -b.dy;
      cv.setBrushColor(b.c);
      cv.fillEllipse(b.x, b.y, 24, 24);
    }
    DisplayController.waitUpdate();
    ++frames;
  }
  auto s = DisplayController.stats();
  printf("Animation: %d frames in 5 s = %.1f fps, %u updates, %u windows, %.1f ms send per update\r\n", frames, frames / 5.0,
         (unsigned)s.updates, (unsigned)s.windows, s.updates ? s.sendTimeUS / 1000.0 / s.updates : 0.0);
}


// rotates the palette items 1..15 for 5 seconds (each change resends the whole screen)
static void testPalette()
{
  drawTestScreen();
  RGB888 pal[16];
  for (int i = 0; i < 16; ++i)
    pal[i] = RGB888((Color)i);
  DisplayController.resetStats();
  auto t0 = esp_timer_get_time();
  int n = 0;
  while (esp_timer_get_time() - t0 < 5000000) {
    ++n;
    for (int i = 1; i < 16; ++i)
      DisplayController.setPaletteItem(i, pal[1 + (i - 1 + n) % 15]);
    DisplayController.waitUpdate();
  }
  for (int i = 0; i < 16; ++i)
    DisplayController.setPaletteItem(i, pal[i]);
  printf("Palette: %d changes in 5 s\r\n", n);
}


// vertical scroll of a text area
static void testScroll()
{
  fabgl::Canvas cv(&DisplayController);
  int W = cv.getWidth(), H = cv.getHeight();
  cv.setBrushColor(Color::Blue);
  cv.clear();
  cv.selectFont(&fabgl::FONT_8x16);
  cv.setGlyphOptions(GlyphOptions().FillBackground(true));
  cv.setScrollingRegion(0, 0, W - 1, H - 1);
  DisplayController.waitUpdate();
  auto t0 = esp_timer_get_time();
  for (int i = 0; i < 100; ++i) {
    cv.scroll(0, -16);
    cv.setPenColor(Color::BrightWhite);
    cv.setBrushColor(Color::Blue);
    cv.drawTextFmt(4, H - 16, "Line %d - the quick brown fox jumps over the lazy dog", i);
    DisplayController.waitUpdate();
  }
  auto t = esp_timer_get_time() - t0;
  // the same without waiting: the background task draws while sending, more lines go in one update
  t0 = esp_timer_get_time();
  for (int i = 0; i < 100; ++i) {
    cv.scroll(0, -16);
    cv.setPenColor(Color::BrightYellow);
    cv.setBrushColor(Color::Blue);
    cv.drawTextFmt(4, H - 16, "Line %d - the quick brown fox jumps over the lazy dog", i);
  }
  DisplayController.waitUpdate();
  auto t2 = esp_timer_get_time() - t0;
  printf("Scroll: 100 lines in %d ms (waiting each line), %d ms (no wait)\r\n", (int)(t / 1000), (int)(t2 / 1000));
}


// plays a scale with the sound output of the board (FNK0104: ES8311 codec, FNK0115: NS4168 amplifier)
static void testSound()
{
  static fabgl::SoundGenerator * soundGenerator = nullptr;
  if (!soundGenerator) {
    soundGenerator = new fabgl::SoundGenerator;
    soundGenerator->setVolume(127);
  }
  auto const & cfg = fabgl::SoundGenerator::I2SConfig();
  printf("Sound: I2S BCLK %d, WS %d, DOUT %d, MCLK %d, %s\r\n", cfg.BCLK, cfg.WS, cfg.DOUT, cfg.MCLK,
         cfg.codec == fabgl::SoundCodec::ES8311 ? "ES8311 codec" : "no codec");
  static const int Notes[] = { 262, 294, 330, 349, 392, 440, 494, 523 };
  for (int f : Notes) {
    soundGenerator->playSound(fabgl::SineWaveformGenerator(), f, 250, 100);
    vTaskDelay(pdMS_TO_TICKS(300));
  }
  printf("Sound test done\r\n");
}


// mounts the SD card (pins of the board) and lists the root directory
static void testSD()
{
  if (!fabgl::FileBrowser::mountSDCard(false, "/SD", 4)) {
    printf("SD card: mount failed\r\n");
    return;
  }
  int64_t total = 0, used = 0;
  fabgl::FileBrowser::getFSInfo(fabgl::DriveType::SDCard, 0, &total, &used);
  printf("SD card: %lld MB, %lld MB used\r\n", total / 1048576, used / 1048576);
  auto dir = opendir("/SD");
  if (dir) {
    int n = 0;
    while (auto e = readdir(dir)) {
      if (n++ < 20)
        printf("  %s%s\r\n", e->d_name, e->d_type == DT_DIR ? "/" : "");
    }
    closedir(dir);
    printf("  (%d entries)\r\n", n);
  }
  fabgl::FileBrowser::unmountSDCard();
}


// draws where the screen is touched and prints raw and display coordinates
static void testTouch()
{
  auto touch = fabgl::touchScreen();
  if (!touch) {
    printf("Touch controller not found\r\n");
    return;
  }
  Canvas cv(&DisplayController);
  cv.setBrushColor(Color::Black);
  cv.clear();
  cv.selectFont(&fabgl::FONT_8x8);
  cv.setPenColor(Color::BrightWhite);
  cv.drawText(4, 4, "TL");
  cv.drawText(cv.getWidth() - 20, 4, "TR");
  cv.drawText(4, cv.getHeight() - 12, "BL");
  cv.drawText(cv.getWidth() - 20, cv.getHeight() - 12, "BR");
  cv.drawText(cv.getWidth() / 2 - 64, cv.getHeight() / 2, "Touch test (30 s)");
  printf("Touch test: touch the corners. %s, chip ID 0x%02x\r\n", touch->name(), touch->chipID());
  int64_t end = esp_timer_get_time() + 30000000;
  int lastX = -1, lastY = -1;
  int color = 0;
  bool wasTouched = false;
  while (esp_timer_get_time() < end) {
    int x, y;
    bool t = touch->touched(&x, &y);
    if (t) {
      if (!wasTouched)
        color = (color + 1) % 6;
      cv.setBrushColor((Color) (9 + color));
      cv.fillEllipse(x, y, 7, 7);
      if (x != lastX || y != lastY) {
        int rx = -1, ry = -1;
        touch->readRaw(&rx, &ry);
        printf("raw %4d %4d -> %3d %3d\r\n", rx, ry, x, y);
        lastX = x;
        lastY = y;
      }
    }
    wasTouched = t;
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  printf("Touch test done\r\n");
}


extern "C" void app_main()
{
  Console.begin();
  vTaskDelay(pdMS_TO_TICKS(500));
  printf("\r\n\nReset\r\n");

  printf("Board: %s\r\n", fabgl::Board::name());

  // FNK0104: ST7796 480x320, FNK0115: RGB panel 800x480
  DisplayController.begin();
  DisplayController.setResolution(nullptr);

  drawTestScreen();

  PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1);
  auto mouse = PS2Controller.mouse();
  mouse->setupAbsolutePositioner(DisplayController.getViewPortWidth(), DisplayController.getViewPortHeight(), false, &DisplayController);
  DisplayController.setMouseCursor(CursorName::CursorPointerShadowed);

  // touch screen of the board (FT6336 or GT911): moves the mouse pointer
  if (fabgl::beginTouchScreen(&DisplayController, mouse))
    printf("Touch: %s, chip ID 0x%02x\r\n", fabgl::touchScreen()->name(), fabgl::touchScreen()->chipID());

  printHelp();
  printInfo();

  int backlight = 0;
  bool upsideDown = false;
  static const int BacklightLevels[4] = { 255, 128, 32, 0 };

  while (true) {
    if (Console.available() > 0) {
      switch (Console.read()) {
        case 'h': printHelp();         break;
        case 't': drawTestScreen();    break;
        case 'i': printInfo();         break;
        case 'f': testFill();          break;
        case 'r': testRects();         break;
        case 'x': testText();          break;
        case 'a': testAnimation();     break;
        case 'p': testPalette();       break;
        case 's': testScroll();        break;
        case 'o': testTouch();         break;
        case 'm': testSound();         break;
        case 'd': testSD();            break;
        case 'u':
          upsideDown = !upsideDown;
          DisplayController.setUpsideDown(upsideDown);
          if (fabgl::touchScreen())
            fabgl::touchScreen()->setTransform(&DisplayController);
          drawTestScreen();
          printf("Upside down: %s\r\n", upsideDown ? "on" : "off");
          break;
        case 'b':
          backlight = (backlight + 1) % 4;
          DisplayController.setBacklight(BacklightLevels[backlight]);
          printf("Backlight: %d\r\n", BacklightLevels[backlight]);
          break;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
