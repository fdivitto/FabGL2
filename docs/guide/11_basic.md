Scripting with FabBASIC {#guide_basic}
=======================

FabBASIC is a structured BASIC included in the library: no line numbers, procedures and functions with local
variables, modern loops, names of any length. The program is compiled to a compact bytecode and run by a small
virtual machine. It has three uses:

- a complete programming environment on the board: the @ref app_FabBASIC app is an IDE with a code
  editor with syntax coloring, an Immediate pane for direct commands, the examples, a help with topics, options
  (themes, screen resolution, fonts, keyboard layout, WiFi) and the commands for graphics, sprites, sound, files and network;
- a program run at power on, without the editor: the @ref app_FabBASICRunner app compiles a program stored in the
  firmware as a string (a snake game) and runs it; its comments show how to load it from the SD card and how to give
  it the SD card and WiFi;
- the scripting language of your own application: add your commands with fabgl::FabBasic::addNative(), call the `sub`s
  and `function`s of the script with fabgl::FabBasic::call().

The <a href="FabBASIC_Manual.pdf">FabBASIC Manual</a> (PDF) describes the language for the users of the IDE: a
tutorial (programming step by step, from the first `print` to games, files, network and hardware) and the complete
reference (every statement, command and function in detail, each with an example, and an index). It is also
available in Italian: <a href="FabBASIC_Manuale.pdf">Manuale FabBASIC</a>.

| Class | Header | Description |
|---|---|---|
| fabgl::FabBasic | `scripting/fabbasic.h` | The language: compiler, virtual machine, core functions (math, strings, arrays, files, time) |
| fabgl::BasicHost | `scripting/fabbasic.h` | Console and path interface of the interpreter (`print`, `input`, `open`...) |
| fabgl::BasicRuntime | `scripting/basicruntime.h` | FabBasic + the library commands: console on the screen, graphics, sprites, sound, keyboard, mouse, SD card, WiFi and HTTP |
| fabgl::uiCodeEditor | `uicodeeditor.h` (in fabgl.h) | GUI control to edit source code with syntax coloring (see @ref gui_code_editor) |
| fabgl::uiMenuBar | `uimenubar.h` (in fabgl.h) | Menu bar with drop-down menus, used by the IDE (see @ref gui_menu_bar) |

`fabgl.h` doesn't include the scripting headers: include `scripting/fabbasic.h` or `scripting/basicruntime.h`.

# The language {#basic_language}

```vb
' comments start with ', # or rem
const SIZE = 10
dim grid[SIZE, SIZE]            ' arrays (indexes 0..SIZE), up to 4 dimensions; also grid(SIZE, SIZE)
names = ["Ann", "Bob"]          ' array literal
total = 0                       ' takes the type of the value (here an integer)
dim title as string             ' declared type: integer, float, string, uint8, char...

type Person                     ' structure
  dim name as string
  dim age as integer
end type

dim team[4] as Person           ' array of structures
team[0].name = "Ann"

function Square(n)
  return n * n
end function

function Label(n) as string     ' parameters and results can be declared too
  return "item " & n
end function

sub Show(text as string, count as integer)
  local i                       ' parameters and local variables are local
  for i = 1 to count
    print text; " "; Square(i); " "; Label(i)
  next
  total += count                ' other names are global
end sub

Show "square", 3
foreach n in names : print "Hello "; n; ", your initial is "; n[0] : next
if total > 2 then print "done" else print "no"
```

- **Values**: 32 bit integers (positive ones up to 4294967295), floats, strings, arrays and structures; integer
  operations that overflow give a float.
- **Strings**: `"..."`, `""` is a quote. An expression in braces is replaced by its value (interpolation):
  `"Your name is {name}, you are {age} years old"`, `"{n} items, total {round(price * n, 2)}"`; `{{` and `}}` are
  literal braces; the expression may contain strings (`"{left(s, 2) & "."}"`). It works in every string literal (`print`, assignments, arguments, the
  `input` prompt), not in `data`.
- **Types**: names never carry a type. A variable takes the type of the value assigned to it (it can change type),
  unless it is declared with `dim name as type`, where type is `integer`, `float`, `string`,
  `any`, `int8`, `uint8`, `int16`, `uint16`, `int32` (= `integer`), `uint32`, `char` (one character) or the name of a
  structure (also `dim name as string = "x"`,
  `local name as float`, parameters `sub S(name as string)`, results `function F() as integer`, array elements
  `dim a[10] as string`). A declared variable starts as 0, 0.0 or "" and converts what is assigned to it: a float
  stored in an `integer` is rounded, a number stored in a `string` becomes its text, a string stored in a number is a
  "Type mismatch" error. `input` stores a number when the text looks like one, except in `string` variables.
  A value out of the range of the type is an error ("Overflow"). Arrays of numeric types and `char` are packed (1, 2 or
  4 bytes per element, 8 without a type).
  `typename(v)` gives "INTEGER", "UINT32" (above 2147483647), "FLOAT", "STRING", "ARRAY" or the name of a structure.
- **Indexes**: `a[i]` or `a(i)`, from 0, also for the characters of a string (`s[0] = "B"`); square brackets can follow
  any value (`split(s)[1]`, `names[2][0]`).
- **Structures**: `type Name ... end type` with one `dim field[sizes] as type` (or more, separated by commas) per line,
  outside `sub` and `function`. Assigning a structure copies it, parameters are references, `foreach` over an array of
  structures gives the elements themselves, `=` and `<>` compare all the fields.
- **Comments**: `'` or `#` up to the end of the line, `rem` as a statement. `#` after `print`, `input`, `close`, `as`,
  a comma or a parenthesis, attached to a number or a name, is a file number (`print #1`).
- **Statements**: one per line or separated by `:`; a line ending with ` _` continues on the next one.
- **Blocks**: `if ... then ... elseif ... else ... end if` (and the one-line form), `for ... to ... step ... next`,
  `foreach [ref] v [, index] in array_or_string ... next` (also `for each`: v is a copy of each element, with `ref` it is
  the element itself and assigning it changes the array; index counts from 0; multi-dimensional arrays row after row), `while ... wend`, `do [while|until cond] ... loop [while|until cond]`,
  `repeat ... until cond`, `select case ... case 1, 2 / case 3 to 9 / case is > 10 / case else ... end select`,
  `exit for|foreach|while|do|repeat|sub|function`, `continue for|foreach|while|do|repeat`, `end`.
- **Procedures**: `sub name(params) ... end sub`, `function name(params) ... return value ... end function`, defined
  anywhere in the program (before or after their use), recursive. Arrays and structures are passed by reference, the other
  values by value; `sub name(ref x)` gives the final value of x back to the variable of the caller. A `sub` is called with or without parentheses (`Show "a", 1`, `call Show("a", 1)`).
- **Operators**: `+ - * / \ mod ^`, `&` (string concatenation; `+` joins strings too), `= <> < > <= >=`,
  `and or xor not` (bitwise, `true` = -1), `andalso orelse` (short circuit), `+= -= *= /= &=`.
- **Other statements**: `dim`, `redim`, `local`, `const`, `swap a, b`, `data` / `read` / `restore`, `print`
  (`;` and `,` separators, `print #n` to files), `input`, `line input`, `open file for input|output|append as #n`,
  `close`.
- **Core functions**: math (`abs sgn int fix cint round sqr sin cos tan atn atan2 exp log log10 pi rnd randomize min
  max clamp`), strings (`len left right mid instr ucase lcase trim ltrim rtrim str val chr asc hex bin space string
  replace split join`), arrays (`ubound lbound sort`), files (`eof lof exists kill rename`), time (`timer millis time
  date`), `typename`, `error`. A variable may have the name of a function: it hides the function in that scope.

The `Help` of the FabBASIC app (F1) is a complete quick reference: its text is in
`apps/Developing/FabBASIC/main/help.h`.

# The library commands {#basic_runtime}

fabgl::BasicRuntime adds to the language the commands of the library (colors are 0..15, the names `black`, `red`...
`brightwhite`, or `rgb(r, g, b)`; a color argument is optional: without it the current `pen` / `brush` is used):

| Area | Commands and functions |
|---|---|
| Console | `cls`, `locate row, col`, `color fg [, bg]`, `csrlin`, `pos`, `rows`, `columns`, `inkey` (key name or ""), `getkey` (waits), `keydown(name)` |
| Graphics | `pen`, `brush`, `penwidth`, `pset`, `point(x, y)`, `line`, `moveto`, `lineto`, `rect`, `fillrect`, `circle`, `fillcircle`, `ellipse`, `fillellipse`, `polygon xs, ys`, `fillpolygon`, `text x, y, s`, `textwidth(s)`, `textheight`, `scroll dx, dy`, `width`, `height`, `palette i, r, g, b`, `waitvsync` |
| Screen modes | `screen w, h [, colors]` (no arguments: starting mode), `screencolors`, `screenmodes` (array of `"1024x768x4"`...) |
| Fonts | `font n or name [, size]` (font of `text`, enlarged when needed), `consolefont name [, size]`, `fontnames`, `fontsizes(name)` |
| Bitmaps and sprites | `bitmap n, w, h, data` (one character per pixel: `.` transparent, `0`..`9` `A`..`F` colors), `drawbitmap n, x, y`, `sprite n, bmp [, bmp...]` (frames), `spritepos n, x, y`, `spriteshow n, on`, `spriteframe n, f`, `spritex(n)`, `spritey(n)`, `spritehit(a, b)` |
| Sound | `sound freq, ms [, volume [, wave]]`, `play mml` (notes, octaves, lengths, tempo, rests), `beep`, `silence` |
| Mouse and time | `mouse on`, `mousex`, `mousey`, `mouseb`, `delay ms` |
| SD card | `files [dir]`, `dirlist([dir])`, `mkdir`, `rmdir`, `chdir`, `curdir`; relative paths start from the base path (`/SD`) |
| System | `freemem([type])`, `maxalloc([type])` (largest allocatable block), `minfreemem([type])`, `totalmem([type])` (bytes; type = none, `"INTERNAL"` or `"PSRAM"`), `chipmodel`, `chiprevision`, `cpucores`, `cpufreq`, `uptime`, `resetreason`, `macaddress`, `idfversion`, `diskfree([path])`, `disksize([path])` (KB), `restart` |
| GPIO, ADC, PWM | `pinmode pin, mode` (`"INPUT"`, `"INPUT_PULLUP"`, `"INPUT_PULLDOWN"`, `"OUTPUT"`, `"OUTPUT_OPENDRAIN"`), `pinwrite pin, v`, `pinread(pin)`, `adcread(pin)` (0..4095, ADC1 pins), `adcvoltage(pin)` (mV), `pwm pin, freq [, duty %]` (7 pins, 3 frequencies), `pwmstop pin`; the pins used are reset when the program ends |
| I2C, SPI | `i2cbegin sda, scl [, freq [, bus]]`, `i2cwrite address, data`, `i2cread(address, n)`, `i2cwriteread(address, data, n)`, `i2cprobe(address)`, `i2cscan`, `i2cend`, `spibegin clk, mosi, miso, cs [, freq [, mode]]`, `spitransfer(data)`, `spiend`; data = array of bytes, string or number, results are arrays of bytes |
| Serial port | `uartbegin port, baud, tx, rx [, format]` (ports 1 and 2, format `"8N1"`), `uartwrite port, data`, `uartprint port [, v]` (adds CR LF), `uartavailable(port)`, `uartread(port [, max [, timeout]])` (string), `uartreadbytes(port, n [, timeout])` (array), `uartreadline(port [, timeout])`, `uartend port`; timeouts in ms, -1 = forever |
| Network | `wifi [ssid, password]`, `netconnected`, `ipaddress`, `httpget(url [, maxSize])`, `httpstatus`, `download(url, path)` |
| Web server | `webstart [port]`, `webrequest([ms])` (`true` when a request arrived), `webmethod`, `webpath`, `webquery`, `webparam(name)` (query or POST form), `webparams`, `webheader(name)`, `webbody`, `webclient`, `webrespond text [, status [, type]]`, `webrespondfile path [, type]`, `webredirect url`, `webstop`; an unanswered request gets 404 (fabgl::WebServer) |
| MQTT | `mqttconnect host [, port [, id [, user, password]]]`, `mqttdisconnect`, `mqttconnected`, `mqttwill topic, msg [, qos [, retain]]`, `mqttpublish topic, msg [, qos [, retain]]` (QoS 0 or 1), `mqttsubscribe topic [, qos]` (wildcards `+` and `#`), `mqttunsubscribe topic`, `mqttreceive([ms])` (`true` when a message arrived), `mqtttopic`, `mqttmessage`, `mqttretained` (fabgl::MQTTClient) |
| Language models | `llmserver address [, model [, key]]` (Ollama, or any server with the OpenAI API), `llmmodels`, `llmsystem text`, `llmset name, value` (`"temperature"`, `"max_tokens"`, `"model"`, `"history"`, `"show_thinking"`...), `llmask(question)` (the whole answer), `llmsend question`, `llmreceive([ms])` (`true` when a new piece has arrived), `llmtext`, `llmanswer`, `llmbusy`, `llmthinking`, `llmstop`, `llmerror`, `llmclear`, `llmadd role, text` (fabgl::LLMClient) |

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
  runtime.setModesDisplay(&DisplayController);     // SCREEN command
  runtime.setKeyboard(PS2Controller.keyboard());
  runtime.setMouse(PS2Controller.mouse());
  runtime.setSoundGenerator(&soundGenerator);

  if (runtime.compile("for r = 10 to 200 step 10\n  circle width / 2, height / 2, r, 9 + r \\ 10 mod 7\nnext\n"))
    runtime.run();     // begin(), run until the end, end()
  else
    printf("Line %d: %s\n", runtime.basic().errorLine(), runtime.basic().errorMessage());
}
```

run() calls begin() (default palette, clear screen, console font), runs the program and calls end() (closes the
files, stops the sounds, removes the sprites, goes back to the screen mode found by `begin()`). To show something after the end of the program (like the IDE does
with "Press a key") call them yourself: `begin()`, `basic().restart()`, `basic().run()`, ..., `end()`.
To use the network commands pass a fabgl::WiFiManager with setWiFiManager() (include `network/downloader.h`).

With a uiApp running, detach the keyboard and the mouse from it while the program runs
(uiApp::enableKeyboardAndMouseEvents(false)) and repaint the windows after end(): see `main/FabBASIC.cpp` of the
FabBASIC app.

# Scripting your application {#basic_scripting}

An application adds its own commands and functions as native functions. They receive the arguments already
evaluated (numbers, strings, arrays or structures: fabgl::FabBasic::field(), fabgl::FabBasic::newStruct()) and return a value in `result`; returning false stops the program with the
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

fabgl::FabBasic::execute() compiles one or more statements typed by the user (`print x * 2 : circle 10, 10, 5`)
after the compiled program: they see its global variables (with the values of the last run), its `sub`s, `function`s and
`const`s, and the variables they create stay for the next execute(). run() then runs them. A compile error leaves the
program and its variables unchanged; `sub` and `function` can't be defined there.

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

usedNativeFlags() combines the flags of the natives used by the last compile() or execute(): fabgl::BasicRuntime marks the
console, graphics, sprites, mouse and keyboard commands with fabgl::BasicUsesScreen (`input` too) and, among them, those
that need the graphic screen with fabgl::BasicUsesGraphics (all but `cls`, `inkey`, `getkey`, `keydown` and `input`); sound,
files, network and the core functions don't use the screen. fabgl::BasicRuntime::onOutput receives the console text
(`print`, `files`...) instead of the screen, fabgl::BasicRuntime::onReadLine reads the lines of `input`,
fabgl::BasicRuntime::onClear replaces `cls` and fabgl::BasicRuntime::onPoll is called while the program runs and waits
(show the collected text from there, a few times per second). `begin(false)` prepares the runtime without touching
the screen (end() then leaves it too), `begin(false, true)` also keeps the current directory. The Immediate pane of
the @ref app_FabBASIC IDE works this way.

A program can declare that it doesn't use the graphic screen with the `graphics off` directive:
fabgl::FabBasic::graphicsOff() is then true after compile() and the natives with fabgl::BasicUsesGraphics are
compile errors. The IDE runs such programs in the Immediate pane, with the same delegates.

# Memory and speed {#basic_memory}

The interpreter takes about 57 KB of flash, the runtime commands 18 KB more (uiCodeEditor 15 KB). A program takes a
few bytes of bytecode per statement plus 8 bytes per variable; strings and arrays are allocated as needed (in PSRAM
when the heap puts them there). The value stack (setStackSize(), default 1024 values) and the call depth
(setMaxCallDepth(), default 256) limit the recursion: the C stack is not used by the user code.
