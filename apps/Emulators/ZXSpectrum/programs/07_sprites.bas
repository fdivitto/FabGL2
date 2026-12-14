#title: UDG Sprites
#model: 48K
#desc: User defined graphics animated with PRINT AT
10 REM UDG Sprites - by Fabrizio Di Vittorio - FabGL2
20 RESTORE 900: FOR i=0 TO 39: READ b: POKE USR "a"+i,b: NEXT i
30 BORDER 5: PAPER 5: INK 0: BRIGHT 0: CLS
40 PRINT AT 0,0; PAPER 1; INK 7; BRIGHT 1;" USER DEFINED GRAPHICS (UDG)    "
50 LET s$="                                "
60 FOR r=18 TO 20: PRINT AT r,0; PAPER 4;s$;: NEXT r
70 PRINT AT 2,0;"POKE USR ""a""+n,byte defines";AT 3,0;"the 21 graphics characters A-U"
80 GO SUB 9000
90 LET x=0: LET f=0: LET bx=31: LET by=5: LET ex=10: LET ey=8: LET dx=1: LET dy=1
100 PRINT AT 17,x; INK 0;CHR$ (144+f);
110 PRINT AT by,bx; INK 2;CHR$ (146+f);
120 PRINT AT ey,ex; INK 1; BRIGHT 1;CHR$ 148;
130 PAUSE 4
140 PRINT AT 17,x;" ";AT by,bx;" ";AT ey,ex; BRIGHT 0;" ";
150 LET f=1-f: LET x=x+1: IF x>31 THEN LET x=0
160 LET bx=bx-1: IF bx<0 THEN LET bx=31: LET by=4+INT (RND*6)
170 LET ex=ex+dx: IF ex<1 OR ex>30 THEN LET dx=-dx
180 LET ey=ey+dy: IF ey<6 OR ey>15 THEN LET dy=-dy
190 GO TO 100
900 DATA 24,24,60,90,24,36,66,66
910 DATA 24,24,60,90,24,40,72,72
920 DATA 0,129,66,36,24,0,0,0
930 DATA 0,0,0,24,36,66,129,0
940 DATA 60,126,255,255,255,255,126,60
9000 PRINT AT 21,0; PAPER 0; INK 5; BRIGHT 1;" Fabrizio Di Vittorio - FabGL2  ";: RETURN
