#title: PLAY Music
#model: 128K
#desc: An original tune on three channels with the PLAY command
10 REM PLAY Music - by Fabrizio Di Vittorio - FabGL2
20 BORDER 1: PAPER 1: INK 7: BRIGHT 0: CLS
30 PRINT AT 0,0; INK 6; BRIGHT 1;"PLAY: THE AY-3-8912 SOUND CHIP"
40 PRINT AT 2,0;"PLAY a$,b$,c$ plays the three";AT 3,0;"strings together on the three";AT 4,0;"channels of the AY chip:";AT 5,0;"melody, bass and arpeggios."
50 GO SUB 9000
60 LET a$="T120O5V13N5e3dc5dg7e5dc5a3gf5ed9c5g3ag5fe5d3ef7g5A3gf5ed7c&"
70 LET b$="O3V11N5cgcgaeaefcfccgc&cgcggdgdfcfc7c&"
80 LET c$="O4V9N3cegecegeaCECaCECfaCafaCacegecegecegecegegbDbgbDbfaCafaCa9c"
90 PRINT AT 8,0; INK 6;"a$ ";a$;AT 11,0; INK 4;"b$ ";b$;AT 13,0; INK 5;"c$ ";c$
100 PRINT AT 19,0; INK 7; FLASH 1;"playing...               ";
110 PLAY a$,b$,c$
120 PRINT AT 19,0; INK 7;"press a key to play again";: PAUSE 0: GO TO 100
9000 PRINT AT 21,0; PAPER 0; INK 5; BRIGHT 1;" Fabrizio Di Vittorio - FabGL2  ";: RETURN
