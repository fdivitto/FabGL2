;title: Meteor Storm
;kind: Game, hi-res
;desc: Defend the base from the meteors: every one that lands or hits the ship costs a shield. Arrow keys move, Space fires; or the joystick with its button (left ALT). ESC ends the game.

; METEOR STORM - by Fabrizio Di Vittorio - FabGL2
; Hi-res game in 6502 assembly, for every Apple II with 48 KB. The objects are drawn with XOR on hi-res page 1.
; On the Apple IIe it is synchronized with the vertical blanking (30 steps per second).

KBD     = $C000
STROBE  = $C010
RDVBL   = $C019
SPKR    = $C030
OPAPPLE = $C061
PADDLE0 = $C064
PTRIG   = $C070

LINELO  = $0900                 ; address of the 192 lines
LINEHI  = $0A00

METEORS = 6
SHOTS   = 3
SHIPY   = 174
GROUND  = 188
MH      = 14                    ; lines of a meteor

; zero page
P       = $06
SPR     = $08
FP      = $0A
COL     = $0C
Y0      = $0D
YEND    = $0E
W       = $0F
T0      = $10
T1      = $11
SEED    = $12
SHIPX   = $14                   ; in units of 2 dots, 0..131
OLDX    = $15
DIR     = $16                   ; 0, 1 = left, 2 = right
KEY     = $17
SCORE   = $18                   ; 3 bytes, BCD
SHIELD  = $1B
LEVEL   = $1C
HITS    = $1D
SPAWN   = $1E
RELOAD  = $1F
HIGH    = $20                   ; 3 bytes, BCD
NOISE   = $23
CHIRP   = $24
ISIIE   = $25
XPOS    = $26
FIRE    = $27
JOY0    = $28
STEPS   = $29
N       = $2A
M       = $2B                   ; meteor of the collisions (shot changes T1)

        .org $4000

        ldx #$FF
        txs
        cld
        jsr tables
        lda #0
        sta HIGH
        sta HIGH+1
        sta HIGH+2
        sta ISIIE
        lda $FBB3               ; $06 = Apple IIe
        cmp #$06
        bne @plus
        inc ISIIE
@plus:  jsr clear
        lda $C050               ; graphics
        lda $C052               ; full screen
        lda $C054               ; page 1
        lda $C057               ; hi-res

;---------------------------------------------------------------------------------------------------- title

title:  jsr clear
        jsr stars
        lda #<ttitle
        ldy #>ttitle
        ldx #8
        jsr big
        ldx #0
@line:  stx N
        lda tlines,x
        beq @wait
        sta Y0
        lda tlines+1,x
        sta COL
        lda tlines+2,x
        ldy tlines+3,x
        jsr print
        lda N
        clc
        adc #4
        tax
        bne @line
@wait:  jsr drawdemo
        lda STROBE
@key:   inc SEED
        bne @1
        inc SEED+1
@1:     lda OPAPPLE
        bmi @start
        lda KBD
        bpl @key
        sta STROBE
        cmp #$9B                ; ESC: restarts the computer
        bne @start
        jmp reboot
@start: lda SEED
        ora #1
        sta SEED

;---------------------------------------------------------------------------------------------------- new game

        jsr clear
        jsr stars
        jsr base
        lda #0
        sta SCORE
        sta SCORE+1
        sta SCORE+2
        sta HITS
        sta DIR
        sta RELOAD
        sta NOISE
        sta CHIRP
        ldx #METEORS-1
@m:     sta mstate,x
        dex
        bpl @m
        ldx #SHOTS-1
@s:     sta sstate,x
        dex
        bpl @s
        lda #1
        sta LEVEL
        lda #5
        sta SHIELD
        lda #30
        sta SPAWN
        lda #66
        sta SHIPX
        jsr readpdl
        sta JOY0
        ldx SHIPX
        jsr ship
        jsr labels
        jsr status

;---------------------------------------------------------------------------------------------------- main loop

loop:   jsr sync
        jsr input
        jsr moveship
        jsr moveshots
        jsr movemeteors
        jsr collisions
        jsr spawnone
        jsr sound
        lda SHIELD
        beq over
        lda KEY
        cmp #$9B
        bne loop
        jmp title

over:   lda #90
        sta Y0
        lda #15
        sta COL
        lda #<tover
        ldy #>tover
        jsr print
        jsr newhigh
        ldx #60
