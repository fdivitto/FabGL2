; Timer interrupt: counts on the leds
; Run it at "Real time"
        CPU 6502

start   LDA #10         ; every 10/50 s
        STA TIMER
        CLI             ; enables interrupts
wait    JMP wait        ; nothing else to do

; called by the timer
tick    PHA
        INC LEDS
        LDA #'.'
        STA CONOUT
        PLA
        RTI

        ORG $FFFE       ; interrupt vector
        DW tick
