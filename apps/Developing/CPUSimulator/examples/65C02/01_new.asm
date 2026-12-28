; What the 65C02 adds to the 6502
; Go step by step with F7 and look at NEXT
        CPU 65C02

ptr     EQU $10

start   STZ result      ; stores 0, A is not used
        LDX #5
        LDY #6
        PHX             ; X and Y on the stack
        PHY
        PLX             ; exchanged
        PLY
        LDA #<result
        STA ptr
        LDA #>result
        STA ptr+1
        LDA #9
        STA (ptr)       ; pointer without index
        INC             ; A + 1
        INC
        DEC
        LDA #$0F
        TSB result      ; sets bits in memory
        LDA #$03
        TRB result      ; clears bits
        BRA end         ; always jumps
        LDA #0          ; never executed
end     RTS

result  DB $FF
