' Hello FabBASIC
' Variables, loops, functions and keyboard input.
' No line numbers: SUBs and FUNCTIONs can be placed anywhere in the program.
' Variables take the type of the value assigned to them, or the type declared
' with DIM name AS INTEGER, FLOAT or STRING.

COLOR BRIGHTYELLOW
PRINT "Hello from FabBASIC!"
COLOR BRIGHTWHITE
PRINT

DIM name AS STRING
INPUT "What is your name"; name
IF name = "" THEN name = "stranger"
' {expression} inside a string is replaced by its value
PRINT "Nice to meet you, {name}! Your name has {LEN(name)} letters."
PRINT

' a FUNCTION returns a value with RETURN
FUNCTION Factorial(n)
  IF n <= 1 THEN RETURN 1
  RETURN n * Factorial(n - 1)
END FUNCTION

' a SUB is a procedure: its variables are local
SUB Banner(text AS STRING, c AS INTEGER)
  LOCAL bar AS STRING = STRING(LEN(text) + 4, "*")
  COLOR c
  PRINT bar
  PRINT "* {text} *"
  PRINT bar
  COLOR BRIGHTWHITE
END SUB

Banner "Factorials", BRIGHTCYAN
FOR i = 1 TO 12
  PRINT "{i}! = {Factorial(i)}"
NEXT
PRINT

Banner "Loops", BRIGHTGREEN
n = 1
WHILE n < 1000
  PRINT n; " ";
  n *= 3
WEND
PRINT

count = 0
DO
  count += 1
LOOP UNTIL count * count > 50
PRINT "First number with a square over 50: "; count

FOREACH word, i IN SPLIT("FabBASIC runs on FabGL", " ")
  PRINT "{i}:{word} ";
NEXT
PRINT
PRINT
PRINT "Today is {DATE}, it is {TIME}"
