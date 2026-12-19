' Starfield
' A fast animation: a few hundred stars flying toward you. ESC to exit.

w = width
h = height
cx = w / 2
cy = h / 2
n = 150
dim x[n], y[n], z[n], ox[n], oy[n]
randomize timer
for i = 0 to n - 1
  x[i] = rnd(2000) - 1000
  y[i] = rnd(2000) - 1000
  z[i] = 1 + rnd(1000)
next
cls
font 3
text 4, 4, "Starfield - ESC to exit", gray
do
  for i = 0 to n - 1
    pset ox[i], oy[i], black
    z[i] -= 12
    if z[i] < 1 then
      x[i] = rnd(2000) - 1000
      y[i] = rnd(2000) - 1000
      z[i] = 1000
    end if
    sx = cx + x[i] * 200 \ z[i]
    sy = cy + y[i] * 200 \ z[i]
    if z[i] < 300 then c = brightwhite else if z[i] < 600 then c = white else c = gray
    pset sx, sy, c
    ox[i] = sx
    oy[i] = sy
  next
loop until inkey = "ESC"
