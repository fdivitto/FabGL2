; Prints a text, a character at a time
        CPU 6502

start   LDX #0
next    LDA text,X      ; character number X
        BEQ done        ; 0 = end of the text
        STA CONOUT      ; to the console
        INX
        BNE next
done    RTS

text    DB "Hello from the 6502!",10,0
