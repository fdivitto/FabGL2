// FabBASIC quick reference, shown by the IDE (F1). Topics start with "' ---- Title ----"; comment lines are shown as
// text, the other lines as highlighted code

#pragma once


static const char HelpText[] = R"FABBASIC(' FabBASIC quick reference
' Choose a topic on the left. ESC or F1 closes the help.
' Full guide: https://www.fabglib.org (User Guide, "FabBASIC")
'
' FabBASIC is a structured BASIC: no line numbers, SUB and FUNCTION
' with local variables, IF / SELECT CASE, FOR, WHILE, DO, REPEAT.
' The program runs on the whole screen: CTRL+C stops it.
'
' The Immediate pane at the bottom runs statements at once:
' type PRINT 2 + 3 and press Enter. It sees the variables, the
' SUBs and the FUNCTIONs of the program. Drag the bar above its
' title with the mouse to make it taller or shorter.

' ---- IDE keys ------------------------------------------------------------
' Menus: ALT + the underlined letter (ALT+F File...) or F10, then the
' arrows and Enter, or the underlined letter of an item. ESC closes.
' F5 or CTRL+R: run the program (CTRL+C stops it)
' CTRL+N: new program, CTRL+O: open (.bas files only)
' CTRL+S: save, F2: save as (adds .bas)
' F4: examples, F9: options, F1: this help
' CTRL+F: find, F3: find next, CTRL+G: go to line
' F6: switch between the editor and the Immediate pane
'
' Editing: CTRL+Z undo, CTRL+Y redo, CTRL+X cut, CTRL+C copy, CTRL+V paste,
' CTRL+A select all, CTRL+D duplicate the line, CTRL+L delete the line,
' TAB and SHIFT+TAB indent. The mouse selects text, the wheel scrolls.

' ---- Immediate pane ------------------------------------------------------
' Enter runs the line, UP / DOWN recall the previous lines.
' Statements that draw, use the keyboard (INPUT, INKEY...) or the
' mouse run on the whole screen, the others print in the pane.
' The program in the editor is compiled (not run) when it changes:
' its SUBs, FUNCTIONs and CONSTs can be used. After a run its
' variables keep their last values.
PRINT 2 ^ 10, SQR(2)
FOR i = 1 TO 5 : PRINT i * i; " "; : NEXT
FILES
CIRCLE 100, 100, 50, RED

' ---- Options -------------------------------------------------------------
' Options (F9): color theme (light, dark, blue) and accent, editor
' font and size, line numbers, indentation, cursor shape, Immediate
' pane, keyboard layout and WiFi network. They are saved for the next
' start. Defaults puts back the default values (applied with OK).

' ---- Program structure ---------------------------------------------------
' No line numbers. Names are case insensitive, any length.
' ' or REM start a comment, " _" continues a line, ":" separates statements.
' A variable takes the type of the value assigned to it, unless declared:
' DIM name AS INTEGER, FLOAT, STRING or ANY (declared ones convert numbers).
x = 10                       ' integer
y = 2.5                      ' floating point
title = "FabGL"              ' string
a = [1, 2, "three"]          ' array literal
DIM count AS INTEGER         ' declared: always an integer (2.6 -> 3)
DIM user AS STRING = "guest" ' declared with a value
DIM grid(9, 9), names(20) AS STRING  ' arrays (0..size), up to 4 dimensions
CONST SPEED = 4
x += 1 : title &= "!"        ' also -= *= /=
REDIM grid(20, 20)           ' new size (contents cleared)
SWAP x, y
DATA 1, 2, "three" : READ p, q, r : RESTORE

' ---- Control flow --------------------------------------------------------
IF x > 5 THEN PRINT "big" ELSE PRINT "small"
IF x = 1 THEN
  PRINT "one"
ELSEIF x = 2 THEN
  PRINT "two"
ELSE
  PRINT "many"
END IF
FOR i = 1 TO 10 STEP 2 : PRINT i : NEXT
FOR EACH item IN a : PRINT item : NEXT
WHILE x > 0 : x -= 1 : WEND
DO WHILE x < 5 : x += 1 : LOOP          ' also DO ... LOOP UNTIL cond
REPEAT : x -= 1 : UNTIL x = 0
SELECT CASE x
  CASE 1, 2      : PRINT "1 or 2"
  CASE 3 TO 9    : PRINT "3..9"
  CASE IS > 100  : PRINT "big"
  CASE ELSE      : PRINT "other"
END SELECT
' EXIT FOR / WHILE / DO / REPEAT / SUB / FUNCTION, CONTINUE FOR..., END

' ---- Procedures and functions --------------------------------------------
SUB Greet(who AS STRING)       ' variables of a SUB are local; globals are
  LOCAL times AS INTEGER = 1   ' visible. Arrays are passed by reference
  PRINT "Hello "; who
END SUB
FUNCTION Square(n)             ' parameters and results may have AS type
  RETURN n * n
END FUNCTION
FUNCTION Describe(n) AS STRING
  RETURN "value " & n
