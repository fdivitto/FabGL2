#title: RAM Disk
#model: 128K
#desc: The 128K RAM disk: SAVE !, CAT !, LOAD ! and ERASE !
10 REM RAM Disk - by Fabrizio Di Vittorio - FabGL2
20 BORDER 6: PAPER 7: INK 0: BRIGHT 0: CLS
30 PRINT AT 0,0; PAPER 6; BRIGHT 1;" THE 128K RAM DISK              "
40 PRINT AT 2,0;"The extra memory of the 128K";AT 3,0;"holds files: SAVE !, LOAD !,";AT 4,0;"CAT ! and ERASE !"
50 GO SUB 9000
60 PRINT AT 6,0;"Drawing a picture...": FOR i=1 TO 30: CIRCLE INK 1+INT (RND*6);40+INT (RND*176),30+INT (RND*80),5+INT (RND*20): NEXT i
70 PRINT AT 6,0;"SAVE !""pic""CODE 16384,6912": SAVE !"pic"CODE 16384,6912
80 PAUSE 50: CLS: PRINT AT 0,0;"CAT ! lists the files:": PRINT: CAT !
90 PRINT: PRINT "Press a key to LOAD it back": PAUSE 0
100 CLS: LOAD !"pic"CODE
110 PRINT AT 6,0; PAPER 2; INK 7;"LOAD !""pic""CODE: back again!": PAUSE 100
120 ERASE !"pic": PRINT AT 8,0; PAPER 7;"ERASE !""pic"": file removed"
130 GO SUB 9000: PRINT AT 19,0;"Press a key to run again";: PAUSE 0: GO TO 20
9000 PRINT AT 21,0; PAPER 0; INK 5; BRIGHT 1;" Fabrizio Di Vittorio - FabGL2  ";: RETURN
