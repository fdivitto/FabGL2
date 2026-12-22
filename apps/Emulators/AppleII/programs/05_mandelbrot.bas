#title: Mandelbrot
#kind: Demo, lo-res
#desc: The Mandelbrot set in 16 colors, computed in floating point by Applesoft. Be patient: it is a computer at 1 MHz.
10 REM MANDELBROT - BY FABRIZIO DI VITTORIO - FABGL2
20 GR : HOME
30 VTAB 22 : PRINT "THE MANDELBROT SET, 40 X 40 POINTS"
40 VTAB 24 : PRINT "BY FABRIZIO DI VITTORIO - FABGL2"; : VTAB 1
50 DIM C(16) : FOR I = 1 TO 16 : READ C(I) : NEXT
60 FOR Y = 0 TO 19 : B = (Y - 19.5) * .064
70 FOR X = 0 TO 39 : A = X * .075 - 2.25
80 U = 0 : V = 0 : P = 0 : Q = 0
90 FOR N = 1 TO 16
100 V = 2 * U * V + B : U = P - Q + A : P = U * U : Q = V * V
110 IF P + Q > 4 THEN 130
120 NEXT N : N = 16
130 COLOR= C(N) : PLOT X,Y : PLOT X,39 - Y
140 NEXT X
150 IF PEEK ( - 16384) > 127 THEN 190
160 NEXT Y
170 VTAB 23 : HTAB 1 : PRINT "PRESS A KEY" : VTAB 1
180 IF PEEK ( - 16384) < 128 THEN 180
190 POKE - 16368,0 : TEXT : HOME : END
200 DATA 2,2,6,6,7,14,12,13,9,1,11,3,15,10,5,0
