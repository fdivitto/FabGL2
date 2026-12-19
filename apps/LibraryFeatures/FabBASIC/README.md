# FabBASIC

A complete **BASIC programming environment** on the board: an IDE with a code editor with syntax coloring, an
Immediate pane for direct commands and the FabBASIC interpreter, with commands for graphics, sprites, sound, mouse, files on the SD card and network. No PC is
needed: write a program, press F5 and it runs on the VGA monitor (or the TFT display).

FabBASIC is a modern, structured BASIC: no line numbers, `SUB` and `FUNCTION` with parameters and local variables,
`IF/ELSEIF/ELSE`, `FOR`, `FOREACH`, `WHILE`, `DO/LOOP`, `REPEAT/UNTIL`, `SELECT CASE`, variable names of any length,
integers, floats, strings (with `{expression}` interpolation: `"Hello {name}, {age} years"`) and arrays. Names carry no type sign: a variable takes the type of its value, or the one
declared with `DIM name AS INTEGER|FLOAT|STRING` (parameters and function results too). The language (`fabgl::FabBasic`), its library commands (`fabgl::BasicRuntime`)
and the editor (`fabgl::uiCodeEditor`) are part of the library: your applications can use FabBASIC as their scripting
language (see the User Guide, "Scripting with FabBASIC").

**Manual (PDF):** the [FabBASIC Manual](../../../docs/fabbasic/FabBASIC_Manual.pdf) teaches programming in
FabBASIC step by step, from the first `PRINT` to games, files, web servers, MQTT and sensors, and ends with the
complete reference: every statement, command and function explained in detail with an example, and an index. The
help of the IDE (`F1`) is a quick reference.

## Screenshots

| | |
|:---:|:---:|
| ![The IDE: menus, code editor and Immediate pane](screenshots/fabbasic_1.webp)<br>The IDE: menus, code editor and Immediate pane | ![The included examples](screenshots/fabbasic_2.webp)<br>The included examples |
| ![Options](screenshots/fabbasic_6.webp)<br>Options | ![Help](screenshots/fabbasic_7.webp)<br>Help |
| ![Mandelbrot set (floating point math)](screenshots/fabbasic_3.webp)<br>Mandelbrot set (floating point math) | ![Analog clock](screenshots/fabbasic_4.webp)<br>Analog clock |
| ![Sprites](screenshots/fabbasic_5.webp)<br>Sprites | |

## Usage

The screen is the editor, with the menu bar at the top (File, Edit, View, Run, Tools, Help), the Immediate pane below
it and a status line at the bottom (cursor position, messages and errors). At the first start it shows the short Hello World
example; then it reopens the last file saved or opened (Hello World again if that file is gone).

The menus open with the mouse, with `ALT` (or `AltGr`, on keyboards without a left ALT) + the underlined letter of the title (`ALT+F`
File...) or with `F10`; arrows,
`Enter` or the underlined letter of an item choose, `ESC` closes. Every command is also a key:

| Key | Action |
|---|---|
| `F5`, `CTRL+R` | Run the program (it takes the whole screen; `CTRL+C` stops it) |
| `CTRL+S` | Save (asks the name only for a new program) |
| `F2` | Save as (file dialog on the SD card, `.bas` added when the name has no extension) |
| `CTRL+O` | Open a program from the SD card (only `.bas` files are listed and opened) |
| `CTRL+N` | New program |
| `F4` | Examples: open one of the 17 included programs |
| `CTRL+F`, `F3` | Find, find next |
| `CTRL+G` | Go to line |
| `F6` | Switch between the editor and the Immediate pane |
| `F9` | Options (see below) |
| `F1` | Help: a quick reference of the language and of every function and statement, with parameters and results (`ESC` closes it) |

The editor: arrows, `Home`/`End`, `PgUp`/`PgDn`, `CTRL`+arrows (words), `SHIFT` to select, `CTRL+A` select all,
`CTRL+C`/`X`/`V` clipboard, `CTRL+Z`/`Y` undo/redo, `CTRL+D` duplicate line, `CTRL+L` delete line, `Tab`/`SHIFT+Tab`
indent the selected lines, automatic indentation on `Enter`. The mouse selects text, the wheel scrolls, a click on the
line numbers selects a line, a double click a word. The View menu shows or hides the Immediate pane and the line
numbers.

### Immediate pane

Drag the bar above the "Immediate" title with the mouse to make the pane taller or shorter (the editor gets the rest;
the height is saved). The line at the bottom runs BASIC statements at once: type `PRINT 2 ^ 10` or `FILES` and press `Enter`; `Up`/`Down`
recall the previous lines. The statements see the SUBs, FUNCTIONs and CONSTs of the program in the editor (it is
compiled, not run) and, after a run, its variables. Statements that print (math, strings, files, network, sound)
write in the pane, `INPUT` reads the line typed at the bottom and `CLS` clears the pane; those that draw or use the
mouse (`CIRCLE`, `COLOR`, `LOCATE`, `MOUSE`...) run on the whole screen like a program. SUB and FUNCTION can't be
defined there.

