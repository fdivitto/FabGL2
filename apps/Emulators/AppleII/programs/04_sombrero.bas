#title: Sombrero
#kind: Demo, hi-res
#desc: A mathematical surface drawn in hi-res with the hidden lines removed. It takes a few minutes on a computer at 1 MHz, as it did in 1979.
10 REM SOMBRERO - BY FABRIZIO DI VITTORIO - FABGL2
20 LOMEM: 16384
30 DIM H(280),L(280),F(150)
40 HOME : VTAB 12 : PRINT "       ONE MOMENT, PLEASE..."
50 FOR I = 0 TO 150 : R = I / 10 + .01 : F(I) = 62 * SIN (R) / R : NEXT
60 HGR : HCOLOR= 3 : HOME
70 VTAB 21 : PRINT "Z = SIN(R) / R"
80 VTAB 24 : PRINT "BY FABRIZIO DI VITTORIO - FABGL2"; : VTAB 1
90 FOR I = 0 TO 280 : H(I) = - 1 : L(I) = 999 : NEXT
100 FOR V = 100 TO - 100 STEP - 8
110 B = 82 + V * .45 : S = 140 + V * .3 : N = 0 : Q = V * V
120 FOR U = - 105 TO 105 STEP 3
130 X = INT (S + U) : R = SQR (U * U + Q)
140 Y = B - F(R) : IF Y > 159 THEN Y = 159
150 IF Y < 0 THEN Y = 0
160 O = 0 : IF Y > H(X) THEN H(X) = Y : O = 1
170 IF Y < L(X) THEN L(X) = Y : O = 1
180 IF O = 0 THEN N = 0 : GOTO 220
190 IF N THEN HPLOT TO X,Y : GOTO 210
200 HPLOT X,Y
210 N = 1
220 NEXT U
230 IF PEEK ( - 16384) > 127 THEN 270
240 NEXT V
250 VTAB 22 : HTAB 1 : PRINT "PRESS A KEY" : VTAB 1
260 IF PEEK ( - 16384) < 128 THEN 260
270 POKE - 16368,0 : TEXT : HOME : END
