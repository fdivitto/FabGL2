; Sum of the numbers from 1 to 10
        CPU 8086

COUNT   EQU 10

start:  xor ax,ax       ; AX = 0: the sum
        mov cx,COUNT
again:  add ax,cx       ; AX = AX + CX
        loop again      ; CX - 1, until CX = 0
        mov [sum],ax    ; 55 = 37h
        ret

sum:    dw 0
