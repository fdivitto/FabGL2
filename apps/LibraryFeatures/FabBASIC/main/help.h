// FabBASIC reference, shown by the IDE (F1). Topics start with "' ---- Title ----"; comment lines are shown as text,
// the other lines as highlighted code, indented by 4. Shown with a 6x13 font: lines up to 74 characters (after the
// indentation) fit at 640x480 (HelpColumns in FabBASIC.cpp), smaller screens get a horizontal scroll bar

#pragma once


static const char HelpText[] = R"FABBASIC(' FabBASIC reference
' Choose a topic on the left. ESC or F1 closes the help.
' Manual (PDF, tutorial + detailed reference with examples):
'   www.fabglib.org/FabBASIC_Manual.pdf
'
' FabBASIC is a structured BASIC: no line numbers, SUB and FUNCTION
' with local variables, IF / SELECT CASE, FOR, WHILE, DO, REPEAT.
' The program runs on the whole screen: CTRL+C stops it.
'
' How to read this reference:
'   [x]      x is optional
'   -> v     the function returns v
'   n        a number, i an integer, s a string, a an array
'   x, y     coordinates in pixels (0, 0 = top left)
'   c        a color (see "Colors")
'   TRUE is -1, FALSE is 0: any value other than 0 is true.
' Functions are used in expressions, with parentheses: x = LEN(s).
' Statements are commands, without parentheses: CIRCLE 10, 10, 5.
' A function without arguments needs no parentheses: t = MILLIS.

' ---- IDE keys ------------------------------------------------------------
' Menus: ALT + the underlined letter (ALT+F File...) or F10, then the
' arrows and Enter, or the underlined letter of an item. ESC closes.
' Keyboards without a left ALT: AltGr + the letter.
' F5 or CTRL+R: run the program (CTRL+C stops it)
' CTRL+N: new program, CTRL+O: open (.bas files only)
' CTRL+S: save, F2: save as (adds .bas)
' F4: examples, F9: options, F1: this help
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
' the others print in the pane (INPUT is typed in the input line,
' CLS clears the pane).
' The program in the editor is compiled (not run) when it changes:
' its SUBs, FUNCTIONs and CONSTs can be used. After a run its
' variables keep their last values. Drag the bar above the pane
' title to make it taller or shorter.
PRINT 2 ^ 10, SQR(2)
FOR i = 1 TO 5 : PRINT i * i; " "; : NEXT
FILES
CIRCLE 100, 100, 50, RED

' ---- Options -------------------------------------------------------------
' Tools, Options (F9): color theme (light, dark, blue) and accent,
' editor font and size, line numbers, indentation, cursor shape,
' Immediate pane, keyboard layout and WiFi network. They are saved
' for the next start. Defaults + OK puts back the default values,
' the height of the Immediate pane and the Hello World program.

' ---- Program structure ---------------------------------------------------
' No line numbers. Names are case insensitive, any length, letters,
' digits and "_". ' or REM start a comment, " _" at the end of a line
' continues it, ":" separates statements on the same line.
' The program runs from the first line; SUBs and FUNCTIONs can be
' anywhere (they run only when called). END stops the program.
' GRAPHICS OFF (anywhere outside SUBs, usually on the first line):
' the program doesn't use the graphic screen and runs in the
' Immediate pane, next to the code. PRINT, INPUT, INKEY, GETKEY,
' KEYDOWN and CLS work; drawing, COLOR, LOCATE, sprites and the
' mouse are compile errors.
'
' Values: integers (32 bit), floating point numbers, strings, arrays.
' Integer results that overflow become floating point.
x = 10                       ' integer
y = 2.5E3                    ' floating point
m = &HFF + &B101             ' hexadecimal and binary integers
title = "Say ""hi"""         ' string: "" is a quote inside it
msg = "Hi {user}, {x + 1} points"
                             ' {expression}: its value
