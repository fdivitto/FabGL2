; Draws with the cursor keys
; Click on the display, then Run
        CPU Z80

start:  LD HL,SCREEN+528
        LD C,1          ; color

draw:   LD (HL),C
wait:   IN A,(KEY)
        OR A
        JR Z,wait
        LD B,A
        XOR A
        OUT (KEY),A     ; ready for another key
        LD A,B
        LD DE,-32
        CP 128          ; up
        JR Z,move
        LD DE,32
        CP 129          ; down
        JR Z,move
        LD DE,-1
        CP 130          ; left
        JR Z,move
        LD DE,1
        CP 131          ; right
        JR Z,move
        INC C           ; another key: color
        JR draw

move:   ADD HL,DE
        LD A,H          ; inside the screen
        AND 3
        OR 0E0h
        LD H,A
        JR draw
