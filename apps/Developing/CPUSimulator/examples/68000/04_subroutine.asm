; Subroutines and stack: prints 0 to 99
; Look at A7 and at the stack during BSR
        CPU 68000

start   MOVEQ #0,D0
loop    BSR print
        ADDQ.L #1,D0
        CMP.L #100,D0
        BNE loop
        RTS

; prints D0 (0..99) and a space
print   MOVEM.L D0/D1,-(A7) ; keeps D0 and D1
        DIVU #10,D0     ; rest : quotient
        BSR digit       ; tens
        SWAP D0
        BSR digit       ; units
        MOVE.B #' ',CONOUT
        MOVEM.L (A7)+,D0/D1
        RTS

digit   MOVE.B D0,D1
        ADD.B #'0',D1   ; 0..9 to '0'..'9'
        MOVE.B D1,CONOUT
        RTS