@bang:  stx N
        lda #40
        sta NOISE
        jsr sound
        ldx N
        dex
        bne @bang
        lda STROBE
        ldx #150                ; a pause, then a key
@pause: jsr sync
        dex
        bne @pause
        lda STROBE
@key:   lda OPAPPLE
        bmi @go
        lda KBD
        bpl @key
@go:    sta STROBE
@up:    lda OPAPPLE
        bmi @up
        jmp title

reboot: lda #0
        sta $03F4
        jmp ($FFFC)

;---------------------------------------------------------------------------------------------------- steps of the game

; two vertical blankings (Apple IIe), a fixed delay otherwise
sync:   lda ISIIE
        beq @delay
        lda #2
        sta T0
@1:     bit RDVBL               ; bit 7 = 0 during the blanking
        bpl @1
@2:     bit RDVBL
        bmi @2
        dec T0
        bne @1
        rts
@delay: ldy #16
@3:     ldx #0
@4:     dex
        bne @4
        dey
        bne @3
        rts

input:  lda #0
        sta KEY
        sta FIRE
        lda KBD
        bpl @nokey
        sta KEY
        sta STROBE
        cmp #$88
        bne @1
        lda #1
        sta DIR
        bne @btn
@1:     cmp #$95
        bne @2
        lda #2
        sta DIR
        bne @btn
@2:     cmp #$A0
        bne @3
        sta FIRE
        beq @btn
@3:     lda #0
        sta DIR
        beq @btn
@nokey: lda ISIIE               ; the Apple IIe knows when the key is released
        beq @btn
        lda STROBE
        bmi @btn
        lda #0
        sta DIR
@btn:   lda OPAPPLE
        bpl @joy
        sta FIRE
@joy:   jsr readpdl
        sta T0
        sec
        sbc JOY0
        bcs @right
        cmp #$D8                ; more than 40 on the left of the rest position
        bcs @end
        lda #1
        bne @set
@right: cmp #40
        bcc @end
        lda #2
@set:   sta XPOS                ; the joystick moves without changing the direction of the keys
        rts
@end:   lda DIR
        sta XPOS
        rts

; paddle 0 -> A, 0..127 in steps of 22 cycles
readpdl:
        ldy #0
        lda PTRIG
        nop
        nop
@1:     lda PADDLE0
        bpl @2
        iny
        cpy #127
        nop
        nop
        nop
        bcc @1
@2:     tya
        rts

moveship:
        lda SHIPX
        sta OLDX
        ldy XPOS
        beq @end
        dey
        bne @right
        sec
        sbc #3
        bcs @move
        lda #0
        beq @move
@right: clc
        adc #3
        cmp #129
        bcc @move
        lda #128
@move:  cmp OLDX
        beq @end
        sta SHIPX
        ldx OLDX
        jsr ship
        ldx SHIPX
        jsr ship
@end:   rts

; draws the ship at X (units of 2 dots)
ship:   lda div7,x
        sta COL
        ldy mod7,x
        lda shipaddrlo,y
        sta SPR
        lda shipaddrhi,y
        sta SPR+1
        lda #4
        sta W
        ldx #SHIPY
        lda #SHIPY+12
        jmp sprite

moveshots:
        lda RELOAD
        beq @ready
        dec RELOAD
        bne @all
@ready: lda FIRE
        beq @all
        ldx #SHOTS-1
@free:  lda sstate,x
        beq @new
        dex
        bpl @free
        bmi @all
@new:   lda SHIPX
        clc
        adc #4
        tay
        lda div7,y
        sta scol,x
        lda mod7,y
        sta sbit,x
        lda #SHIPY-9
        sta sy,x
        inc sstate,x
        lda #8
        sta RELOAD
        sta CHIRP
        jsr shot
        ldx #SHOTS-1
        bne @loop
@all:   ldx #SHOTS-1
@loop:  lda sstate,x
        beq @next
        jsr shot
        lda sy,x
        sec
        sbc #7
        sta sy,x
        cmp #17
        bcs @draw
        lda #0
        sta sstate,x
        beq @next
@draw:  jsr shot
@next:  dex
        bpl @loop
        rts

; draws shot X, 7 lines. X is kept
shot:   stx N
        ldy sbit,x
        lda dots,y
        sta T0
        lda dots2,y
        sta T1
        lda scol,x
        sta COL
        lda sy,x
        tax
        clc
        adc #7
        sta YEND
