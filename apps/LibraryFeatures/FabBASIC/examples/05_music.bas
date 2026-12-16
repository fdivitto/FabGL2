' Music
' A melody with PLAY, a scale with SOUND and a small keyboard piano.
' PLAY uses the music macro language: notes A..G (# or + sharp, - flat),
' O octave, L length, T tempo, R rest, V volume, W wave (0 sine, 1 square,
' 2 triangle, 3 sawtooth, 4 noise). SOUND plays a frequency without waiting.

PRINT "Ode to Joy"
PLAY "T140 W2 O4 L4 E E F G G F E D C C D E E. L8 D L2 D"
PLAY "L4 E E F G G F E D C C D E D. L8 C L2 C"
PRINT

PRINT "A scale with SOUND"
f = 261.63
FOR i = 0 TO 12
  SOUND f * 2 ^ (i / 12), 150, 80, 1
  DELAY 160
NEXT
PRINT

PRINT "Piano: keys A S D F G H J K play notes, ESC exits"
notes = "ASDFGHJK"
DIM freq(7)
freq = [262, 294, 330, 349, 392, 440, 494, 523]
DO
  k = UCASE(GETKEY)
  IF k = "ESC" THEN EXIT DO
  p = INSTR(notes, k)
  IF LEN(k) = 1 AND p > 0 THEN
    SOUND freq(p - 1), 300, 100, 2
    PRINT k; " ";
  END IF
LOOP
