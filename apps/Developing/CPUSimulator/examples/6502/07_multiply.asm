; 8 x 8 bit multiplication, 16 bit result
; The 6502 has no MUL: shifts and additions
        CPU 6502

start   LDA #0          ; high byte
        LDX #8          ; 8 bits
        LSR number1
loop    BCC skip        ; bit = 0
        CLC
        ADC number2
skip    ROR             ; result / 2
        ROR number1     ; next bit to carry
        DEX
        BNE loop
        STA result+1
        LDA number1
        STA result      ; 200 x 123 = $6018
        RTS

number1 DB 200
number2 DB 123
result  DW 0
