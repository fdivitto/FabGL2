// FabBASIC reference (the words of the language are written in lower case), shown by the IDE (F1). Topics start with "' ---- Title ----"; comment lines are shown as text,
// the other lines as highlighted code, indented by 4. Shown with a 6x13 font: lines up to 74 characters (after the
// indentation) fit at 640x480 (HelpColumns in FabBASIC.cpp), smaller screens get a horizontal scroll bar

#pragma once


static const char HelpText[] = R"FABBASIC(' FabBASIC reference
' Choose a topic on the left. ESC or F1 closes the help.
' Manual (PDF, tutorial + detailed reference with examples):
'   www.fabglib.org/FabBASIC_Manual.pdf
'
' FabBASIC is a structured BASIC: no line numbers, sub and function
' with local variables, if / select case, for, while, do, repeat.
' The program runs on the whole screen: CTRL+C stops it.
'
' How to read this reference:
'   [x]      x is optional
'   -> v     the function returns v
'   n        a number, i an integer, s a string, a an array
'   x, y     coordinates in pixels (0, 0 = top left)
'   c        a color (see "Colors")
'   true is -1, false is 0: any value other than 0 is true.
' Functions are used in expressions, with parentheses: x = len(s).
' The words of the language are in lower case here, but the case
' doesn't matter. Statements are commands, without parentheses:
' circle 10, 10, 5.
' A function without arguments needs no parentheses: t = millis.

' ---- IDE keys ------------------------------------------------------------
' Menus: ALT + the underlined letter (ALT+F File...) or F10, then the
' arrows and Enter, or the underlined letter of an item. ESC closes.
' Keyboards without a left ALT: AltGr + the letter.
' F5 or CTRL+R: run the program (CTRL+C stops it)
' CTRL+N: new program, CTRL+O: open (.bas files only)
' CTRL+S: save, F2: save as (adds .bas)
' F4: examples, F9: options, F1: this help
' CTRL+F9: default screen resolution (see Options)
' CTRL+F: find, F3: find next, CTRL+G: go to line
' F6: switch between the editor and the Immediate pane
'
' Editing: CTRL+Z undo, CTRL+Y redo, CTRL+X cut, CTRL+C copy,
' CTRL+V paste, CTRL+A select all, CTRL+D duplicate the line,
' CTRL+L delete the line, TAB and SHIFT+TAB indent.
' The mouse selects text, the wheel scrolls.

' ---- Immediate pane ------------------------------------------------------
' Enter runs the line, UP / DOWN recall the previous lines.
' Statements that draw or use the mouse run on the whole screen,
' the others print in the pane (input is typed in the input line,
' cls clears the pane).
' The program in the editor is compiled (not run) when it changes:
' its subs, functions and consts can be used. After a run its
' variables keep their last values. Drag the bar above the pane
' title to make it taller or shorter.
print 2 ^ 10, sqr(2)
for i = 1 to 5 : print i * i; " "; : next
files
circle 100, 100, 50, red

' ---- Options -------------------------------------------------------------
' Tools, Options (F9): color theme (light, dark, blue) and accent,
' editor font and size, line numbers, indentation, cursor shape,
' Immediate pane, keyboard layout and WiFi network. They are saved
' for the next start.
' Size of the font: height in points and size of a character. If the
' monitor shows squashed characters choose a tall one (8x16, 6x12,
' 9x18), if they are too narrow a wide one (8x8, 8x13).
' Screen: resolution of the IDE (bigger ones have 4 or 2 colors). The
' new one is only tried: press OK within 15 seconds to keep it, else
' the default one comes back. CTRL+F9 goes back to the default one at
' any time. Programs start with the resolution and the colors of the
' IDE: they can choose others with the screen command.
' Defaults + OK puts back the default values, the default resolution,
' the height of the Immediate pane and the Hello World program.

