; Prints a text, a character at a time
        CPU 8086

start:  mov si,text     ; address of the text
next:   lodsb           ; AL = [SI], SI + 1
        or al,al        ; sets the flags
        jz done         ; 0 = end of the text
        out CONOUT,al   ; to the console
        jmp next
done:   ret

text:   db "Hello from the 8086!",10,0
