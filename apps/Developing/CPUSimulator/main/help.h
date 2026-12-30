// Text of the help. A topic starts with "== Title". Lines that start with a space are code (syntax coloring)

#pragma once


static char const HelpGeneral[] = R"HELP(== Using the simulator
Write a program in the editor: every line is assembled while you type. The columns on
the left of the text are the address and the machine code; a red mark is an error, its
explanation is under the editor.

F7 executes one instruction. What it changes is highlighted in the registers, in the
flags, in the memory and in the stack, and written under the editor (DID). NEXT explains
the instruction that will be executed.
SHIFT+F7 goes back one instruction (up to 1000), F8 executes a whole subroutine.
F5 runs the program at the selected speed: click the bars in the toolbar, or use
CTRL + and CTRL -. Up to 100 instructions per second you can see each one.
REAL is the speed of a computer with that CPU (the 16 bit ones are slower than that on
the board), MAX is as fast as possible.

F9, or a click on the left of a line, sets a breakpoint: the program stops there.
The program can be changed while it is paused: it goes on with the new code.

Everything can be changed with the mouse too:
- double click on a register: new value
- click on a flag, or on a bit of the selected register: 0 <-> 1
- click on a byte of the memory: type the new value in hexadecimal
== Keys
F1          Help. On an instruction: its description
F2          Reset: loads the program again, the CPU starts from the beginning
F3          Finds the next one          CTRL+F  Find
F4          Examples
F5          Run, pause
F6          Runs up to the line of the cursor
F7          Step: one instruction       SHIFT+F7  Step back
F8          Step over a subroutine      SHIFT+F8  Step out: up to the end of it
F9          Breakpoint on this line
F10, ALT+letter   Menu
F11         Next panel: MEMORY, CONSOLE, LABELS, TRACE
F12         Next window: editor, memory, display
            (small screens: REGISTERS or DISPLAY on the right)
CTRL +/-    Speed

CTRL+N  New       CTRL+O  Open      CTRL+S  Save
CTRL+Z  Undo      CTRL+Y  Redo      CTRL+A  Select all
CTRL+X  Cut       CTRL+C  Copy      CTRL+V  Paste
== The computer
The same simple computer is around every CPU. The names can be used in the programs:

SCREEN  E000h  Display of 32 x 32 pixels. A byte for each pixel, row after row: 0..15
CONOUT  F000h  Write: a character on the console (10 = new line)
KEY     F001h  Read: last key pressed, 0 = none. Write 0: ready for another key
RND     F002h  Read: random number
LEDS    F003h  Write: the 8 leds. It can be read too
TICKS   F004h  Read: increases 50 times per second
TIMER   F005h  Write: an interrupt every n/50 s, 0 = off

The CPUs with I/O instructions find the devices also at the ports 0 to 5:
 OUT (CONOUT),A   ; Z80
 out CONOUT,al    ; 8086

Cursor keys: 128 up, 129 down, 130 left, 131 right. To send the keys to the program the
display must be selected: Run does it, or click on it.

The program starts at its first instruction, or at the operand of END. The stack is below
E000h (page 1 with the 6502) and contains a return address: RET, or RTS, ends the program.

Colors: 0 black, 1 blue, 2 green, 3 cyan, 4 red, 5 magenta, 6 brown, 7 gray, 8 dark gray,
9..14 the same but lighter, 15 white.
== Writing a program
 label:  MOV A,B      ; comment

A label starts in the first column, or ends with a colon. .name is a local label: it
belongs to the label before it. Upper and lower case are the same.

Numbers:     100   1Fh   $1F   0x1F   %1010   1010b   'A'
Expressions: + - * / % & | ^ << >> ( )   $ or * = address of this line
             <x or LOW x = low byte, >x or HIGH x = high byte

 CPU Z80              ; CPU of the program
 ORG 100h             ; address of what follows
size EQU 32           ; a name for a number
text DB "Hello",13,0  ; bytes (also BYTE, DEFB, DC.B)
 DW 1234h, text       ; 16 bit words (also WORD, DEFW, DC.W)
 DD 12345678h         ; 32 bit (also LONG, DC.L)
buffer DS 16          ; 16 bytes, zero (also DEFS, DS.B, DS.W, DS.L)
 ASCIIZ "Hello"       ; text with a zero at the end
 EVEN                 ; next even address
 ALIGN 16             ; next multiple of 16
 END start            ; end, and first instruction to execute
)HELP";


