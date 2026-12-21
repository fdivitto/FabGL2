' Algorithms
' Recursion, arrays passed by reference, local variables, typed functions, select case.

graphics off    ' text only: runs in the Immediate pane, next to the code

' quicksort: arrays are passed by reference
sub QuickSort(a, lo, hi)
  if lo >= hi then exit sub
  local p = a[(lo + hi) \ 2]
  local i = lo
  local j = hi
  while i <= j
    while a[i] < p : i += 1 : wend
    while a[j] > p : j -= 1 : wend
    if i <= j then
      swap a[i], a[j]
      i += 1
      j -= 1
    end if
  wend
  QuickSort a, lo, j
  QuickSort a, i, hi
end sub

sub Hanoi(n, source, target, via)
  if n = 0 then exit sub
  Hanoi n - 1, source, via, target
  moves += 1
  if n = 3 then print "  move disk 3 from {source} to {target}"
  Hanoi n - 1, via, target, source
end sub

function IsPrime(n)
  if n < 2 then return false
  for d = 2 to sqr(n)
    if n mod d = 0 then return false
  next
  return true
end function

function Describe(n) as string
  select case n
    case 0
      return "zero"
    case 1 to 9
      return "small"
    case is >= 1000
      return "big"
    case else
      return "medium"
  end select
end function

randomize timer
dim v[19]
for i = 0 to 19 : v[i] = rnd(100) : next
print "Random: "; v
QuickSort v, 0, 19
print "Sorted: "; v
print

moves = 0
print "Towers of Hanoi, 6 disks"
Hanoi 6, "A", "C", "B"
print moves; " moves"
print

print "Primes under 100:"
for n = 1 to 100
  if IsPrime(n) then print n; " ";
next
print
print

foreach n in [0, 7, 42, 2026]
  print n; " is "; Describe(n)
next

t = millis
s = 0
for i = 1 to 100000
  s += i
next
print
print "100000 loop iterations in "; millis - t; " ms"
