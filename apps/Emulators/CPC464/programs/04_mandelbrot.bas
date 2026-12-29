#title: Mandelbrot
#desc: the fractal in 16 colours (it takes some minutes)
10 ' Mandelbrot - (c) 2026 Fabrizio Di Vittorio - FabGL2
20 MODE 0:BORDER 0:INK 0,0:PAPER 0:CLS
30 FOR i=1 TO 15:READ c:INK i,c:NEXT
40 DATA 1,2,11,10,20,19,18,21,24,15,6,3,4,5,26
50 PEN 15:LOCATE 1,25:PRINT "Fabrizio Di Vittorio";
60 DEFINT i,c,s,t:DEFREAL x,y,a,b,u,v
70 ' coarse picture first, then finer and finer
80 FOR s=8 TO 1 STEP -7
90 FOR t=0 TO 90 STEP s
100 y=(t-90)/72
110 FOR i=0 TO 159 STEP s
120 x=(i-112)/52:a=x:b=y:c=0
130 u=a*a:v=b*b
140 IF u+v>4 THEN 170
150 b=2*a*b+y:a=u-v+x:c=c+1:IF c<30 THEN 130
160 c=0:GOTO 180
170 c=1+c MOD 15
180 IF s=1 THEN PLOT i*4,20+t*2,c:PLOT i*4,380-t*2 ELSE ORIGIN 0,0,i*4,i*4+31,20+t*2+14,20+t*2:CLG c:ORIGIN 0,0,i*4,i*4+31,380-t*2,380-t*2-14:CLG c
190 NEXT:NEXT:ORIGIN 0,0,0,639,399,0:NEXT
200 FOR i=1 TO 15:INK i,INT(RND*26)+1:CALL &BD19:CALL &BD19:CALL &BD19:NEXT:IF INKEY$="" THEN 200
210 MODE 1:INK 0,1:INK 1,24:BORDER 1:PEN 1:END
