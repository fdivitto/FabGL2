; Draws with the cursor keys
; Click on the display, then Run
        CPU 8086

start:  mov di,SCREEN+528
        mov bl,1        ; color

draw:   mov [di],bl
wait1:  in al,KEY
        or al,al
        jz wait1
        mov ah,al
        xor al,al
        out KEY,al      ; ready for another key
        mov dx,-32
        cmp ah,128      ; up
        je move
        mov dx,32
        cmp ah,129      ; down
        je move
        mov dx,-1
        cmp ah,130      ; left
        je move
        mov dx,1
        cmp ah,131      ; right
        je move
        inc bl          ; another key: color
        jmp draw

move:   add di,dx
        and di,3FFh     ; inside the screen
        or di,SCREEN
        jmp draw
