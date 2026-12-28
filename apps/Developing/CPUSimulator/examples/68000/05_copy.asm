; Copies a block of memory with pointers
; Go to $1100 in the memory panel
        CPU 68000

start   LEA text,A0     ; from
        LEA $1100,A1    ; to
        MOVE.W #LENGTH-1,D0
copy    MOVE.B (A0)+,(A1)+
        DBRA D0,copy    ; D0 - 1, until -1
        RTS

text    DC.B "The quick brown fox jumps"
LENGTH  EQU * - text
