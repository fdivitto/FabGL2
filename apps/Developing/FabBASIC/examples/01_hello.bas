' Hello FabBASIC
' Variables, loops, functions and keyboard input.
' No line numbers: subs and functions can be placed anywhere in the program.
' Variables take the type of the value assigned to them, or the type declared
' with dim name as integer, float or string.

color brightyellow
print "Hello from FabBASIC!"
color brightwhite
print

dim name as string
input "What is your name"; name
if name = "" then name = "stranger"
' {expression} inside a string is replaced by its value
print "Nice to meet you, {name}! Your name has {len(name)} letters."
print

' a function returns a value with return
function Factorial(n)
  if n <= 1 then return 1
  return n * Factorial(n - 1)
end function

' a sub is a procedure: its variables are local
sub Banner(text as string, c as integer)
  local bar as string = string(len(text) + 4, "*")
  color c
  print bar
  print "* {text} *"
  print bar
  color brightwhite
end sub

Banner "Factorials", brightcyan
for i = 1 to 12
  print "{i}! = {Factorial(i)}"
next
print

Banner "Loops", brightgreen
n = 1
while n < 1000
  print n; " ";
  n *= 3
wend
print

count = 0
do
  count += 1
loop until count * count > 50
print "First number with a square over 50: "; count

foreach word, i in split("FabBASIC runs on FabGL", " ")
  print "{i}:{word} ";
next
print
print
print "Today is {date}, it is {time}"
