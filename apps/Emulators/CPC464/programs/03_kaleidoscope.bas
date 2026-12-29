#title: Kaleidoscope
#desc: coloured patterns with four axes of symmetry
10 ' Kaleidoscope - (c) 2026 Fabrizio Di Vittorio - FabGL2
20 MODE 0:BORDER 0:INK 0,0:PAPER 0:CLS:DEFINT a-z
30 FOR i=1 TO 15:READ c:INK i,c:NEXT
40 DATA 26,24,21,18,20,23,11,2,5,8,17,16,15,6,3
50 PEN 1:LOCATE 1,25:PRINT "Fabrizio Di Vittorio";
60 ORIGIN 320,208,0,639,399,18
70 RANDOMIZE TIME
80 x=RND*180:y=RND*180:u=RND*16-8:v=RND*16-8
90 FOR n=1 TO 900
100 a=x:b=y
110 x=x+u:y=y+v
120 IF x<0 OR x>300 THEN u=-u:x=a
130 IF y<0 OR y>180 THEN v=-v:y=b
140 IF RND<0.06 THEN u=RND*16-8:v=RND*16-8
150 c=1+(n\6) MOD 15
160 PLOT a,b,c:DRAW x,y:PLOT -a,b:DRAW -x,y
170 PLOT a,-b:DRAW x,-y:PLOT -a,-b:DRAW -x,-y
180 a=a*5\3:b=b*3\5:p=x*5\3:q=y*3\5
190 a=b:b=b:PLOT p\2,q,c:PLOT -p\2,q:PLOT p\2,-q:PLOT -p\2,-q
200 IF INKEY$=" " THEN n=900
210 NEXT
220 FOR n=1 TO 60
230 t=INT(RND*15)+1:INK t,INT(RND*26)+1
240 CALL &BD19:CALL &BD19:NEXT
250 CLG 0:RESTORE:FOR i=1 TO 15:READ c:INK i,c:NEXT:GOTO 80
