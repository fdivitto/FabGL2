' Snake
' A complete game: arrays, keyboard (inkey), graphics and sound.
' Arrow keys to move, ESC to exit.

const CELL = 16
cols = width \ CELL
rows = height \ CELL - 1
dim sx[cols * rows], sy[cols * rows]

sub DrawCell(x, y, c)
  fillrect x * CELL + 1, (y + 1) * CELL + 1, x * CELL + CELL - 2, (y + 1) * CELL + CELL - 2, c
end sub

sub PlaceFood
  do
    fx = rnd(cols)
    fy = rnd(rows)
    free = true
    for i = 0 to length - 1
      if sx[i] = fx and sy[i] = fy then free = false
    next
  loop until free
  DrawCell fx, fy, brightred
end sub

sub ShowScore
  fillrect 0, 0, width - 1, CELL - 1, blue
  font 3
  text 4, 1, "SNAKE   Score: " + str(score) + "   Best: " + str(best), brightwhite
end sub

best = 0
randomize timer
do
  cls
  length = 4
  for i = 0 to length - 1
    sx[i] = cols \ 2 - i
    sy[i] = rows \ 2
    DrawCell sx[i], sy[i], brightgreen
  next
  dx = 1
  dy = 0
  score = 0
  ShowScore
  PlaceFood
  alive = true
  while alive
    k = inkey
    select case k
      case "UP"
        if dy = 0 then dx = 0 : dy = -1
      case "DOWN"
        if dy = 0 then dx = 0 : dy = 1
      case "LEFT"
        if dx = 0 then dx = -1 : dy = 0
      case "RIGHT"
        if dx = 0 then dx = 1 : dy = 0
      case "ESC"
        end
    end select
    nx = sx[0] + dx
    ny = sy[0] + dy
    if nx < 0 or ny < 0 or nx >= cols or ny >= rows then alive = false
    for i = 0 to length - 2
      if sx[i] = nx and sy[i] = ny then alive = false
    next
    if alive then
      eat = (nx = fx and ny = fy)
      if not eat then
        DrawCell sx[length - 1], sy[length - 1], black
      else
        length += 1
        score += 10
        if score > best then best = score
        sound 1200, 40, 80, 1
        ShowScore
      end if
      for i = length - 1 to 1 step -1
        sx[i] = sx[i - 1]
        sy[i] = sy[i - 1]
      next
      sx[0] = nx
      sy[0] = ny
      DrawCell nx, ny, brightgreen
      if eat then PlaceFood
      delay max(40, 120 - score / 5)
    end if
  wend
  play "T200 W1 O3 L8 C < G E C"
  font 5
  text width / 2 - 110, height / 2 - 10, "GAME OVER - ENTER", brightyellow
  do
    k = getkey
  loop until k = "ENTER" or k = "ESC"
loop until k = "ESC"
