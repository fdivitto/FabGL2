#title: Music Box
#desc: the Ode to Joy with three voices
10 ' Music Box - (c) 2026 Fabrizio Di Vittorio - FabGL2
20 ' Ode to Joy: Ludwig van Beethoven (1824)
30 MODE 1:BORDER 0:INK 0,0:INK 1,24:INK 2,18:INK 3,6:PAPER 0:PEN 1:CLS:DEFINT a-z
40 PEN 1:LOCATE 13,2:PRINT "Ode to Joy":PEN 2:LOCATE 10,3:PRINT "L. van Beethoven"
50 PEN 3:LOCATE 7,25:PRINT "Fabrizio Di Vittorio  FabGL2";
60 ENV 1,3,4,1,1,0,8,12,-1,6:ENV 2,1,12,1,12,-1,9:ENT -1,2,1,2,2,-1,2
70 DIM m(62),d(62),p(7):FOR i=1 TO 7:READ p(i):NEXT
80 ' periods of C D E F G and of the low G
90 DATA 239,213,190,179,159,142,319
100 FOR i=1 TO 62:READ m(i),d(i):NEXT
110 DATA 3,2,3,2,4,2,5,2,5,2,4,2,3,2,2,2,1,2,1,2,2,2,3,2,3,3,2,1,2,4
120 DATA 3,2,3,2,4,2,5,2,5,2,4,2,3,2,2,2,1,2,1,2,2,2,3,2,2,3,1,1,1,4
130 DATA 2,2,2,2,3,2,1,2,2,2,3,1,4,1,3,2,1,2,2,2,3,1,4,1,3,2,2,2,1,2,2,2,7,4
140 DATA 3,2,3,2,4,2,5,2,5,2,4,2,3,2,2,2,1,2,1,2,2,2,3,2,2,3,1,1,1,4
150 q=18:b=0:x=0
160 FOR i=1 TO 62
170 WHILE (SQ(1) AND 7)=0:WEND
180 n=p(m(i)):l=d(i)*q
190 SOUND 1,n,l,0,1,1
200 IF b MOD 4=0 THEN k=p(1)*4:IF m(i)=2 OR m(i)=7 THEN k=p(5)*4
210 IF b MOD 2=0 THEN SOUND 2,k,q*2,0,2:SOUND 4,k\2,q*2,0,2
220 b=b+d(i)
230 x=(x+10) MOD 640:y=60+(319-n)
240 ORIGIN 0,0,x,x+7,y+10,y-6:CLG 1+(i MOD 3)
250 IF x>620 THEN ORIGIN 0,0,0,639,300,40:CLG 0:x=0
260 NEXT
270 IF INKEY$="" THEN 270 ELSE RUN
