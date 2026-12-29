#title: Snake
#desc: eat the apples, don't bite yourself
#keys: Cursor keys or joystick
10 ' Snake - (c) 2026 Fabrizio Di Vittorio - FabGL2
20 DEFINT a-z:DIM x(800),y(800),g(41,25):hi=0
30 SYMBOL AFTER 240:SYMBOL 240,60,126,255,255,255,255,126,60:SYMBOL 241,8,16,60,126,126,126,60,0
40 MODE 1:BORDER 0:INK 0,0:INK 1,24:INK 2,18:INK 3,6:PAPER 0:PEN 1:CLS
50 ENV 1,5,-3,3:ENT 1,10,-6,1
60 PEN 2:LOCATE 17,6:PRINT "S N A K E":PEN 1
70 LOCATE 9,10:PRINT "Cursor keys or joystick"
80 LOCATE 11,13:PRINT "Press SPACE or fire"
90 PEN 3:LOCATE 7,25:PRINT "Fabrizio Di Vittorio  FabGL2";
100 IF INKEY(47)<>0 AND JOY(0)<16 THEN 100
110 CLS:RANDOMIZE TIME:ERASE g:DIM g(41,25)
120 PEN 2:PAPER 2:FOR i=1 TO 40:LOCATE i,2:PRINT " ";:LOCATE i,25:PRINT " ";:g(i,2)=1:g(i,25)=1:NEXT
130 FOR j=2 TO 24:LOCATE 1,j:PRINT " ";:LOCATE 40,j:PRINT " ";:g(1,j)=1:g(40,j)=1:NEXT:PAPER 0
140 sc=0:l=5:hd=5:FOR i=1 TO 5:x(i)=10+i:y(i)=13:g(x(i),13)=1:LOCATE x(i),13:PEN 1:PRINT CHR$(240);:NEXT
150 tl=1:dx=1:dy=0:gr=0:GOSUB 400:GOSUB 450
160 t!=TIME+30-MIN(sc\5,18)
170 ' keys, until it is time to move
180 j=JOY(0)
190 IF (INKEY(8)=0 OR (j AND 4)) AND ox=0 THEN dx=-1:dy=0
200 IF (INKEY(1)=0 OR (j AND 8)) AND ox=0 THEN dx=1:dy=0
210 IF (INKEY(0)=0 OR (j AND 1)) AND oy=0 THEN dx=0:dy=-1
220 IF (INKEY(2)=0 OR (j AND 2)) AND oy=0 THEN dx=0:dy=1
230 IF TIME<t! THEN 180
240 ox=dx:oy=dy
250 nx=x(hd)+dx:ny=y(hd)+dy
260 IF g(nx,ny)=1 AND NOT (nx=x(tl) AND ny=y(tl) AND gr=0) THEN 350
270 hd=hd MOD 800+1:x(hd)=nx:y(hd)=ny
280 IF gr>0 THEN gr=gr-1 ELSE LOCATE x(tl),y(tl):PRINT " ";:g(x(tl),y(tl))=0:tl=tl MOD 800+1
290 a=g(nx,ny):g(nx,ny)=1:PEN 1:LOCATE nx,ny:PRINT CHR$(240);
300 IF nx<>ax OR ny<>ay THEN 160
310 sc=sc+1:gr=gr+3:SOUND 129,100,10,15,1,1:GOSUB 400:GOSUB 450
320 GOTO 160
350 SOUND 129,0,60,15,1,0,25:SOUND 130,1000,60,15
360 IF sc>hi THEN hi=sc
370 PEN 3:LOCATE 14,12:PRINT " GAME  OVER ":GOSUB 450
380 t!=TIME+450:WHILE TIME<t!:WEND
390 WHILE INKEY$<>"":WEND:GOTO 40
400 ax=2+INT(RND*38):ay=3+INT(RND*21):IF g(ax,ay)<>0 THEN 400
410 PEN 3:LOCATE ax,ay:PRINT CHR$(241);:RETURN
450 PEN 2:LOCATE 2,1:PRINT "Score";sc;:LOCATE 28,1:PRINT "Best";hi;:RETURN
