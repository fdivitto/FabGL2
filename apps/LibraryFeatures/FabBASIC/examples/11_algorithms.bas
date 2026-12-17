' Algorithms
' Recursion, arrays passed by reference, local variables, typed functions, SELECT CASE.

GRAPHICS OFF    ' text only: runs in the Immediate pane, next to the code

' quicksort: arrays are passed by reference
SUB QuickSort(a, lo, hi)
  IF lo >= hi THEN EXIT SUB
  LOCAL p = a((lo + hi) \ 2)
  LOCAL i = lo
  LOCAL j = hi
  WHILE i <= j
    WHILE a(i) < p : i += 1 : WEND
    WHILE a(j) > p : j -= 1 : WEND
    IF i <= j THEN
      SWAP a(i), a(j)
      i += 1
      j -= 1
    END IF
  WEND
  QuickSort a, lo, j
  QuickSort a, i, hi
END SUB

SUB Hanoi(n, source, target, via)
  IF n = 0 THEN EXIT SUB
  Hanoi n - 1, source, via, target
  moves += 1
  IF n = 3 THEN PRINT "  move disk 3 from {source} to {target}"
  Hanoi n - 1, via, target, source
END SUB

FUNCTION IsPrime(n)
  IF n < 2 THEN RETURN FALSE
  FOR d = 2 TO SQR(n)
    IF n MOD d = 0 THEN RETURN FALSE
  NEXT
  RETURN TRUE
END FUNCTION

FUNCTION Describe(n) AS STRING
  SELECT CASE n
    CASE 0
      RETURN "zero"
    CASE 1 TO 9
      RETURN "small"
    CASE IS >= 1000
      RETURN "big"
    CASE ELSE
      RETURN "medium"
  END SELECT
END FUNCTION

RANDOMIZE TIMER
DIM v(19)
FOR i = 0 TO 19 : v(i) = RND(100) : NEXT
PRINT "Random: "; v
QuickSort v, 0, 19
PRINT "Sorted: "; v
PRINT

moves = 0
PRINT "Towers of Hanoi, 6 disks"
Hanoi 6, "A", "C", "B"
PRINT moves; " moves"
PRINT

PRINT "Primes under 100:"
FOR n = 1 TO 100
  IF IsPrime(n) THEN PRINT n; " ";
NEXT
PRINT
PRINT

FOREACH n IN [0, 7, 42, 2026]
  PRINT n; " is "; Describe(n)
NEXT

t = MILLIS
s = 0
FOR i = 1 TO 100000
  s += i
NEXT
PRINT
PRINT "100000 loop iterations in "; MILLIS - t; " ms"
