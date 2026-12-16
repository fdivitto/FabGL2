' Paint
' Draw with the mouse: left button paints, right button changes color.
' Click the color bar to choose a color, C clears, ESC exits.

MOUSE 1
CLS
FONT 3
c = BRIGHTYELLOW
size = 3

SUB Palette
  FOR i = 0 TO 15
    FILLRECT i * 20, 0, i * 20 + 19, 15, i
  NEXT
  RECT c * 20, 0, c * 20 + 19, 15, BRIGHTWHITE
  TEXT 330, 1, "left: paint  right/top bar: color  C: clear  ESC: exit", BRIGHTWHITE
END SUB

Palette
lx = -1
DO
  x = MOUSEX
  y = MOUSEY
  b = MOUSEB
  IF b AND 1 THEN
    IF y < 16 THEN
      IF x < 320 THEN c = x \ 20 : Palette
      lx = -1
    ELSE
      IF lx >= 0 THEN
        PENWIDTH size
        LINE lx, ly, x, y, c
        PENWIDTH 1
      ELSE
        FILLCIRCLE x, y, size \ 2, c
      END IF
      lx = x
      ly = y
    END IF
  ELSE
    lx = -1
  END IF
  IF b AND 2 THEN
    c = (c + 1) MOD 16
    Palette
    DO : DELAY 10 : LOOP WHILE MOUSEB AND 2
  END IF
  k = UCASE(INKEY)
  IF k = "C" THEN CLS : Palette
  DELAY 5
LOOP UNTIL k = "ESC"
