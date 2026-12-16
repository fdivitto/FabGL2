' Starfield
' A fast animation: a few hundred stars flying toward you. ESC to exit.

w = WIDTH
h = HEIGHT
cx = w / 2
cy = h / 2
n = 150
DIM x(n), y(n), z(n), ox(n), oy(n)
RANDOMIZE TIMER
FOR i = 0 TO n - 1
  x(i) = RND(2000) - 1000
  y(i) = RND(2000) - 1000
  z(i) = 1 + RND(1000)
NEXT
CLS
FONT 3
TEXT 4, 4, "Starfield - ESC to exit", GRAY
DO
  FOR i = 0 TO n - 1
    PSET ox(i), oy(i), BLACK
    z(i) -= 12
    IF z(i) < 1 THEN
      x(i) = RND(2000) - 1000
      y(i) = RND(2000) - 1000
      z(i) = 1000
    END IF
    sx = cx + x(i) * 200 \ z(i)
    sy = cy + y(i) * 200 \ z(i)
    IF z(i) < 300 THEN c = BRIGHTWHITE ELSE IF z(i) < 600 THEN c = WHITE ELSE c = GRAY
    PSET sx, sy, c
    ox(i) = sx
    oy(i) = sy
  NEXT
LOOP UNTIL INKEY = "ESC"
