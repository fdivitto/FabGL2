' Analog clock
' Trigonometry, thick lines and time. ESC to exit.
' time is the clock of the ESP32: it starts at power on unless the time has
' been set (for example from the network).

cx = width / 2
cy = height / 2
r = min(cx, cy) - 20

sub Hand(angle, length, c, w)
  a = (angle - 90) * pi / 180
  penwidth w
  line cx, cy, cx + cos(a) * length, cy + sin(a) * length, c
  penwidth 1
end sub

cls
fillcircle cx, cy, r + 8, gray
fillcircle cx, cy, r, blue
for i = 0 to 59
  a = i * 6 * pi / 180
  if i mod 5 = 0 then d = 14 else d = 5
  line cx + cos(a) * (r - d), cy + sin(a) * (r - d), cx + cos(a) * (r - 2), cy + sin(a) * (r - 2), brightwhite
next

last = ""
do
  t = time
  if t <> last then
    ' erase the previous hands
    if last <> "" then
      Hand hh * 30 + mm / 2, r * 0.5, blue, 5
      Hand mm * 6, r * 0.75, blue, 3
      Hand ss * 6, r * 0.85, blue, 1
    end if
    hh = val(left(t, 2)) mod 12
    mm = val(mid(t, 4, 2))
    ss = val(right(t, 2))
    Hand hh * 30 + mm / 2, r * 0.5, brightwhite, 5
    Hand mm * 6, r * 0.75, brightcyan, 3
    Hand ss * 6, r * 0.85, brightred, 1
    fillcircle cx, cy, 6, brightyellow
    font 4
    fillrect cx - 40, cy + r / 2, cx + 40, cy + r / 2 + 16, blue
    text cx - 32, cy + r / 2, t, brightyellow
    last = t
  end if
  delay 50
loop until inkey = "ESC"
