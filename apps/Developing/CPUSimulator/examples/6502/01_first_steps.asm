; First steps: registers, flags, memory
; Press F7 and look at what changes
        CPU 6502

start   LDA #7          ; A = 7
        CLC             ; carry = 0
        ADC #5          ; A = 7 + 5
        STA result      ; into the memory
        SEC             ; carry = 1
        SBC #12         ; 0: Z is set
        SBC #1          ; -1: N is set
        LDX #$FF
        INX             ; from FF to 0
        TAY             ; Y = A
        RTS             ; end

result  DB 0
