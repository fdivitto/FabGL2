; Fills the screen: 32 x 32 pixels at E000h
; Color of a pixel = (column + row) / 2
        CPU 8080

start:  LXI H,SCREEN
        MVI B,0         ; row
line:   MVI C,0         ; column
pixel:  MOV A,B
        ADD C
        RRC             ; / 2
        ANI 15
        MOV M,A
        INX H
        INR C
        MOV A,C
        CPI 32
        JNZ pixel
        INR B
        MOV A,B
        CPI 32
        JNZ line
        RET