' ---- Program structure ---------------------------------------------------
' No line numbers. Names are case insensitive, any length, letters,
' digits and "_". ', # or rem start a comment, " _" at the end of a line
' continues it, ":" separates statements on the same line.
' The program runs from the first line; subs and functions can be
' anywhere (they run only when called). end stops the program.
' graphics off (anywhere outside subs, usually on the first line):
' the program doesn't use the graphic screen and runs in the
' Immediate pane, next to the code. print, input, inkey, getkey,
' keydown and cls work; drawing, color, locate, sprites and the
' mouse are compile errors.
'
' Values: integers (32 bit), floating point numbers, strings, arrays,
' structures. Integer results that overflow become floating point.
x = 10                       ' integer
y = 2.5E3                    ' floating point
m = &hFF + &b101             ' hexadecimal and binary integers
title = "Say ""hi"""         ' string: "" is a quote inside it
msg = "Hi {user}, {x + 1} points"
                             ' {expression}: its value
' {expression} inside a string is replaced by the value of the
' expression, which may contain strings ("{left(s, 2) & "."}");
' {{ and }} are { and }.
'
' A variable is created by the first assignment and takes the type
' of the value. A declared variable keeps its type and converts
' the numbers assigned to it (2.6 -> 3 for an integer):
dim count as integer         ' types: see "Types"
dim user as string = "guest"
                             ' declared with a value
dim a as float, b as string  ' more variables
const SPEED = 4, NAME = "Rex"
                             ' constants
let x = 1                    ' let is optional
x += 1 : x -= 2 : x *= 3 : x /= 4 : title &= "!"
swap x, y                    ' exchanges two variables
data 1, 2, "three"           ' values read by read
read p, q, r                 ' next data values
restore                      ' read starts again from the first data

' ---- Types ---------------------------------------------------------------
' Types of dim, local, parameters, results and fields:
'   integer      -2147483648..2147483647 (the same as int32)
'   int8 uint8   -128..127, 0..255
'   int16 uint16 -32768..32767, 0..65535
'   int32 uint32 -2147483648..2147483647, 0..4294967295
'   float        floating point number (7 digits)
'   char         one character, or an empty string
'   string       text of any length
'   any          every value, like an undeclared variable
' A value out of the range of its type is an error. Arrays of these
' types take less memory (int8: 1 byte per element, any: 8).
dim level as uint8, key as char = "A"
key = 66                     ' a number is a character code: "B"
' A structure groups more values (fields) under one name. Define it
' outside subs, anywhere in the program:
type Person
  dim name as string
  dim age as integer, marks[4] as uint8
end type
dim p as Person              ' a variable may be called Person too
p.name = "Ann" : p.age = 31 : p.marks[0] = 9
dim team[9] as Person        ' array of structures
team[0] = p                  ' copies all the fields
foreach m in team : m.age += 1 : next     ' changes the array
' Structures are passed to subs by reference; = and <> compare all
' the fields, print shows them.

' ---- Arrays --------------------------------------------------------------
' Indexes start from 0. dim a[10] has 11 elements: a[0]..a[10].
' Round brackets work too: dim a(10), a(0).
' Up to 4 dimensions. Arrays are passed to subs by reference.
dim grid[9, 9]               ' 10 x 10, all 0
dim names[20] as string      ' typed array
redim grid[20, 20]           ' new size (contents cleared)
v = [1, 2.5, "three"]        ' array literal (1 dimension)
v[0] = 7 : print grid[2, 3]
s = "basic" : s[0] = "B"      ' characters of a string, from 0
foreach item in v : print item : next     ' every element
foreach item, i in v                      ' i = index 0, 1...
  print i; ": "; item
next
' foreach gives a copy of each element (structures are not copied,
' see "Types"); with ref it gives the element itself:
foreach ref item in v : item *= 2 : next  ' changes the array
' Multi-dimensional arrays are walked row after row, strings
' character by character. for each is the same as foreach.
' Functions for arrays: see "Array functions".

