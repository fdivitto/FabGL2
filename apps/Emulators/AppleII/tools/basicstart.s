; Start of the included BASIC programs: loaded at DEST, followed by the program (see bootloader.s). The first page goes to
; $0300: a sound routine for the programs and the input hook that starts the program.
; Symbols given by make_programs.py: DEST, SIZE (bytes of the program)

KSWL    = $38
VARTAB  = $69
PRGEND  = $AF
SRC     = $06
DST     = $08

        .org DEST
        ldx #0
@1:     lda page3,x
        sta $0300,x
        inx
        cpx #page3end-page3
        bne @1
        jsr $FE89               ; standard input and output
        jsr $FE93
        lda #<hook
        sta KSWL
        lda #>hook
        sta KSWL+1
        jmp $E000               ; cold start of BASIC

page3:

; CALL 768: a square wave. Address 6 = pitch (26855 / frequency), 7 = duration (4.8 ms), 8 = 0
TONE    = $0300
@0:     ldy #0
        ldx 6
@1:     dex
        bne @2
        bit $C030
        ldx 6
        bne @3
@2:     nop
        nop
        nop
        bit 6
@3:     dey
        bne @1
        dec 7
        bne @1
        rts

hook    = *-page3+$0300
        sta ($28),y             ; removes the cursor
        stx savex
        sty savey
        ldx index
        bne @type
        ; first call, BASIC is ready: the program goes to $0801
        lda #<program
        sta SRC
        lda #>program
        sta SRC+1
        lda #$01
        sta DST
        lda #$08
        sta DST+1
        ldx #>(SIZE+255)
        ldy #0
@copy:  lda (SRC),y
        sta (DST),y
        iny
        bne @copy
        inc SRC+1
        inc DST+1
        dex
        bne @copy
        lda #<($0801+SIZE)
        sta VARTAB
        sta PRGEND
        lda #>($0801+SIZE)
        sta VARTAB+1
        sta PRGEND+1
        ldx #0
@type:  lda text,x
        inc index
        cpx #3
        bne @more
        pha
        jsr $FE89               ; last character: back to the keyboard
        pla
@more:  ldx savex
        ldy savey
        rts
text    = *-page3+$0300
        .text "RUN"
        .byte $8D
index   = *-page3+$0300
        .byte 0
savex   = *-page3+$0300
        .byte 0
savey   = *-page3+$0300
        .byte 0
page3end:

program:
