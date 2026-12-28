; Timer interrupt: counts on the leds
; Run it at "Real time"
        CPU 8080

        ORG 38h         ; the timer does RST 7
        JMP tick

        ORG 100h
start:  MVI A,10        ; every 10/50 s
        OUT TIMER
        EI              ; enables interrupts
wait:   HLT             ; waits for the interrupt
        JMP wait

; called by the timer
tick:   PUSH PSW
        IN LEDS
        INR A
        OUT LEDS
        MVI A,'.'
        OUT CONOUT
        POP PSW
        EI
        RET

        END start