' ---- Control flow --------------------------------------------------------
if x > 5 then print "big" else print "small"
if x = 1 then
  print "one"
elseif x = 2 then            ' any number of elseif
  print "two"
else
  print "many"
end if                       ' or endif
for i = 1 to 10 step 2       ' step is optional (1), may be < 0
  print i
next                         ' next i is accepted too
foreach [ref] item [, index] in a : print item : next
while x > 0 : x -= 1 : wend
do while x < 5 : x += 1 : loop
                             ' do until cond ... loop
do : x -= 1 : loop until x = 0
                             ' loop while cond, or do ... loop
repeat : x -= 1 : until x = 0
select case x
  case 1, 2      : print "1 or 2"
  case 3 to 9    : print "3..9"
  case is > 100  : print "big"
  case else      : print "other"
end select
' exit for, foreach, while, do, repeat: leave the loop
' continue for, foreach, while, do, repeat: next iteration
' exit sub, exit function: return at once
' end: stops the program

' ---- Procedures and functions --------------------------------------------
' A sub is called as a statement, a function returns a value.
' Their variables (parameters, local, first assignments) are local;
' a name assigned outside any sub is a global variable, visible
' everywhere. Numbers and strings are passed by value, arrays by
' reference. ref before a parameter gives its final value back to
' the variable of the caller. They can call themselves (recursion).
sub Greet(who as string, times)
  local i as integer         ' local variable, also with "= value"
  for i = 1 to times : print "Hello "; who : next
end sub
function Square(n)           ' parameters may have as type
  return n * n               ' return value: result of the function
end function
function Describe(n) as string
                             ' the result converted to a type
  return "value " & n
end function
sub Double(ref x)            ' changes the variable of the caller
  x *= 2
end sub
Greet "world", 2             ' or call Greet("world", 2)
print Square(7)
k = 5 : Double k : print k   ' 10

' ---- Operators -----------------------------------------------------------
' From the highest priority:
'   ^                 power
'   - +               sign
'   * / \ mod         multiply, divide, integer division, remainder
'   + -               add, subtract (+ joins strings too)
'   &                 joins strings (and numbers as text)
'   = <> < > <= >=    compare numbers or strings -> true / false
'   not               bitwise not
'   and andalso       bitwise and; andalso skips the right side
'   or xor orelse     bitwise or, xor; orelse skips the right side
' Parentheses change the order. 7 / 2 -> 3.5, 6 / 2 -> 3,
' 7 \ 2 -> 3, 7 mod 2 -> 1, "a" & 1 -> "a1".

' ---- Console -------------------------------------------------------------
' The console writes text on the screen, with its own font.
print [e] [; e] [, e]        ' ";" joins, "," goes to the next zone
' A ";" or "," at the end doesn't go to a new line.
input ["prompt";] var [, var...]
                             ' reads values separated by ","
line input ["prompt";] var   ' reads a whole line
cls                          ' clears the screen
locate row, col              ' cursor position (1, 1 = top left)
color c [, background]       ' text colors
csrlin                       ' -> cursor row (1..)
pos                          ' -> cursor column (1..)
rows                         ' -> number of text rows
columns                      ' -> number of text columns
consolefont name [, size]    ' font of the console, clears the screen
                             ' (fixed width fonts, see Text and fonts)

' ---- Keyboard ------------------------------------------------------------
inkey                        ' -> pressed key or "" (no wait)
getkey                       ' -> key, waits for it
getkey                       ' as a statement: waits for a key
keydown(name)                ' -> true while the key is held
' inkey and getkey return the character ("a", "A", "?") or a name:
' UP DOWN LEFT RIGHT ENTER ESC SPACE TAB BACKSPACE DEL INS HOME end
' PGUP PGDN F1..F12. keydown also accepts SHIFT CTRL ALT and the
' letters and digits ("A", "5").
if keydown("LEFT") then x -= 1