' {expression} inside a string is replaced by the value of the
' expression, which may contain strings ("{LEFT(s, 2) & "."}");
' {{ and }} are { and }.
'
' A variable is created by the first assignment and takes the type
' of the value. A declared variable keeps its type and converts
' the numbers assigned to it (2.6 -> 3 for an INTEGER):
DIM count AS INTEGER         ' types: INTEGER FLOAT STRING ANY
DIM user AS STRING = "guest"
                             ' declared with a value
DIM a AS FLOAT, b AS STRING  ' more variables
CONST SPEED = 4, NAME = "Rex"
                             ' constants
LET x = 1                    ' LET is optional
x += 1 : x -= 2 : x *= 3 : x /= 4 : title &= "!"
SWAP x, y                    ' exchanges two variables
DATA 1, 2, "three"           ' values read by READ
READ p, q, r                 ' next DATA values
RESTORE                      ' READ starts again from the first DATA

' ---- Arrays --------------------------------------------------------------
' Indexes start from 0. DIM a(10) has 11 elements: a(0)..a(10).
' Up to 4 dimensions. Arrays are passed to SUBs by reference.
DIM grid(9, 9)               ' 10 x 10, all 0
DIM names(20) AS STRING      ' typed array
REDIM grid(20, 20)           ' new size (contents cleared)
v = [1, 2.5, "three"]        ' array literal (1 dimension)
v(0) = 7 : PRINT grid(2, 3)
FOREACH item IN v : PRINT item : NEXT     ' every element
FOREACH item, i IN v                      ' i = index 0, 1...
  PRINT i; ": "; item
NEXT
' FOREACH gives a copy of each element: to change the array assign
' v(i). Multi-dimensional arrays are walked row after row, strings
' character by character. FOR EACH is the same as FOREACH.
' Functions for arrays: see "Array functions".

' ---- Control flow --------------------------------------------------------
IF x > 5 THEN PRINT "big" ELSE PRINT "small"
IF x = 1 THEN
  PRINT "one"
ELSEIF x = 2 THEN            ' any number of ELSEIF
  PRINT "two"
ELSE
  PRINT "many"
END IF                       ' or ENDIF
FOR i = 1 TO 10 STEP 2       ' STEP is optional (1), may be < 0
  PRINT i
NEXT                         ' NEXT i is accepted too
FOREACH item [, index] IN a : PRINT item : NEXT   ' see "Arrays"
WHILE x > 0 : x -= 1 : WEND
DO WHILE x < 5 : x += 1 : LOOP
                             ' DO UNTIL cond ... LOOP
DO : x -= 1 : LOOP UNTIL x = 0
                             ' LOOP WHILE cond, or DO ... LOOP
REPEAT : x -= 1 : UNTIL x = 0
SELECT CASE x
  CASE 1, 2      : PRINT "1 or 2"
  CASE 3 TO 9    : PRINT "3..9"
  CASE IS > 100  : PRINT "big"
  CASE ELSE      : PRINT "other"
END SELECT
' EXIT FOR, FOREACH, WHILE, DO, REPEAT: leave the loop
' CONTINUE FOR, FOREACH, WHILE, DO, REPEAT: next iteration
' EXIT SUB, EXIT FUNCTION: return at once
' END: stops the program

' ---- Procedures and functions --------------------------------------------
' A SUB is called as a statement, a FUNCTION returns a value.
' Their variables (parameters, LOCAL, first assignments) are local;
' a name assigned outside any SUB is a global variable, visible
' everywhere. Numbers and strings are passed by value, arrays by
' reference. They can call themselves (recursion).
SUB Greet(who AS STRING, times)
  LOCAL i AS INTEGER         ' local variable, also with "= value"
  FOR i = 1 TO times : PRINT "Hello "; who : NEXT
END SUB
FUNCTION Square(n)           ' parameters may have AS type
  RETURN n * n               ' RETURN value: result of the function
END FUNCTION
FUNCTION Describe(n) AS STRING
                             ' the result converted to a type
  RETURN "value " & n
END FUNCTION
Greet "world", 2             ' or CALL Greet("world", 2)
PRINT Square(7)

