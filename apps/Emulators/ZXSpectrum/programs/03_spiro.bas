#title: Spirograph
#model: 48K
#desc: Curves drawn with PLOT, DRAW, SIN and COS
10 REM Spirograph - by Fabrizio Di Vittorio - FabGL2
20 BORDER 0: PAPER 0: INK 7: BRIGHT 0: CLS
30 RESTORE 500
40 READ r1: IF r1=0 THEN GO TO 30
50 READ r2,d,u
60 CLS: GO SUB 9000
70 PRINT AT 0,0; INK 6;"R=";r1;" r=";r2;" d=";d
80 LET a=r1-r2: LET s=84/(a+d): LET b=a/r2
90 LET px=INT (128+s*(a+d)+.5): LET py=88: PLOT INK 7;px,py
100 LET n=60*u
110 FOR j=1 TO n
120 LET t=j*PI/30
130 LET nx=INT (128+s*(a*COS t+d*COS (b*t))+.5): LET ny=INT (88+s*(a*SIN t-d*SIN (b*t))+.5)
140 DRAW INK 1+INT (6*j/n);nx-px,ny-py
150 LET px=nx: LET py=ny: NEXT j
160 PAUSE 150: GO TO 40
500 DATA 5,3,5,3
510 DATA 7,4,4,4
520 DATA 8,5,3,5
530 DATA 9,2,6,2
540 DATA 6,5,4,5
550 DATA 11,4,7,4
560 DATA 0
9000 PRINT AT 21,0; PAPER 0; INK 5; BRIGHT 1;" Fabrizio Di Vittorio - FabGL2  ";: RETURN