' ---- Colors --------------------------------------------------------------
' Color numbers 0..15, or these functions:
'   black (0) red (1) green (2) yellow (3) blue (4) magenta (5)
'   cyan (6) white (7) gray (8) brightred (9) brightgreen (10)
'   brightyellow (11) brightblue (12) brightmagenta (13)
'   brightcyan (14) brightwhite (15)
rgb(r, g, b)                 ' -> color, components 0..255
palette i, r, g, b           ' changes the color number i (0..15)

' ---- Screen modes --------------------------------------------------------
screen w, h [, colors]       ' changes the resolution, clears the screen
                             ' (without colors: the most available)
screen                       ' back to the starting mode
screencolors                 ' -> colors of the mode: 2, 4, 8 or 16
screenmodes                  ' -> array of modes, like "1024x768x4"
' VGA: 320x240, 400x300, 512x384, 640x480 (2 to 16 colors),
'   800x600, 1024x768 (2 or 4), 1280x720, 1280x768 (2).
' TFT displays: the sizes that fit the panel.
' The big modes need PSRAM and a monitor that supports them; the
' height can be a few lines less: use width and height.
' With fewer colors each color is shown with the nearest one:
'   2 colors: 0 black, 1 white     4: also red (1) and green (2)
'   8 colors: 0 black, 1 red, 2 green, 3 yellow, 4 blue,
'             5 magenta, 6 cyan, 7 white
' Changing the mode removes the sprites (not the bitmaps). The
' starting mode is back when the program ends.

' ---- Graphics ------------------------------------------------------------
' The color argument is optional: without it lines use the pen
' color, filled shapes the brush color.
pen c                        ' color of lines and outlines
brush c                      ' color of filled shapes
penwidth n                   ' line width in pixels
width                        ' -> screen width in pixels
height                       ' -> screen height in pixels
pset x, y [, c]              ' draws a pixel
point(x, y)                  ' -> color of a pixel
line x1, y1, x2, y2 [, c]
moveto x, y                  ' moves the pen
lineto x, y [, c]            ' line from the pen position
rect x1, y1, x2, y2 [, c]    ' rectangle outline
fillrect x1, y1, x2, y2 [, c]
circle x, y, radius [, c]
fillcircle x, y, radius [, c]
ellipse x, y, width, height [, c]
                             ' centered on x, y
fillellipse x, y, width, height [, c]
polygon xs, ys [, c]         ' xs, ys: arrays of coordinates
fillpolygon xs, ys [, c]
scroll dx, dy                ' moves the screen content
waitvsync                    ' waits the end of the frame

' ---- Text and fonts ------------------------------------------------------
font n                       ' font of text (not of the console)
' 0 = 4x6, 1 = 6x8, 2 = 8x8, 3 = 8x14, 4 = 8x16, 5 = 10x20,
' 6 = proportional 16, 7 = proportional 24
font name [, size]           ' font by name, size = height in pixels
font n, size                 ' the font n enlarged
' Names: sans (proportional), fixed, vga, sansfixed, serif, courier,
'   slant, computer, lcd, block, broadway, gothic, wiggly
' Big sizes enlarge the font 2, 3, 4... times: textheight gives
' the real height.
fontnames                    ' -> array with the names of the fonts
fontsizes(name)              ' -> array of the sizes not enlarged
text x, y, s [, c]           ' draws s (or a number) at x, y
ctext y, s [, c]             ' draws s centered on the screen width
textwidth(s)                 ' -> width of s in pixels
textheight                   ' -> height of the font in pixels

' ---- Bitmaps and sprites -------------------------------------------------
' Bitmaps 0..63, sprites 0..31.
bitmap n, width, height, data
                             ' defines a bitmap
' data: one character per pixel, row after row: "." or space =
' transparent, "0".."9" "A".."F" = colors 0..15.
bitmap 0, 3, 3, ".F.FFF.F."
drawbitmap n, x, y           ' draws a bitmap on the screen
sprite n, bitmap [, bitmap...]
                             ' defines and shows a sprite
