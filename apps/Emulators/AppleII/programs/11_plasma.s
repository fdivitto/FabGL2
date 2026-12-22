;title: Plasma
;kind: Demo, double hi-res
;desc: Double hi-res graphics: 16 colors, 140 dots on a line. It needs an Apple IIe with 128 KB (Extended 80-Column Text Card). Space changes the pattern, ESC ends.

; PLASMA - by Fabrizio Di Vittorio - FabGL2
; Double hi-res: 560 x 192 dots, 4 dots = a pixel of 16 colors. A line is 80 bytes, 40 in the auxiliary memory and 40 in
; the main memory, interleaved (auxiliary first), 7 dots each.
; The picture is made of 70 x 32 blocks (2 x 6 pixels): color = sine(x) + sine(y) + sine(x + y), all moving.

KBD     = $C000
STROBE  = $C010
LINELO  = $0900
LINEHI  = $0A00
SINE    = $0B00                 ; 256 bytes, 0..42
ROW     = $0C00                 ; the 35 pairs of pixels of a row
AUXB    = $0C80                 ; bytes of a line for the auxiliary memory, main memory
MAINB   = $0CC0

P       = $06
T1      = $08                   ; phases of the three waves
T2      = $09
T3      = $0A
LINE    = $0B
SY      = $0C
A1      = $0D
A3      = $0E
Q       = $0F
N       = $10
D1      = $11                   ; steps along x
D3      = $12
A2      = $13
PIX     = $14                   ; 7 colors

        .org $4000

        ldx #$FF
        txs
        cld
        jsr tables
        lda $FBB3
        cmp #$06
        beq @iie
        jmp noaux
@iie:   sta $C001               ; 80STORE: PAGE2 selects main or auxiliary display memory
        lda $C050
        lda $C052
        lda $C057
        sta $C00D               ; 80 columns
        lda $C05E               ; double hi-res
        ; is there an auxiliary memory for the hi-res page?
        lda $C055
        lda #$A5
        sta $2000
        lda $C054
        lda #$5A
        sta $2000
        lda $C055
        lda #0                  ; the 80 column card with 1 KB repeats it everywhere
        sta $2400
        lda $2000
        cmp #$A5
        beq @ok
        jmp noaux
@ok:    lda $C054
        lda #3
        sta D1
        lda #2
        sta D3
        lda #0
        sta N

frame:  lda #0
        sta LINE
@row:   jsr calcrow
        jsr pack
        ldx LINE
        ldy #6
@lines: tya
        pha
        jsr copyline
        pla
        tay
        inx
        dey
        bne @lines
        stx LINE
        cpx #192
        bne @row
        inc T1
        inc T1
        inc T1
        dec T2
        dec T2
        inc T3
        lda KBD
        bpl frame
        sta STROBE
        cmp #$9B
        beq exit
        inc N                   ; another pattern
        lda N
        and #3
        tax
        lda steps1,x
        sta D1
        lda steps3,x
        sta D3
        jmp frame

steps1: .byte 3,1,7,5
steps3: .byte 2,5,1,250

exit:   lda #0                  ; cold start
        sta $03F4
        sta $C000
        jmp ($FFFC)

noaux:  sta $C000               ; 80STORE off, 40 columns
        sta $C00C
        lda $C05F
        jsr $FB2F               ; text mode
        jsr $FC58
        ldx #0
@1:     lda message,x
        beq @2
        jsr $FDED
        inx
        bne @1
@2:     beq @2
message: .text "THIS DEMO NEEDS AN APPLE IIE WITH 128 KB"
        .byte 0

; colors of the 70 blocks of a row, two by two: ROW = 35 bytes, a block in each half
calcrow:
        ldx LINE
        txa
        clc
        adc T2
        tax
        lda SINE,x
        sta SY
        lda T1
        sta A1
        lda LINE
        clc
        adc T3
        sta A3
        ldy #0
