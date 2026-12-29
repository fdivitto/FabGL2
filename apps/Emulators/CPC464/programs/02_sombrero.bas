#title: Sombrero
#desc: a surface drawn with hidden lines (some minutes)
10 ' Sombrero - (c) 2026 Fabrizio Di Vittorio - FabGL2
20 MODE 1:BORDER 0:INK 0,0:INK 1,24:INK 2,15:INK 3,6:PAPER 0:PEN 1:CLS
30 LOCATE 1,25:PEN 3:PRINT " Sombrero  Fabrizio Di Vittorio  FabGL2";
40 DEFINT i,j,h,p,t:DIM h(320)
50 FOR i=0 TO 320:h(i)=-1:NEXT
60 FOR j=0 TO 30
70 y=(j-15)/3:t=0
80 FOR i=0 TO 80
90 x=(i-40)/8:r=SQR(x*x+y*y)*1.6
100 IF r<0.01 THEN z=1 ELSE z=SIN(r)/r
110 px=60+i*5+j*4:py=60+j*5+z*110
120 p=px\2
130 v=py>h(p):IF v THEN h(p)=py
140 IF i=0 THEN PLOT px,py,1 ELSE IF v THEN DRAW px,py,1-(z>0.25)-(z>0.7) ELSE MOVE px,py
150 IF i>0 AND v THEN h(p-1)=MAX(h(p-1),py):h(p-2)=MAX(h(p-2),py)
160 NEXT:NEXT
170 IF INKEY$="" THEN 170
180 RUN
