; Subroutines and stack: prints 0 to 99
; Look at SP and at the stack during CALL
        CPU Z80

start:  LD A,0
loop:   CALL print
        INC A
        CP 100
        JR NZ,loop
        RET

; prints A (0..99) and a space
print:  PUSH AF         ; keeps A
        LD B,0
tens:   CP 10
        JR C,units      ; less than 10
        SUB 10
        INC B
        JR tens
units:  LD C,A
        LD A,B
        CALL digit
        LD A,C
        CALL digit
        LD A,' '
        OUT (CONOUT),A
        POP AF          ; A as before
        RET

digit:  ADD A,'0'       ; 0..9 to '0'..'9'
        OUT (CONOUT),A
        RET