A program with `GRAPHICS OFF` (usually its first line) runs in the pane too: `F5` keeps the code in view, the text
appears while the program runs and `INPUT` is typed at the bottom of the pane; when it ends the editor is back at once.
Drawing commands, `COLOR`, `LOCATE`, sprites and the mouse are compile errors in such a program. The Algorithms
example uses it.

### Options

`F9` (or Tools, Options) opens the settings, saved for the next start:

- Theme: Light (default), Dark or Blue, and the accent color (orange, cyan, violet, green)
- Editor font: Sans (proportional), Mono or Classic (VGA, default), in three sizes; line numbers on/off (off by default), automatic
  indentation, indent size (2 or 4 spaces), cursor shape (vertical line, underscore or block), Immediate pane on/off
- Keyboard layout (US, UK, German, Italian, Spanish, French, Belgian, Norwegian, Japanese)
- WiFi: scan the networks and enter the password (used by the `WIFI` command)

The Defaults button puts the default values back in the dialog. OK applies them, and also resets the height of the
Immediate pane and loads the Hello World program, now and at the next start (a changed program can be saved first). The
WiFi credentials and the files on the SD card are kept.

When the program ends, "Press a key" returns to the editor. A compile or runtime error is shown in the status line
and the line is highlighted in the editor.

A small program:

```vb
' bouncing ball
x = 100 : y = 100 : dx = 3 : dy = 2
DO
  FILLCIRCLE x, y, 10, BLACK
  x += dx : y += dy
  IF x < 10 OR x > WIDTH - 10 THEN dx = -dx : SOUND 440, 30
  IF y < 10 OR y > HEIGHT - 10 THEN dy = -dy : SOUND 660, 30
  FILLCIRCLE x, y, 10, BRIGHTYELLOW
  WAITVSYNC
LOOP UNTIL INKEY = "ESC"
```

### The included examples

| Example | Shows |
|---|---|
| Hello World | `RECT`, `FONT`, `TEXT`, `TEXTWIDTH`: a colored greeting inside a frame (opened at the first start) |
| Hello FabBASIC | variables, loops, `FUNCTION`, `SUB`, `INPUT`, `FOREACH` |
| Graphics | lines, rectangles, circles, ellipses, polygons, text, `RGB()` colors |
| Mandelbrot set | floating point math |
| Sprites | `BITMAP`, `SPRITE`, `SPRITEHIT` |
| Music | `PLAY` (music macro language), `SOUND`, a keyboard piano |
| Snake | a complete game |
| Analog clock | trigonometry, `TIME`, thick lines |
| Paint | drawing with the mouse |
| Files | `OPEN`, `PRINT #`, `LINE INPUT #`, `FILES`, `DIRLIST` |
| Network | `WIFI`, `HTTPGET`, `DOWNLOAD` |
| Algorithms | recursion, quicksort, towers of Hanoi, typed functions, `SELECT CASE` |
| Starfield | a fast animation |
| Web Server | `WEBSTART`, `WEBREQUEST`, `WEBPARAM`, `WEBRESPOND`, `WEBREDIRECT`: a page with a form that writes on the screen |
| MQTT Chat | `MQTTCONNECT`, `MQTTSUBSCRIBE`, `MQTTPUBLISH`, `MQTTRECEIVE`, `MQTTWILL`: a chat between boards through a public broker |
| Hardware I/O | `ADCVOLTAGE`, `PWM`, `PINMODE`, `PINREAD`, `I2CSCAN`: voltage graph, LED fading, button, I2C devices (set the pins at the top) |
| Serial Terminal | `UARTBEGIN`, `UARTREAD`, `UARTPRINT`: a small terminal on a UART (set the pins at the top; TX wired to RX echoes the lines) |

They live in `examples/*.bas`: `tools/make_examples.py` writes them into `main/examples.h` (run it after changing
them). Opening an example and saving it writes it to the SD card.

## The commands

Besides the language (see the User Guide or the `F1` reference):

- Console: `PRINT`, `INPUT`, `CLS`, `LOCATE`, `COLOR`, `INKEY`, `GETKEY`, `KEYDOWN(name)`
- Graphics: `PSET`, `LINE`, `RECT`, `FILLRECT`, `CIRCLE`, `FILLCIRCLE`, `ELLIPSE`, `FILLELLIPSE`, `POLYGON`,
  `FILLPOLYGON`, `TEXT`, `FONT`, `PEN`, `BRUSH`, `PENWIDTH`, `SCROLL`, `PALETTE`, `POINT()`, `WIDTH`, `HEIGHT`,
  `WAITVSYNC`; 16 colors (`BLACK`... `BRIGHTWHITE`, or 0..15) and `RGB(r, g, b)`
