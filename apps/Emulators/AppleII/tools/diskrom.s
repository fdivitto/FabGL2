; Boot ROM of the floppy controller (slot 6) of the Apple II emulator, for FabGL2.
; It is not a copy of the ROM of the Apple Disk II card, but it has the same interface, because the first sector of the
; disks calls it:
;   $C600  boots: loads sector 0 of track 0 at $0800 (and the following ones, $0800 = number of sectors), then jumps to
;          $0801 with X = slot * 16
;   $C65C  loads a sector: $26-$27 = destination, $3D = sector, $41 = track (under the head), X = slot * 16. It goes on
;          until $3D reaches the count at $0800, then jumps to $0801
;   $C663-$C6EA  the boot block of ProDOS copies these bytes to $09F7 and replaces seven branch offsets ($C666, $C67C,
;          $C682, $C69D, $C6A3, $C6A5, $C6D4) with its own: the read routine must have these branches there, with the same
;          meaning, and its variables in the same places. This leaves almost no choice about its instructions
; Memory used: $0300-$0355 (low bits of the sector), $036C-$03D5 (decoding table: some boot sectors use it,
; address = $02D6 + nibble), $2B = slot * 16, $3C, $40 (track read).
; The initialization is in the expansion ROM of the card ($C800).

SLOT16  = $60
DEST    = $26
SLOT    = $2B
TEMP    = $3C
SECTOR  = $3D
FOUND   = $40
TRACK   = $41
TWOS    = $0300
DECODE  = $02D6
BOOT    = $0800
DATA    = $C08C

        .org $C600
        ldx #$20        ; the operands ($20, $00, $03, $3C) identify a disk controller
        ldy #$00
        ldx #$03
        stx TEMP
        sta $CFFF       ; releases $C800, the next fetch from $C6xx gives it to this card
        jmp start

        ; looks for the address field of the sector (carry clear on the stack), then for its data field (carry set)
        .org $C65C
read:   clc
field:  php
@d5:    lda DATA,x
        bpl @d5
@test:  cmp #$D5
        bne @d5         ; $C665
@aa:    lda DATA,x
        bpl @aa
        cmp #$AA
        bne @test
        nop
@third: lda DATA,x
        bpl @third
        cmp #$96
        beq address
        plp
        bcc read        ; $C67B
        eor #$AD
        beq bytes       ; with A = 0
again:  bne read        ; $C681

        ; address field: volume, track, sector as pairs of nibbles. The carry is set
address:  ldy #3
@value: sta FOUND       ; at the end = track
@n1:    lda DATA,x
        bpl @n1
        rol a
        sta TEMP
@n2:    lda DATA,x
        bpl @n2
        and TEMP
        dey
        bne @value
        plp
        cmp SECTOR
        bne read        ; $C69C
        lda FOUND
        cmp TRACK
        bne read        ; $C6A2: wrong track
        bcs field       ; $C6A4: always

        ; 86 nibbles with the low bits, 256 with the high ones, checksum. Each value is XORed with the previous one
bytes:  ldy #86
@low:   sty TEMP
@l1:    ldy DATA,x
        bpl @l1
        eor DECODE,y
        ldy TEMP
        dey
        sta TWOS,y
        bne @low
@high:  sty TEMP
@h1:    ldy DATA,x
        bpl @h1
        eor DECODE,y
        ldy TEMP
        sta (DEST),y
        iny
        bne @high
@sum:   ldy DATA,x
        bpl @sum
        eor DECODE,y
        bne again       ; $C6D3

        ; joins the bits
        ldy #0
@group: ldx #86
@byte:  dex
        bmi @group
        lda (DEST),y
        lsr TWOS,x
        rol a
        lsr TWOS,x
        rol a
        sta (DEST),y
        iny
        bne @byte

        ldx SLOT        ; $C6EB
        inc DEST+1
        inc SECTOR
        lda SECTOR
        cmp BOOT
        bcc again       ; Z is clear
        jmp BOOT+1

        .org $C6FF
        .byte 0         ; 16 sector controller

        .org $C800
start:  ldx #63         ; decoding table
@tab:   ldy nibbles,x
        txa
        sta DECODE,y
        dex
        bpl @tab

        ldx #SLOT16
        stx SLOT
        lda $C08E,x     ; read mode
        lda DATA,x
        lda $C08A,x     ; drive 1
        lda $C089,x     ; motor on

        ; head to track 0: 80 half tracks outwards, wherever it is
        ldy #80
@step:  tya
        and #3
        asl a
        tax
        lda $C081+SLOT16,x
        lda #$56        ; about 20 ms
        jsr wait
        lda $C080+SLOT16,x
        dey
        bpl @step

        ldx #SLOT16
        lda #0
        sta DEST
        sta SECTOR
        sta TRACK
        lda #>BOOT
        sta DEST+1
        jmp read

        ; A = $56: about 20 ms (own copy: no calls to the ROM of the computer)
wait:   sec
@outer: pha
@inner: sbc #1
        bne @inner
        pla
        sbc #1
        bne @outer
        rts

nibbles:
        .byte $96,$97,$9A,$9B,$9D,$9E,$9F,$A6,$A7,$AB,$AC,$AD,$AE,$AF,$B2,$B3
        .byte $B4,$B5,$B6,$B7,$B9,$BA,$BB,$BC,$BD,$BE,$BF,$CB,$CD,$CE,$CF,$D3
        .byte $D6,$D7,$D9,$DA,$DB,$DC,$DD,$DE,$DF,$E5,$E6,$E7,$E9,$EA,$EB,$EC
        .byte $ED,$EE,$EF,$F2,$F3,$F4,$F5,$F6,$F7,$F9,$FA,$FB,$FC,$FD,$FE,$FF
