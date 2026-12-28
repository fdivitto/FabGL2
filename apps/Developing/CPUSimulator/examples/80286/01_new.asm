; What the 80286 adds to the 8086
; Constants on the stack, PUSHA, ENTER...
        CPU 80286

start:  push 1234h      ; a constant on the stack
        pop ax
        shl ax,4        ; shift by a constant
        imul bx,ax,3    ; BX = AX x 3
        pusha           ; all the registers
        xor ax,ax
        mov bx,ax
        popa            ; as before
        push 5
        push 6
        call area
        mov [result],ax ; 5 x 6 = 30 = 1Eh
        smsw cx         ; machine status word
        ret

; area(a, b): parameters on the stack
area:   enter 2,0       ; BP = frame, 2 bytes
        mov ax,[bp+6]   ; a
        imul word [bp+4] ; x b: DX:AX
        mov [bp-2],ax   ; local variable
        leave           ; removes the frame
        ret 4           ; and the parameters

result: dw 0
