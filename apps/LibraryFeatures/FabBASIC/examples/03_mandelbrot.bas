' Mandelbrot set
' Floating point math: every pixel is computed by the interpreter.
' Press CTRL+C to stop.

w = WIDTH
h = HEIGHT
maxIter = 32
CLS
FOR py = 0 TO h - 1
  y0 = (py - h / 2) * 2.4 / h
  FOR px = 0 TO w - 1
    x0 = (px - w * 0.62) * 2.4 / h
    x = 0
    y = 0
    i = 0
    WHILE x * x + y * y < 4 ANDALSO i < maxIter
      t = x * x - y * y + x0
      y = 2 * x * y + y0
      x = t
      i += 1
    WEND
    IF i < maxIter THEN PSET px, py, 1 + i MOD 15 ELSE PSET px, py, BLACK
  NEXT
NEXT
LOCATE 1, 1
PRINT "Mandelbrot - press a key";
k = GETKEY