END FUNCTION
Greet "world"
PRINT Square(7)

' ---- Operators -----------------------------------------------------------
' Arithmetic: + - * / \ (integer division) MOD ^
' Strings: & (concatenation)
' Comparison: = <> < > <= >=
' Logic: AND OR XOR NOT (bitwise), ANDALSO ORELSE (short circuit)
' TRUE = -1, FALSE = 0

' ---- Console -------------------------------------------------------------
PRINT "a"; "b", "next zone"; : PRINT
INPUT "Your name"; n : LINE INPUT l
CLS : LOCATE 5, 10 : COLOR BRIGHTYELLOW, BLUE
' CSRLIN POS ROWS COLUMNS
k = INKEY       ' "" or the key: "A", "UP", "DOWN", "LEFT", "RIGHT",
k = GETKEY      ' "ENTER", "ESC", "SPACE", "F1".. (GETKEY waits)
IF KEYDOWN("LEFT") THEN PRINT "left is held"

' ---- Graphics ------------------------------------------------------------
' Colors: 0..15 or BLACK RED GREEN YELLOW BLUE MAGENTA CYAN WHITE GRAY
' BRIGHTRED BRIGHTGREEN BRIGHTYELLOW BRIGHTBLUE BRIGHTMAGENTA BRIGHTCYAN
' BRIGHTWHITE, or RGB(r, g, b). The color argument is optional (PEN/BRUSH)
PEN RED : BRUSH BLUE : PENWIDTH 2
PSET 10, 10 : c = POINT(10, 10)
LINE 0, 0, 100, 100, GREEN
MOVETO 0, 0 : LINETO 50, 20
RECT 10, 10, 60, 40 : FILLRECT 10, 10, 60, 40, CYAN
CIRCLE 100, 100, 30 : FILLCIRCLE 100, 100, 20, RGB(255, 128, 0)
ELLIPSE 200, 100, 80, 40 : FILLELLIPSE 200, 100, 60, 30
POLYGON xs, ys : FILLPOLYGON xs, ys     ' arrays of coordinates
FONT 4 : TEXT 10, 200, "Hello", BRIGHTWHITE   ' fonts 0..7
' TEXTWIDTH(s) TEXTHEIGHT WIDTH HEIGHT
SCROLL 0, -8 : WAITVSYNC : PALETTE 1, 255, 128, 0

' ---- Sprites -------------------------------------------------------------
' BITMAP n, w, h, data: "." transparent, "0".."9" "A".."F" colors
BITMAP 0, 3, 3, ".F.FFF.F."
SPRITE 0, 0                   ' sprite 0 with bitmap 0 (more = frames)
SPRITEPOS 0, 100, 50 : SPRITESHOW 0, TRUE : SPRITEFRAME 0, -1 ' next frame
' SPRITEX(n) SPRITEY(n) SPRITEHIT(a, b)   DRAWBITMAP n, x, y

' ---- Sound ---------------------------------------------------------------
SOUND 440, 200               ' frequency, ms [, volume 0..127 [, wave 0..4]]
PLAY "T120 O4 L8 C D E F G"  ' A..G # - . R O < > L T V W
BEEP : SILENCE

' ---- Mouse and time ------------------------------------------------------
MOUSE 1 : x = MOUSEX : y = MOUSEY : b = MOUSEB    ' b: 1 left, 2 right
DELAY 500 : t = MILLIS : s = TIMER : PRINT TIME, DATE

' ---- Files ---------------------------------------------------------------
' Relative paths start from /SD (the SD card).
OPEN "data.txt" FOR OUTPUT AS #1 : PRINT #1, "hello" : CLOSE #1
OPEN "data.txt" FOR INPUT AS #1 : LINE INPUT #1, l : CLOSE #1
' FOR APPEND, EOF(n), LOF(n), EXISTS(f), KILL f, RENAME a, b
' FILES, DIRLIST(), MKDIR d, RMDIR d, CHDIR d, CURDIR

' ---- Network -------------------------------------------------------------
' WIFI connects to the network set in Options (F9)
WIFI                         ' or WIFI "network", "password"
PRINT IPADDRESS, NETCONNECTED
p = HTTPGET("https://www.fabglib.org") : PRINT HTTPSTATUS
ok = DOWNLOAD("https://www.fabglib.org/index.html", "index.html")

' ---- Functions -----------------------------------------------------------
' Math: ABS SGN INT FIX CINT ROUND SQR SIN COS TAN ATN ATAN2 EXP LOG LOG10
'       PI RND (0..1) RND(n) (0..n-1) RANDOMIZE MIN MAX CLAMP
' Strings: LEN LEFT RIGHT MID INSTR UCASE LCASE TRIM LTRIM RTRIM
'       STR VAL CHR ASC HEX BIN SPACE STRING REPLACE SPLIT JOIN
' Arrays: UBOUND LBOUND SORT a [, descending]
' Other: TYPENAME(v) ("INTEGER", "FLOAT", "STRING", "ARRAY"), ERROR msg
)FABBASIC";
