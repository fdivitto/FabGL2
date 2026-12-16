' Hello World
' A colored greeting inside a frame. Press F5 to run it.

CLS
w = WIDTH
h = HEIGHT

' a frame of colored rectangles
FOR i = 0 TO 7
  RECT i * 4, i * 4, w - 1 - i * 4, h - 1 - i * 4, 9 + i MOD 7
NEXT

' text centered with a big proportional font
FONT 7
s = "Hello World FabGL2!"
TEXT (w - TEXTWIDTH(s)) \ 2, h \ 2 - 30, s, BRIGHTYELLOW

FONT 3
s = "Press a key to exit"
TEXT (w - TEXTWIDTH(s)) \ 2, h \ 2 + 20, s, BRIGHTCYAN

k = GETKEY
