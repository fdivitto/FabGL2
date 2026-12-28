; First steps: registers, flags, memory
; Press F7 and look at what changes
        CPU 8080

start:  MVI A,7         ; A = 7
        ADI 5           ; A = 7 + 5
        STA result      ; into the memory
        SUI 12          ; 0: Z is set
        SUI 1           ; -1: S and C are set
        MVI B,0FFh
        INR B           ; from FF to 0
        LXI H,1234h     ; H = 12h, L = 34h
        MOV C,L         ; C = L
        INX H           ; HL + 1
        RET             ; end

result: DB 0
