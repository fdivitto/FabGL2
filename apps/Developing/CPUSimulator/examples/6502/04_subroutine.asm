; Subroutines and stack: prints 0 to 99
; Look at S and at the stack during JSR, PHA
        CPU 6502

start   LDA #0
loop    JSR print
        CLC
        ADC #1
        CMP #100
        BNE loop
        RTS

; prints A (0..99) and a space
print   PHA             ; keeps A
        LDX #0
tens    CMP #10
        BCC units       ; less than 10
        SBC #10         ; here carry = 1
        INX
        BNE tens
units   PHA
        TXA
        JSR digit
        PLA
        JSR digit
        LDA #' '
        STA CONOUT
        PLA             ; A as before
        RTS

digit   ORA #'0'        ; 0..9 to '0'..'9'
        STA CONOUT
        RTS
