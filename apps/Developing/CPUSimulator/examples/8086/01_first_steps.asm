; First steps: registers, flags, memory
; Press F7 and look at what changes
        CPU 8086

start:  mov al,7        ; AL = low byte of AX
        add al,5        ; AL = 7 + 5
        mov [result],al ; into the memory
        sub al,12       ; 0: Z is set
        sub al,1        ; -1: S and C are set
        mov bx,1234h    ; BH = 12h, BL = 34h
        inc bl
        xchg bh,bl
        mov ax,7FFFh    ; the largest signed
        add ax,1        ; O is set: overflow
        ret             ; end

result: db 0
