; Sum of the numbers from 1 to 10
        CPU 68000

COUNT   EQU 10

start   MOVEQ #0,D0     ; the sum
        MOVEQ #COUNT,D1
loop    ADD.L D1,D0     ; D0 = D0 + D1
        SUBQ.L #1,D1
        BNE loop        ; until D1 = 0
        MOVE.L D0,sum   ; 55 = $37
        RTS

        EVEN
sum     DC.L 0
