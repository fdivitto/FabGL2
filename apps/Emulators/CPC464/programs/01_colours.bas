#title: Colours
#desc: the 27 colours of the CPC, sixteen at a time
10 ' Colours - (c) 2026 Fabrizio Di Vittorio - FabGL2
20 MODE 0:BORDER 0:INK 0,0:INK 1,26:PAPER 0:PEN 1:CLS
30 DEFINT a-z:DIM n$(26)
40 FOR i=0 TO 26:READ n$(i):NEXT
50 FOR p=2 TO 14:INK p,p-2:NEXT
60 LOCATE 3,1:PRINT "27 CPC COLOURS"
70 f=0
80 FOR p=2 TO 14
90 c=(f+p-2) MOD 27:INK p,c
100 LOCATE 1,p+2:PEN 1:PRINT USING "##";c;:PRINT " ";
110 PAPER p:PRINT "      ";:PAPER 0:PRINT " ";LEFT$(n$(c)+"         ",9);
120 NEXT
130 PEN 1:LOCATE 2,19:PRINT "SPACE: next ones"
140 LOCATE 1,22:PRINT "Fabrizio Di Vittorio"
150 LOCATE 8,23:PRINT "FabGL2"
160 a$=INKEY$:IF a$<>" " THEN 160
170 SOUND 1,80,4,5
180 f=(f+13) MOD 27:GOTO 80
190 DATA black,blue,br.blue,red,magenta,mauve,br.red,purple,br.magen,green,cyan,sky blue,yellow,white,past.blu,orange,pink,past.mag
200 DATA br.green,seagreen,br.cyan,lime,past.gre,past.cya,br.yell,past.yel,br.white
