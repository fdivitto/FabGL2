' Files
' Writes, appends and reads a text file on the SD card, then lists the files.
' Relative paths start from /SD.

file = "fabbasic_test.txt"

open file for output as #1
for i = 1 to 10
  print #1, "Line {i}: {i * i}"
next
close #1
print "Written "; file

open file for append as #1
print #1, "Appended at "; time
close #1

print "Reading it back:"
open file for input as #1
n = 0
while not eof(1)
  line input #1, l
  n += 1
  color brightcyan
  print "  "; l
wend
close #1
color brightwhite
print n; " lines"
print

print "Files in "; curdir; ":"
color brightgreen
files
color brightwhite
print

names = dirlist()
print "DIRLIST returned "; len(names); " names, sorted:"
sort names
foreach entry in names
  print entry; "  ";
next
print

kill file
print "Deleted {file}: exists = {exists(file)}"
