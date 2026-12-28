; Timer interrupt: counts on the leds
; Run it at "Real time"
        CPU Z80

        ORG 38h         ; interrupt mode 1
        JP tick

        ORG 100h
start:  LD A,10         ; every 10/50 s
        OUT (TIMER),A
        IM 1            ; interrupts call 0038h
        EI              ; and are enabled
wait:   HALT            ; waits for the interrupt
        JR wait

; called by the timer
tick:   PUSH AF
        IN A,(LEDS)
        INC A
        OUT (LEDS),A
        LD A,'.'
        OUT (CONOUT),A
        POP AF
        EI
        RETI

        END start
