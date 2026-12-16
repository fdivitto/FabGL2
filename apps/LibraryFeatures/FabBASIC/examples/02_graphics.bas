' Graphics
' Lines, rectangles, circles, ellipses, polygons and text.
' Colors: 0..15 (or BLACK, RED, BRIGHTBLUE...) and RGB(r, g, b).

w = WIDTH
h = HEIGHT
RANDOMIZE TIMER

' a star made of lines
CLS
FOR a = 0 TO 359 STEP 6
  r = a * PI / 180
  LINE w / 2, h / 2, w / 2 + COS(r) * h * 0.45, h / 2 + SIN(r) * h * 0.45, 9 + (a \ 6) MOD 7
NEXT
FONT 5
TEXT 10, 10, "Lines", BRIGHTWHITE
DELAY 1500

' random filled shapes
CLS
FOR i = 1 TO 300
  x = RND(w)
  y = RND(h)
  SELECT CASE RND(4)
    CASE 0
      FILLRECT x, y, x + RND(80), y + RND(60), RND(16)
    CASE 1
      FILLCIRCLE x, y, 5 + RND(40), RND(16)
    CASE 2
      FILLELLIPSE x, y, 10 + RND(100), 10 + RND(50), RND(16)
    CASE ELSE
      CIRCLE x, y, 5 + RND(60), RND(16)
  END SELECT
NEXT
TEXT 10, 10, "Shapes", BRIGHTWHITE
DELAY 1500

' polygons from arrays of coordinates
CLS
DIM px(4), py(4)
FOR n = 1 TO 30
  cx = RND(w)
  cy = RND(h)
  size = 20 + RND(50)
  FOR k = 0 TO 4
    ang = k * 2 * PI / 5 - PI / 2
    px(k) = cx + COS(ang) * size
    py(k) = cy + SIN(ang) * size
  NEXT
  FILLPOLYGON px, py, RND(16)
  POLYGON px, py, BRIGHTWHITE
NEXT
TEXT 10, 10, "Polygons", BRIGHTWHITE
DELAY 1500

' gradients with RGB colors
CLS
FOR y = 0 TO h - 1 STEP 4
  FILLRECT 0, y, w - 1, y + 3, RGB(0, y * 255 / h, 255 - y * 255 / h)
NEXT
FONT 7
TEXT w / 2 - TEXTWIDTH("FabBASIC") / 2, h / 2 - 12, "FabBASIC", BRIGHTWHITE
FONT 4
LOCATE ROWS, 1
PRINT "Press a key";
k = GETKEY
