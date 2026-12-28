; Segments: address = segment x 16 + offset
; The memory of the 8086 is 1 MB
        CPU 8086

start:  mov ax,0E00h    ; 0E00h x 16 = E000h:
        mov es,ax       ; ES is on the screen
        xor di,di
        mov al,2
        mov cx,64       ; the first two rows
        rep stosb

        mov ax,2000h    ; above the first 64 KB
        mov ds,ax
        mov word [10h],1234h  ; at 20010h
        mov bx,[10h]    ; BX = 1234h
        mov bp,sp       ; BP uses the segment SS
        mov dx,[bp]     ; return address
        ret
