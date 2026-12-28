; Fills the screen: 32 x 32 pixels at $E000
; Color of a pixel = (column + row) / 2
        CPU 68000

start   LEA SCREEN,A0
        MOVEQ #0,D1     ; row
line    MOVEQ #0,D0     ; column
pixel   MOVE.B D0,D2
        ADD.B D1,D2
        LSR.B #1,D2     ; / 2
        AND.B #15,D2
        MOVE.B D2,(A0)+
        ADDQ.W #1,D0
        CMP.W #32,D0
        BNE pixel
        ADDQ.W #1,D1
        CMP.W #32,D1
        BNE line
        RTS