' (more bitmaps = animation frames)
spritepos n, x, y            ' moves a sprite
spriteshow n, visible        ' true shows, false hides
spriteframe n, frame         ' frame 0.., -1 = next frame
spritex(n)                   ' -> x of the sprite
spritey(n)                   ' -> y of the sprite
spritehit(n1, n2)            ' -> true if the two sprites touch

' ---- Sound ---------------------------------------------------------------
sound freq, ms [, volume [, wave]]
                             ' plays a tone, doesn't wait
' freq in Hz, ms duration, volume 0..127 (100),
' wave: 0 sine, 1 square, 2 triangle, 3 sawtooth, 4 noise
play s                       ' plays music, waits the end
' play commands: A..G note (# or + sharp, - flat, then length and
' "." dots), R rest, N0..84 note number, O0..7 octave, < > octave
' down / up, L1..64 length (4 = quarter), T32..255 tempo, V0..15
' volume, W0..4 wave, MS MN ML staccato / normal / legato.
play "T120 O4 L8 C D E F G4 R4 > C2"
beep                         ' short beep
silence                      ' stops all sounds

' ---- Mouse ---------------------------------------------------------------
mouse on                     ' true shows the pointer, false hides it
mousex                       ' -> pointer x
mousey                       ' -> pointer y
mouseb                       ' -> buttons: 1 left, 2 right, 4 middle
if mouseb and 1 then pset mousex, mousey

' ---- Time ----------------------------------------------------------------
delay ms                     ' waits ms milliseconds
millis                       ' -> milliseconds since the start
timer                        ' -> seconds since the start (float)
time                         ' -> "hh:mm:ss"
date                         ' -> "yyyy-mm-dd"
' time and date read the clock of the board: it is not set at power
' on (it starts from 1970-01-01).

' ---- Math functions ------------------------------------------------------
abs(n)                       ' -> absolute value
sgn(n)                       ' -> -1, 0 or 1
int(n)                       ' -> integer <= n (int(-2.5) = -3)
fix(n)                       ' -> integer part (fix(-2.5) = -2)
cint(n)                      ' -> nearest integer
round(n [, digits])          ' -> n rounded to digits decimals
sqr(n)                       ' -> square root
sin(n)  cos(n)  tan(n)       ' -> trigonometry, n in radians
atn(n)                       ' -> arc tangent (radians)
atan2(y, x)                  ' -> angle of the point x, y
exp(n)                       ' -> e ^ n
log(n)                       ' -> natural logarithm
log10(n)                     ' -> base 10 logarithm
pi                           ' -> 3.14159...
rnd                          ' -> random number 0 <= r < 1
rnd(n)                       ' -> random integer 0..n-1
randomize [seed]             ' new random sequence
min(n1, n2 [, ...])          ' -> smallest (also min(array))
max(n1, n2 [, ...])          ' -> largest (also max(array))
clamp(n, lo, hi)             ' -> n limited to lo..hi

' ---- String functions ----------------------------------------------------
' Positions start from 1 (but s[0] is the first character of s).
len(s)                       ' -> number of characters
left(s, n)                   ' -> the first n characters
right(s, n)                  ' -> the last n characters
mid(s, start [, n])          ' -> n characters from start
instr([start,] s, find)      ' -> position of find in s, 0 = none
ucase(s)  lcase(s)           ' -> upper case, lower case
trim(s)  ltrim(s)  rtrim(s)  ' -> without the spaces at the ends
str(n)                       ' -> number as text
val(s)                       ' -> number from text (0 if none)
chr(i)                       ' -> character with code i
asc(s)                       ' -> code of the first character
hex(i [, digits])            ' -> hexadecimal text
bin(i [, digits])            ' -> binary text
space(n)                     ' -> n spaces
string(n, ch)                ' -> ch (text or code) n times
replace(s, find, new)        ' -> s with every find replaced
split(s [, separator])       ' -> array of the parts (sep. ",")
join(a [, separator])        ' -> text of the elements of a

