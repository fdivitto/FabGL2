' Hello World

cls
w = width : h = height

' colored rectangles
colors = [red, yellow, green, cyan, blue, magenta]
for i = 0 to 5
  m = i * 4
  rect m, m, w - 1 - m, h - 1 - m, colors[i]
next

' text centered
font 7
ctext h / 2 - 30, "Hello World FabGL2!", brightyellow

getkey
