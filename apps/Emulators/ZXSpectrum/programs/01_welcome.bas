#title: Welcome
#model: 48K
#desc: The FabGL2 logo, the character set and the colours
10 REM Welcome - by Fabrizio Di Vittorio - FabGL2
20 BORDER 0: PAPER 0: INK 7: BRIGHT 0: CLS
30 LET t$="FabGL2": LET y0=1: LET x0=4
40 FOR c=1 TO LEN t$
50 LET a=15360+8*CODE t$(c)
60 FOR r=0 TO 3
70 LET p=PEEK (a+2*r): LET q=PEEK (a+2*r+1): LET m=128
80 FOR k=0 TO 3
90 LET n=m/2
100 LET g=128+2*(INT (p/m)-2*INT (p/m/2))+(INT (p/n)-2*INT (p/n/2))+8*(INT (q/m)-2*INT (q/m/2))+4*(INT (q/n)-2*INT (q/n/2))
110 PRINT AT y0+r,x0+4*(c-1)+k; INK c; BRIGHT 1;CHR$ g;
120 LET m=m/4: NEXT k: NEXT r: NEXT c
130 FOR i=0 TO 3: PRINT AT 6,12+2*i; PAPER 2+(i=1)*4+(i=2)*2+(i=3)*3;"  ";: NEXT i
140 PRINT AT 8,1; INK 7; BRIGHT 1;"ZX Spectrum 48K/128K emulator"
150 PRINT AT 10,1; INK 6;"by Fabrizio Di Vittorio"
160 PRINT AT 11,1; INK 6;"made with the FabGL2 library"
170 PRINT AT 12,1; INK 5;"www.fabglib.org"
180 PRINT AT 14,1; INK 7;"F12: emulator menu (programs,"
190 PRINT AT 15,1; INK 7;"tapes, snapshots, joystick...)"
200 PRINT AT 17,1; INK 4;"Load the other demos and games"
210 PRINT AT 18,1; INK 4;"from F12 > Included Programs"
215 GO SUB 9000
220 PRINT AT 20,9; INK 7; FLASH 1;"press any key";
230 PAUSE 0
240 CLS: PRINT AT 0,0; INK 6; BRIGHT 1;"The character set"
250 PRINT AT 2,0;: FOR i=32 TO 127: PRINT CHR$ i;: NEXT i
260 PRINT AT 6,0; INK 6; BRIGHT 1;"Block graphics"
270 PRINT AT 7,0;: FOR i=128 TO 143: PRINT CHR$ i;" ";: NEXT i
280 PRINT AT 9,0; INK 6; BRIGHT 1;"Colours: normal and BRIGHT"
290 FOR i=0 TO 7: PRINT AT 11,4*i; PAPER i;"    ";AT 12,4*i; PAPER i; BRIGHT 1;"    ";: NEXT i
300 PRINT AT 14,0; INK 6; BRIGHT 1;"Keywords (48K: one key each)"
310 PRINT AT 15,0;: FOR i=165 TO 255 STEP 7: PRINT CHR$ i;: NEXT i
320 GO SUB 9000
330 PRINT AT 20,9; FLASH 1;"press any key";
340 PAUSE 0: GO TO 20
9000 PRINT AT 21,0; PAPER 0; INK 5; BRIGHT 1;" Fabrizio Di Vittorio - FabGL2  ";: RETURN
