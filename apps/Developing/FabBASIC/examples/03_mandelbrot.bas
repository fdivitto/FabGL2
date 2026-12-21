' Mandelbrot set
' Floating point math: every pixel is computed by the interpreter.
' Press CTRL+C to stop.

w = width
h = height
maxIter = 32
cls
for py = 0 to h - 1
  y0 = (py - h / 2) * 2.4 / h
  for px = 0 to w - 1
    x0 = (px - w * 0.62) * 2.4 / h
    x = 0
    y = 0
    i = 0
    while x * x + y * y < 4 andalso i < maxIter
      t = x * x - y * y + x0
      y = 2 * x * y + y0
      x = t
      i += 1
    wend
    if i < maxIter then pset px, py, 1 + i mod 15 else pset px, py, black
  next
next
locate 1, 1
print "Mandelbrot - press a key";
k = getkey