@row:   lda LINELO,x
        clc
        adc COL
        sta P
        lda LINEHI,x
        sta P+1
        ldy #0
        lda (P),y
        eor T0
        sta (P),y
        iny
        lda (P),y
        eor T1
        sta (P),y
        inx
        cpx YEND
        bne @row
        ldx N
        rts

movemeteors:
        ldx #METEORS-1
@loop:  stx N
        lda mstate,x
        beq @next
        cmp #1
        bne @boom
        jsr meteor
        ldx N
        lda mfrac,x
        clc
        adc mspeed,x
        sta mfrac,x
        lda my,x
        adc mspeedh,x
        sta my,x
        cmp #GROUND-MH
        bcc @draw
        jsr damage              ; it has landed
        jmp @next
@draw:  jsr meteor
        jmp @next
@boom:  dec mstate,x            ; explosion: 9..2, then free
        lda mstate,x
        cmp #1
        bne @next
        lda #0
        sta mstate,x
        jsr explosion
@next:  ldx N
        dex
        bpl @loop
        rts

; draws meteor X
meteor: ldy mkind,x
        lda madrlo,y
        sta SPR
        lda madrhi,y
        sta SPR+1
drawm:  lda mcol,x
        sta COL
        lda #3
        sta W
        lda my,x
        tax
        clc
        adc #MH
        jmp sprite

explosion:
        lda #<boom
        sta SPR
        lda #>boom
        sta SPR+1
        bne drawm

; meteor X explodes on the ground or on the ship
damage: dec SHIELD
        lda #30
        sta NOISE
        jsr explode
        jmp status

explode:
        lda my,x
        cmp #GROUND-MH
        bcc @1
        lda #GROUND-MH
        sta my,x
@1:     lda #9
        sta mstate,x
        jmp explosion

collisions:
        ldx #METEORS-1
@m:     stx M
        lda mstate,x
        cmp #1
        bne @next
        ; the shots: same column (3 bytes wide), overlapping lines
        ldy #SHOTS-1
@s:     lda sstate,y
        beq @s2
        lda scol,y
        sec
        sbc mcol,x
        cmp #3
        bcs @s2
        lda sy,y
        sec
        sbc my,x
        cmp #MH
        bcc @hit
        cmp #$FA                ; the lower end of the shot
        bcs @hit
@s2:    dey
        bpl @s
        ; the ship: 15 dots wide
        lda my,x
        cmp #SHIPY-MH+4
        bcc @next
        ldy SHIPX
        lda div7,y
        sec
        sbc mcol,x
        clc
        adc #2
        cmp #5
        bcs @next
        stx N
        jsr meteor
        ldx N
        jsr damage
        jmp @next
@hit:   tya                     ; both disappear
        pha
        stx M
        jsr meteor
        ldx M
        jsr explode
        pla
        tax
        lda #0
        sta sstate,x
        jsr shot
        lda #14
        sta NOISE
        jsr points
        ldx M
@next:  ldx M
        dex
        bpl @m
        rts

; 10 points for each level
points: sed
        lda LEVEL
        cmp #9
        bcc @1
        lda #9
@1:     asl
        asl
        asl
        asl
        clc
        adc SCORE
        sta SCORE
        lda SCORE+1
        adc #0
        sta SCORE+1
        lda SCORE+2
        adc #0
        sta SCORE+2
        cld
        inc HITS
        lda HITS
        cmp #15
        bcc status
        lda #0
        sta HITS
        inc LEVEL
        lda SHIELD              ; a new level gives a shield back
        cmp #5
        bcs status
        inc SHIELD
status: lda T1
        pha
        lda #0
        sta Y0
        lda #7
        sta COL
        ldx #2
@1:     lda SCORE,x
        jsr bcd
        dex
        bpl @1
        lda #22
        sta COL
        lda SHIELD
        jsr digit
        lda #33
        sta COL
        lda LEVEL
        ldx #0
@2:     cmp #10
        bcc @3
        sbc #10
        inx
        bne @2
@3:     sta T0
        txa
        jsr digit
        lda T0
        jsr digit
        pla
        sta T1
        rts

bcd:    pha
        lsr
        lsr
        lsr
        lsr
        jsr digit
        pla
        and #15
digit:  clc
        adc #48
        jmp char

labels: lda #0
        sta Y0
        ldx #0
