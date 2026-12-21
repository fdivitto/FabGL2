' Paint
' Draw with the mouse: left button paints, right button changes color.
' Click the color bar to choose a color, C clears, ESC exits.

mouse 1
cls
font 3
c = brightyellow
size = 3

sub Palette
  for i = 0 to 15
    fillrect i * 20, 0, i * 20 + 19, 15, i
  next
  rect c * 20, 0, c * 20 + 19, 15, brightwhite
  text 330, 1, "left: paint  right/top bar: color  C: clear  ESC: exit", brightwhite
end sub

Palette
lx = -1
do
  x = mousex
  y = mousey
  b = mouseb
  if b and 1 then
    if y < 16 then
      if x < 320 then c = x \ 20 : Palette
      lx = -1
    else
      if lx >= 0 then
        penwidth size
        line lx, ly, x, y, c
        penwidth 1
      else
        fillcircle x, y, size \ 2, c
      end if
      lx = x
      ly = y
    end if
  else
    lx = -1
  end if
  if b and 2 then
    c = (c + 1) mod 16
    Palette
    do : delay 10 : loop while mouseb and 2
  end if
  k = ucase(inkey)
  if k = "C" then cls : Palette
  delay 5
loop until k = "ESC"
