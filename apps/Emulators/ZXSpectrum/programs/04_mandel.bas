#title: Mandelbrot
#model: 48K
#desc: The Mandelbrot set in colour attributes, computed in BASIC
10 REM Mandelbrot - by Fabrizio Di Vittorio - FabGL2
20 BORDER 0: PAPER 0: INK 7: BRIGHT 0: CLS
30 GO SUB 9000
40 FOR y=0 TO 20
50 LET ci=(y-10)*.1
60 FOR x=0 TO 31
70 LET cr=-2.1+x*.085: LET zr=0: LET zi=0: LET n=0
80 LET t=zr*zr-zi*zi+cr: LET zi=2*zr*zi+ci: LET zr=t: LET n=n+1
90 IF n<14 AND zr*zr+zi*zi<4 THEN GO TO 80
100 IF n=14 THEN PRINT AT y,x; PAPER 0;" ";: GO TO 120
110 PRINT AT y,x; PAPER 1+n-7*INT ((n-1)/7); BRIGHT n>7;" ";
120 NEXT x: NEXT y
130 BEEP .2,12: PAUSE 0: GO TO 20
9000 PRINT AT 21,0; PAPER 0; INK 5; BRIGHT 1;" Fabrizio Di Vittorio - FabGL2  ";: RETURN
