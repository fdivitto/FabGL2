; First steps: registers, flags, memory
; Press F7 and look at what changes
        CPU 68000

start   MOVEQ #7,D0     ; D0 = 7
        ADDQ.L #5,D0    ; D0 = 7 + 5
        MOVE.W D0,result ; into the memory
        SUB.L #12,D0    ; 0: Z is set
        SUBQ.L #1,D0    ; -1: N, C and X are set
        MOVE.L #$12345678,D1
        MOVE.B D1,D0    ; only the low byte
        MOVE.W D1,D0    ; only the low word
        SWAP D1         ; exchanges the words
        LEA result,A0   ; A0 = address
        MOVE.W (A0),D2  ; D2 = its contents
        RTS             ; end

result  DC.W 0
