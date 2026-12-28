; Copies a block of memory with pointers
; Go to $0700 in the memory panel
        CPU 6502

from    EQU $10         ; pointers in page 0
to      EQU $12
DEST    EQU $0700

start   LDA #<text      ; low byte
        STA from
        LDA #>text      ; high byte
        STA from+1
        LDA #<DEST
        STA to
        LDA #>DEST
        STA to+1

        LDY #0
copy    LDA (from),Y
        STA (to),Y
        INY
        CPY #LENGTH
        BNE copy
        RTS

text    DB "The quick brown fox jumps"
LENGTH  EQU * - text
