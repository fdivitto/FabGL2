; Boot sector of the included programs: loads COUNT pages at DEST from the sectors that follow it, then starts them.
; No operating system: it calls the read routine of the boot ROM of the controller ($Cs5C), which returns to $0801.
; BASIC = 1: the pages are copied after the start of BASIC: page 3 (with a sound routine, CALL 768), then the program in
; memory format. BASIC starts, then the input hook in page 3 moves the program to $0801 and types RUN.
; Symbols given by make_programs.py: COUNT, DEST, BASIC, START

        .org $0800
        .byte 1                 ; the boot ROM loads one sector at a time
        ldx $2B                 ; slot * 16
        lda count
        beq loaded
        dec count
        inc sector
        lda sector
        cmp #16
        bcc @same
        jsr nexttrack
        lda #0
        sta sector
@same:  tay
        lda order,y
        sta $3D                 ; physical sector
        lda page
        sta $27
        inc page
        lda #0
        sta $26
        txa
        lsr
        lsr
        lsr
        lsr
        ora #$C0
        sta $3F
        lda #$5C
        sta $3E
        jmp ($3E)

; moves the head to the next track: two phases forward
nexttrack:
        inc $41
        jsr @step
@step:  inc phase
        lda phase
        and #3
        asl
        ora $2B
        tax
        lda $C081,x             ; phase on
        lda #86
        jsr wait                ; 20 ms
        lda $C080,x             ; phase off
        ldx $2B
        rts

wait:   sec
@1:     pha
@2:     sbc #1
        bne @2
        pla
        sbc #1
        bne @1
        rts

loaded: lda $C088,x             ; motor off
        jmp START

count:  .byte COUNT
sector: .byte 0
page:   .byte >DEST
phase:  .byte 0
order:  .byte 0,2,4,6,8,10,12,14,1,3,5,7,9,11,13,15