@1:     jsr @block
        sta Q
        jsr @block
        asl
        asl
        asl
        asl
        ora Q
        sta ROW,y
        iny
        cpy #35
        bne @1
        rts
@block: ldx A1
        lda SINE,x
        clc
        adc SY
        ldx A3
        adc SINE,x
        lsr
        lsr                     ; 0..31
        tax
        lda A1
        clc
        adc D1
        sta A1
        lda A3
        clc
        adc D3
        sta A3
        lda palette,x
        rts

; ROW -> bytes of the line. 14 pixels (7 blocks) = 56 dots = 8 bytes: here 7 pixels at a time
pack:   ldy #0                  ; column
        ldx #0                  ; ROW
        lda #0
        sta A2                  ; pixel in the pair of blocks, 0..3
@group: tya
        pha
        ldy #0
@get:   lda A2                  ; pixels 0,1 = low half, 2,3 = high half
        cmp #2
        lda ROW,x
        bcs @high
        and #15
        bcc @store
@high:  lsr
        lsr
        lsr
        lsr
@store: sta PIX,y
        inc A2
        lda A2
        and #3
        sta A2
        bne @same
        inx
@same:  iny
        cpy #7
        bne @get
        pla
        tay
        lda PIX+1               ; 0000 111
        asl
        asl
        asl
        asl
        ora PIX
        and #$7F
        sta AUXB,y
        lda PIX+3               ; 1 2222 33
        and #3
        asl
        asl
        asl
        asl
        asl
        sta Q
        lda PIX+2
        asl
        ora Q
        sta Q
        lda PIX+1
        lsr
        lsr
        lsr
        ora Q
        sta MAINB,y
        iny
        lda PIX+5               ; 33 4444 5
        and #1
        lsr
        ror
        lsr
        sta Q
        lda PIX+4
        asl
        asl
        ora Q
        sta Q
        lda PIX+3
        lsr
        lsr
        ora Q
        sta AUXB,y
        lda PIX+6               ; 555 6666
        asl
        asl
        asl
        sta Q
        lda PIX+5
        lsr
        ora Q
        sta MAINB,y
        iny
        cpy #40
        beq @end
        jmp @group
@end:   rts

; copies the line to line X of the screen
copyline:
        lda LINELO,x
        sta P
        lda LINEHI,x
        sta P+1
        ldy #39
        sta $C055               ; auxiliary memory
@1:     lda AUXB,y
        sta (P),y
        dey
        bpl @1
        ldy #39
        sta $C054
@2:     lda MAINB,y
        sta (P),y
        dey
        bpl @2
        rts

; address of the lines, sine table
tables: ldx #0
@1:     txa
        and #$C0
        sta Q
        lsr
        lsr
        ora Q
        sta Q
        txa
        and #8
        beq @2
        lda #$80
@2:     sta A2
        lda Q
        lsr
        ora A2
        sta LINELO,x
        txa
        and #7
        asl
        asl
        sta A2
        txa
        lsr
        lsr
        lsr
        lsr
        and #3
        ora A2
        ora #$20
        sta LINEHI,x
        inx
        cpx #192
        bne @1
        ; the first quarter of the sine gives the others
        ldx #0
        ldy #63
@3:     lda quarter,x
        clc
        adc #21
        sta SINE,x
        sta SINE+64,y
        lda #21
        sec
        sbc quarter,x
        sta SINE+128,x
        sta SINE+192,y
        inx
        dey
        bpl @3
        rts

palette: .byte 0,1,1,9,9,8,12,12,14,14,6,6,4,4,2,2,0,2,2,6,6,7,7,15,15,13,13,12,8,9,1,1
quarter: .byte 0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,11,12,12,13,13,14,14,14,15,15,15,16,16,16,17,17,17,18,18,18,18,19,19,19,19,19,20,20,20,20,20,20,21,21,21,21,21,21,21,21,21
