' Analog clock
' Trigonometry, thick lines and TIME. ESC to exit.
' TIME is the clock of the ESP32: it starts at power on unless the time has
' been set (for example from the network).

cx = WIDTH / 2
cy = HEIGHT / 2
r = MIN(cx, cy) - 20

SUB Hand(angle, length, c, w)
  a = (angle - 90) * PI / 180
  PENWIDTH w
  LINE cx, cy, cx + COS(a) * length, cy + SIN(a) * length, c
  PENWIDTH 1
END SUB

CLS
FILLCIRCLE cx, cy, r + 8, GRAY
FILLCIRCLE cx, cy, r, BLUE
FOR i = 0 TO 59
  a = i * 6 * PI / 180
  IF i MOD 5 = 0 THEN d = 14 ELSE d = 5
  LINE cx + COS(a) * (r - d), cy + SIN(a) * (r - d), cx + COS(a) * (r - 2), cy + SIN(a) * (r - 2), BRIGHTWHITE
NEXT

last = ""
DO
  t = TIME
  IF t <> last THEN
    ' erase the previous hands
    IF last <> "" THEN
      Hand hh * 30 + mm / 2, r * 0.5, BLUE, 5
      Hand mm * 6, r * 0.75, BLUE, 3
      Hand ss * 6, r * 0.85, BLUE, 1
    END IF
    hh = VAL(LEFT(t, 2)) MOD 12
    mm = VAL(MID(t, 4, 2))
    ss = VAL(RIGHT(t, 2))
    Hand hh * 30 + mm / 2, r * 0.5, BRIGHTWHITE, 5
    Hand mm * 6, r * 0.75, BRIGHTCYAN, 3
    Hand ss * 6, r * 0.85, BRIGHTRED, 1
    FILLCIRCLE cx, cy, 6, BRIGHTYELLOW
    FONT 4
    FILLRECT cx - 40, cy + r / 2, cx + 40, cy + r / 2 + 16, BLUE
    TEXT cx - 32, cy + r / 2, t, BRIGHTYELLOW
    last = t
  END IF
  DELAY 50
LOOP UNTIL INKEY = "ESC"
