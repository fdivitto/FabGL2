#title: Star Catcher
#model: 48K
#desc: Game: catch the falling stars (O P or cursor keys)
10 REM Star Catcher - by Fabrizio Di Vittorio - FabGL2
20 RESTORE 900: FOR i=0 TO 7: READ b: POKE USR "a"+i,b: NEXT i: LET hi=0
30 BORDER 1: PAPER 1: INK 7: BRIGHT 0: CLS
40 PRINT AT 3,9; INK 6; BRIGHT 1;"STAR  CATCHER"
50 PRINT AT 7,2;"Catch the falling stars with";AT 8,2;"the basket: O P or cursor keys";AT 10,2;"A missed star costs a life"
60 GO SUB 9000: PRINT AT 16,9; FLASH 1;"press any key";: PAUSE 0
70 CLS: GO SUB 9000: LET sc=0: LET li=3: LET bx=14
80 FOR i=0 TO 31: PRINT AT 20,i; PAPER 4;" ";: NEXT i
90 GO SUB 600: PRINT AT 19,bx; INK 6; BRIGHT 1;"\_/";
100 LET sx=1+INT (RND*30): LET sy=1
110 PRINT AT sy,sx; INK 6; BRIGHT 1;CHR$ 144;
130 LET k$=INKEY$: LET ob=bx
140 IF k$="o" OR k$=CHR$ 8 THEN LET bx=bx-2: IF bx<0 THEN LET bx=0
150 IF k$="p" OR k$=CHR$ 9 THEN LET bx=bx+2: IF bx>29 THEN LET bx=29
160 IF bx<>ob THEN PRINT AT 19,ob;"   ";AT 19,bx; INK 6; BRIGHT 1;"\_/";
170 PRINT AT sy,sx;" ";: LET sy=sy+1
180 IF sy=19 THEN GO TO 300
190 PRINT AT sy,sx; INK 6; BRIGHT 1;CHR$ 144;: GO TO 130
300 IF sx>=bx AND sx<=bx+2 THEN LET sc=sc+1: BEEP .02,20: BEEP .02,27: GO SUB 600: GO TO 100
310 LET li=li-1: BEEP .2,-10: GO SUB 600: PRINT AT 19,bx; INK 6; BRIGHT 1;"\_/";
320 IF li>0 THEN GO TO 100
330 IF sc>hi THEN LET hi=sc
340 PRINT AT 10,10; PAPER 2; BRIGHT 1;" GAME OVER ";AT 12,9; FLASH 1;"press any key";: PAUSE 50: PAUSE 0: GO TO 70
600 PRINT AT 0,0; INK 7;"STARS ";sc;"  LIVES ";li;"  HIGH ";hi;"  ";: RETURN
900 DATA 16,16,56,254,56,108,68,0
9000 PRINT AT 21,0; PAPER 0; INK 5; BRIGHT 1;" Fabrizio Di Vittorio - FabGL2  ";: RETURN
