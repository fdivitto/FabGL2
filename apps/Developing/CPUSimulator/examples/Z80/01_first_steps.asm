; First steps: registers, flags, memory
; Press F7 and look at what changes
        CPU Z80

start:  LD A,7          ; A = 7
        ADD A,5         ; A = 7 + 5
        LD (result),A   ; into the memory
        SUB 12          ; 0: Z is set
        SUB 1           ; -1: S and C are set
        LD B,0FFh
        INC B           ; from FF to 0
        LD HL,1234h     ; H = 12h, L = 34h
        LD C,L          ; C = L
        INC HL
        EX AF,AF'       ; the other A and flags
        EXX             ; the other BC, DE, HL
        RET             ; end

result: DB 0