@1:     stx N
        lda tstatus,x
        bmi @end
        sta COL
        lda tstatus+1,x
        ldy tstatus+2,x
        jsr print
        lda N
        clc
        adc #3
        tax
        bne @1
@end:   rts

spawnone:
        dec SPAWN
        beq @go
        rts
@go:    lda LEVEL               ; more frequent with the level
        asl
        asl
        sta T0
        lda #46
        sec
        sbc T0
        cmp #14
        bcs @1
        lda #14
@1:     sta SPAWN
        ldx #METEORS-1
@free:  lda mstate,x
        beq @new
        dex
        bpl @free
        rts
@new:   stx N
        jsr random
        and #31
        cmp #19
        bcc @2
        sbc #13
@2:     asl                     ; an even column: the colors depend on it
        sta mcol,x
        ldy #METEORS-1          ; not over another one at the top
@3:     cpy N
        beq @4
        lda mstate,y
        beq @4
        lda my,y
        cmp #40
        bcs @4
        lda mcol,y
        sec
        sbc mcol,x
        clc
        adc #2
        cmp #5
        bcc @busy
@4:     dey
        bpl @3
        jsr random
        and #3
        cmp #3
        bne @5
        lda #0
@5:     sta mkind,x
        jsr random
        and #127
        sta mspeed,x
        lda LEVEL
        cmp #12
        bcc @6
        lda #12
@6:     asl
        asl
        asl
        asl
        clc
        adc mspeed,x
        sta mspeed,x
        lda #0
        adc #0
        sta mspeedh,x
        inc mspeedh,x
        lda #0
        sta mfrac,x
        lda #14
        sta my,x
        lda #1
        sta mstate,x
        jmp meteor
@busy:  lda #6
        sta SPAWN
        rts

random: lda SEED                ; 16 bit shift register, 8 steps
        ldy #8
@1:     asl
        rol SEED+1
        bcc @2
        eor #$2D
@2:     dey
        bne @1
        sta SEED
        rts

; a few milliseconds of sound for each step
sound:  lda NOISE
        beq @chirp
        dec NOISE
        ldx #24
@1:     jsr random
        and #31
        tay
@2:     dey
        bpl @2
        bit SPKR
        dex
        bne @1
        rts
@chirp: lda CHIRP
        beq @end
        dec CHIRP
        lda #16
        sec
        sbc CHIRP
        asl
        asl
        sta T0
        ldx #20
@3:     ldy T0
@4:     dey
        bne @4
        bit SPKR
        dex
        bne @3
@end:   rts

newhigh:
        ldx #2
@1:     lda SCORE,x
        cmp HIGH,x
        bcc @end
        bne @copy
        dex
        bpl @1
@end:   rts
@copy:  ldx #2
@2:     lda SCORE,x
        sta HIGH,x
        dex
        bpl @2
        rts

;---------------------------------------------------------------------------------------------------- drawing

; XOR of a sprite: SPR, COL, W bytes, from line X to line A - 1
sprite: sta YEND
@row:   lda LINELO,x
        clc
        adc COL
        sta P
        lda LINEHI,x
        sta P+1
        ldy W
        dey
@byte:  lda (SPR),y
        eor (P),y
        sta (P),y
        dey
        bpl @byte
        lda SPR
        clc
        adc W
        sta SPR
        bcc @1
        inc SPR+1
@1:     inx
        cpx YEND
        bne @row
        rts

clear:  lda #$20
        sta P+1
        lda #0
        sta P
        tay
@1:     sta (P),y
        iny
        bne @1
        inc P+1
        ldx P+1
        cpx #$40
        bne @1
        rts

; address of the lines: 000fghcd eabab000 + $2000
tables: ldx #0
@1:     txa
        and #$C0
        sta T0                  ; ab000000
        lsr
        lsr
        ora T0
        sta T0                  ; abab0000
        txa
        and #8
        beq @2
        lda #$80
@2:     sta T1
        lda T0
        lsr                     ; 0abab000
        ora T1
        sta LINELO,x
        txa
        and #7
        asl
        asl
        sta T1
        txa
        lsr
        lsr
        lsr
        lsr
        and #3
        ora T1
        ora #$20
        sta LINEHI,x
        inx
        cpx #192
        bne @1
        rts

; character A at COL (which advances), line Y0. X is kept
char:   sta FP
        stx T1
        lda #0
        sta FP+1
        lda FP
        sec
        sbc #32
        asl
        asl
        rol FP+1
        asl
        rol FP+1
        clc
        adc #<font
        sta FP
        lda FP+1
        adc #>font
        sta FP+1
        ldx Y0
        ldy #0
