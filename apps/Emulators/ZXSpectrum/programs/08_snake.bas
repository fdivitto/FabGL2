#title: Snake
#model: 48K
#desc: Game: eat the apples and grow (Q A O P or cursor keys)
10 REM Snake - by Fabrizio Di Vittorio - FabGL2
20 BORDER 0: PAPER 0: INK 7: BRIGHT 0: CLS: DIM x(400): DIM y(400): LET hi=0
30 PRINT AT 4,11; INK 4; BRIGHT 1;"S N A K E"
40 PRINT AT 8,3;"Eat the red apples and grow";AT 10,3;"Q A O P or the cursor keys";AT 12,3;"Don't hit the walls or";AT 13,3;"your own tail!"
50 GO SUB 9000: PRINT AT 17,9; FLASH 1;"press any key";: PAUSE 0
60 CLS: GO SUB 9000
70 FOR i=0 TO 31: PRINT AT 1,i; PAPER 1;" ";AT 20,i; PAPER 1;" ";: NEXT i
80 FOR i=2 TO 19: PRINT AT i,0; PAPER 1;" ";AT i,31; PAPER 1;" ";: NEXT i
90 LET h=4: LET t=1: LET dx=1: LET dy=0: LET sc=0
100 FOR i=1 TO 4: LET x(i)=8+i: LET y(i)=10: PRINT AT 10,8+i; PAPER 4;" ";: NEXT i
110 GO SUB 800
120 LET k$=INKEY$
130 IF (k$="q" OR k$=CHR$ 11) AND dy=0 THEN LET dx=0: LET dy=-1
140 IF (k$="a" OR k$=CHR$ 10) AND dy=0 THEN LET dx=0: LET dy=1
150 IF (k$="o" OR k$=CHR$ 8) AND dx=0 THEN LET dx=-1: LET dy=0
160 IF (k$="p" OR k$=CHR$ 9) AND dx=0 THEN LET dx=1: LET dy=0
170 LET nx=x(h)+dx: LET ny=y(h)+dy: LET c=ATTR (ny,nx)
180 IF c=39 OR c=15 THEN GO TO 700
190 IF c=23 THEN LET sc=sc+10: BEEP .01,24: GO SUB 800: GO TO 210
200 PRINT AT y(t),x(t);" ";: LET t=t+1: IF t>400 THEN LET t=1
210 LET h=h+1: IF h>400 THEN LET h=1
220 LET x(h)=nx: LET y(h)=ny: PRINT AT ny,nx; PAPER 4;" ";
230 GO TO 120
700 FOR i=20 TO 0 STEP -2: BEEP .03,i: NEXT i
710 IF sc>hi THEN LET hi=sc
720 PRINT AT 10,10; PAPER 2; INK 7; BRIGHT 1;" GAME OVER ";AT 12,9; PAPER 0; FLASH 1;"press any key";
730 PAUSE 50: PAUSE 0: GO TO 60
800 LET fx=1+INT (RND*30): LET fy=2+INT (RND*18): IF ATTR (fy,fx)<>7 THEN GO TO 800
810 PRINT AT fy,fx; PAPER 2;" ";AT 0,0; INK 6;"SCORE ";sc;AT 0,22;"HIGH ";hi;: RETURN
9000 PRINT AT 21,0; PAPER 0; INK 5; BRIGHT 1;" Fabrizio Di Vittorio - FabGL2  ";: RETURN
