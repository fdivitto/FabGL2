; Factorial of 10 with MULU and recursion
; Look at the stack: a frame for each call
        CPU 68000

start   MOVEQ #10,D0
        BSR fact
        MOVE.L D0,result ; 3628800 = $375F00
        RTS

; D0 = factorial of D0
fact    CMP.L #1,D0
        BLS end         ; 1 or less: end
        MOVE.L D0,-(A7) ; keeps n
        SUBQ.L #1,D0
        BSR fact        ; factorial of n - 1
        MOVE.L (A7)+,D1 ; n
        MOVE.L D0,D2    ; 32 x 16 bits:
        SWAP D2
        MULU D1,D2      ; high part x n
        SWAP D2
        CLR.W D2
        MULU D1,D0      ; low part x n
        ADD.L D2,D0
end     RTS

        EVEN
result  DC.L 0
