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
 * FabBASICRunner: runs a FabBASIC program at power on, without the editor of the FabBASIC app.
 *
 * The program is the string Program below ("Snaker", the snake game). The comments in app_main() show how to load
 * it from the SD card instead, how to give the program the SD card (open, dirlist, chdir...) and how to connect to
 * a WiFi network (httpget, download, webstart, mqttconnect...).
 *
 * ESP32: VGA output, PS/2 keyboard (and mouse), sound on the DAC.
 * ESP32-S3 (Freenove ESP32-S3 Display FNK0104 / FNK0115): TFT display, Bluetooth LE keyboard and mouse, I2S sound.
 */


// The BASIC program run at start (the line numbers of the errors count from the line of this declaration)
static char const * Program = R"BASIC(' Snaker - by Fabrizio Di Vittorio - FabGL2
' The snake eats the apples and grows longer: don't hit the walls or
' your own tail. Arrow keys (or W A S D) turn, P pauses, ESC goes
' back to the title screen.

' ---- field geometry (any screen size) ----
cell = 16
if width < 640 then cell = 12
top = cell * 2                          ' score bar height
fw = width \ cell - 2                   ' field size in cells, walls excluded
fh = (height - top) \ cell - 2
ox = (width - fw * cell) \ 2            ' screen position of the cell 0, 0
oy = top + (height - top - fh * cell) \ 2
maxlen = fw * fh

' ---- game state ----
dim bx[maxlen], by[maxlen]              ' body cells: ring buffer, tail -> head
dim busy[maxlen] as int8                ' 1 where the body is (fast collision test)
dim qx[1], qy[1]                        ' turns typed and not done yet (max 2)
qn = 0
head = 0 : tail = 0 : size = 0
dx = 1 : dy = 0
ax = 0 : ay = 0                         ' apple
score = 0 : best = 0 : level = 1 : apples = 0 : speed = 0
paused = false

sub DrawCell(x, y, c)
  local px = ox + x * cell, py = oy + y * cell
  fillrect px + 1, py + 1, px + cell - 2, py + cell - 2, c
end sub

sub DrawHead(x, y)
  local px = ox + x * cell, py = oy + y * cell, e = cell \ 4
  fillrect px, py, px + cell - 1, py + cell - 1, black      ' clears the apple
  fillrect px + 1, py + 1, px + cell - 2, py + cell - 2, brightgreen
  ' eyes, looking where the snake goes
  local cx = px + cell \ 2 + dx * e, cy = py + cell \ 2 + dy * e
  fillrect cx - dy * e - 1, cy - dx * e - 1, cx - dy * e, cy - dx * e, black
  fillrect cx + dy * e - 1, cy + dx * e - 1, cx + dy * e, cy + dx * e, black
end sub

sub DrawApple(x, y)
  local px = ox + x * cell, py = oy + y * cell, r = cell \ 2 - 2
  fillcircle px + cell \ 2, py + cell \ 2 + 1, r, brightred
  fillrect px + cell \ 2, py, px + cell \ 2 + 2, py + 2, brightgreen
end sub

sub DrawField
  cls
  fillrect ox - cell, oy - cell, ox + fw * cell + cell - 1, oy + fh * cell + cell - 1, blue
  rect ox - cell, oy - cell, ox + fw * cell + cell - 1, oy + fh * cell + cell - 1, brightblue
  fillrect ox, oy, ox + fw * cell - 1, oy + fh * cell - 1, black
  rect ox - 1, oy - 1, ox + fw * cell, oy + fh * cell, brightblue
end sub

sub ShowScore
  fillrect 0, 0, width - 1, top - 4, gray
  font 3
  local y = (top - 4 - textheight) \ 2
  text cell, y, "SNAKER", brightyellow
  if paused then
    ctext y, "PAUSED - P to continue", brightwhite
  else
    ctext y, "Score {score}   Level {level}", brightwhite
  end if
  local s = "Best {best}"
  text width - cell - textwidth(s), y, s, brightcyan
end sub

sub PlaceApple
  do
    ax = rnd(fw)
    ay = rnd(fh)
  loop while busy[ay * fw + ax]
  DrawApple ax, ay
end sub

' adds a turn to the queue: no reverse, no repeated direction
sub Turn(x, y)
  local lx = dx, ly = dy
  if qn > 0 then lx = qx[qn - 1] : ly = qy[qn - 1]
  if qn < 2 andalso x <> -lx andalso y <> -ly andalso (x <> lx or y <> ly) then
    qx[qn] = x : qy[qn] = y
    qn += 1
  end if
end sub

