#title: Breakout
#model: 48K
#desc: Game: break every brick with the ball (O P or cursor keys)
10 REM Breakout - by Fabrizio Di Vittorio - FabGL2
20 BORDER 0: PAPER 0: INK 7: BRIGHT 0: CLS: LET hi=0
30 PRINT AT 4,8; INK 6; BRIGHT 1;"B R E A K O U T"
40 PRINT AT 8,3;"Move the bat: O P or cursor";AT 9,3;"Break every brick!"
50 GO SUB 9000: PRINT AT 14,9; FLASH 1;"press any key";: PAUSE 0
55 LET b$="": FOR c=0 TO 16: LET b$=b$+CHR$ 19+CHR$ (c-2*INT (c/2))+"  ": NEXT c
60 LET sc=0: LET li=3
70 CLS: GO SUB 9000
80 FOR r=0 TO 4: PRINT AT 3+r,0; PAPER 2+r;b$(1+4*(r-2*INT (r/2)) TO 64+4*(r-2*INT (r/2)));: NEXT r: LET nb=80
90 LET bx=14: LET dx=1
95 LET x=bx+1: LET y=12: LET dy=1
100 PRINT AT 0,0; INK 6;"SCORE ";sc;AT 0,14;"LIVES ";li;AT 0,24;"HI ";hi;
110 PRINT AT 20,bx; PAPER 5;"    ";
120 PRINT AT y,x; BRIGHT 1;"O";
130 LET k$=INKEY$
140 IF (k$="o" OR k$=CHR$ 8) AND bx>0 THEN LET bx=bx-2: PRINT AT 20,bx; PAPER 5;"  ";AT 20,bx+4; PAPER 0;"  ";
150 IF (k$="p" OR k$=CHR$ 9) AND bx<28 THEN PRINT AT 20,bx; PAPER 0;"  ";AT 20,bx+4; PAPER 5;"  ";: LET bx=bx+2
160 LET nx=x+dx: LET ny=y+dy
170 IF nx<0 OR nx>31 THEN LET dx=-dx: LET nx=x+dx
180 IF ny<2 THEN LET dy=1: LET ny=y+dy
190 IF ny=20 THEN IF nx>=bx AND nx<=bx+3 THEN LET dy=-1: LET ny=y-1: LET dx=1-2*(nx<bx+2): LET nx=x+dx: BEEP .005,10
195 IF nx<0 OR nx>31 THEN LET dx=-dx: LET nx=x+dx
200 IF ny>20 THEN GO TO 400
210 IF ny>=3 AND ny<=7 THEN IF ATTR (ny,nx)<>7 THEN GO SUB 300: LET dy=-dy: LET ny=y+dy
215 IF ny>=3 AND ny<=7 THEN IF ATTR (ny,nx)<>7 THEN LET nx=x: LET ny=y
220 PRINT AT y,x;" ";: LET x=nx: LET y=ny: PRINT AT y,x; BRIGHT 1;"O";
230 IF nb=0 THEN PRINT AT 12,9; PAPER 4; BRIGHT 1;" WELL DONE! ";: BEEP .2,12: BEEP .4,19: PAUSE 100: GO TO 70
240 GO TO 130
300 LET c=2*INT (nx/2): PRINT AT ny,c;"  ";: LET sc=sc+10*(8-ny): LET nb=nb-1: BEEP .005,30+ny: PRINT AT 0,6; INK 6;sc;: RETURN
400 PRINT AT y,x;" ";: LET li=li-1: BEEP .3,-15: IF li=0 THEN GO TO 500
410 LET x=bx+1: LET y=12: LET dy=1: GO TO 100
500 IF sc>hi THEN LET hi=sc
510 PRINT AT 12,10; PAPER 2; BRIGHT 1;" GAME OVER ";AT 14,9; FLASH 1;"press any key";: PAUSE 50: PAUSE 0: GO TO 60
9000 PRINT AT 21,0; PAPER 0; INK 5; BRIGHT 1;" Fabrizio Di Vittorio - FabGL2  ";: RETURN
