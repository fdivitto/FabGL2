#title: Kaleidoscope
#kind: Demo, lo-res
#desc: Endless symmetric patterns in the 40 x 48 lo-res mode. Any key ends the program.
10 REM KALEIDOSCOPE - BY FABRIZIO DI VITTORIO - FABGL2
20 GR : POKE - 16302,0 : REM FULL SCREEN, 48 ROWS
30 COLOR= 0 : FOR I = 40 TO 47 : HLIN 0,39 AT I : NEXT
40 FOR W = 3 TO 50
50 FOR I = 1 TO 19
60 FOR J = 0 TO 19
70 K = I + J
80 COLOR= J * 3 / (I + 3) + I * W / 12
90 X = I : Y = K : GOSUB 200
100 X = K : Y = I : GOSUB 200
110 NEXT J
120 IF PEEK ( - 16384) > 127 THEN 170
130 NEXT I
140 NEXT W
150 GOTO 40
170 POKE - 16368,0 : TEXT : HOME : END
200 IF X > 39 THEN X = 39 - (X - 39)
210 PLOT X,Y + 4 : PLOT 39 - X,Y + 4 : PLOT X,43 - Y : PLOT 39 - X,43 - Y
220 RETURN
