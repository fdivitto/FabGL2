#title: 80 Columns
#kind: Demo, text
#desc: What the card in the auxiliary slot adds: 80 columns, lower case, the MouseText symbols, and a table of the prime numbers.
10 REM 80 COLUMNS - BY FABRIZIO DI VITTORIO - FABGL2
20 PR# 3 : PRINT : HOME
30 M$ = CHR$ (15) + CHR$ (27) : N$ = CHR$ (24) + CHR$ (14)
40 GOSUB 500
50 PRINT : PRINT "  The Extended 80-Column Card fills the auxiliary slot of the Apple IIe: 64 KB"
60 PRINT "  more of RAM, twice the characters on a line, double hi-res graphics."
70 PRINT : PRINT "  The MouseText symbols of the Enhanced Apple IIe:"
80 PRINT : PRINT "      "; : FOR I = 64 TO 95 : PRINT M$; CHR$ (I);N$;" "; : NEXT : PRINT
90 PRINT : PRINT "  ";M$;"XY";N$;" A window made of characters:"
100 PRINT : PRINT "      "; : FOR I = 1 TO 62 : PRINT "_"; : NEXT : PRINT
110 FOR J = 1 TO 5 : PRINT "     ";M$;"Z";N$;
120 IF J = 1 THEN PRINT " The first prime numbers"; SPC( 38);
130 IF J > 1 THEN GOSUB 600
140 PRINT M$;"_";N$ : NEXT J
150 PRINT "      ";M$; : FOR I = 1 TO 62 : PRINT "L"; : NEXT : PRINT N$
160 PRINT : PRINT "  Press a key: back to 40 columns ";
170 GET A$ : PRINT CHR$ (21) : HOME : END
500 REM A TITLE BAR
510 INVERSE : PRINT "  80 Columns"; SPC( 27);"by Fabrizio Di Vittorio - FabGL2        "; : NORMAL
520 PRINT : RETURN
600 REM A ROW OF 10 PRIME NUMBERS
610 IF P = 0 THEN P = 1
620 FOR I = 1 TO 10
630 P = P + 1 : IF P < 4 THEN 680
640 IF P / 2 = INT (P / 2) THEN 630
650 FOR D = 3 TO SQR (P) STEP 2
660 IF P / D = INT (P / D) THEN D = 999 : NEXT : GOTO 630
670 NEXT D
680 P$ = "      " + STR$ (P) : PRINT RIGHT$ (P$,6);
690 NEXT I : PRINT "  "; : RETURN