' ---- Operators -----------------------------------------------------------
' From the highest priority:
'   ^                 power
'   - +               sign
'   * / \ MOD         multiply, divide, integer division, remainder
'   + -               add, subtract (+ joins strings too)
'   &                 joins strings (and numbers as text)
'   = <> < > <= >=    compare numbers or strings -> TRUE / FALSE
'   NOT               bitwise not
'   AND ANDALSO       bitwise and; ANDALSO skips the right side
'   OR XOR ORELSE     bitwise or, xor; ORELSE skips the right side
' Parentheses change the order. 7 / 2 -> 3.5, 6 / 2 -> 3,
' 7 \ 2 -> 3, 7 MOD 2 -> 1, "a" & 1 -> "a1".

' ---- Console -------------------------------------------------------------
' The console writes text on the screen with the current font.
PRINT [e] [; e] [, e]        ' ";" joins, "," goes to the next zone
' A ";" or "," at the end doesn't go to a new line.
INPUT ["prompt";] var [, var...]
                             ' reads values separated by ","
LINE INPUT ["prompt";] var   ' reads a whole line
CLS                          ' clears the screen
LOCATE row, col              ' cursor position (1, 1 = top left)
COLOR c [, background]       ' text colors
CSRLIN                       ' -> cursor row (1..)
POS                          ' -> cursor column (1..)
ROWS                         ' -> number of text rows
COLUMNS                      ' -> number of text columns

' ---- Keyboard ------------------------------------------------------------
INKEY                        ' -> pressed key or "" (no wait)
GETKEY                       ' -> key, waits for it
GETKEY                       ' as a statement: waits for a key
KEYDOWN(name)                ' -> TRUE while the key is held
' INKEY and GETKEY return the character ("a", "A", "?") or a name:
' UP DOWN LEFT RIGHT ENTER ESC SPACE TAB BACKSPACE DEL INS HOME END
' PGUP PGDN F1..F12. KEYDOWN also accepts SHIFT CTRL ALT and the
' letters and digits ("A", "5").
IF KEYDOWN("LEFT") THEN x -= 1

' ---- Colors --------------------------------------------------------------
' Color numbers 0..15, or these functions:
'   BLACK (0) RED (1) GREEN (2) YELLOW (3) BLUE (4) MAGENTA (5)
'   CYAN (6) WHITE (7) GRAY (8) BRIGHTRED (9) BRIGHTGREEN (10)
'   BRIGHTYELLOW (11) BRIGHTBLUE (12) BRIGHTMAGENTA (13)
'   BRIGHTCYAN (14) BRIGHTWHITE (15)
RGB(r, g, b)                 ' -> color, components 0..255
PALETTE i, r, g, b           ' changes the color number i (0..15)

' ---- Graphics ------------------------------------------------------------
' The color argument is optional: without it lines use the pen
' color, filled shapes the brush color.
PEN c                        ' color of lines and outlines
BRUSH c                      ' color of filled shapes
PENWIDTH n                   ' line width in pixels
WIDTH                        ' -> screen width in pixels
HEIGHT                       ' -> screen height in pixels
PSET x, y [, c]              ' draws a pixel
POINT(x, y)                  ' -> color of a pixel
LINE x1, y1, x2, y2 [, c]
MOVETO x, y                  ' moves the pen
LINETO x, y [, c]            ' line from the pen position
RECT x1, y1, x2, y2 [, c]    ' rectangle outline
FILLRECT x1, y1, x2, y2 [, c]
CIRCLE x, y, radius [, c]
FILLCIRCLE x, y, radius [, c]
ELLIPSE x, y, width, height [, c]
                             ' centered on x, y
FILLELLIPSE x, y, width, height [, c]
POLYGON xs, ys [, c]         ' xs, ys: arrays of coordinates
FILLPOLYGON xs, ys [, c]
SCROLL dx, dy                ' moves the screen content
WAITVSYNC                    ' waits the end of the frame

