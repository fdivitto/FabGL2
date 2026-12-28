; Fills the screen: 32 x 32 pixels at E000h
; Color of a pixel = (column + row) / 2
        CPU Z80

start:  LD HL,SCREEN
        LD D,0          ; row
line:   LD E,0          ; column
pixel:  LD A,D
        ADD A,E
        SRL A           ; / 2
        AND 15
        LD (HL),A
        INC HL
        INC E
        BIT 5,E         ; 32?
        JR Z,pixel
        INC D
        BIT 5,D
        JR Z,line
        RET
