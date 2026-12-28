; Subroutines and stack: prints 0 to 99
; Look at SP and at the stack during CALL
        CPU 8080

start:  MVI A,0
loop:   CALL print
        INR A
        CPI 100
        JNZ loop
        RET

; prints A (0..99) and a space
print:  PUSH PSW        ; keeps A
        MVI B,0
tens:   CPI 10
        JC units        ; less than 10
        SUI 10
        INR B
        JMP tens
units:  MOV C,A
        MOV A,B
        CALL digit
        MOV A,C
        CALL digit
        MVI A,' '
        OUT CONOUT
        POP PSW         ; A as before
        RET

digit:  ADI '0'         ; 0..9 to '0'..'9'
        OUT CONOUT
        RET