' ---- Text and fonts ------------------------------------------------------
FONT n                       ' font of TEXT (not of the console)
' 0 = 4x6, 1 = 6x8, 2 = 8x8, 3 = 8x14, 4 = 8x16, 5 = 10x20,
' 6 = proportional 16, 7 = proportional 24
TEXT x, y, s [, c]           ' draws s (or a number) at x, y
CTEXT y, s [, c]             ' draws s centered on the screen width
TEXTWIDTH(s)                 ' -> width of s in pixels
TEXTHEIGHT                   ' -> height of the font in pixels

' ---- Bitmaps and sprites -------------------------------------------------
' Bitmaps 0..63, sprites 0..31.
BITMAP n, width, height, data
                             ' defines a bitmap
' data: one character per pixel, row after row: "." or space =
' transparent, "0".."9" "A".."F" = colors 0..15.
BITMAP 0, 3, 3, ".F.FFF.F."
DRAWBITMAP n, x, y           ' draws a bitmap on the screen
SPRITE n, bitmap [, bitmap...]
                             ' defines and shows a sprite
' (more bitmaps = animation frames)
SPRITEPOS n, x, y            ' moves a sprite
SPRITESHOW n, visible        ' TRUE shows, FALSE hides
SPRITEFRAME n, frame         ' frame 0.., -1 = next frame
SPRITEX(n)                   ' -> x of the sprite
SPRITEY(n)                   ' -> y of the sprite
SPRITEHIT(n1, n2)            ' -> TRUE if the two sprites touch

' ---- Sound ---------------------------------------------------------------
SOUND freq, ms [, volume [, wave]]
                             ' plays a tone, doesn't wait
' freq in Hz, ms duration, volume 0..127 (100),
' wave: 0 sine, 1 square, 2 triangle, 3 sawtooth, 4 noise
PLAY s                       ' plays music, waits the end
' PLAY commands: A..G note (# or + sharp, - flat, then length and
' "." dots), R rest, N0..84 note number, O0..7 octave, < > octave
' down / up, L1..64 length (4 = quarter), T32..255 tempo, V0..15
' volume, W0..4 wave, MS MN ML staccato / normal / legato.
PLAY "T120 O4 L8 C D E F G4 R4 > C2"
BEEP                         ' short beep
SILENCE                      ' stops all sounds

' ---- Mouse ---------------------------------------------------------------
MOUSE on                     ' TRUE shows the pointer, FALSE hides it
MOUSEX                       ' -> pointer x
MOUSEY                       ' -> pointer y
MOUSEB                       ' -> buttons: 1 left, 2 right, 4 middle
IF MOUSEB AND 1 THEN PSET MOUSEX, MOUSEY

' ---- Time ----------------------------------------------------------------
DELAY ms                     ' waits ms milliseconds
MILLIS                       ' -> milliseconds since the start
TIMER                        ' -> seconds since the start (float)
TIME                         ' -> "hh:mm:ss"
DATE                         ' -> "yyyy-mm-dd"
' TIME and DATE read the clock of the board: it is not set at power
' on (it starts from 1970-01-01).

' ---- Math functions ------------------------------------------------------
ABS(n)                       ' -> absolute value
SGN(n)                       ' -> -1, 0 or 1
INT(n)                       ' -> integer <= n (INT(-2.5) = -3)
FIX(n)                       ' -> integer part (FIX(-2.5) = -2)
CINT(n)                      ' -> nearest integer
ROUND(n [, digits])          ' -> n rounded to digits decimals
SQR(n)                       ' -> square root
SIN(n)  COS(n)  TAN(n)       ' -> trigonometry, n in radians
ATN(n)                       ' -> arc tangent (radians)
ATAN2(y, x)                  ' -> angle of the point x, y
EXP(n)                       ' -> e ^ n
LOG(n)                       ' -> natural logarithm
LOG10(n)                     ' -> base 10 logarithm
PI                           ' -> 3.14159...
RND                          ' -> random number 0 <= r < 1
RND(n)                       ' -> random integer 0..n-1
RANDOMIZE [seed]             ' new random sequence
MIN(n1, n2 [, ...])          ' -> smallest (also MIN(array))
MAX(n1, n2 [, ...])          ' -> largest (also MAX(array))
CLAMP(n, lo, hi)             ' -> n limited to lo..hi

