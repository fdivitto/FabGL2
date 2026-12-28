; Draws with the cursor keys
; Click on the display, then Run
        CPU 8080

start:  LXI H,SCREEN+528
        MVI C,1         ; color

draw:   MOV M,C
wait:   IN KEY
        ORA A
        JZ wait
        MOV B,A
        XRA A
        OUT KEY         ; ready for another key
        MOV A,B
        LXI D,-32
        CPI 128         ; up
        JZ move
        LXI D,32
        CPI 129         ; down
        JZ move
        LXI D,-1
        CPI 130         ; left
        JZ move
        LXI D,1
        CPI 131         ; right
        JZ move
        INR C           ; another key: color
        JMP draw

move:   DAD D           ; HL + DE
        MOV A,H         ; inside the screen
        ANI 3
        ORI 0E0h
        MOV H,A
        JMP draw
