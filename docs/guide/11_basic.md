Scripting with FabBASIC {#guide_basic}
=======================

FabBASIC is a structured BASIC included in the library: no line numbers, procedures and functions with local
variables, modern loops, names of any length. The program is compiled to a compact bytecode and run by a small
virtual machine. It has two uses:

- a complete programming environment on the board: the @ref app_FabBASIC app is an IDE with a code
  editor with syntax coloring, an Immediate pane for direct commands, the examples, a help with topics, options
  (themes, fonts, keyboard layout, WiFi) and the commands for graphics, sprites, sound, files and network;
- the scripting language of your own application: add your commands with fabgl::FabBasic::addNative(), call the SUBs
  and FUNCTIONs of the script with fabgl::FabBasic::call().

The <a href="FabBASIC_Manual.pdf">FabBASIC Manual</a> (PDF) describes the language for the users of the IDE: a
tutorial (programming step by step, from the first PRINT to games, files, network and hardware) and the complete
reference (every statement, command and function in detail, each with an example, and an index).

| Class | Header | Description |
|---|---|---|
| fabgl::FabBasic | `scripting/fabbasic.h` | The language: compiler, virtual machine, core functions (math, strings, arrays, files, time) |
| fabgl::BasicHost | `scripting/fabbasic.h` | Console and path interface of the interpreter (PRINT, INPUT, OPEN...) |
| fabgl::BasicRuntime | `scripting/basicruntime.h` | FabBasic + the library commands: console on the screen, graphics, sprites, sound, keyboard, mouse, SD card, WiFi and HTTP |
| fabgl::uiCodeEditor | `uicodeeditor.h` (in fabgl.h) | GUI control to edit source code with syntax coloring (see @ref gui_code_editor) |
| fabgl::uiMenuBar | `uimenubar.h` (in fabgl.h) | Menu bar with drop-down menus, used by the IDE (see @ref gui_menu_bar) |

`fabgl.h` doesn't include the scripting headers: include `scripting/fabbasic.h` or `scripting/basicruntime.h`.

# The language {#basic_language}

```vb
' comments start with ' or REM
CONST SIZE = 10
DIM grid(SIZE, SIZE)            ' arrays (indexes 0..SIZE), up to 4 dimensions
names = ["Ann", "Bob"]          ' array literal
total = 0                       ' takes the type of the value (here an integer)
DIM title AS STRING             ' declared type: INTEGER, FLOAT, STRING or ANY

FUNCTION Square(n)
  RETURN n * n
END FUNCTION

FUNCTION Label(n) AS STRING     ' parameters and results can be declared too
  RETURN "item " & n
END FUNCTION

SUB Show(text AS STRING, count AS INTEGER)
  LOCAL i                       ' parameters and LOCAL variables are local
  FOR i = 1 TO count
    PRINT text; " "; Square(i); " "; Label(i)
  NEXT
  total += count                ' other names are global
END SUB

Show "square", 3
FOREACH n IN names : PRINT "Hello "; n : NEXT
IF total > 2 THEN PRINT "done" ELSE PRINT "no"
```

- **Values**: 32 bit integers, floats, strings and arrays; integer operations that overflow give a float.
- **Strings**: `"..."`, `""` is a quote. An expression in braces is replaced by its value (interpolation):
  `"Your name is {name}, you are {age} years old"`, `"{n} items, total {ROUND(price * n, 2)}"`; `{{` and `}}` are
  literal braces; the expression may contain strings (`"{LEFT(s, 2) & "."}"`). It works in every string literal (`PRINT`, assignments, arguments, the
  `INPUT` prompt), not in `DATA`.
- **Types**: names never carry a type. A variable takes the type of the value assigned to it (it can change type),
  unless it is declared with `DIM name AS INTEGER|FLOAT|STRING|ANY` (also `DIM name AS STRING = "x"`,
  `LOCAL name AS FLOAT`, parameters `SUB S(name AS STRING)`, results `FUNCTION F() AS INTEGER`, array elements
  `DIM a(10) AS STRING`). A declared variable starts as 0, 0.0 or "" and converts what is assigned to it: a float
  stored in an INTEGER is rounded, a number stored in a STRING becomes its text, a string stored in a number is a
  "Type mismatch" error. `INPUT` stores a number when the text looks like one, except in STRING variables.
  `TYPENAME(v)` gives "INTEGER", "FLOAT", "STRING" or "ARRAY".
- **Statements**: one per line or separated by `:`; a line ending with ` _` continues on the next one.
- **Blocks**: `IF ... THEN ... ELSEIF ... ELSE ... END IF` (and the one-line form), `FOR ... TO ... STEP ... NEXT`,
  `FOREACH v [, index] IN array_or_string ... NEXT` (also `FOR EACH`: v is a copy of each element, index counts from
  0; multi-dimensional arrays row after row), `WHILE ... WEND`, `DO [WHILE|UNTIL cond] ... LOOP [WHILE|UNTIL cond]`,
  `REPEAT ... UNTIL cond`, `SELECT CASE ... CASE 1, 2 / CASE 3 TO 9 / CASE IS > 10 / CASE ELSE ... END SELECT`,
  `EXIT FOR|FOREACH|WHILE|DO|REPEAT|SUB|FUNCTION`, `CONTINUE FOR|FOREACH|WHILE|DO|REPEAT`, `END`.
- **Procedures**: `SUB name(params) ... END SUB`, `FUNCTION name(params) ... RETURN value ... END FUNCTION`, defined
  anywhere in the program (before or after their use), recursive. Arrays are passed by reference, the other values by
  value. A SUB is called with or without parentheses (`Show "a", 1`, `CALL Show("a", 1)`).
- **Operators**: `+ - * / \ MOD ^`, `&` (string concatenation; `+` joins strings too), `= <> < > <= >=`,
  `AND OR XOR NOT` (bitwise, TRUE = -1), `ANDALSO ORELSE` (short circuit), `+= -= *= /= &=`.
- **Other statements**: `DIM`, `REDIM`, `LOCAL`, `CONST`, `SWAP a, b`, `DATA` / `READ` / `RESTORE`, `PRINT`
  (`;` and `,` separators, `PRINT #n` to files), `INPUT`, `LINE INPUT`, `OPEN file FOR INPUT|OUTPUT|APPEND AS #n`,
  `CLOSE`.
- **Core functions**: math (`ABS SGN INT FIX CINT ROUND SQR SIN COS TAN ATN ATAN2 EXP LOG LOG10 PI RND RANDOMIZE MIN
  MAX CLAMP`), strings (`LEN LEFT RIGHT MID INSTR UCASE LCASE TRIM LTRIM RTRIM STR VAL CHR ASC HEX BIN SPACE STRING
  REPLACE SPLIT JOIN`), arrays (`UBOUND LBOUND SORT`), files (`EOF LOF EXISTS KILL RENAME`), time (`TIMER MILLIS TIME
  DATE`), `TYPENAME`, `ERROR`. A variable may have the name of a function: it hides the function in that scope.

The `Help` of the FabBASIC app (F1) is a complete quick reference: its text is in
`apps/LibraryFeatures/FabBASIC/main/help.h`.

# The library commands {#basic_runtime}

fabgl::BasicRuntime adds to the language the commands of the library (colors are 0..15, the names `BLACK`, `RED`...
`BRIGHTWHITE`, or `RGB(r, g, b)`; a color argument is optional: without it the current `PEN` / `BRUSH` is used):

| Area | Commands and functions |
|---|---|
| Console | `CLS`, `LOCATE row, col`, `COLOR fg [, bg]`, `CSRLIN`, `POS`, `ROWS`, `COLUMNS`, `INKEY` (key name or ""), `GETKEY` (waits), `KEYDOWN(name)` |
| Graphics | `PEN`, `BRUSH`, `PENWIDTH`, `PSET`, `POINT(x, y)`, `LINE`, `MOVETO`, `LINETO`, `RECT`, `FILLRECT`, `CIRCLE`, `FILLCIRCLE`, `ELLIPSE`, `FILLELLIPSE`, `POLYGON xs, ys`, `FILLPOLYGON`, `FONT n`, `TEXT x, y, s`, `TEXTWIDTH(s)`, `TEXTHEIGHT`, `SCROLL dx, dy`, `WIDTH`, `HEIGHT`, `PALETTE i, r, g, b`, `WAITVSYNC` |
| Bitmaps and sprites | `BITMAP n, w, h, data` (one character per pixel: `.` transparent, `0`..`9` `A`..`F` colors), `DRAWBITMAP n, x, y`, `SPRITE n, bmp [, bmp...]` (frames), `SPRITEPOS n, x, y`, `SPRITESHOW n, on`, `SPRITEFRAME n, f`, `SPRITEX(n)`, `SPRITEY(n)`, `SPRITEHIT(a, b)` |
| Sound | `SOUND freq, ms [, volume [, wave]]`, `PLAY mml` (notes, octaves, lengths, tempo, rests), `BEEP`, `SILENCE` |
| Mouse and time | `MOUSE on`, `MOUSEX`, `MOUSEY`, `MOUSEB`, `DELAY ms` |
| SD card | `FILES [dir]`, `DIRLIST([dir])`, `MKDIR`, `RMDIR`, `CHDIR`, `CURDIR`; relative paths start from the base path (`/SD`) |
| System | `FREEMEM([type])`, `MAXALLOC([type])` (largest allocatable block), `MINFREEMEM([type])`, `TOTALMEM([type])` (bytes; type = none, `"INTERNAL"` or `"PSRAM"`), `CHIPMODEL`, `CHIPREVISION`, `CPUCORES`, `CPUFREQ`, `UPTIME`, `RESETREASON`, `MACADDRESS`, `IDFVERSION`, `DISKFREE([path])`, `DISKSIZE([path])` (KB), `RESTART` |
| GPIO, ADC, PWM | `PINMODE pin, mode` (`"INPUT"`, `"INPUT_PULLUP"`, `"INPUT_PULLDOWN"`, `"OUTPUT"`, `"OUTPUT_OPENDRAIN"`), `PINWRITE pin, v`, `PINREAD(pin)`, `ADCREAD(pin)` (0..4095, ADC1 pins), `ADCVOLTAGE(pin)` (mV), `PWM pin, freq [, duty %]` (7 pins, 3 frequencies), `PWMSTOP pin`; the pins used are reset when the program ends |
| I2C, SPI | `I2CBEGIN sda, scl [, freq [, bus]]`, `I2CWRITE address, data`, `I2CREAD(address, n)`, `I2CWRITEREAD(address, data, n)`, `I2CPROBE(address)`, `I2CSCAN`, `I2CEND`, `SPIBEGIN clk, mosi, miso, cs [, freq [, mode]]`, `SPITRANSFER(data)`, `SPIEND`; data = array of bytes, string or number, results are arrays of bytes |
| Serial port | `UARTBEGIN port, baud, tx, rx [, format]` (ports 1 and 2, format `"8N1"`), `UARTWRITE port, data`, `UARTPRINT port [, v]` (adds CR LF), `UARTAVAILABLE(port)`, `UARTREAD(port [, max [, timeout]])` (string), `UARTREADBYTES(port, n [, timeout])` (array), `UARTREADLINE(port [, timeout])`, `UARTEND port`; timeouts in ms, -1 = forever |
| Network | `WIFI [ssid, password]`, `NETCONNECTED`, `IPADDRESS`, `HTTPGET(url [, maxSize])`, `HTTPSTATUS`, `DOWNLOAD(url, path)` |
| Web server | `WEBSTART [port]`, `WEBREQUEST([ms])` (TRUE when a request arrived), `WEBMETHOD`, `WEBPATH`, `WEBQUERY`, `WEBPARAM(name)` (query or POST form), `WEBPARAMS`, `WEBHEADER(name)`, `WEBBODY`, `WEBCLIENT`, `WEBRESPOND text [, status [, type]]`, `WEBRESPONDFILE path [, type]`, `WEBREDIRECT url`, `WEBSTOP`; an unanswered request gets 404 (fabgl::WebServer) |
| MQTT | `MQTTCONNECT host [, port [, id [, user, password]]]`, `MQTTDISCONNECT`, `MQTTCONNECTED`, `MQTTWILL topic, msg [, qos [, retain]]`, `MQTTPUBLISH topic, msg [, qos [, retain]]` (QoS 0 or 1), `MQTTSUBSCRIBE topic [, qos]` (wildcards `+` and `#`), `MQTTUNSUBSCRIBE topic`, `MQTTRECEIVE([ms])` (TRUE when a message arrived), `MQTTTOPIC`, `MQTTMESSAGE`, `MQTTRETAINED` (fabgl::MQTTClient) |

CTRL+C stops a running program.

```cpp
#include "fabgl.h"
#include "scripting/basicruntime.h"

fabgl::VGA16Controller DisplayController;
fabgl::PS2Controller   PS2Controller;
fabgl::SoundGenerator  soundGenerator;
fabgl::BasicRuntime    runtime;

extern "C" void app_main()
{
  // the runtime reads the keys from the virtual keys queue
  PS2Controller.begin(fabgl::PS2Preset::KeyboardPort0_MousePort1, fabgl::KbdMode::CreateVirtualKeysQueue);
  DisplayController.begin();
  DisplayController.setResolution(VGA_640x480_60Hz);

  runtime.setDisplay(&DisplayController);
  runtime.setPaletteDisplay(&DisplayController);   // PALETTE command, default palette at start
  runtime.setKeyboard(PS2Controller.keyboard());
  runtime.setMouse(PS2Controller.mouse());
  runtime.setSoundGenerator(&soundGenerator);

  if (runtime.compile("FOR r = 10 TO 200 STEP 10\n  CIRCLE WIDTH / 2, HEIGHT / 2, r, 9 + r \\ 10 MOD 7\nNEXT\n"))
    runtime.run();     // begin(), run until the end, end()
  else
    printf("Line %d: %s\n", runtime.basic().errorLine(), runtime.basic().errorMessage());
}
```

run() calls begin() (default palette, clear screen, console font), runs the program and calls end() (closes the
files, stops the sounds, removes the sprites). To show something after the end of the program (like the IDE does
with "Press a key") call them yourself: `begin()`, `basic().restart()`, `basic().run()`, ..., `end()`.
To use the network commands pass a fabgl::WiFiManager with setWiFiManager() (include `network/downloader.h`).

With a uiApp running, detach the keyboard and the mouse from it while the program runs
(uiApp::enableKeyboardAndMouseEvents(false)) and repaint the windows after end(): see `main/FabBASIC.cpp` of the
FabBASIC app.

# Scripting your application {#basic_scripting}

An application adds its own commands and functions as native functions. They receive the arguments already
evaluated (numbers, strings or arrays) and return a value in `result`; returning false stops the program with the
error set by fabgl::FabBasic::setError().

```cpp
#include "scripting/fabbasic.h"

// LIGHT n, on: a statement
static bool light(fabgl::FabBasic * basic, fabgl::BasicValue * args, int argc, fabgl::BasicValue & result, void * ctx)
{
  int n = args[0].toInt();
  if (n < 0 || n > 7) {
    basic->setError("LIGHT: invalid lamp %d", n);
    return false;
  }
  gpio_set_level(LampPins[n], args[1].toInt() != 0);
  return true;
}

// TEMPERATURE: a function without arguments (usable without parentheses)
static bool temperature(fabgl::FabBasic * basic, fabgl::BasicValue * args, int argc, fabgl::BasicValue & result, void * ctx)
{
  result = fabgl::BasicValue(readSensor());   // float
  return true;
}

fabgl::FabBasic script;
script.addNative("LIGHT", light, 2, 2, fabgl::BasicStatement);
script.addNative("TEMPERATURE", temperature, 0, 0, fabgl::BasicFunction);

if (script.compile(source)) {
  script.run();                                  // runs the main code (initialization)
  // later: call a FUNCTION of the script
  fabgl::BasicValue args[1] = { fabgl::BasicValue(22) }, r;
  if (script.hasFunction("OnTimer"))
    script.call("OnTimer", args, 1, &r);
}
```

- Natives are added before compile(); one with the name of a core function replaces it. Names are case insensitive,
  at most 15 characters (letters, digits and `_`). `maxArgs` -1 = any number of arguments. Add
  fabgl::BasicUsesScreen to the flags of a native that draws or reads the keyboard, and fabgl::BasicUsesGraphics
  to one that needs the graphic screen (see @ref basic_immediate).
- `run(maxSteps)` runs at most maxSteps instructions and returns BasicResult::Running when they are done: call it
  again from a loop or a timer to run a script without blocking the application. fabgl::FabBasic::stop() stops it
  from another task.
- The console and the files go through a fabgl::BasicHost (setHost()): the default one uses stdout and stdin.
- global() reads or changes a global variable of the script.
- fabgl::FabBasic::highlight() gives the syntax coloring classes of a line: connect it to
  fabgl::uiCodeEditor::onHighlight to edit FabBASIC code in a GUI.

# Immediate mode {#basic_immediate}

fabgl::FabBasic::execute() compiles one or more statements typed by the user (`PRINT x * 2 : CIRCLE 10, 10, 5`)
after the compiled program: they see its global variables (with the values of the last run), its SUBs, FUNCTIONs and
CONSTs, and the variables they create stay for the next execute(). run() then runs them. A compile error leaves the
program and its variables unchanged; SUB and FUNCTION can't be defined there.

```cpp
auto & basic = runtime.basic();
if (!basic.execute(line))
  printf("Error: %s\n", basic.errorMessage());
else if (basic.usedNativeFlags() & fabgl::BasicUsesGraphics) {
  // draws or uses the mouse: give it the screen like a program
  runtime.begin();
  basic.run();
  runtime.end();
} else {
  // text only: catch the output, the screen is left as it is
  runtime.onOutput   = [&](char const * text, int length) { appendToPane(text, length); };
  runtime.onReadLine = [&](char * buffer, int size, bool * ok) { *ok = readLineInPane(buffer, size); };
  runtime.onClear    = [&]() { clearPane(); };
  runtime.onPoll     = [&]() { showPaneEvery100ms(); };
  runtime.begin(false, true);
  basic.run();
  runtime.onOutput.clear();
  runtime.onReadLine.clear();
  runtime.onClear.clear();
  runtime.onPoll.clear();
}
```

usedNativeFlags() ORs the flags of the natives used by the last compile() or execute(): fabgl::BasicRuntime marks the
console, graphics, sprites, mouse and keyboard commands with fabgl::BasicUsesScreen (INPUT too) and, among them, those
that need the graphic screen with fabgl::BasicUsesGraphics (all but CLS, INKEY, GETKEY, KEYDOWN and INPUT); sound,
files, network and the core functions don't use the screen. fabgl::BasicRuntime::onOutput receives the console text
(PRINT, FILES...) instead of the screen, fabgl::BasicRuntime::onReadLine reads the lines of INPUT,
fabgl::BasicRuntime::onClear replaces CLS and fabgl::BasicRuntime::onPoll is called while the program runs and waits
(show the collected text from there, a few times per second). `begin(false)` prepares the runtime without touching
the screen (end() then leaves it too), `begin(false, true)` also keeps the current directory. The Immediate pane of
the @ref app_FabBASIC IDE works this way.

A program can declare that it doesn't use the graphic screen with the `GRAPHICS OFF` directive:
fabgl::FabBasic::graphicsOff() is then true after compile() and the natives with fabgl::BasicUsesGraphics are
compile errors. The IDE runs such programs in the Immediate pane, with the same delegates.

# Memory and speed {#basic_memory}

The interpreter takes about 57 KB of flash, the runtime commands 18 KB more (uiCodeEditor 15 KB). A program takes a
few bytes of bytecode per statement plus 8 bytes per variable; strings and arrays are allocated as needed (in PSRAM
when the heap puts them there). The value stack (setStackSize(), default 1024 values) and the call depth
(setMaxCallDepth(), default 256) limit the recursion: the C stack is not used by the user code.