' ---- String functions ----------------------------------------------------
' Positions start from 1.
LEN(s)                       ' -> number of characters
LEFT(s, n)                   ' -> the first n characters
RIGHT(s, n)                  ' -> the last n characters
MID(s, start [, n])          ' -> n characters from start
INSTR([start,] s, find)      ' -> position of find in s, 0 = none
UCASE(s)  LCASE(s)           ' -> upper case, lower case
TRIM(s)  LTRIM(s)  RTRIM(s)  ' -> without the spaces at the ends
STR(n)                       ' -> number as text
VAL(s)                       ' -> number from text (0 if none)
CHR(i)                       ' -> character with code i
ASC(s)                       ' -> code of the first character
HEX(i [, digits])            ' -> hexadecimal text
BIN(i [, digits])            ' -> binary text
SPACE(n)                     ' -> n spaces
STRING(n, ch)                ' -> ch (text or code) n times
REPLACE(s, find, new)        ' -> s with every find replaced
SPLIT(s [, separator])       ' -> array of the parts (sep. ",")
JOIN(a [, separator])        ' -> text of the elements of a

' ---- Array functions -----------------------------------------------------
LEN(a)                       ' -> number of elements
UBOUND(a [, dimension])      ' -> last index (dimension 1..4)
LBOUND(a [, dimension])      ' -> first index (always 0)
SORT a [, descending]        ' sorts the array (numbers first)
MIN(a)  MAX(a)               ' -> smallest, largest element
SPLIT(s)  JOIN(a)            ' text <-> array, see "String functions"

' ---- Other functions -----------------------------------------------------
TYPENAME(v)                  ' -> "INTEGER" "FLOAT" "STRING" "ARRAY"
ERROR s                      ' stops the program with the message s

' ---- System --------------------------------------------------------------
' Memory in bytes. type: none = all the heap, "INTERNAL" (the RAM of
' the chip) or "PSRAM" (external RAM, when the board has it).
FREEMEM([type])              ' -> free memory
MAXALLOC([type])             ' -> biggest block that can be allocated
MINFREEMEM([type])           ' -> lowest free memory since the start
TOTALMEM([type])             ' -> size of the heap
CHIPMODEL                    ' -> "ESP32" or "ESP32-S3"
CHIPREVISION                 ' -> chip revision ("3.0")
CPUCORES                     ' -> number of cores
CPUFREQ                      ' -> CPU clock in MHz
UPTIME                       ' -> seconds since the board started
RESETREASON                  ' -> "Power on", "Software restart",
                             '    "Watchdog", "Brownout", "Panic"...
MACADDRESS                   ' -> MAC address ("d8:a0:1d:4c:74:e4")
IDFVERSION                   ' -> ESP-IDF version ("v6.1.1")
DISKFREE([path])             ' -> free KB on the drive of path
DISKSIZE([path])             ' -> size of the drive in KB
' DISKFREE and DISKSIZE use the current folder when path is missing
' and return -1 when the drive can't be read.
RESTART                      ' restarts the board (save first!)
PRINT "Free: {FREEMEM("INTERNAL") \ 1024} KB"

' ---- GPIO, ADC, PWM ------------------------------------------------------
' Pins are GPIO numbers. Never use pins taken by the video, the
' keyboard, the SD card or the audio of the board. The pins used by
' the program are reset when it ends.
PINMODE pin, mode            ' mode: "INPUT", "INPUT_PULLUP",
                             '    "INPUT_PULLDOWN", "OUTPUT",
                             '    "OUTPUT_OPENDRAIN"
PINWRITE pin, v              ' output level: 0 = low, else high
PINREAD(pin)                 ' -> level of the pin (0 or 1)
ADCREAD(pin)                 ' -> analog input, raw 0..4095
ADCVOLTAGE(pin)              ' -> analog input in millivolts
' ADC1 pins only: GPIO 32..39 on ESP32, GPIO 1..10 on ESP32-S3.
' Range 0..about 3100 mV (calibrated when the chip allows it).
PWM pin, freq [, duty]       ' PWM output, freq in Hz, duty 0..100
                             '    (%, default 50); again = change
