#title: Border Effects
#model: 48K
#desc: Machine code that changes the border colour on every line
10 REM Border Effects - by Fabrizio Di Vittorio - FabGL2
20 CLEAR 39999
30 RESTORE 900: FOR i=0 TO 41: READ b: POKE 40000+i,b: NEXT i
40 FOR i=0 TO 15: READ b: POKE 40100+i,b: NEXT i: POKE 40099,0
50 BORDER 0: PAPER 0: INK 7: BRIGHT 0: CLS
60 PRINT AT 2,9; INK 6; BRIGHT 1;"BORDER EFFECTS"
70 PRINT AT 5,1;"A machine code routine waits";AT 6,1;"for the frame interrupt (HALT)";AT 7,1;"then writes a new colour to";AT 8,1;"port 254 on every scan line."
80 PRINT AT 10,1;"The emulator draws the border";AT 11,1;"colour of each line, so the";AT 12,1;"bars move smoothly."
90 PRINT AT 16,6; INK 5; FLASH 1;"SPACE: back to BASIC";
100 GO SUB 9000
110 RANDOMIZE USR 40000
120 BORDER 0: PRINT AT 16,0;"                                ";AT 16,3; INK 4;"press a key to start again";: PAUSE 50: PAUSE 0: GO TO 50
900 DATA 118,33,163,156,52,94,6,0
910 DATA 123,15,15,230,15,198,164,111,126,211,254,28,22,9,21,32,253,0,0,0,16,234
920 DATA 62,127,219,254,31,56,219,62,0,211,254,201
930 DATA 0,1,1,5,5,7,5,1,0,2,2,6,6,7,6,2
9000 PRINT AT 21,0; PAPER 0; INK 5; BRIGHT 1;" Fabrizio Di Vittorio - FabGL2  ";: RETURN
