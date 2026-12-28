; Draws with the cursor keys
; Click on the display, then Run
        CPU 6502

pos     EQU $10         ; address of the pixel
color   EQU $12

start   LDA #<SCREEN+528
        STA pos
        LDA #>SCREEN+528
        STA pos+1
        LDA #1
        STA color
        LDY #0

draw    LDA color
        STA (pos),Y
wait    LDA KEY
        BEQ wait
        STY KEY         ; ready for another key
        LDX #3
find    CMP keys,X
        BEQ move
        DEX
        BPL find
        INC color       ; another key: color
        JMP draw

move    CLC
        LDA pos
        ADC lows,X
        STA pos
        LDA pos+1
        ADC highs,X
        AND #$03        ; inside the screen
        ORA #>SCREEN
        STA pos+1
        JMP draw

; up, down, left, right
keys    DB 128, 129, 130, 131
lows    DB <-32, 32, <-1, 1
highs   DB >-32, 0, >-1, 0
