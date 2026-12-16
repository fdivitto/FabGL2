' Sprites
' Bouncing balls made with BITMAP and SPRITE, collision sound.
' BITMAP defines a picture: one character per pixel ("." = transparent,
' 0..9 and A..F = colors 0..15). SPRITE moves pictures over the screen
' without erasing what is under them.

ball = "....FFFF...." + _
        "..FFBBBBFF.." + _
        ".FBBBBBBBBF." + _
        ".FBBFFBBBBF." + _
        "FBBBFFBBBBBF" + _
        "FBBBBBBBBBBF" + _
        "FBBBBBBBBBBF" + _
        "FBBBBBBBBBBF" + _
        ".FBBBBBBBBF." + _
        ".FBBBBBBBBF." + _
        "..FFBBBBFF.." + _
        "....FFFF...."
BITMAP 0, 12, 12, ball
BITMAP 1, 12, 12, REPLACE(ball, "B", "9")
BITMAP 2, 12, 12, REPLACE(ball, "B", "A")

w = WIDTH
h = HEIGHT
' background
CLS
FOR i = 0 TO 40
  FILLRECT RND(w), RND(h), RND(w), RND(h), RND(8)
NEXT
FONT 5
TEXT 10, 10, "Sprites - press ESC to exit", BRIGHTWHITE

n = 12
DIM x(n), y(n), dx(n), dy(n)
FOR i = 0 TO n - 1
  SPRITE i, i MOD 3
  x(i) = RND(w - 12)
  y(i) = RND(h - 12)
  dx(i) = 1 + RND(4)
  dy(i) = 1 + RND(4)
NEXT

DO
  FOR i = 0 TO n - 1
    x(i) += dx(i)
    y(i) += dy(i)
    IF x(i) < 0 OR x(i) > w - 12 THEN dx(i) = -dx(i)
    IF y(i) < 0 OR y(i) > h - 12 THEN dy(i) = -dy(i)
    SPRITEPOS i, x(i), y(i)
  NEXT
  IF SPRITEHIT(0, 1) THEN SOUND 880, 20, 40
  WAITVSYNC
LOOP UNTIL INKEY = "ESC"
