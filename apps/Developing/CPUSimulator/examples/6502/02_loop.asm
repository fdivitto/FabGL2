; Sum of the numbers from 1 to 10
        CPU 6502

COUNT   EQU 10

start   LDA #0          ; the sum
        LDX #COUNT
loop    STX value
        CLC
        ADC value       ; A = A + X
        DEX
        BNE loop        ; until X = 0
        STA sum         ; 55 = $37
        RTS

value   DB 0
sum     DB 0