@1:     lda LINELO,x
        clc
        adc COL
        sta P
        lda LINEHI,x
        sta P+1
        lda (FP),y
        sty YEND
        ldy #0
        sta (P),y
        ldy YEND
        inx
        iny
        cpy #8
        bne @1
        inc COL
        ldx T1
        rts

; text at A/Y (low, high), ends with 0
print:  sta SPR
        sty SPR+1
        ldy #0
@1:     lda (SPR),y
        beq @end
        sty T0
        jsr char
        ldy T0
        iny
        bne @1
@end:   rts

; text at A/Y centered on line X, characters twice as large in two colors
big:    sta SPR
        sty SPR+1
        stx Y0
        lda #8
        sta COL
        ldy #0
@char:  lda (SPR),y
        beq @end
        sty T0
        cmp #32
        beq @space
        sec
        sbc #32
        ldx #0
        stx FP+1
        asl
        asl
        rol FP+1
        asl
        rol FP+1
        clc
        adc #<font
        sta FP
        lda FP+1
        adc #>font
        sta FP+1
        ldx Y0
        ldy #0
@row:   lda (FP),y
        sty W
        jsr widen
        jsr @put
        jsr @put
        jsr @put
        ldy W
        iny
        cpy #8
        bne @row
@space: inc COL
        inc COL
        ldy T0
        iny
        bne @char
@end:   rts
@put:   lda LINELO,x
        clc
        adc COL
        sta P
        lda LINEHI,x
        sta P+1
        ldy #0
        lda T1
        ora #$80
        sta (P),y
        iny
        lda YEND
        ora #$80
        sta (P),y
        inx
        rts

; 7 dots in A -> 14 dots in T1, YEND
widen:  sta N
        lda #0
        sta T1
        sta YEND
        ldy #0
@1:     lsr N
        bcc @2
        lda T1
        ora wide1,y
        sta T1
        lda YEND
        ora wide2,y
        sta YEND
@2:     iny
        cpy #7
        bne @1
        rts
wide1:  .byte $03,$0C,$30,$40,0,0,0
wide2:  .byte 0,0,0,$01,$06,$18,$60

stars:  ldx #60
@1:     stx N
        jsr random
        and #127
        clc
        adc #20
        tax
        lda LINELO,x
        sta P
        lda LINEHI,x
        sta P+1
        jsr random
        and #63
        cmp #40
        bcs @2
        pha
        and #3
        asl
        tax
        lda dots,x
        and #$55
        tax
        pla
        tay
        txa
        ora #1
        sta (P),y
@2:     ldx N
        dex
        bne @1
        rts

; the ground of the base
base:   ldx #GROUND
@1:     lda LINELO,x
        sta P
        lda LINEHI,x
        sta P+1
        ldy #38
@2:     lda #$2A                ; green
        sta (P),y
        iny
        lda #$55
        sta (P),y
        dey
        dey
        dey
        bpl @2
        inx
        cpx #192
        bne @1
        rts

; the ship and three meteors in the title page
drawdemo:
        jsr base
        ldx #62
        jsr ship
        ldx #2
@1:     stx N
        txa
        sta mkind,x
        lda demox,x
        sta mcol,x
        lda demoy,x
        sta my,x
        jsr meteor
        ldx N
        dex
        bpl @1
        rts
demox:  .byte 4,18,32
demoy:  .byte 44,50,40

;---------------------------------------------------------------------------------------------------- data

ttitle: .ascii "METEOR STORM"
        .byte 0
tlines: .byte 80,4,<t1,>t1
        .byte 92,3,<t2,>t2
        .byte 112,7,<t3,>t3
        .byte 124,7,<t4,>t4
        .byte 136,7,<t5,>t5
        .byte 156,4,<t6,>t6
        .byte 0
t1:     .ascii "DEFEND THE BASE FROM THE METEORS"
        .byte 0
t2:     .ascii "EVERY ONE THAT LANDS COSTS A SHIELD"
        .byte 0
t3:     .ascii "ARROWS  MOVE    SPACE  FIRE"
        .byte 0
t4:     .ascii "OR JOYSTICK AND ITS BUTTON"
        .byte 0
t5:     .ascii "PRESS A KEY     ESC  ENDS"
        .byte 0