' ---- Array functions -----------------------------------------------------
len(a)                       ' -> number of elements
ubound(a [, dimension])      ' -> last index (dimension 1..4)
lbound(a [, dimension])      ' -> first index (always 0)
sort a [, descending]        ' sorts the array (numbers first)
min(a)  max(a)               ' -> smallest, largest element
split(s)  join(a)            ' text <-> array, see "String functions"

' ---- Other functions -----------------------------------------------------
typename(v)                  ' -> "INTEGER" "FLOAT" "STRING" "ARRAY",
                             '    "UINT32", name of a structure
error s                      ' stops the program with the message s

' ---- System --------------------------------------------------------------
' Memory in bytes. type: none = all the heap, "INTERNAL" (the RAM of
' the chip) or "PSRAM" (external RAM, when the board has it).
freemem([type])              ' -> free memory
maxalloc([type])             ' -> biggest block that can be allocated
minfreemem([type])           ' -> lowest free memory since the start
totalmem([type])             ' -> size of the heap
chipmodel                    ' -> "ESP32" or "ESP32-S3"
chiprevision                 ' -> chip revision ("3.0")
cpucores                     ' -> number of cores
cpufreq                      ' -> CPU clock in MHz
uptime                       ' -> seconds since the board started
resetreason                  ' -> "Power on", "Software restart",
                             '    "Watchdog", "Brownout", "Panic"...
macaddress                   ' -> MAC address ("d8:a0:1d:4c:74:e4")
idfversion                   ' -> ESP-IDF version ("v6.1.1")
diskfree([path])             ' -> free KB on the drive of path
disksize([path])             ' -> size of the drive in KB
' diskfree and disksize use the current folder when path is missing
' and return -1 when the drive can't be read.
restart                      ' restarts the board (save first!)
print "Free: {freemem("INTERNAL") \ 1024} KB"

' ---- GPIO, ADC, PWM ------------------------------------------------------
' Pins are GPIO numbers. Never use pins taken by the video, the
' keyboard, the SD card or the audio of the board. The pins used by
' the program are reset when it ends.
pinmode pin, mode            ' mode: "INPUT", "INPUT_PULLUP",
                             '    "INPUT_PULLDOWN", "OUTPUT",
                             '    "OUTPUT_OPENDRAIN"
pinwrite pin, v              ' output level: 0 = low, else high
pinread(pin)                 ' -> level of the pin (0 or 1)
adcread(pin)                 ' -> analog input, raw 0..4095
adcvoltage(pin)              ' -> analog input in millivolts
' ADC1 pins only: GPIO 32..39 on ESP32, GPIO 1..10 on ESP32-S3.
' Range 0..about 3100 mV (calibrated when the chip allows it).
pwm pin, freq [, duty]       ' PWM output, freq in Hz, duty 0..100
                             '    (%, default 50); again = change
pwmstop pin                  ' stops the PWM (pin low)
' Up to 7 PWM pins with up to 3 different frequencies.
pwm 2, 1000, 25              ' 1 KHz, high for 25% of the time

' ---- I2C and SPI ---------------------------------------------------------
' Data to send: an array of bytes ([1, 2, &HFF]), a string or one
' number. Received data: an array of bytes (numbers 0..255).
i2cbegin sda, scl [, freq [, bus]]
                             ' starts the I2C bus (100000 Hz, bus 1;
                             '    bus 0 is shared with the board)
i2cwrite address, data       ' sends data (7 bit address)
i2cread(address, n)          ' -> array of n bytes from the device
i2cwriteread(address, data, n)
                             ' -> writes data (e.g. a register), then
                             '    reads n bytes
