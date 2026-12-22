# FabBASIC

A complete **BASIC programming environment** on the board: an IDE with a code editor with syntax coloring, an
Immediate pane for direct commands and the FabBASIC interpreter, with commands for graphics, sprites, sound, mouse, files on the SD card and network. No PC is
needed: write a program, press F5 and it runs on the VGA monitor (or the TFT display).

FabBASIC is a modern, structured BASIC: no line numbers, `sub` and `function` with parameters and local variables,
`if/elseif/else`, `for`, `foreach`, `while`, `do/loop`, `repeat/until`, `select case`, variable names of any length,
integers, floats, strings (with `{expression}` interpolation: `"Hello {name}, {age} years"`), arrays and structures
(`type ... end type`). Names carry no type sign: a variable takes the type of its value, or the one
declared with `dim name as integer|float|string|uint8|char...` (parameters and function results too). The language (`fabgl::FabBasic`), its library commands (`fabgl::BasicRuntime`)
and the editor (`fabgl::uiCodeEditor`) are part of the library: your applications can use FabBASIC as their scripting
language (see the User Guide, "Scripting with FabBASIC").

**Manual (PDF):** the [FabBASIC Manual](../../../docs/fabbasic/FabBASIC_Manual.pdf) teaches programming in
FabBASIC step by step, from the first `print` to games, files, web servers, MQTT, language models (LLM) and sensors, and ends with the
complete reference: every statement, command and function explained in detail with an example, and an index. The
help of the IDE (`F1`) is a quick reference. Italian translation:
[Manuale FabBASIC](../../../docs/fabbasic/FabBASIC_Manuale.pdf).

## Screenshots

| | |
|:---:|:---:|
| ![The IDE: menus, code editor and Immediate pane](screenshots/fabbasic_1.webp)<br>The IDE: menus, code editor and Immediate pane | ![The included examples](screenshots/fabbasic_2.webp)<br>The included examples |
| ![Options](screenshots/fabbasic_6.webp)<br>Options | ![Help](screenshots/fabbasic_7.webp)<br>Help |
| ![Mandelbrot set (floating point math)](screenshots/fabbasic_3.webp)<br>Mandelbrot set (floating point math) | ![Analog clock](screenshots/fabbasic_4.webp)<br>Analog clock |
| ![Sprites](screenshots/fabbasic_5.webp)<br>Sprites | ![LLM Chat: a language model on Ollama](screenshots/fabbasic_8.webp)<br>LLM Chat: a language model on Ollama |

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
| `F4` | Examples: open one of the 19 included programs |
| `CTRL+F`, `F3` | Find, find next |
| `CTRL+G` | Go to line |
| `F6` | Switch between the editor and the Immediate pane |
| `F9` | Options (see below) |
| `CTRL+F9` | Back to the default screen resolution |
| `F1` | Help: a quick reference of the language and of every function and statement, with parameters and results (`ESC` closes it) |

The editor: arrows, `Home`/`End`, `PgUp`/`PgDn`, `CTRL`+arrows (words), `SHIFT` to select, `CTRL+A` select all,
`CTRL+C`/`X`/`V` clipboard, `CTRL+Z`/`Y` undo/redo, `CTRL+D` duplicate line, `CTRL+L` delete line, `Tab`/`SHIFT+Tab`
indent the selected lines, automatic indentation on `Enter`. The mouse selects text, the wheel scrolls, a click on the
line numbers selects a line, a double click a word. The View menu shows or hides the Immediate pane and the line
numbers.

### Immediate pane

Drag the bar above the "Immediate" title with the mouse to make the pane taller or shorter (the editor gets the rest;
the height is saved). The line at the bottom runs BASIC statements at once: type `print 2 ^ 10` or `files` and press `Enter`; `Up`/`Down`
recall the previous lines. The statements see the `sub`s, `function`s and `const`s of the program in the editor (it is
compiled, not run) and, after a run, its variables. Statements that print (math, strings, files, network, sound)
write in the pane, `input` reads the line typed at the bottom and `cls` clears the pane; those that draw or use the
mouse (`circle`, `color`, `locate`, `mouse`...) run on the whole screen like a program. `sub` and `function` can't be
defined there.

A program with `graphics off` (usually its first line) runs in the pane too: `F5` keeps the code in view, the text
appears while the program runs and `input` is typed at the bottom of the pane; when it ends the editor is back at once.
Drawing commands, `color`, `locate`, sprites and the mouse are compile errors in such a program. The Algorithms
example uses it.

### Options

