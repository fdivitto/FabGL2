#title: Clock
#model: 48K
#desc: Analogue clock timed by the FRAMES variable (H M set it)
10 REM Clock - by Fabrizio Di Vittorio - FabGL2
20 BORDER 1: PAPER 1: INK 7: BRIGHT 0: CLS
30 PRINT AT 0,0; INK 6; BRIGHT 1;"CLOCK: the FRAMES variable"
40 GO SUB 9000: PRINT AT 20,0; INK 5;"H M: set the time";
50 CIRCLE 128,86,70: CIRCLE 128,86,68
60 FOR i=0 TO 59: LET a=i*PI/30: LET l=2+4*(i/5=INT (i/5))
70 PLOT 128+64*SIN a,86+64*COS a: DRAW -l*SIN a,-l*COS a: NEXT i
80 LET of=36480: LET ps=-1: LET hx=0: LET hy=0: LET mx=0: LET my=0: LET sx=0: LET sy=0
90 LET f=PEEK 23672+256*PEEK 23673+65536*PEEK 23674
100 LET s=INT (f/50)+of: LET s=s-86400*INT (s/86400)
110 IF s=ps THEN GO TO 200
120 LET ps=s
130 LET h=INT (s/3600): LET m=INT (s/60)-60*h: LET se=s-60*INT (s/60)
140 LET a=se*PI/30: LET nsx=INT (58*SIN a+.5): LET nsy=INT (58*COS a+.5)
150 LET a=(m+se/60)*PI/30: LET nmx=INT (52*SIN a+.5): LET nmy=INT (52*COS a+.5)
160 LET a=(h+m/60)*PI/6: LET nhx=INT (34*SIN a+.5): LET nhy=INT (34*COS a+.5)
170 PLOT OVER 1;128,86: DRAW OVER 1;sx,sy: PLOT OVER 1;128,86: DRAW OVER 1;nsx,nsy: LET sx=nsx: LET sy=nsy
175 IF nmx<>mx OR nmy<>my THEN PLOT OVER 1;128,86: DRAW OVER 1;mx,my: PLOT OVER 1;128,86: DRAW OVER 1;nmx,nmy: LET mx=nmx: LET my=nmy
180 IF nhx<>hx OR nhy<>hy THEN PLOT OVER 1;128,86: DRAW OVER 1;hx,hy: PLOT OVER 1;128,86: DRAW OVER 1;nhx,nhy: LET hx=nhx: LET hy=nhy
190 PRINT AT 20,24; INK 7; BRIGHT 1;INT (h/10);h-10*INT (h/10);":";INT (m/10);m-10*INT (m/10);":";INT (se/10);se-10*INT (se/10);
200 LET k$=INKEY$: IF k$="h" THEN LET of=of+3600: LET ps=-1: PAUSE 10
210 IF k$="m" THEN LET of=of+60: LET ps=-1: PAUSE 10
220 GO TO 90
9000 PRINT AT 21,0; PAPER 0; INK 5; BRIGHT 1;" Fabrizio Di Vittorio - FabGL2  ";: RETURN
