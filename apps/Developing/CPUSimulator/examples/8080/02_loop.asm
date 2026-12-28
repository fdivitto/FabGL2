; Sum of the numbers from 1 to 10
        CPU 8080

COUNT   EQU 10

start:  XRA A           ; A = 0: the sum
        MVI B,COUNT
loop:   ADD B           ; A = A + B
        DCR B
        JNZ loop        ; until B = 0
        STA sum         ; 55 = 37h
        RET

sum:    DB 0
