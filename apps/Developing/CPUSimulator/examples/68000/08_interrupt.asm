; Timer interrupt: counts on the leds
; Run it at "Real time"
        CPU 68000

        ORG $64         ; vector of level 1
        DC.L tick

        ORG $1000
start   MOVE.B #10,TIMER ; every 10/50 s
wait    STOP #$2000     ; waits, level 0 enabled
        BRA wait

; called by the timer
tick    ADDQ.B #1,LEDS
        MOVE.B #'.',CONOUT
        RTE

        END start
