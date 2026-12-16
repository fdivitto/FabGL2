' Files
' Writes, appends and reads a text file on the SD card, then lists the files.
' Relative paths start from /SD.

file = "fabbasic_test.txt"

OPEN file FOR OUTPUT AS #1
FOR i = 1 TO 10
  PRINT #1, "Line "; i; ": "; i * i
NEXT
CLOSE #1
PRINT "Written "; file

OPEN file FOR APPEND AS #1
PRINT #1, "Appended at "; TIME
CLOSE #1

PRINT "Reading it back:"
OPEN file FOR INPUT AS #1
n = 0
WHILE NOT EOF(1)
  LINE INPUT #1, l
  n += 1
  COLOR BRIGHTCYAN
  PRINT "  "; l
WEND
CLOSE #1
COLOR BRIGHTWHITE
PRINT n; " lines"
PRINT

PRINT "Files in "; CURDIR; ":"
COLOR BRIGHTGREEN
FILES
COLOR BRIGHTWHITE
PRINT

names = DIRLIST()
PRINT "DIRLIST returned "; LEN(names); " names, sorted:"
SORT names
FOR EACH entry IN names
  PRINT entry; "  ";
NEXT
PRINT

KILL file
PRINT "Deleted "; file; ": exists = "; EXISTS(file)
