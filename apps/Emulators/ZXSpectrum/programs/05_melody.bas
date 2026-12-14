#title: Beeper Melody
#model: 48K
#desc: An original tune played with BEEP, with a note display
10 REM Beeper Melody - by Fabrizio Di Vittorio - FabGL2
20 BORDER 5: PAPER 7: INK 0: BRIGHT 0: CLS
30 PRINT AT 0,0; PAPER 5; BRIGHT 1;"         BEEPER MELODY          "
40 PRINT AT 2,0;"The 48K has a one bit speaker:";AT 3,0;"BEEP duration,semitones"
50 GO SUB 9000
60 LET n$="C C#D D#E F F#G G#A A#B "
65 LET x=0
70 RESTORE 500
80 READ d,p: IF d=0 THEN PAUSE 50: GO TO 70
90 IF p>99 THEN PAUSE 12*d: GO TO 80
100 LET c=p+12-12*INT ((p+12)/12)
110 LET o=4+INT (p/12)
120 PRINT AT 5,0; INK 2; BRIGHT 1;"Note ";n$(2*c+1 TO 2*c+2);o;"  "
130 LET h=INT (p/2)+5: IF h<1 THEN LET h=1
140 PLOT INK 1+c-6*INT (c/6);4+8*x,16: DRAW INK 1+c-6*INT (c/6);0,4*h
150 PLOT INK 1+c-6*INT (c/6);5+8*x,16: DRAW INK 1+c-6*INT (c/6);0,4*h
160 BEEP d/4,p
170 LET x=x+1: IF x>31 THEN LET x=0: FOR r=8 TO 19: PRINT AT r,0;"                                ";: NEXT r
180 GO TO 80
500 DATA 2,7,1,9,1,7,2,4,2,0
510 DATA 2,2,1,4,1,5,4,7
520 DATA 2,9,1,11,1,12,2,11,2,7
530 DATA 2,9,1,7,1,5,4,4
540 DATA 2,5,1,4,1,2,2,0,2,4
550 DATA 2,7,1,9,1,7,4,12
560 DATA 1,12,1,11,1,9,1,7,2,5,2,2
570 DATA 6,0,2,100
580 DATA 0,0
9000 PRINT AT 21,0; PAPER 0; INK 5; BRIGHT 1;" Fabrizio Di Vittorio - FabGL2  ";: RETURN
