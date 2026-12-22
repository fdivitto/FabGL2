' Screen Modes
' All the resolutions, up to 1280x768 in 2 colors, and all the fonts.

modes = screenmodes
fonts = fontnames
selected = 0

do
  Menu
  do
    k = getkey
    old = selected
    if k = "UP" then selected = max(0, selected - 1)
    if k = "DOWN" then selected = min(ubound(modes), selected + 1)
    if k = "ESC" then end
    if selected <> old then
      DrawMode old
      DrawMode selected
    end if
  loop until k = "ENTER"
  m = split(modes[selected], "x")
  screen val(m[0]), val(m[1]), val(m[2])
  TestCard
  k = getkey
  screen                        ' back to the starting mode
loop


' the list of the modes, in two columns
sub Menu()
  local i
  cls
  font "sans", 24
  text 10, 6, "Screen modes", brightyellow
  for i = 0 to ubound(modes)
    DrawMode i
  next
  font "sans", 14
  text 10, height - 20, "Up, Down: choose   Enter: show   ESC: end", gray
end sub


sub DrawMode(i)
  local half, x, y, m
  half = (ubound(modes) + 2) \ 2
  x = 10 + (i \ half) * (width \ 2)
  y = 42 + (i mod half) * ((height - 70) \ half)
  m = split(modes[i], "x")
  fillrect x - 4, y - 2, x + width \ 2 - 20, y + 15, iif(i = selected, blue, black)
  font "vga", 14
  text x, y, "{m[0]} x {m[1]}", brightwhite
  text x + 100, y, "{m[2]} colors", iif(i = selected, brightwhite, cyan)
end sub


' frame, circle, all the colors and the fonts
sub TestCard()
  local w, h, n, i, x, y, bar, title
  w = width
  h = height
  n = screencolors
  rect 0, 0, w - 1, h - 1, brightwhite
  circle w \ 2, h \ 2, h \ 2 - 2, brightgreen
  ' the size of the texts follows the height of the screen
  title = "{w} x {h}"
  font "sans", h \ 7
  fillrect w \ 2 - textwidth(title) \ 2 - 4, h \ 20, w \ 2 + textwidth(title) \ 2 + 4, h \ 20 + textheight, black
  ctext h \ 20, title, brightwhite
  y = h \ 20 + textheight + 2
  font "sans", h \ 20
  ctext y, "{n} colors", brightyellow
  y += textheight + 4
  ' the colors
  bar = (w - 40) \ n
  for i = 0 to n - 1
    fillrect 20 + i * bar, y, 18 + (i + 1) * bar, y + h \ 14, i
    rect 20 + i * bar, y, 18 + (i + 1) * bar, y + h \ 14, brightwhite
  next
  y += h \ 14 + 6
  ' as many fonts as fit, at two sizes
  foreach name in fonts
    font name, 14
    if y + 32 > h - 4 then exit foreach
    text 20, y, "{name} 14", brightwhite
    font name, 28
    text 20 + w \ 3, y, "{name} 28", brightcyan
    y += 32
  next
end sub


function iif(cond, a, b)
  if cond then return a else return b
end function
