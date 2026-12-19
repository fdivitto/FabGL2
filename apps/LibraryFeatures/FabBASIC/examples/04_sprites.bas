' Sprites
' Bouncing balls made with bitmap and sprite, collision sound.
' bitmap defines a picture: one character per pixel ("." = transparent,
' 0..9 and A..F = colors 0..15). sprite moves pictures over the screen
' without erasing what is under them.

picture = "....FFFF...." + _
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
bitmap 0, 12, 12, picture
bitmap 1, 12, 12, replace(picture, "B", "9")
bitmap 2, 12, 12, replace(picture, "B", "A")

w = width
h = height
' background
cls
for i = 0 to 40
  fillrect rnd(w), rnd(h), rnd(w), rnd(h), rnd(8)
next
font 5
text 10, 10, "Sprites - press ESC to exit", brightwhite

# position and speed of a ball
type Ball
  dim x as integer, y as integer
  dim dx as integer, dy as integer
end type

const BALLS = 12
dim b[BALLS - 1] as Ball
for i = 0 to BALLS - 1
  sprite i, i mod 3
  b[i].x = rnd(w - 12)
  b[i].y = rnd(h - 12)
  b[i].dx = 1 + rnd(4)
  b[i].dy = 1 + rnd(4)
next

do
  foreach p, i in b          # p is the ball number i
    p.x += p.dx
    p.y += p.dy
    if p.x < 0 or p.x > w - 12 then p.dx = -p.dx
    if p.y < 0 or p.y > h - 12 then p.dy = -p.dy
    spritepos i, p.x, p.y
  next
  if spritehit(0, 1) then sound 880, 20, 40
  waitvsync
loop until inkey = "ESC"