sub Title
  DrawField
  ' a decorative snake chasing an apple
  local y = fh \ 2 + 3, x
  for x = fw \ 2 - 6 to fw \ 2 + 3
    DrawCell x, y, green
  next
  dx = 1 : dy = 0
  DrawHead fw \ 2 + 4, y
  DrawApple fw \ 2 + 7, y
  font 7
  ctext oy + cell * 2, "SNAKER", brightgreen
  font 3
  ctext oy + cell * 5, "Eat the apples, grow, don't bite yourself!", brightwhite
  ctext oy + cell * 6 + 4, "Arrow keys or W A S D to turn, P to pause", white
  ctext oy + fh * cell - cell * 2, "by Fabrizio Di Vittorio - FabGL2", gray
  local k = "", t = millis, blink = true, c
  do
    if millis >= t then
      if blink then c = brightyellow else c = black
      ctext oy + cell * 9, "Press ENTER to play", c
      blink = not blink
      t = millis + 500
    end if
    k = inkey
    delay 10
  loop until k = "ENTER" or k = "SPACE"
end sub

' plays until the snake crashes; returns false when ESC has been pressed
function PlayGame
  local i, k, nx, ny, eat
  DrawField
  for i = 0 to maxlen - 1 : busy[i] = 0 : next
  ' a snake of 4 cells in the middle, going right
  size = 4 : tail = 0 : head = size - 1
  for i = 0 to size - 1
    bx[i] = fw \ 2 - size + i : by[i] = fh \ 2
    busy[by[i] * fw + bx[i]] = 1
    DrawCell bx[i], by[i], green
  next
  dx = 1 : dy = 0 : qn = 0
  DrawHead bx[head], by[head]
  score = 0 : level = 1 : apples = 0 : speed = 140 : paused = false
  ShowScore
  PlaceApple
  do
    ' keys
    do
      k = ucase(inkey)
      select case k
        case "UP", "W"    : Turn 0, -1
        case "DOWN", "S"  : Turn 0, 1
        case "LEFT", "A"  : Turn -1, 0
        case "RIGHT", "D" : Turn 1, 0
        case "ESC"        : return false
        case "P"
          paused = true : ShowScore
          do : k = ucase(getkey) : loop until k = "P" or k = "ESC"
          if k = "ESC" then return false
          paused = false : ShowScore
      end select
    loop until k = ""
    ' next turn
    if qn > 0 then
      dx = qx[0] : dy = qy[0]
      qx[0] = qx[1] : qy[0] = qy[1]
      qn -= 1
    end if
    nx = bx[head] + dx
    ny = by[head] + dy
    if nx < 0 or ny < 0 or nx >= fw or ny >= fh then exit do
    eat = (nx = ax and ny = ay)
    if not eat then
      ' the tail moves away (before the test: the head may take its place)
      busy[by[tail] * fw + bx[tail]] = 0
      DrawCell bx[tail], by[tail], black
      tail = (tail + 1) mod maxlen
      size -= 1
    end if
    if busy[ny * fw + nx] then exit do
    DrawCell bx[head], by[head], green
    head = (head + 1) mod maxlen
    bx[head] = nx : by[head] = ny
    busy[ny * fw + nx] = 1
    size += 1
    DrawHead nx, ny
    if eat then
      score += 10 * level
      apples += 1
      if score > best then best = score
      if apples mod 5 = 0 then
        level += 1
        speed = max(50, speed - 15)
        play "T240 O5 L16 C E G > C"
      else
        sound 1200, 40, 80, 1
      end if
      ShowScore
      if size = maxlen then exit do
      PlaceApple
    end if
    delay speed
  loop
  ' crash
  DrawCell bx[head], by[head], brightred
  sound 150, 300, 100, 3
  delay 300
  play "T180 O3 L8 E D C < G2"
  font 3
  local msg = "ENTER play again - ESC title"
  local w = textwidth(msg) + cell * 2, h = cell * 5, x0 = (width - w) \ 2, y0 = oy + (fh * cell - h) \ 2
  fillrect x0, y0, x0 + w, y0 + h, red
  rect x0, y0, x0 + w, y0 + h, brightwhite
  font 5
  if size = maxlen then ctext y0 + cell, "YOU WIN!", brightyellow else ctext y0 + cell, "GAME OVER", brightyellow
  font 3
  ctext y0 + h - cell * 2, msg, brightwhite
  do : k = getkey : loop until k = "ENTER" or k = "SPACE" or k = "ESC"
  return k <> "ESC"
end function

randomize timer
do
  Title
  while PlayGame : wend
loop
)BASIC";



#include "esp_heap_caps.h"
#include <stdio.h>
#include <stdlib.h>

#include "fabgl.h"
#include "scripting/basicruntime.h"
// #include "network/downloader.h"    // fabgl::WiFiManager: needed only for the WiFi (see app_main())


