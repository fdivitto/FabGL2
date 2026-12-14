#title: Simon
#model: 48K
#desc: Game: repeat the sequence of colours and tones (keys 1-4)
10 REM Simon - by Fabrizio Di Vittorio - FabGL2
20 BORDER 0: PAPER 0: INK 7: BRIGHT 0: CLS: DIM s(50): LET hi=0
30 LET q$="          "
40 PRINT AT 0,11; INK 6; BRIGHT 1;"S I M O N"
50 GO SUB 9000
60 LET b=0: FOR i=1 TO 4: GO SUB 500: NEXT i
70 PRINT AT 19,5; FLASH 1;"press any key to start";: PAUSE 0: PRINT AT 19,0;"                                ";
80 LET n=0
90 LET n=n+1: LET s(n)=1+INT (RND*4)
100 PRINT AT 0,0; INK 7;"LEVEL ";n;" ";AT 0,24;"BEST ";hi;" ";
110 PAUSE 30: FOR m=1 TO n: LET i=s(m): GO SUB 600: PAUSE 5: NEXT m
120 PRINT AT 19,7; INK 5;"your turn: 1 2 3 4";
130 FOR m=1 TO n
140 PAUSE 0: LET k$=INKEY$: IF k$<"1" OR k$>"4" THEN GO TO 140
150 LET i=VAL k$: GO SUB 600
160 IF i<>s(m) THEN GO TO 300
170 NEXT m
180 PRINT AT 19,0;"                                ";: IF n=50 THEN GO TO 400
190 GO TO 90
300 BEEP 1,-20: IF n-1>hi THEN LET hi=n-1
310 PRINT AT 19,0;"                                ";AT 19,6; PAPER 2; BRIGHT 1;" WRONG! press a key ";: PAUSE 50: PAUSE 0
320 PRINT AT 19,0;"                                ";: GO TO 80
400 PRINT AT 19,6; INK 4;"You win! press a key";: PAUSE 0: GO TO 80
500 LET r=2+9*(i>2): LET c=4+14*(i=2 OR i=4): LET p=4*(i=1)+2*(i=2)+6*(i=3)+(i=4)
510 FOR j=0 TO 7: PRINT AT r+j,c; PAPER p; BRIGHT b;q$;: NEXT j
520 PRINT AT r+3,c+4; PAPER p; BRIGHT b; INK 0;" ";i;" ";: RETURN
600 LET b=1: GO SUB 500: BEEP .3,4*(i=2)+7*(i=3)+12*(i=4): LET b=0: GO SUB 500: RETURN
9000 PRINT AT 21,0; PAPER 0; INK 5; BRIGHT 1;" Fabrizio Di Vittorio - FabGL2  ";: RETURN
