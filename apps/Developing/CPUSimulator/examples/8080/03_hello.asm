; Prints a text, a character at a time
        CPU 8080

start:  LXI H,text      ; HL = address of the text
next:   MOV A,M         ; M = memory at HL
        ORA A           ; sets the flags
        RZ              ; 0 = end of the text
        OUT CONOUT      ; to the console
        INX H
        JMP next

text:   DB "Hello from the 8080!",10,0
