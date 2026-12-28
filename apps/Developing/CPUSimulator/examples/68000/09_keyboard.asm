; Draws with the cursor keys
; Click on the display, then Run
        CPU 68000

start   LEA SCREEN,A0
        MOVE.W #528,D0  ; position
        MOVEQ #1,D1     ; color

draw    MOVE.B D1,(A0,D0.W)
wait    MOVE.B KEY,D2
        BEQ wait
        CLR.B KEY       ; ready for another key
        MOVEQ #-32,D3
        CMP.B #128,D2   ; up
        BEQ go
        MOVEQ #32,D3
        CMP.B #129,D2   ; down
        BEQ go
        MOVEQ #-1,D3
        CMP.B #130,D2   ; left
        BEQ go
        MOVEQ #1,D3
        CMP.B #131,D2   ; right
        BEQ go
        ADDQ.B #1,D1    ; another key: color
        BRA draw

go      ADD.W D3,D0
        AND.W #$3FF,D0  ; inside the screen
        BRA draw
