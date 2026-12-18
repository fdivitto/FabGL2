' Hello World

CLS
w = WIDTH : h = HEIGHT

' colored rectangles
colors = [RED, YELLOW, GREEN, CYAN, BLUE, MAGENTA]
FOR i = 0 TO 5
  m = i * 4
  RECT m, m, w - 1 - m, h - 1 - m, colors(i)
NEXT

' text centered
FONT 7
CTEXT h / 2 - 30, "Hello World FabGL2!", BRIGHTYELLOW

GETKEY