PWMSTOP pin                  ' stops the PWM (pin low)
' Up to 7 PWM pins with up to 3 different frequencies.
PWM 2, 1000, 25              ' 1 KHz, high for 25% of the time

' ---- I2C and SPI ---------------------------------------------------------
' Data to send: an array of bytes ([1, 2, &HFF]), a string or one
' number. Received data: an array of bytes (numbers 0..255).
I2CBEGIN sda, scl [, freq [, bus]]
                             ' starts the I2C bus (100000 Hz, bus 1;
                             '    bus 0 is shared with the board)
I2CWRITE address, data       ' sends data (7 bit address)
I2CREAD(address, n)          ' -> array of n bytes from the device
I2CWRITEREAD(address, data, n)
                             ' -> writes data (e.g. a register), then
                             '    reads n bytes
I2CPROBE(address)            ' -> TRUE when the device answers
I2CSCAN                      ' -> array of the addresses that answer
I2CEND                       ' closes the bus
SPIBEGIN clk, mosi, miso, cs [, freq [, mode]]
                             ' starts SPI (1000000 Hz, mode 0..3);
                             '    -1 = pin not used
SPITRANSFER(data)            ' -> sends data, returns the bytes
                             '    received meanwhile (also statement)
SPIEND                       ' closes the bus
I2CBEGIN 21, 22
temp = I2CWRITEREAD(&H48, 0, 2)   ' register 0 of a sensor
PRINT temp(0); "."; temp(1)

' ---- Serial port (UART) -------------------------------------------------
' Ports 1 and 2 (0 is the console). timeout in ms: -1 = forever.
UARTBEGIN port, baud, tx, rx [, format]
                             ' starts the port; tx or rx -1 = not
                             '    used; format "8N1" (bits 5..8,
                             '    parity N/E/O, stop bits 1 or 2)
UARTWRITE port, data         ' sends a string, an array of bytes or
                             '    one byte
UARTPRINT port [, v]         ' sends v as text, then CR LF
UARTAVAILABLE(port)          ' -> bytes received, not read yet
UARTREAD(port [, max [, timeout]])
                             ' -> string with the bytes received
                             '    (max 256), "" when none arrives
                             '    within timeout (default 0)
UARTREADBYTES(port, n [, timeout])
                             ' -> array of n bytes (fewer on timeout,
                             '    default -1)
UARTREADLINE(port [, timeout])
                             ' -> next line without CR LF, "" on
                             '    timeout (default -1)
UARTEND port                 ' closes the port
UARTBEGIN 1, 9600, 17, 16
UARTPRINT 1, "AT"
PRINT UARTREADLINE(1, 1000)

' ---- Files ---------------------------------------------------------------
' Paths are relative to the current folder (/SD at the start,
' the SD card). Up to 8 files open at the same time (#1..#8).
OPEN "data.txt" FOR OUTPUT AS #1
                             ' FOR INPUT, OUTPUT, APPEND
PRINT #1, "hello"; 42        ' writes like PRINT
INPUT #1, a, b               ' reads values separated by ","
LINE INPUT #1, l             ' reads a line
CLOSE #1                     ' CLOSE alone closes every file
EOF(n)                       ' -> TRUE at the end of file #n
LOF(n)                       ' -> size of file #n in bytes
EXISTS(path)                 ' -> TRUE if the file exists
KILL path                    ' deletes a file
RENAME old, new              ' renames a file

' ---- Folders -------------------------------------------------------------
FILES [folder]               ' lists a folder on the console
DIRLIST([folder])            ' -> array of names (folders end in /)
CHDIR folder                 ' current folder ("..": up one)
CURDIR                       ' -> current folder
MKDIR folder                 ' creates a folder
RMDIR folder                 ' removes an empty folder

