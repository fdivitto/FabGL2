; Copies a block: with a loop, then with LDIR
; Go to 0200h in the memory panel
        CPU Z80

DEST    EQU 200h

start:  LD HL,text      ; from
        LD DE,DEST      ; to
        LD B,LENGTH     ; how many
copy:   LD A,(HL)
        LD (DE),A
        INC HL
        INC DE
        DJNZ copy

        LD HL,text      ; the same in one
        LD DE,DEST+32   ; instruction
        LD BC,LENGTH
        LDIR
        RET

text:   DB "The quick brown fox jumps"
LENGTH  EQU $ - text
