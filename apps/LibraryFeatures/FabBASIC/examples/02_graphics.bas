' Graphics
' Lines, rectangles, circles, ellipses, polygons and text.
' Colors: 0..15 (or black, red, brightblue...) and RGB(r, g, b).

w = width
h = height
randomize timer

' a star made of lines
cls
for a = 0 to 359 step 6
  r = a * pi / 180
  line w / 2, h / 2, w / 2 + cos(r) * h * 0.45, h / 2 + sin(r) * h * 0.45, 9 + (a \ 6) mod 7
next
font 5
text 10, 10, "Lines", brightwhite
delay 1500

' random filled shapes
cls
for i = 1 to 300
  x = rnd(w)
  y = rnd(h)
  select case rnd(4)
    case 0
      fillrect x, y, x + rnd(80), y + rnd(60), rnd(16)
    case 1
      fillcircle x, y, 5 + rnd(40), rnd(16)
    case 2
      fillellipse x, y, 10 + rnd(100), 10 + rnd(50), rnd(16)
    case else
      circle x, y, 5 + rnd(60), rnd(16)
  end select
next
text 10, 10, "Shapes", brightwhite
delay 1500

' polygons from arrays of coordinates
cls
dim px[4], py[4]
for n = 1 to 30
  cx = rnd(w)
  cy = rnd(h)
  size = 20 + rnd(50)
  for k = 0 to 4
    ang = k * 2 * pi / 5 - pi / 2
    px[k] = cx + cos(ang) * size
    py[k] = cy + sin(ang) * size
  next
  fillpolygon px, py, rnd(16)
  polygon px, py, brightwhite
next
text 10, 10, "Polygons", brightwhite
delay 1500

' gradients with RGB colors
cls
for y = 0 to h - 1 step 4
  fillrect 0, y, w - 1, y + 3, rgb(0, y * 255 / h, 255 - y * 255 / h)
next
font 7
text w / 2 - textwidth("FabBASIC") / 2, h / 2 - 12, "FabBASIC", brightwhite
font 4
locate rows, 1
print "Press a key";
k = getkey