i2cprobe(address)            ' -> true when the device answers
i2cscan                      ' -> array of the addresses that answer
i2cend                       ' closes the bus
spibegin clk, mosi, miso, cs [, freq [, mode]]
                             ' starts SPI (1000000 Hz, mode 0..3);
                             '    -1 = pin not used
spitransfer(data)            ' -> sends data, returns the bytes
                             '    received meanwhile (also statement)
spiend                       ' closes the bus
i2cbegin 21, 22
temp = i2cwriteread(&h48, 0, 2)   ' register 0 of a sensor
print temp[0]; "."; temp[1]

' ---- Serial port (UART) -------------------------------------------------
' Ports 1 and 2 (0 is the console). timeout in ms: -1 = forever.
uartbegin port, baud, tx, rx [, format]
                             ' starts the port; tx or rx -1 = not
                             '    used; format "8N1" (bits 5..8,
                             '    parity N/E/O, stop bits 1 or 2)
uartwrite port, data         ' sends a string, an array of bytes or
                             '    one byte
uartprint port [, v]         ' sends v as text, then CR LF
uartavailable(port)          ' -> bytes received, not read yet
uartread(port [, max [, timeout]])
                             ' -> string with the bytes received
                             '    (max 256), "" when none arrives
                             '    within timeout (default 0)
uartreadbytes(port, n [, timeout])
                             ' -> array of n bytes (fewer on timeout,
                             '    default -1)
uartreadline(port [, timeout])
                             ' -> next line without CR LF, "" on
                             '    timeout (default -1)
uartend port                 ' closes the port
uartbegin 1, 9600, 17, 16
uartprint 1, "AT"
print uartreadline(1, 1000)

' ---- Files ---------------------------------------------------------------
' Paths are relative to the current folder (/SD at the start,
' the SD card). Up to 8 files open at the same time (#1..#8).
open "data.txt" for output as #1
                             ' for input, output, append
print #1, "hello"; 42        ' writes like print
input #1, a, b               ' reads values separated by ","
line input #1, l             ' reads a line
close #1                     ' close alone closes every file
eof(n)                       ' -> true at the end of file #n
lof(n)                       ' -> size of file #n in bytes
exists(path)                 ' -> true if the file exists
kill path                    ' deletes a file
rename old, new              ' renames a file

' ---- Folders -------------------------------------------------------------
files [folder]               ' lists a folder on the console
dirlist([folder])            ' -> array of names (folders end in /)
chdir folder                 ' current folder ("..": up one)
curdir                       ' -> current folder
mkdir folder                 ' creates a folder
rmdir folder                 ' removes an empty folder

' ---- Network -------------------------------------------------------------
wifi [name, password]        ' connects to a WiFi network
' Without arguments: the network set in Options (F9).
netconnected                 ' -> true if connected
ipaddress                    ' -> IP address as text
httpget(url [, maxLength])   ' -> page content ("" on errors)
httpstatus                   ' -> HTTP status of the last httpget
download url, path           ' saves a web file on the SD card
ok = download(url, path)     ' as a function -> true if done
' HTTP and HTTPS. httpget reads up to 32768 characters unless
' maxLength is given.

' ---- Web server ----------------------------------------------------------
' A small web server: the program waits for the requests of the
' browsers in a loop and answers each one. Open http://address/
' (ipaddress) from a device on the same network.
webstart [port]              ' starts the server (port 80)
webrequest([ms])             ' -> true when a request arrived
' waits up to ms milliseconds (0 = just check)
webmethod                    ' -> "GET", "POST"...
webpath                      ' -> path without the query ("/led")
webquery                     ' -> text after "?" ("a=1&b=2")
webparam(name)               ' -> parameter of the query or of
                             '    the form (POST), "" if missing
webparams                    ' -> array of the parameter names
webheader(name)              ' -> header ("User-Agent"...) or ""
webbody                      ' -> body of the request (POST)
webclient                    ' -> IP address of the browser
webrespond text [, status [, type]]
                             ' answers (200, "text/html")
