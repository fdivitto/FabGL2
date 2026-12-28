; Fills the screen: 32 x 32 pixels at $E000
; Color of a pixel = (column + row) / 2
        CPU 6502

ptr     EQU $10         ; pointer to the row
row     EQU $12

start   LDA #<SCREEN
        STA ptr
        LDA #>SCREEN
        STA ptr+1
        LDA #0
        STA row

line    LDY #31
pixel   TYA
        CLC
        ADC row
        LSR             ; / 2
        AND #15
        STA (ptr),Y
        DEY
        BPL pixel

        LDA ptr      ; next row: + 32
        CLC
        ADC #32
        STA ptr
        BCC same
        INC ptr+1
same    INC row
        LDA row
        CMP #32
        BNE line
        RTS
