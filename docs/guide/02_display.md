Choosing and configuring a display controller {#guide_display}
=============================================

[TOC]

# Available controllers {#display_controllers}

All bitmapped controllers derive from fabgl::BitmappedDisplayController and can be used with fabgl::Canvas,
fabgl::Terminal and fabgl::uiApp. They differ in the number of colors, in the memory used by the frame
buffer and in the CPU time needed to generate the signal.

| Controller | Output | Colors | Frame buffer | Frame buffer at 640x480 | CPU usage at 640x480 |
|---|---|---|---|---|---|
| fabgl::VGAController | VGA | 64 (8 with 5 GPIOs) | 1 byte per pixel | 300 KB (too large: use lower resolutions) | no signal generation load (DMA) |
| fabgl::VGA16Controller | VGA | 16 from a 64-color palette | 4 bits per pixel | about 153 KB | up to 19% of one core |
| fabgl::VGA8Controller | VGA | 8 from a 64-color palette | 3 bits per pixel | about 113 KB | up to 23% of one core |
| fabgl::VGA4Controller | VGA | 4 from a 64-color palette | 2 bits per pixel | about 75 KB | up to 11% of one core |
| fabgl::VGA2Controller | VGA | 2 from a 64-color palette | 1 bit per pixel | about 40 KB | up to 10% of one core |
| fabgl::VGATextController | VGA | 16, text only | character map | less than 50 KB in total | up to 30% of one core |
| fabgl::VGADirectController | VGA | 64 | none: you draw each scanline | a few scanline buffers | depends on your callback |
| fabgl::CVBS16Controller | PAL/NTSC composite | 16 from a palette | 4 bits per pixel | depends on the mode | depends on the mode |
| fabgl::TFT16Controller | SPI TFT panel or 16 bit RGB panel | 16 from a 65536-color palette | 4 bits per pixel | 75 KB at 480x320, 188 KB at 800x480 (PSRAM) | SPI: only for the changed areas (see @ref display_tft) |
| fabgl::TFTController | SPI TFT panel or 16 bit RGB panel | 65536 | 16 bits per pixel | 300 KB at 480x320, 750 KB at 800x480 (PSRAM) | SPI: only for the changed areas |

How to choose:
- **Many colors at low resolution** (games, 320x200, 400x300): fabgl::VGAController.
- **High resolution user interfaces and terminals** (640x480 and above): fabgl::VGA16Controller, or
  fabgl::VGA2Controller / fabgl::VGA4Controller when memory is tight (WiFi, large applications).
- **Text only, maximum free memory**: fabgl::VGATextController (no Canvas, fixed 640x480, 80 columns).
- **Effects generated on the fly** (racing games, demos): fabgl::VGADirectController.
- **TV output**: fabgl::CVBS16Controller.
- **TFT panel** (ESP32-S3 boards): fabgl::TFT16Controller, or fabgl::TFTController for pictures and terminals with many colors.

Only one display controller can be active at a time.


# GPIOs {#display_gpios}

VGA controllers offer three `begin()` overloads:

```cpp
DisplayController.begin();                       // 64 colors, default pinout:
                                                 // R = 22/21, G = 19/18, B = 5/4, HSync = 23, VSync = 15
DisplayController.begin(GPIO_NUM_22, GPIO_NUM_21, GPIO_NUM_19, GPIO_NUM_18,
                        GPIO_NUM_5, GPIO_NUM_4, GPIO_NUM_23, GPIO_NUM_15);  // 64 colors, custom pinout
DisplayController.begin(GPIO_NUM_22, GPIO_NUM_19, GPIO_NUM_5,
                        GPIO_NUM_23, GPIO_NUM_15);                          // 8 colors, 5 GPIOs
```

The default pinout matches the TTGO VGA32 board. See @ref confVGA for the
resistor DAC schematic.

fabgl::CVBS16Controller uses one DAC output, for example `DisplayController.begin(GPIO_NUM_25)`.


# Resolutions and modelines {#display_resolution}

The resolution is set with `setResolution()`, using a Linux-style modeline. fabglconf.h defines ready-made
modelines, such as `VGA_320x200_75Hz`, `VGA_400x300_60Hz`, `VGA_640x350_70Hz`, `VGA_640x480_60Hz`,
`SVGA_800x600_56Hz` and `SVGA_1024x768_60Hz`:

```cpp
DisplayController.setResolution(VGA_640x480_60Hz);

// custom modeline
DisplayController.setResolution("\"640x480@60Hz\" 25.175 640 656 752 800 480 490 492 525 -HSync -VSync");
```

The optional `viewPortWidth` and `viewPortHeight` parameters reduce the drawable area (and the memory used)
while keeping the timings of the full resolution. The `ModelineStudio` app lets you tune modelines
interactively; once a good position is found, `moveScreen()` and `shrinkScreen()` can be used to adjust the image
on a specific monitor.

Composite modes are selected by name: "P-PAL-B", "I-PAL-B", "P-NTSC-M", "I-NTSC-M" and their "-WIDE"
variants ("P" = progressive, "I" = interlaced).

## 60 Hz only displays {#display_force60hz}

Many VGA-to-HDMI converters, TVs and some monitors accept only the standard 60 Hz timings: the 70 Hz and 75 Hz
modes (`VGA_320x200_75Hz`, `VGA_640x350_70HzAlt1`, `VGA_640x400_70Hz`...) give "no signal". With
`fabgl::VGABaseController::setForce60Hz()` (or `CONFIG_FABGL_VGA_FORCE_60HZ` in menuconfig, component "FabGL"),
`setResolution()` replaces a mode above 60 Hz with the smallest standard 60 Hz mode that contains the viewport
(`QVGA_320x240_60Hz`, `VGA_640x240_60Hz` for double scan modes, `VGA_640x480_60Hz`, `SVGA_800x600_60Hz`,
`SVGA_1024x768_60Hz`):

```cpp
fabgl::VGABaseController::setForce60Hz(true);        // before setResolution()
DisplayController.setResolution(VGA_320x200_75Hz);  // 320x240@60Hz, viewport 320x200 centered
```

The viewport keeps the requested size (by default the visible area of the original mode), so the application
draws as before, with black borders around it. `getScreenWidth()` / `getScreenHeight()` return the size of the
new mode: code that needs the drawing area (for example the last line in a `fabgl::VGADirectController` callback)
must use `getViewPortWidth()` / `getViewPortHeight()`. The new mode can have a higher pixel clock (a 720 pixel wide
mode becomes 800x600): check the drawing speed of demanding apps.


# Double buffering {#display_doublebuffer}

Pass `doubleBuffered = true` to `setResolution()` to allocate a second frame buffer. Drawing then always happens
on the back buffer, and fabgl::Canvas::swapBuffers() shows it at the next vertical retrace:

```cpp
DisplayController.setResolution(VGA_320x200_75Hz, -1, -1, true);
fabgl::Canvas cv(&DisplayController);

while (true) {
  cv.clear();
  // ... draw the whole frame ...
  cv.swapBuffers();
}
```

Double buffering doubles the frame buffer memory, so it is practical only at low resolutions.


# Frame buffer in PSRAM {#display_psram}

The palette-based VGA controllers (fabgl::VGA2Controller, fabgl::VGA4Controller, fabgl::VGA8Controller,
fabgl::VGA16Controller) never let the DMA read the frame buffer: the video interrupt converts a few lines at a
time into small line buffers in internal RAM, and the DMA sends those. So the frame buffer itself can live in
PSRAM, freeing most of the internal RAM it would use. This is an option, off by default:

```cpp
DisplayController.begin();
DisplayController.setFrameBufferCaps(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);   // before setResolution()
DisplayController.setResolution(VGA_640x480_60Hz);
if (!DisplayController.isFrameBufferInPSRAM())
  printf("no PSRAM: frame buffer in internal RAM\n");
```

Requirements: a board with PSRAM, `CONFIG_SPIRAM_USE_CAPS_ALLOC=y` or `CONFIG_SPIRAM_USE_MALLOC=y` in
sdkconfig.defaults (not `CONFIG_SPIRAM_USE_MEMMAP`), and PSRAM at 80 MHz (`CONFIG_SPIRAM_SPEED_80M=y`, with
`CONFIG_ESPTOOLPY_FLASHMODE_QIO=y` and `CONFIG_ESPTOOLPY_FLASHFREQ_80M=y`). At 40 MHz the PSRAM is too slow
for 640x480 with 16 colors. Without PSRAM the frame buffer is allocated in internal RAM as usual.

The price is CPU time and drawing speed. Measured on a TTGO VGA32 (PSRAM at 80 MHz):

| Mode | Frame buffer | Video interrupt (% of core 1) | 2000 filled rectangles | Internal RAM free |
|---|---|---|---|---|
| 640x480, 16 colors | internal RAM | 23% | 0.5 s | 93 KB |
| 640x480, 16 colors | PSRAM | 56% | 1.9 s | 251 KB |
| 640x480, 16 colors, Bluetooth keyboard in use | PSRAM | 60-73% | - | 124 KB |
| 800x600, 4 colors | PSRAM | 46% | 1.5 s | 244 KB |
| 1024x768, 4 colors | PSRAM | 72% | 1.7 s | 238 KB |
| 1024x768, 2 colors | PSRAM | 47% | 1.6 s | 238 KB |

800x600 with 16 colors is too much (the video interrupt takes almost the whole core).

The rectangles were drawn on core 0 (see below: now the drawing runs on core 1, sharing it with the video interrupt).

What the controller does with the frame buffer in PSRAM:
- **Half of the PSRAM.** With two cores and more than 2 MB of PSRAM the cache works in low/high mode: each 2 MB
  half is cached by a different CPU cache. The frame buffer is allocated in the half cached together with the video
  core (core 1: the high half), the free part of the low half being reserved for a moment. In the low half the
  video interrupt was slowed down by everything core 0 does: with WiFi connected (WiFi code is read from the flash,
  and flash and PSRAM share the SPI bus) the longest interrupt calls went from 87K to 200K cycles, the lines came
  out late and the screen flickered (measured on an ESP32-SBC-FabGL).
- **Drawing on the video core.** Primitives are drawn by a task on the video core instead of the other core:
  writes into the PSRAM from core 0 while the interrupt read it made the screen flicker whenever the UI was repainted.
  On the same core the interrupt simply preempts the drawing.
- **32 line buffers** instead of 4 (20 KB of internal RAM at 640 pixels, VGAPalettedController::PSRAMLinesCount):
  the video interrupt prepares 16 lines in advance, absorbing the slower periods of the PSRAM.
- **Flash accesses.** While the flash cache is disabled (reads and writes of NVS, SPIFFS or the flash) the PSRAM
  cannot be read. The video interrupt is allocated without `ESP_INTR_FLAG_IRAM`, so IDF holds it off before
  disabling the cache (as an IRAM interrupt it could be reading the PSRAM at that moment: crash "Cache disabled but
  cached memory region accessed"). Meanwhile the DMA shows the last prepared lines again: many flash accesses in a
  row (mounting SPIFFS, formatting it) make the screen flicker until they end. Do them before the video starts when
  possible (@ref app_FileBrowser "FileBrowser" mounts the SD card and SPIFFS before setResolution()).

Notes:
- If the application uses a PSRAM buffer heavily from core 0 in the same half as the frame buffer, the video
  interrupt slows down (56% -> 84% of core 1 in a test; 66% when the buffer was in the other half).
- Good for user interfaces that need internal RAM for WiFi or Bluetooth (the
  @ref app_GraphicalUserInterface "GraphicalUserInterface", @ref app_FileBrowser "FileBrowser" and
  @ref app_Synth "Synth" apps use it when the board has PSRAM); not suited to games or animations
  (slower drawing), nor to the emulators, which already use the PSRAM themselves.


# Changing mode at run time {#display_modes}

fabgl::DisplayModes switches a running fabgl::Display16Controller to other resolutions and numbers of colors, and back.
The `screen` command of FabBASIC uses it (see @ref basic_runtime):

```cpp
fabgl::Display16Controller DisplayController;   // begin() and setResolution() (or beginDisplay16()) already called

fabgl::DisplayModes modes(&DisplayController);

for (int i = 0; i < modes.count(); ++i)
  printf("%d x %d, %d colors\n", modes.get(i).width, modes.get(i).height, modes.get(i).colors);

if (modes.set(1024, 768, 2)) {                  // at least 2 colors
  fabgl::Canvas canvas(modes.display());        // the controller of the new mode
  canvas.setPenColor(modes.drawingColor(1));    // color of the palette entry 1
  canvas.drawLine(0, 0, canvas.getWidth() - 1, canvas.getHeight() - 1);
  canvas.waitCompletion();
}
modes.restore();                                // starting mode, DisplayController is in use again
```

| VGA resolution | Colors |
|---|---|
| 320x240, 400x300, 512x384, 640x480 | 16, 8, 4, 2 |
| 800x600, 1024x768 | 4, 2 |
| 1280x720, 1280x768 (50 Hz) | 2 |

- On VGA the modes with fewer than 16 colors use a temporary fabgl::VGA2Controller, fabgl::VGA4Controller or
  fabgl::VGA8Controller on the same GPIOs: always draw on display(), and create the canvas again after every change.
  Stop the drawing, remove the sprites and the mouse cursor before changing mode.
- The frame buffer goes in internal RAM when at least 60 KB (see fabgl::DisplayModes::setInternalReserve()) remain free, otherwise in PSRAM (the height is then a
  multiple of 32 lines). Without PSRAM the frame buffers over 128 KB are not listed. set() returns false, with the starting mode
  back, when the memory is not enough.
- The number of colors is limited by the load of the video interrupt with the frame buffer in PSRAM (see @ref display_psram).
- On a TFT the same controller is used, with the sizes that fit the panel.
- For a GUI: fabgl::uiDarkTheme::setupPalette() accepts a DisplayModes object with 16, 4 or 2 colors. Close the
  application (fabgl::uiApp::quit()), change the mode and run it again on display(). A monitor may not show a mode: ask
  for a confirmation and go back when it doesn't arrive, like the Options of @ref app_FabBASIC.

# Palettes {#display_palette}

Palette-based controllers (VGA2/4/8/16 and CVBS16) map each pixel to a palette entry. Drawing with an RGB888
color selects the nearest palette entry. The palette can be changed with `setPaletteItem()`:

```cpp
DisplayController.setPaletteItem(0, RGB888(0, 0, 64));   // dark blue background
```

Changing a palette entry immediately changes all the pixels that use it.


# TFT displays {#display_tft}

fabgl::TFT16Controller drives SPI TFT panels with a MIPI DCS command set (currently the ST7796, 320x480; tested on
the Freenove ESP32-S3 Display FNK0104S) and 16 bit parallel RGB panels of the ESP32-S3 LCD peripheral (tested on the
800x480 panel of the Freenove FNK0115Q). begin() without parameters takes the display of the board detected by
fabgl::Board. The frame buffer is in the ESP32 memory, 4 bits per pixel like
fabgl::VGA16Controller, and drawing works the same way (Canvas, Terminal, uiApp, sprites, mouse pointer).
A background task draws the queued primitives and sends to the panel only the changed areas (blocks of 16 columns of
each row, grouped in rectangles), converted to 16 bit RGB565 with DMA; it goes on drawing while the DMA sends, so
many small changes (text, scrolling) end up in one update.

```cpp
fabgl::TFT16Controller DisplayController;

DisplayController.begin();                       // display of the board (FNK0104S: ST7796, FNK0115Q: RGB 800x480)
DisplayController.setResolution(TFT_480x320);    // SPI panels: landscape (TFT_320x480 = portrait)
DisplayController.setResolution(nullptr);        // the whole panel, landscape
```

Other boards: `begin(fabgl::TFTPanel_ST7796, bus)` with a fabgl::TFTBusConfig (SPI host, pins, clock, backlight), or
`begin(rgbConfig)` with a fabgl::TFTRGBPanelConfig (size, timings, pins). RGB panels:
- the panel is refreshed continuously (13 MHz pixel clock on the FNK0115Q): two bounce buffers of 10 lines are
  converted from the 4 bit frame buffer in the LCD interrupt, so there is no full 16 bit frame in memory and every
  change shows at the next refresh;
- the frame buffer goes in PSRAM by default (188 KB at 800x480; setFrameBufferCaps() to change it);
- the size is the panel size (landscape only, no setUpsideDown()); a smaller viewport is centered;
- swapBuffers() (double buffering) waits for the vertical sync.
Differences from the VGA controllers:
- there is no vertical retrace: fast animations can show some tearing. TFTBaseController::waitUpdate() waits
  until the changes are on the panel;
- the palette items can have any RGB color (65536 colors), but drawing colors keep selecting the items of the
  default palette, like VGA16Controller (Color::Red draws with item 1, whatever its color);
- SPI panels: the speed depends on the SPI clock: at 80 MHz (the maximum of the ESP32-S3 SPI, already above the ST7796
  specification) a full 480x320 screen takes 31.5 ms (31 fps), small changes much less (8 moving balls: 255 fps);
- TFTBaseController::setUpsideDown() rotates by 180 degrees, TFTBaseController::setBacklight() dims the backlight;
- code that writes the frame buffer directly (getScanline()) must call TFTBaseController::markDirty() (SPI panels).

fabgl::TFTController has the same functions, with 65536 colors instead of a palette: every pixel is a 16 bit RGB565 value,
so the frame buffer is four times larger (in PSRAM by default) and full screen fills and scrolling are slower. Colors
given as RGB888 are drawn with all their bits; bitmaps of the RGBA2222 format keep their 64 colors. fabgl::Terminal shows
the 256 color and 24 bit color sequences with their real colors on it (@ref terminal_colors).

A game written for a small VGA resolution can keep its layout: with TFTBaseController::setAutoZoom() a viewport smaller than
the panel is enlarged 1.5, 2, 3 or 4 times (the largest that fits). At 1.5 the added pixels have the mean color of their
neighbors. @ref app_SpaceInvaders uses it:

```cpp
fabgl::TFTController DisplayController;

DisplayController.begin();
DisplayController.setAutoZoom(true);
DisplayController.setResolution(nullptr, 320, 200);   // 480x300 on 480x320, 640x400 on 800x480
```

See @ref app_TFTTest and, for fabgl::TFTController, @ref app_AnsiTerminal.

## One source for VGA and TFT {#display_16}

fabgl::Display16Controller is fabgl::VGA16Controller on ESP32 and fabgl::TFT16Controller on targets without VGA
(ESP32-S3): same drawing functions, palette and frame buffer format. fabgl::beginDisplay16() starts it: the VGA
modeline and viewport are used on ESP32; on ESP32-S3 a panel that contains the VGA size (the 800x480 of the FNK0115Q)
shows that size centered, so the VGA layout of the application is kept, a smaller panel (the 480x320 of the
FNK0104S) is used whole; a null modeline asks for the whole panel. Check getViewPortWidth() / getViewPortHeight()
for the size you got and choose the layout at runtime. fabgl::beginTouchScreen() starts the touch screen of a TFT board: a uiApp then takes its fingers
(pointer-less, @ref input_touch_gui); on VGA it does nothing. `FABGL_DISPLAY16_IS_TFT` tells which one is used.

```cpp
fabgl::Display16Controller DisplayController;
fabgl::PS2Controller       PS2Controller;

void app_main()
{
  PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1, KbdMode::GenerateVirtualKeys);
  fabgl::beginDisplay16(&DisplayController, VGA_640x480_60Hz);   // VGA 640x480, TFT 640x480 (800x480 panel) or 480x320
  fabgl::beginTouchScreen(&DisplayController);                   // TFT boards: the GUI is driven by the fingers
  ...
}
```

Used by @ref app_GraphicalUserInterface, @ref app_FileBrowser, @ref app_Synth and @ref app_DrumMachine.

## Monochrome frames on a TFT {#display_monoview}

fabgl::MonoFrameView shows a 1 bit per pixel frame buffer, such as the screen of an emulated machine, on a
fabgl::TFT16Controller. Its task compares each frame with the last one shown and converts only the changed lines.
In MonoFrameViewMode::Fit a frame larger than the display (up to twice its size) is scaled down with gray levels
(box filter), in MonoFrameViewMode::OneToOne a window of the display size follows a point of interest such as the
mouse pointer; a display larger than the frame shows it 1:1, centered (Macintosh screen on the 800x480 panel).
disable() / enable() let other code (a menu) use the display meanwhile.

```cpp
fabgl::MonoFrameView view;
view.begin(&DisplayController, 512, 342);         // Macintosh screen on a 480x320 TFT
view.enable();
// for each emulated frame:
view.present(frameBuffer, pointerX, pointerY);
```

See @ref app_MacEmulator.

## Emulated video adapters on a TFT {#display_scanlineview}

fabgl::ScanlineView has the drawing contract of fabgl::VGADirectController (a callback fills lines of raw pixels,
called in order from line 0 at every frame) and shows the result on a fabgl::TFTBaseController. Its task renders up
to 30 frames per second into a frame in PSRAM, converts only the lines that changed and shows the frame with
TFTBaseController::setExternalFrame(): the controller keeps its own frame buffer for the user interface, and
`setExternalFrame(nullptr)` shows it again. setResolution() gives the size of the source and its display size (320x200
modes are shown as 640x400): when the display size fits the panel pixels are repeated, when only the source fits it
is shown 1:1, otherwise it is reduced with a box filter keeping the aspect ratio. setActiveArea() selects the part of
the source that holds the picture.

```cpp
fabgl::ScanlineView view;
view.setDisplay(&DisplayController);              // started TFT16Controller
view.setDrawScanlineCallback(drawScanline, arg);
view.setScanlinesPerCallBack(2);
view.setResolution(320, 200, 640, 400);
view.run();
// ...
view.end();
DisplayController.setExternalFrame(nullptr);       // back to the user interface
```

fabgl::GraphicsAdapter uses it on ESP32-S3 (GraphicsAdapter::setDisplay()). See @ref app_PCEmulator.
