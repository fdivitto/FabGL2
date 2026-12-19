' Music
' A melody with play, a scale with sound and a small keyboard piano.
' play uses the music macro language: notes A..G (# or + sharp, - flat),
' O octave, L length, T tempo, R rest, V volume, W wave (0 sine, 1 square,
' 2 triangle, 3 sawtooth, 4 noise). sound plays a frequency without waiting.

print "Ode to Joy"
play "T140 W2 O4 L4 E E F G G F E D C C D E E. L8 D L2 D"
play "L4 E E F G G F E D C C D E D. L8 C L2 C"
print

print "A scale with SOUND"
f = 261.63
for i = 0 to 12
  sound f * 2 ^ (i / 12), 150, 80, 1
  delay 160
next
print

print "Piano: keys A S D F G H J K play notes, ESC exits"
notes = "ASDFGHJK"
dim freq[7]
freq = [262, 294, 330, 349, 392, 440, 494, 523]
do
  k = ucase(getkey)
  if k = "ESC" then exit do
  p = instr(notes, k)
  if len(k) = 1 and p > 0 then
    sound freq[p - 1], 300, 100, 2
    print k; " ";
  end if
loop
