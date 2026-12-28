; Subroutines and stack: prints 0 to 99
; Look at SP and at the stack during CALL
        CPU 8086

start:  mov ax,0
again:  call print
        inc ax
        cmp ax,100
        jne again
        ret

; prints AX (0..99) and a space
print:  push ax         ; keeps AX
        mov bl,10
        div bl          ; AL = tens, AH = units
        add ax,3030h    ; both to characters
        out CONOUT,al
        mov al,ah
        out CONOUT,al
        mov al,' '
        out CONOUT,al
        pop ax          ; AX as before
        ret