// 16 colors: VGA (ESP32) or TFT (ESP32-S3)
fabgl::Display16Controller DisplayController;
fabgl::PS2Controller       PS2Controller;
fabgl::SoundGenerator      soundGenerator;
fabgl::BasicRuntime        runtime;

// WiFi (see app_main()): the credentials are kept in this NVS namespace
// fabgl::Preferences         preferences;
// fabgl::WiFiManager         wifi(&preferences);


// the error message, on the serial console and on the screen
static void showError(char const * what)
{
  auto & basic = runtime.basic();
  char msg[200];
  snprintf(msg, sizeof(msg), "%s error at line %d: %s\n", what, basic.errorLine(), basic.errorMessage());
  printf("%s", msg);
  runtime.print(msg);
  runtime.print("Press a key to restart\n");
  runtime.waitKey();
}


extern "C" void app_main()
{
  char const * source = Program;

  // ---- SD card for the BASIC program (open, dirlist, chdir, download...) ----
  // Mount it here, before the display (ESP32: the VGA frame buffer in PSRAM can't be read while the flash or the SD
  // card are accessed at mount time). SPI on ESP32 (MISO 16 (2 for PICO-D4), MOSI 17 (12 for PICO-D4), CLK 14,
  // CS 13), SDMMC or SPI on ESP32-S3 (pins of the detected board). false = never format the card.
  //
  //   FileBrowser::mountSDCard(false, "/SD");
  //
  // and below, after the other runtime settings: relative paths of the program refer to this folder
  //
  //   runtime.setBasePath("/SD");

  // ---- Program loaded from the SD card instead of the string Program (needs the SD card mounted above) ----
  //
  //   if (FILE * f = fopen("/SD/snaker.bas", "rb")) {
  //     fseek(f, 0, SEEK_END);
  //     long size = ftell(f);
  //     fseek(f, 0, SEEK_SET);
  //     char * text = (char *) malloc(size + 1);
  //     if (text) {
  //       text[fread(text, 1, size, f)] = 0;
  //       source = text;    // compiled below, never freed: the program runs until power off
  //     }
  //     fclose(f);
  //   }

  // ---- WiFi network for the BASIC program (httpget, download, webstart, mqttconnect, llmask...) ----
  // Uncomment the include of network/downloader.h and the preferences/wifi globals at the top, then:
  //
  //   preferences.begin("FabBASICRunner", false);
  //   wifi.setCredentials("MyNetwork", "MyPassword");   // saved in NVS: once is enough
  //   if (!wifi.connect())                               // connects with the saved credentials
  //     printf("WiFi connection failed\n");
  //
  // and below: runtime.setWiFiManager(&wifi). Without connect() here the program connects by itself at the first
  // network command (or with the "wifi" command, which can also set the credentials).

  // keyboard (and mouse): PS/2 on ESP32, Bluetooth LE on ESP32-S3. The virtual keys queue is needed by inkey/getkey
  PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1, KbdMode::CreateVirtualKeysQueue);

  // display. VGA: 640x480 with the frame buffer in PSRAM (sdkconfig.defaults.esp32), else 400x300 in internal RAM
  // (room for WiFi and HTTPS). TFT: the whole panel (480x320, 800x480), frame buffer in PSRAM for the same reason
  #if FABGL_DISPLAY16_IS_TFT
  DisplayController.setFrameBufferCaps(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  fabgl::beginDisplay16(&DisplayController, nullptr);
  #else
  bool const psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM) > 256 * 1024;
  if (psram)
    DisplayController.setFrameBufferCaps(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  fabgl::beginDisplay16(&DisplayController, psram ? VGA_640x480_60Hz : VGA_400x300_60Hz);
  #endif
  printf("FabBASICRunner: screen %dx%d, internal RAM free %u\n", DisplayController.getViewPortWidth(), DisplayController.getViewPortHeight(),
         heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));

  // the interpreter: display, input devices, sound
  runtime.setDisplay(&DisplayController);
  runtime.setPaletteDisplay(&DisplayController);
  runtime.setModesDisplay(&DisplayController);     // screen command
  runtime.setKeyboard(PS2Controller.keyboard());
  runtime.setMouse(PS2Controller.mouse());
  runtime.setSoundGenerator(&soundGenerator);
  // runtime.setBasePath("/SD");       // SD card, see above
  // runtime.setWiFiManager(&wifi);    // WiFi, see above

  // compile once, then run the program again whenever it ends (end, CTRL+C, error)
  bool const compiled = runtime.compile(source);
  while (true) {
    runtime.begin();
    if (!compiled) {
      showError("Compile");
    } else {
      runtime.basic().restart();
      if (runtime.basic().run() == fabgl::BasicResult::Error)
        showError("Runtime");
    }
    runtime.end();
  }
}
