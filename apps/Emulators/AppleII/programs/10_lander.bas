#title: Moon Lander
#kind: Game, hi-res
#desc: Land softly on the flat ground: vertical speed under 8, horizontal under 4. Space or up arrow fires the engine, left and right arrows push sideways.
10 REM MOON LANDER - BY FABRIZIO DI VITTORIO - FABGL2
20 LOMEM: 16384 : DIM G(28) : W = 0 : POKE 8,0
30 HGR : HOME : HCOLOR= 3 : I = RND ( - PEEK (78) - 256 * PEEK (79))
40 FOR I = 1 TO 40 : HPLOT RND (1) * 279, RND (1) * 90 : NEXT
50 REM THE GROUND: 28 SEGMENTS OF 10 DOTS, THREE FLAT ONES IN A ROW
60 L = INT ( RND (1) * 20) + 4 : H = 140
70 FOR I = 0 TO 28 : IF I > L AND I < = L + 3 THEN 90
80 H = H + INT ( RND (1) * 21) - 10 : IF H < 115 THEN H = 115
85 IF H > 157 THEN H = 157
90 G(I) = H : NEXT
100 HCOLOR= 1 : HPLOT 0,G(0) : FOR I = 1 TO 28 : HPLOT TO I * 10 - (I = 28),G(I) : NEXT
110 HCOLOR= 3 : FOR I = 1 TO 3 : HPLOT L * 10,G(L) + I TO L * 10 + 30,G(L) + I : NEXT
120 X = 20 + RND (1) * 220 : Y = 8 : U = RND (1) * 4 - 2 : V = 0 : F = 100 : A = X : B = Y : E = 0
130 VTAB 24 : PRINT "BY FABRIZIO DI VITTORIO - FABGL2"; : VTAB 1
140 HCOLOR= 3 : GOSUB 500
150 REM MAIN LOOP
160 K = PEEK ( - 16384) : POKE - 16368,0 : E = 0
170 IF K = 155 THEN TEXT : HOME : END
180 IF F < 1 THEN F = 0 : GOTO 220
190 IF K = 160 OR K = 139 THEN V = V - 1.4 : F = F - 2 : E = 1
200 IF K = 136 THEN U = U - .7 : F = F - 1
210 IF K = 149 THEN U = U + .7 : F = F - 1
220 V = V + .45 : C = X + U : D = Y + V * .5
230 IF C < 6 THEN C = 6 : U = 0
240 IF C > 272 THEN C = 272 : U = 0
250 IF D < 6 THEN D = 6 : V = 0
270 X = C : Y = D : I = INT (X / 10) : Q = G(I) : IF G(I + 1) < Q THEN Q = G(I + 1)
280 Z = Y + 7 > = Q : IF Z THEN Y = Q - 7
285 HCOLOR= 0 : GOSUB 500
290 HCOLOR= 3 : A = X : B = Y : GOSUB 500
300 VTAB 21 : HTAB 1 : PRINT "FUEL "; INT (F);"  DOWN "; INT (V * 10) / 10;"  SIDE "; INT (U * 10) / 10;"    " : VTAB 1
310 IF E THEN POKE 6,250 : POKE 7,2 : CALL 768
320 IF NOT Z THEN 160
330 REM TOUCHDOWN
340 IF V < 8 AND ABS (U) < 4 AND G(I) = G(I + 1) THEN 400
350 HCOLOR= 5 : FOR I = 1 TO 14 : HPLOT X,Y TO X + RND (1) * 30 - 15,Y + RND (1) * 20 - 15 : POKE 6,100 + RND (1) * 150 : POKE 7,3 : CALL 768 : NEXT
360 A$ = "CRASHED!" : GOTO 420
400 W = W + 1 : A$ = "A PERFECT LANDING!" : FOR I = 120 TO 40 STEP - 20 : POKE 6,I : POKE 7,20 : CALL 768 : NEXT
420 VTAB 22 : HTAB 1 : PRINT A$;"  LANDINGS ";W
430 PRINT "ANOTHER FLIGHT (Y/N)? "; : GET A$
440 IF A$ = "N" OR A$ = "n" OR A$ = CHR$ (27) THEN TEXT : HOME : END
450 IF A$ < > "Y" AND A$ < > "y" AND A$ < > " " THEN GET A$ : GOTO 440
460 GOTO 30
500 REM THE LANDER AT A,B: 12 X 12 DOTS
510 HPLOT A - 3,B - 5 TO A + 3,B - 5 TO A + 4,B - 1 TO A - 4,B - 1 TO A - 3,B - 5
520 HPLOT A - 3,B TO A - 5,B + 6 : HPLOT A + 3,B TO A + 5,B + 6
530 RETURN