t6:     .ascii "BY FABRIZIO DI VITTORIO - FABGL2"
        .byte 0
tover:  .ascii "GAME OVER"
        .byte 0
tstatus:
        .byte 1,<ts1,>ts1,15,<ts2,>ts2,27,<ts3,>ts3,255
ts1:    .ascii "SCORE"
        .byte 0
ts2:    .ascii "SHIELD"
        .byte 0
ts3:    .ascii "LEVEL"
        .byte 0

; two dots of a shot, white, at 2 * bit in 14 dots
dots:   .byte $03,$0C,$30,$40,0,0,0
dots2:  .byte 0,0,0,$01,$06,$18,$60

mstate: .res METEORS            ; 0 = free, 1 = falling, 2..9 = explosion
mkind:  .res METEORS
mcol:   .res METEORS
my:     .res METEORS
mfrac:  .res METEORS
mspeed: .res METEORS
mspeedh: .res METEORS
sstate: .res SHOTS
scol:   .res SHOTS
sbit:   .res SHOTS
sy:     .res SHOTS

madrlo: .byte <met0,<met1,<met2
madrhi: .byte >met0,>met1,>met2

SHIPLEN = 48
shipaddrlo: .byte <ships,<(ships+SHIPLEN),<(ships+2*SHIPLEN),<(ships+3*SHIPLEN),<(ships+4*SHIPLEN),<(ships+5*SHIPLEN),<(ships+6*SHIPLEN)
shipaddrhi: .byte >ships,>(ships+SHIPLEN),>(ships+2*SHIPLEN),>(ships+3*SHIPLEN),>(ships+4*SHIPLEN),>(ships+5*SHIPLEN),>(ships+6*SHIPLEN)

        .div7 136

ships:  .shifted 1,4,".......XX......", ".......XX......", "......XXXX.....", "......XXXX.....", ".....XX..XX....", ".X...XX..XX..X.", ".X..XXXXXXXX.X.", ".X.XXXXXXXXXXX.", ".XXXX.X..X.XXX.", ".XXXXXXXXXXXXX.", ".XX..X.XX.X.XX.", ".X.....XX....X."

met0:   .art 1,".......X.X.X.........", ".....X.X.X.X.X.......", "...X.XXX.X.X.X.X.....", "...X.XXXXX.X.X.X.....", ".X.X.X.XXX.X.X.X.X...", ".X.X.X.X.X.X.XXX.X...", ".X.X.X.X.X.X.XXXXX...", ".X.XXX.X.X.X.X.XXX.X.", ".X.XXXXX.X.X.X.X.X.X.", "...X.XXX.X.X.X.X.X.X.", "...X.X.X.X.XXX.X.X...", ".....X.X.X.XXXXX.X...", ".....X.X.X.X.X.X.....", ".........X.X.X......."
met1:   .art 0,"......X.X.X.X........", "....X.X.X.X.X.X......", "..X.X.X.XXX.X.X.X....", "..X.X.X.XXXXX.X.X.X..", "X.X.X.X.X.XXX.X.X.X..", "X.XXX.X.X.X.X.X.X.X..", "X.XXXXX.X.X.X.XXX.X..", "X.X.XXX.X.X.X.XXXXX..", "X.X.X.X.X.X.X.X.XXX..", "..X.X.X.XXX.X.X.X.X..", "..X.X.X.XXXXX.X.X....", "....X.X.X.X.X.X.X....", "....X.X.X.X.X.X......", "........X.X.X........"
met2:   .art 0,".......XXXXXX........", ".....XX......XX......", "...XX..XX......XX....", "..XX.....XX.....XX...", ".XX..............XX..", ".XX.XXX......XX..XX..", ".XX.XXX.......X..XX..", ".XX..............XX..", ".XX......XXX.....XX..", "..XX....XXXXX...XX...", "..XX.....XXX....XX...", "...XX..........XX....", ".....XX..XX..XX......", ".......XXXXXX........"
boom:   .art 1,"X.........X.........X", "..X....X.....X....X..", "....X.....X.....X....", ".X....X..XXX..X....X.", "....X...XXXXX...X....", "X......XXXXXXX......X", "...X..XXXXXXXXX..X...", ".....XXXXXXXXXXX.....", "X...X..XXXXXXX..X...X", "...X....XXXXX....X...", ".....X...XXX...X.....", "..X.....X.X.X.....X..", ".....X....X....X.....", "X.........X.........X"

font:   .font
