; Prints a text, a character at a time
        CPU 68000

start   LEA text,A0     ; address of the text
next    MOVE.B (A0)+,D0 ; reads, then A0 + 1
        BEQ done        ; 0 = end of the text
        MOVE.B D0,CONOUT ; to the console
        BRA next
done    RTS

text    DC.B "Hello from the 68000!",10,0
