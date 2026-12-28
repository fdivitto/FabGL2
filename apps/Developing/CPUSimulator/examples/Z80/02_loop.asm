; Sum of the numbers from 1 to 10
        CPU Z80

COUNT   EQU 10

start:  XOR A           ; A = 0: the sum
        LD B,COUNT
loop:   ADD A,B         ; A = A + B
        DJNZ loop       ; B - 1, until B = 0
        LD (sum),A      ; 55 = 37h
        RET

sum:    DB 0
