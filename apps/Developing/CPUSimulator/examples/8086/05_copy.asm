; Copies a block with a string instruction
; Go to 0200h in the memory panel
        CPU 8086

DEST    EQU 200h

start:  mov si,text     ; from DS:SI
        mov di,DEST     ; to ES:DI
        mov cx,LENGTH   ; how many
        cld             ; upwards
        rep movsb       ; copies CX bytes

        mov al,'-'      ; fills a line
        mov cx,LENGTH
        rep stosb
        ret

text:   db "The quick brown fox jumps"
LENGTH  EQU $ - text
