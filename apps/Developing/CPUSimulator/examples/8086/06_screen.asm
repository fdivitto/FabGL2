; Fills the screen: 32 x 32 pixels at E000h
; Color of a pixel = (column + row) / 2
        CPU 8086

start:  mov di,SCREEN
        xor bh,bh       ; row
line:   xor bl,bl       ; column
pixel:  mov al,bl
        add al,bh
        shr al,1        ; / 2
        and al,15
        stosb           ; [DI] = AL, DI + 1
        inc bl
        cmp bl,32
        jne pixel
        inc bh
        cmp bh,32
        jne line
        ret
