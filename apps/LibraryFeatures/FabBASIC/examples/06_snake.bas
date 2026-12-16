' Snake
' A complete game: arrays, keyboard (INKEY), graphics and sound.
' Arrow keys to move, ESC to exit.

CONST CELL = 16
cols = WIDTH \ CELL
rows = HEIGHT \ CELL - 1
DIM sx(cols * rows), sy(cols * rows)

SUB DrawCell(x, y, c)
  FILLRECT x * CELL + 1, (y + 1) * CELL + 1, x * CELL + CELL - 2, (y + 1) * CELL + CELL - 2, c
END SUB

SUB PlaceFood
  DO
    fx = RND(cols)
    fy = RND(rows)
    free = TRUE
    FOR i = 0 TO length - 1
      IF sx(i) = fx AND sy(i) = fy THEN free = FALSE
    NEXT
  LOOP UNTIL free
  DrawCell fx, fy, BRIGHTRED
END SUB

SUB ShowScore
  FILLRECT 0, 0, WIDTH - 1, CELL - 1, BLUE
  FONT 3
  TEXT 4, 1, "SNAKE   Score: " + STR(score) + "   Best: " + STR(best), BRIGHTWHITE
END SUB

best = 0
RANDOMIZE TIMER
DO
  CLS
  length = 4
  FOR i = 0 TO length - 1
    sx(i) = cols \ 2 - i
    sy(i) = rows \ 2
    DrawCell sx(i), sy(i), BRIGHTGREEN
  NEXT
  dx = 1
  dy = 0
  score = 0
  ShowScore
  PlaceFood
  alive = TRUE
  WHILE alive
    k = INKEY
    SELECT CASE k
      CASE "UP"
        IF dy = 0 THEN dx = 0 : dy = -1
      CASE "DOWN"
        IF dy = 0 THEN dx = 0 : dy = 1
      CASE "LEFT"
        IF dx = 0 THEN dx = -1 : dy = 0
      CASE "RIGHT"
        IF dx = 0 THEN dx = 1 : dy = 0
      CASE "ESC"
        END
    END SELECT
    nx = sx(0) + dx
    ny = sy(0) + dy
    IF nx < 0 OR ny < 0 OR nx >= cols OR ny >= rows THEN alive = FALSE
    FOR i = 0 TO length - 2
      IF sx(i) = nx AND sy(i) = ny THEN alive = FALSE
    NEXT
    IF alive THEN
      eat = (nx = fx AND ny = fy)
      IF NOT eat THEN
        DrawCell sx(length - 1), sy(length - 1), BLACK
      ELSE
        length += 1
        score += 10
        IF score > best THEN best = score
        SOUND 1200, 40, 80, 1
        ShowScore
      END IF
      FOR i = length - 1 TO 1 STEP -1
        sx(i) = sx(i - 1)
        sy(i) = sy(i - 1)
      NEXT
      sx(0) = nx
      sy(0) = ny
      DrawCell nx, ny, BRIGHTGREEN
      IF eat THEN PlaceFood
      DELAY MAX(40, 120 - score / 5)
    END IF
  WEND
  PLAY "T200 W1 O3 L8 C < G E C"
  FONT 5
  TEXT WIDTH / 2 - 110, HEIGHT / 2 - 10, "GAME OVER - ENTER", BRIGHTYELLOW
  DO
    k = GETKEY
  LOOP UNTIL k = "ENTER" OR k = "ESC"
LOOP UNTIL k = "ESC"
