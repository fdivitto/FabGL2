; Prints a text, a character at a time
        CPU Z80

start:  LD HL,text      ; address of the text
next:   LD A,(HL)
        OR A            ; sets the flags
        RET Z           ; 0 = end of the text
        OUT (CONOUT),A  ; to the console
        INC HL
        JR next

text:   DB "Hello from the Z80!",10,0