webrespondfile path [, type] ' sends a file (404 if missing)
webredirect url              ' the browser goes to url (303)
webstop                      ' stops the server
' A request not answered gets "404 Not Found" at the next
' webrequest. The server stops when the program ends.
' Characters beyond ASCII arrive from the browsers as UTF-8.
webstart
do
  if webrequest(100) then
    if webpath = "/" then webrespond "<h1>Hi {webparam("name")}</h1>"
  end if
loop until inkey = "ESC"

' ---- MQTT ----------------------------------------------------------------
' MQTT client (plain TCP, port 1883): messages published on "topics"
' by boards, sensors and PCs, exchanged through a broker. Public test
' brokers: test.mosquitto.org, broker.hivemq.com.
mqttconnect host [, port [, id [, user, password]]]
                             ' connects to the broker (port 1883,
                             '    id = random "fabgl-..." name)
mqttdisconnect               ' closes the connection
mqttconnected                ' -> true while connected
mqttwill topic, msg [, qos [, retain]]
                             ' message the broker publishes if the
                             '    connection drops (before connecting)
mqttpublish topic, msg [, qos [, retain]]
                             ' sends a message (qos 0 or 1)
mqttsubscribe topic [, qos]  ' receives the messages of topic:
                             '    + = one level, # = all below
mqttunsubscribe topic        ' stops receiving topic
mqttreceive([ms])            ' -> true when a message arrived
' waits up to ms milliseconds (0 = just check); the message stays
' available until the next mqttreceive:
mqtttopic                    ' -> topic of the message
mqttmessage                  ' -> text of the message
mqttretained                 ' -> true for a retained message
' A retain message is kept by the broker and sent to every new
' subscriber. Messages that arrive while the program does something
' else are queued (16). The connection closes when the program ends.
mqttconnect "test.mosquitto.org"
mqttsubscribe "fabbasic/demo/#"
mqttpublish "fabbasic/demo/temp", 21.5
do
  if mqttreceive(100) then print mqtttopic; " = "; mqttmessage
loop until inkey = "ESC"

' ---- Language models (LLM) -----------------------------------------------
' Questions to an AI model on a server with the OpenAI API: Ollama,
' llama.cpp, LM Studio... on your network, or on the Internet.
' Ollama must be exposed to the network (see its settings).
llmserver address [, model [, key]]
                             ' "192.168.1.10" = Ollama, or the URL
                             '    "https://api.openai.com/v1"
                             '    model "" = the first of the server
llmmodels                    ' -> array: models of the server
llmsystem text               ' instructions for the model
llmset name, value           ' "model", "stream" (true, false),
                             '    "show_thinking" (true, false),
                             '    "history" (bytes), "timeout" (ms)
                             '    or a parameter of the API:
                             '    "temperature", "max_tokens",
                             '    "reasoning_effort"... ("" = none)
llmask(question)             ' -> the whole answer ("" on errors)
llmsend question             ' starts an answer (streaming)
llmreceive([ms])             ' -> true: new piece in llmtext
' waits up to ms milliseconds; without ms waits for the next piece,
' false = end of the answer
llmtext                      ' -> last piece received
llmanswer                    ' -> answer received so far
llmbusy                      ' -> true until the answer ends
llmthinking                  ' -> true while the model reasons. After
                             '    llmset "show_thinking", true the
                             '    reasoning comes in llmtext too
llmstop                      ' stops the answer
llmerror                     ' -> last error ("" = none)
llmclear                     ' starts a new conversation
llmadd role, text            ' adds a message: "user", "assistant"
                             '    or "system"
' The model remembers the conversation until llmclear or the end of
' the program. Errors don't stop the program: test llmerror.
llmserver "192.168.1.10"
llmsend "Why is the sky blue?"
while llmreceive
  print llmtext;
wend
print llmerror
)FABBASIC";
