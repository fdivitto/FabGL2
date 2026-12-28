; 8 x 8 bit multiplication, 16 bit result
; The Z80 has no MUL: shifts and additions
        CPU Z80

start:  LD A,(number1)
        LD E,A
        LD D,0          ; DE = first number
        LD A,(number2)
        LD HL,0         ; HL = result
        LD B,8          ; 8 bits
loop:   ADD HL,HL       ; HL x 2
        RLCA            ; next bit to carry
        JR NC,skip
        ADD HL,DE
skip:   DJNZ loop
        LD (result),HL  ; 200 x 123 = 6018h
        RET

number1: DB 200
number2: DB 123
result:  DW 0
