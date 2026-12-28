; Timer interrupt: counts on the leds
; Run it at "Real time"
        CPU 8086

start:  mov word [8*4],tick   ; vector 8: offset
        mov word [8*4+2],0    ; and segment
        mov al,10       ; every 10/50 s
        out TIMER,al
        sti             ; enables interrupts
wait1:  hlt             ; waits for the interrupt
        jmp wait1

; called by the timer
tick:   push ax
        in al,LEDS
        inc al
        out LEDS,al
        mov al,'.'
        out CONOUT,al
        pop ax
        iret
