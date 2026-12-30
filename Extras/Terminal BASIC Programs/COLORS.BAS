1 PRINT "Shows the 256 color palette and some true color (24 bit) shades"
2 REM
100 WIDTH 255
110 E$=CHR$(27)+"["
120 REM E$ + 48;5;N m : background color N (0..255)
130 FOR N=0 TO 255
140     PRINT E$;"48;5;";MID$(STR$(N),2);"m  ";
150     IF N<16 THEN IF N MOD 8=7 THEN PRINT E$;"0m"
160     IF N>15 THEN IF (N-16) MOD 36=35 THEN PRINT E$;"0m"
170 NEXT N
180 PRINT E$;"0m"
190 REM E$ + 48;2;R;G;B m : background color with red, green and blue 0..255
200 FOR L=1 TO 4
210     FOR X=0 TO 71
220         V$=MID$(STR$(INT(X*3.59)),2)
230         IF L=1 THEN C$=V$+";0;0"
240         IF L=2 THEN C$="0;"+V$+";0"
250         IF L=3 THEN C$="0;0;"+V$
260         IF L=4 THEN C$=V$+";"+V$+";"+V$
270         PRINT E$;"48;2;";C$;"m ";
280     NEXT X
290     PRINT E$;"0m"
300 NEXT L