' ---- Network -------------------------------------------------------------
WIFI [name, password]        ' connects to a WiFi network
' Without arguments: the network set in Options (F9).
NETCONNECTED                 ' -> TRUE if connected
IPADDRESS                    ' -> IP address as text
HTTPGET(url [, maxLength])   ' -> page content ("" on errors)
HTTPSTATUS                   ' -> HTTP status of the last HTTPGET
DOWNLOAD url, path           ' saves a web file on the SD card
ok = DOWNLOAD(url, path)     ' as a function -> TRUE if done
' HTTP and HTTPS. HTTPGET reads up to 32768 characters unless
' maxLength is given.

' ---- Web server ----------------------------------------------------------
' A small web server: the program waits for the requests of the
' browsers in a loop and answers each one. Open http://address/
' (IPADDRESS) from a device on the same network.
WEBSTART [port]              ' starts the server (port 80)
WEBREQUEST([ms])             ' -> TRUE when a request arrived
' waits up to ms milliseconds (0 = just check)
WEBMETHOD                    ' -> "GET", "POST"...
WEBPATH                      ' -> path without the query ("/led")
WEBQUERY                     ' -> text after "?" ("a=1&b=2")
WEBPARAM(name)               ' -> parameter of the query or of
                             '    the form (POST), "" if missing
WEBPARAMS                    ' -> array of the parameter names
WEBHEADER(name)              ' -> header ("User-Agent"...) or ""
WEBBODY                      ' -> body of the request (POST)
WEBCLIENT                    ' -> IP address of the browser
WEBRESPOND text [, status [, type]]
                             ' answers (200, "text/html")
WEBRESPONDFILE path [, type] ' sends a file (404 if missing)
WEBREDIRECT url              ' the browser goes to url (303)
WEBSTOP                      ' stops the server
' A request not answered gets "404 Not Found" at the next
' WEBREQUEST. The server stops when the program ends.
' Characters beyond ASCII arrive from the browsers as UTF-8.
WEBSTART
DO
  IF WEBREQUEST(100) THEN
    IF WEBPATH = "/" THEN WEBRESPOND "<h1>Hi {WEBPARAM("name")}</h1>"
  END IF
LOOP UNTIL INKEY = "ESC"

' ---- MQTT ----------------------------------------------------------------
' MQTT client (plain TCP, port 1883): messages published on "topics"
' by boards, sensors and PCs, exchanged through a broker. Public test
' brokers: test.mosquitto.org, broker.hivemq.com.
MQTTCONNECT host [, port [, id [, user, password]]]
                             ' connects to the broker (port 1883,
                             '    id = random "fabgl-..." name)
MQTTDISCONNECT               ' closes the connection
MQTTCONNECTED                ' -> TRUE while connected
MQTTWILL topic, msg [, qos [, retain]]
                             ' message the broker publishes if the
                             '    connection drops (before CONNECT)
MQTTPUBLISH topic, msg [, qos [, retain]]
                             ' sends a message (qos 0 or 1)
MQTTSUBSCRIBE topic [, qos]  ' receives the messages of topic:
                             '    + = one level, # = all below
MQTTUNSUBSCRIBE topic        ' stops receiving topic
MQTTRECEIVE([ms])            ' -> TRUE when a message arrived
' waits up to ms milliseconds (0 = just check); the message stays
' available until the next MQTTRECEIVE:
MQTTTOPIC                    ' -> topic of the message
MQTTMESSAGE                  ' -> text of the message
MQTTRETAINED                 ' -> TRUE for a retained message
' A retain message is kept by the broker and sent to every new
' subscriber. Messages that arrive while the program does something
' else are queued (16). The connection closes when the program ends.
MQTTCONNECT "test.mosquitto.org"
MQTTSUBSCRIBE "fabbasic/demo/#"
MQTTPUBLISH "fabbasic/demo/temp", 21.5
DO
  IF MQTTRECEIVE(100) THEN PRINT MQTTTOPIC; " = "; MQTTMESSAGE
LOOP UNTIL INKEY = "ESC"
)FABBASIC";
