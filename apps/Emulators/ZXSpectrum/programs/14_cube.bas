#title: 3D Cube
#model: 48K
#desc: A rotating wireframe cube drawn with OVER 1
10 REM 3D Cube - by Fabrizio Di Vittorio - FabGL2
20 BORDER 0: PAPER 0: INK 5: BRIGHT 0: CLS
30 PRINT AT 0,0; INK 6; BRIGHT 1;"3D CUBE: DRAW with OVER 1";AT 1,0; INK 7;"erases and redraws each edge"
40 GO SUB 9000
50 DIM v(8,3): DIM e(12,2): DIM p(8,2): DIM q(8,2)
60 RESTORE 900: FOR i=1 TO 8: FOR j=1 TO 3: READ v(i,j): NEXT j: NEXT i
70 FOR i=1 TO 12: READ e(i,1),e(i,2): NEXT i
80 LET a=0: LET b=0: LET f=0
90 LET ca=COS a: LET sa=SIN a: LET cb=COS b: LET sb=SIN b
100 FOR i=1 TO 8
110 LET x=v(i,1)*ca-v(i,3)*sa: LET z=v(i,1)*sa+v(i,3)*ca
120 LET y=v(i,2)*cb-z*sb: LET z=v(i,2)*sb+z*cb
130 LET d=120/(z+5)
140 LET p(i,1)=INT (128+x*d+.5): LET p(i,2)=INT (84+y*d+.5)
150 NEXT i
160 GO SUB 500
170 FOR i=1 TO 8: LET q(i,1)=p(i,1): LET q(i,2)=p(i,2): NEXT i
180 LET f=1
190 LET a=a+.15: LET b=b+.1: GO TO 90
500 FOR i=1 TO 12: LET m=e(i,1): LET n=e(i,2)
510 IF f=1 THEN PLOT OVER 1;q(m,1),q(m,2): DRAW OVER 1;q(n,1)-q(m,1),q(n,2)-q(m,2)
520 PLOT OVER 1;p(m,1),p(m,2): DRAW OVER 1;p(n,1)-p(m,1),p(n,2)-p(m,2)
530 NEXT i: RETURN
900 DATA -1,-1,-1,1,-1,-1,1,1,-1,-1,1,-1
910 DATA -1,-1,1,1,-1,1,1,1,1,-1,1,1
920 DATA 1,2,2,3,3,4,4,1,5,6,6,7,7,8,8,5,1,5,2,6,3,7,4,8
9000 PRINT AT 21,0; PAPER 0; INK 5; BRIGHT 1;" Fabrizio Di Vittorio - FabGL2  ";: RETURN