`F9` (or Tools, Options) opens the settings, saved for the next start:

- Theme: Light (default), Dark or Blue, and the accent color (orange, cyan, violet, green)
- Screen: resolution of the IDE. On VGA: the default one, 400x300, 512x384 (16 colors), 800x600, 1024x768 (4 colors),
  1280x720 and 1280x768 (2 colors), less without PSRAM; on a display the sizes that fit the panel. The new resolution is
  only tried: a window with a 15 second countdown asks to confirm it. OK keeps and saves it, Cancel goes back to the
  previous one; without an answer (the monitor doesn't show it) the default one comes back. `CTRL+F9` goes back to
  the default one at any time. Programs start with the resolution and the colors of the IDE, so the monitor doesn't
  have to synchronize again, unless they choose others with the `screen` command
- Editor font and size, with a preview: Sans (proportional, 12 to 24 points), Mono (7 to 20), Classic (VGA, 6 to 19,
  default 8x8), Sans (fixed), Serif, Courier, Computer, LCD (14 or 16). The size is the height in points (pixels), followed
  by the size of a character: if the monitor makes the characters look squashed choose a tall one (8x16, 8x19, 6x12,
  9x18, 10x20), if they look too narrow a wide one (8x8, 8x9, 8x13)
- Line numbers on/off (off by default), automatic indentation, indent size (2 or 4 spaces), cursor shape (vertical line, underscore or block), Immediate pane on/off
- Keyboard layout (US, UK, German, Italian, Spanish, French, Belgian, Norwegian, Japanese)
- WiFi: scan the networks and enter the password (used by the `wifi` command)

The Defaults button puts the default values back in the dialog. OK applies them (default resolution included), and also resets the height of the
Immediate pane and loads the Hello World program, now and at the next start (a changed program can be saved first). The
WiFi credentials and the files on the SD card are kept.

When the program ends, "Press a key" returns to the editor. A compile or runtime error is shown in the status line
and the line is highlighted in the editor.

A small program:

```vb
' bouncing ball
x = 100 : y = 100 : dx = 3 : dy = 2
do
  fillcircle x, y, 10, black
  x += dx : y += dy
  if x < 10 or x > width - 10 then dx = -dx : sound 440, 30
  if y < 10 or y > height - 10 then dy = -dy : sound 660, 30
  fillcircle x, y, 10, brightyellow
  waitvsync
loop until inkey = "ESC"
```

### Chat with a language model (LLM)

The LLM Chat example talks to a model on a server with the OpenAI API: set the WiFi network in the Options and the
address of the server in the constants at the top of the program. For [Ollama](https://ollama.com) the IP address of the
PC is enough, but Ollama must accept connections from the network: turn on "Expose Ollama to the network" in its
settings, or start it with `OLLAMA_HOST=0.0.0.0`. `MODEL` can be empty (the first model of the server), `API_KEY` is
needed only by the services on the Internet. The answer appears while the model writes it, `ESC` stops it; `/new` starts
a new conversation, `/models` lists the models, `/model name` changes it, `/think` shows or hides the
reasoning of the models that think before answering, `/quit` ends.

### The included examples

| Example | Shows |
|---|---|
| Hello World | `rect`, `font`, `text`, `textwidth`: a colored greeting inside a frame (opened at the first start) |
| Hello FabBASIC | variables, loops, `function`, `sub`, `input`, `foreach` |
| Graphics | lines, rectangles, circles, ellipses, polygons, text, `rgb()` colors |
| Mandelbrot set | floating point math |
| Sprites | `bitmap`, `sprite`, `spritehit` |
| Music | `play` (music macro language), `sound`, a keyboard piano |
| Snake | a complete game |
| Analog clock | trigonometry, `time`, thick lines |
| Paint | drawing with the mouse |
| Files | `open`, `print #`, `line input #`, `files`, `dirlist` |
| Network | `wifi`, `httpget`, `download` |
| Algorithms | recursion, quicksort, towers of Hanoi, typed functions, `select case` |
| Starfield | a fast animation |
| Web Server | `webstart`, `webrequest`, `webparam`, `webrespond`, `webredirect`: a page with a form that writes on the screen |
| MQTT Chat | `mqttconnect`, `mqttsubscribe`, `mqttpublish`, `mqttreceive`, `mqttwill`: a chat between boards through a public broker |
| Hardware I/O | `adcvoltage`, `pwm`, `pinmode`, `pinread`, `i2cscan`: voltage graph, LED fading, button, I2C devices (set the pins at the top) |
| Serial Terminal | `uartbegin`, `uartread`, `uartprint`: a small terminal on a UART (set the pins at the top; TX wired to RX echoes the lines) |
| LLM Chat | `llmserver`, `llmsystem`, `llmset`, `llmsend`, `llmreceive`, `llmthinking`, `llmerror`: a chat with a language model on Ollama or any server with the OpenAI API (set the address at the top) |
| Screen Modes | `screen`, `screenmodes`, `screencolors`, `font` with name and size, `fontnames`: a list of the resolutions with a test card for each one |

They live in `examples/*.bas`: `tools/make_examples.py` writes them into `main/examples.h` (run it after changing
them). Opening an example and saving it writes it to the SD card.

## The commands

Besides the language (see the User Guide or the `F1` reference):

- Console: `print`, `input`, `cls`, `locate`, `color`, `inkey`, `getkey`, `keydown(name)`
- Graphics: `pset`, `line`, `rect`, `fillrect`, `circle`, `fillcircle`, `ellipse`, `fillellipse`, `polygon`,
  `fillpolygon`, `text`, `font`, `pen`, `brush`, `penwidth`, `scroll`, `palette`, `point()`, `width`, `height`,
  `waitvsync`; 16 colors (`black`... `brightwhite`, or 0..15) and `rgb(r, g, b)`
- Screen modes: `screen width, height [, colors]`, `screencolors`, `screenmodes` (see below)
- Fonts: `font name [, size]` (13 fonts, enlarged to any size), `consolefont`, `fontnames`, `fontsizes()`
- Sprites: `bitmap`, `drawbitmap`, `sprite`, `spritepos`, `spriteshow`, `spriteframe`, `spritehit()`
- Sound: `sound`, `play`, `beep`, `silence`
- Mouse: `mouse`, `mousex`, `mousey`, `mouseb`
- Files (relative paths start from `/SD`): `open`, `close`, `eof()`, `files`, `dirlist()`, `mkdir`, `chdir`, `kill`...
- Network: `wifi`, `ipaddress`, `httpget()`, `httpstatus`, `download()`
- Web server: `webstart`, `webrequest()`, `webmethod`, `webpath`, `webparam()`, `webbody`, `webrespond`,
  `webrespondfile`, `webredirect`, `webstop` (`fabgl::WebServer`)
- System: `freemem()`, `maxalloc()`, `minfreemem()`, `totalmem()` (all, internal or PSRAM), `chipmodel`, `cpufreq`,
  `uptime`, `resetreason`, `macaddress`, `diskfree()`, `disksize()`, `restart`...
- Hardware: `pinmode`, `pinwrite`, `pinread()`, `adcread()`, `adcvoltage()`, `pwm`, `pwmstop`, `i2cbegin`, `i2cwrite`,
  `i2cread()`, `i2cwriteread()`, `i2cscan`, `spibegin`, `spitransfer()`...
- Serial port: `uartbegin`, `uartwrite`, `uartprint`, `uartread()`, `uartreadline()`, `uartreadbytes()`, `uartavailable()`, `uartend`
- MQTT client: `mqttconnect`, `mqttpublish`, `mqttsubscribe`, `mqttreceive()`, `mqtttopic`, `mqttmessage`, `mqttwill`,
  `mqttdisconnect` (`fabgl::MQTTClient`)
- Language models (Ollama, llama.cpp, OpenAI...): `llmserver`, `llmask()`, or `llmsend` + `llmreceive()` + `llmtext` to
  show the answer while it arrives; `llmsystem`, `llmset`, `llmmodels`, `llmclear`... (`fabgl::LLMClient`)

### Screen modes

A program starts with the resolution and the colors of the IDE (see the Options) and changes them with `screen width, height [, colors]`: more pixels with
fewer colors, down to black and white. The starting mode is back when the program ends.

| Resolution (VGA) | Colors |
|---|---|
| 320x240, 400x300, 512x384, 640x480 | 16, 8, 4 or 2 |
| 800x600, 1024x768 | 4 or 2 |
| 1280x720, 1280x768 (50 Hz) | 2 |

- The frame buffer goes in internal RAM when enough remains free, otherwise in PSRAM. Without PSRAM the modes over
  128 KB are not available, and the others need enough free memory (WiFi takes a lot of it). In PSRAM the height is a multiple of 32 lines
  (for example 800x576): programs should use `width` and `height`.
- The monitor must support the resolution, and takes a moment to show the new mode.
- On the TFT displays the modes are the sizes that fit the panel (up to 480x320 or 800x480), centered.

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
