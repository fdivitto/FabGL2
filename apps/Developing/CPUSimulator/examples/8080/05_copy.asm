; Copies a block of memory with pointers
; Go to 0200h in the memory panel
        CPU 8080

DEST    EQU 200h

start:  LXI H,text      ; from
        LXI D,DEST      ; to
        LXI B,LENGTH    ; how many
copy:   MOV A,M
        STAX D
        INX H
        INX D
        DCX B           ; doesn't change the flags
        MOV A,B
        ORA C           ; 0 only when BC = 0
        JNZ copy
        RET

text:   DB "The quick brown fox jumps"
LENGTH  EQU $ - text