- Sprites: `BITMAP`, `DRAWBITMAP`, `SPRITE`, `SPRITEPOS`, `SPRITESHOW`, `SPRITEFRAME`, `SPRITEHIT()`
- Sound: `SOUND`, `PLAY`, `BEEP`, `SILENCE`
- Mouse: `MOUSE`, `MOUSEX`, `MOUSEY`, `MOUSEB`
- Files (relative paths start from `/SD`): `OPEN`, `CLOSE`, `EOF()`, `FILES`, `DIRLIST()`, `MKDIR`, `CHDIR`, `KILL`...
- Network: `WIFI`, `IPADDRESS`, `HTTPGET()`, `HTTPSTATUS`, `DOWNLOAD()`
- Web server: `WEBSTART`, `WEBREQUEST()`, `WEBMETHOD`, `WEBPATH`, `WEBPARAM()`, `WEBBODY`, `WEBRESPOND`,
  `WEBRESPONDFILE`, `WEBREDIRECT`, `WEBSTOP` (`fabgl::WebServer`)
- System: `FREEMEM()`, `MAXALLOC()`, `MINFREEMEM()`, `TOTALMEM()` (all, internal or PSRAM), `CHIPMODEL`, `CPUFREQ`,
  `UPTIME`, `RESETREASON`, `MACADDRESS`, `DISKFREE()`, `DISKSIZE()`, `RESTART`...
- Hardware: `PINMODE`, `PINWRITE`, `PINREAD()`, `ADCREAD()`, `ADCVOLTAGE()`, `PWM`, `PWMSTOP`, `I2CBEGIN`, `I2CWRITE`,
  `I2CREAD()`, `I2CWRITEREAD()`, `I2CSCAN`, `SPIBEGIN`, `SPITRANSFER()`...
- Serial port: `UARTBEGIN`, `UARTWRITE`, `UARTPRINT`, `UARTREAD()`, `UARTREADLINE()`, `UARTREADBYTES()`, `UARTAVAILABLE()`, `UARTEND`
- MQTT client: `MQTTCONNECT`, `MQTTPUBLISH`, `MQTTSUBSCRIBE`, `MQTTRECEIVE()`, `MQTTTOPIC`, `MQTTMESSAGE`, `MQTTWILL`,
  `MQTTDISCONNECT` (`fabgl::MQTTClient`)

## What it demonstrates

- `fabgl::FabBasic`: compiling and running a program, error line and message, syntax coloring classes, immediate
  statements (`execute()`, `usedNativeFlags()`)
- `fabgl::BasicRuntime`: the library commands, giving the screen, keyboard and mouse to the program and taking them
  back (`uiApp::enableKeyboardAndMouseEvents()`)
- `fabgl::uiCodeEditor`: the code editor control with `onHighlight`, `onCursorMove`, `onChange`, marked error line,
  proportional and fixed fonts; also used read-only as the Immediate output and the help viewer (`appendText()`)
- `fabgl::uiDarkTheme` with its Light/Dark/Blue variants switched at run time, `BasicRuntime::onOutput`, modal dialogs (examples list, file dialog, input boxes), `fabgl::WiFiManager`, `Preferences`

## Hardware

- VGA output (default pins), PS/2 keyboard on port 0 and PS/2 mouse on port 1 (optional), audio on GPIO 25
- SD card (FAT) to save the programs. Default connections (TTGO VGA32 slot): MISO = GPIO16 (2 on PICO-D4 boards),
  MOSI = GPIO17 (12 on PICO-D4), CLK = GPIO14, CS = GPIO13. Without SD card the programs can be written and run, not
  saved.
- Optional PSRAM (TTGO VGA32 v1.4, ESP32-SBC-FabGL...): the frame buffer goes there and the screen is 640x480
  (`sdkconfig.defaults.esp32`); without PSRAM the screen is 400x300 in internal RAM, leaving memory for WiFi and HTTPS.

### ESP32-S3

On ESP32-S3 (for example the Freenove ESP32-S3 Display FNK0104S, 480x320, and FNK0115Q, 800x480; same build) the app
uses the whole TFT display, I2S audio, a Bluetooth LE keyboard and mouse and the SD
card of the board. Select the target in the build command (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3));
`sdkconfig.defaults.esp32s3` is then applied automatically:

```bash
idf.py set-target esp32s3 build flash
```

## Build

The app ships a `partitions.csv` (one 4 MB flash application partition).
See [Building the apps](../../../README.md#building-the-apps) in the main README.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#FabBASIC).