static char const Help6502[] = R"HELP(Registers: A accumulator, X and Y indexes, S stack pointer (page 1), PC, P flags.
Everything is 8 bit: 16 bit values are handled one byte at a time, the low one first.

 LDA #10        ; immediate: the number 10
 LDA $10        ; zero page: address 0..255, shorter and faster
 LDA $1234      ; absolute
 LDA $1234,X    ; indexed: address + X (or Y)
 LDA ($10,X)    ; the address is in the zero page at $10 + X
 LDA ($10),Y    ; the address is in the zero page at $10, then + Y
 LSR            ; on A
 BNE loop       ; relative: from -128 to +127 bytes

The carry is 1 when a subtraction needs no borrow: SEC before SBC, CLC before ADC.
Interrupt (TIMER): vector at $FFFE. CLI enables it, RTI ends the routine.
BRK without a vector ends the program.
)HELP";

static char const Help65C02[] = R"HELP(
Only 65C02:
 LDA ($10)      ; zero page indirect, without index
 STZ $1234      ; stores zero
 BRA loop       ; always
 PHX            ; PHX PHY PLX PLY
 INC            ; INC and DEC on A
)HELP";

static char const Help8080[] = R"HELP(Registers: A accumulator, B C D E H L, in pairs BC DE HL; SP, PC, F flags.
M is the byte of memory at the address in HL. In the instructions the pairs are called
B, D, H, and PSW is A with the flags.

 MVI A,10       ; immediate, 8 bit
 LXI H,1234h    ; immediate, 16 bit: HL
 MOV A,B        ; destination, source
 MOV A,M        ; byte at the address in HL
 LDA 1234h      ; byte at an address
 LDAX D         ; byte at the address in DE
 PUSH PSW
 OUT CONOUT     ; port

Interrupt (TIMER): RST 7, address 38h. EI enables it.
)HELP";

static char const HelpZ80[] = R"HELP(Registers: A accumulator, B C D E H L, in pairs BC DE HL; IX and IY indexes; SP, PC,
F flags. A second set, AF' BC' DE' HL', is exchanged with EX AF,AF' and EXX.

 LD A,10        ; immediate
 LD A,B         ; destination, source
 LD A,(HL)      ; byte at the address in HL
 LD A,(1234h)   ; byte at an address
 LD (HL),A      ; writes in memory
 LD A,(IX+5)    ; address in IX + 5
 LD HL,(1234h)  ; 16 bit
 DJNZ loop      ; B = B - 1, jumps if B is not 0
 LDIR           ; copies BC bytes from HL to DE
 OUT (CONOUT),A ; port

Interrupt (TIMER): IM 1 = address 38h. EI enables it, RETI ends the routine.
)HELP";

static char const Help8086[] = R"HELP(Registers: AX BX CX DX (their halves are AH AL...), SI DI indexes, BP SP on the stack;
CS DS ES SS segments; IP, FLAGS. Address in memory = segment x 16 + offset: 1 MB.
All the segments are 0 at the start.

 mov ax,10        ; immediate
 mov ax,bx        ; destination, source
 mov al,[1234h]   ; memory: always between brackets
 mov al,[bx+si+4] ; one of BX, BP and one of SI, DI, with a displacement
 mov al,es:[di]   ; in another segment
 mov byte [bx],1  ; size, when it can't be deduced
 mov bx,text      ; address of a label
 rep movsb        ; copies CX bytes from DS:SI to ES:DI
 loop again       ; CX = CX - 1, jumps if it is not 0
 out CONOUT,al    ; port

Interrupt (TIMER): vector 8, address and segment at 20h. STI enables it, IRET ends it.
The clock cycles are an average, not the ones of each instruction.
)HELP";

static char const Help80286[] = R"HELP(
Only 80286 (real mode here):
 push 10          ; immediate
 pusha            ; all the registers, popa
 shl ax,4         ; more than 1 without CL
 imul ax,bx,10
 enter 4,0        ; stack frame, leave
)HELP";

static char const Help68000[] = R"HELP(Registers: D0..D7 data, A0..A7 addresses (A7 is the stack), PC, SR flags. All 32 bit.
The size is part of the name: .B 8, .W 16 (default), .L 32 bit. The source comes first.
Words and long words must be at even addresses, the high byte is the first one.

 MOVE.L #10,D0      ; immediate
 MOVE.W D0,D1       ; source, destination
 MOVE.B (A0),D0     ; byte at the address in A0
 MOVE.B (A0)+,D0    ; then A0 = A0 + 1
 MOVE.B -(A0),D0    ; A0 = A0 - 1 before
 MOVE.W 4(A0),D0    ; A0 + 4
 MOVE.B 4(A0,D1.W),D0
 MOVE.B SCREEN,D0   ; address
 LEA text,A0        ; address of a label
 MOVEM.L D0-D3/A0,-(A7)
 DBRA D0,loop       ; D0 = D0 - 1, jumps until it is -1

Interrupt (TIMER): level 1, vector at $64. ANDI #$F8FF,SR enables it, RTE ends it.
)HELP";
