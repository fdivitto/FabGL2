; 8 x 8 bit multiplication, 16 bit result
; The 8080 has no MUL: shifts and additions
        CPU 8080

start:  LDA number1
        MOV E,A
        MVI D,0         ; DE = first number
        LDA number2
        LXI H,0         ; HL = result
        MVI B,8         ; 8 bits
loop:   DAD H           ; HL x 2
        RLC             ; next bit to carry
        JNC skip
        DAD D           ; HL + DE
skip:   DCR B
        JNZ loop
        SHLD result     ; 200 x 123 = 6018h
        RET

number1: DB 200
number2: DB 123
result:  DW 0
