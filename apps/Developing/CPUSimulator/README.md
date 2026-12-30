# CPU Simulator

Learn **assembly language** by watching the CPU at work. Write a program in the editor: every line is assembled while
you type. Then execute it one instruction at a time, forwards and backwards, or let it run at the speed you want: the
registers, the flags, the stack and the memory are always on the screen, and what every instruction changes is
highlighted. The look is the one of a monochrome terminal of the '80s, with menus, mouse and a modern editor.

| CPU | Notes |
|---|---|
| MOS 6502, 65C02 | The CPUs of the Apple II, Commodore and Atari computers |
| Intel 8080 | Altair 8800, CP/M (Intel mnemonics: `MOV`, `MVI`, `LXI`...) |
| Zilog Z80 | ZX Spectrum, MSX, CP/M |
| Intel 8086, 80286 | IBM PC and AT (real mode) |
| Motorola 68000 | Macintosh, Amiga, Atari ST |

The CPUs are the ones of the library (`emudevs`), used by the emulator apps.

**Manual (PDF):** the [CPU Simulator Manual](../../../docs/cpusimulator/CPUSimulator_Manual.pdf) describes the simulator, teaches
assembly from the first instruction to a small game, and has the reference of the instructions of every CPU. Italian
translation: [Manuale CPU Simulator](../../../docs/cpusimulator/CPUSimulator_Manuale.pdf).

## Screenshots

| | |
|:---:|:---:|
| ![A Z80 program stopped inside a subroutine, with a breakpoint](screenshots/cpusimulator_1.webp)<br>A Z80 program stopped inside a subroutine, with a breakpoint | ![A program that fills the display](screenshots/cpusimulator_2.webp)<br>A program that fills the display |
| ![68000, amber screen](screenshots/cpusimulator_3.webp)<br>68000, amber screen | ![6502, blue screen](screenshots/cpusimulator_4.webp)<br>6502, blue screen |
| ![The examples of the 8086](screenshots/cpusimulator_5.webp)<br>The examples of the 8086 | ![Help: the instructions of the Z80](screenshots/cpusimulator_6.webp)<br>Help: the instructions of the Z80 |

## First steps

1. Choose the CPU in the menu `CPU` (or with the button at the top left).
2. Press `F4` and open the first example, *First steps*.
3. Press `F7`: one instruction is executed. Look at what lights up in the registers, in the flags and in the memory.
   Under the editor, `NEXT` explains the instruction that will be executed and `DID` tells what the last one changed.
4. `SHIFT+F7` goes back one instruction, `F5` runs the program, `F2` starts again.
5. Change the program: the machine code on the left of the line changes with it.

There are 9 examples for each CPU (10 for the 65C02 and the 80286): registers and flags, loops, text, subroutines and stack, block copy, graphics,
multiplication (memory segments on the 8086), interrupts and keyboard. They are the same programs for all the CPUs, to compare
them. A changed example can be saved with another name on the SD card.

## The screen

- **Editor**: on the left of the text there are the breakpoints (red dot), the arrow of the next instruction, the
  address and the machine code. A line with a mistake shows `ERROR`: its explanation is under the editor.
- **Registers, flags and stack**: what the last instruction changed is highlighted. A double click on a register changes
  its value, a click on a flag or on a bit of the selected register inverts it. Next to the return addresses of
  the stack there is the line of the program they go back to.
- **Memory, Console, Labels, Trace** (`F11`): the memory in hexadecimal and text (a click on a byte, then type the new
  value; `GO TO` shows an address or a label; with `FOLLOW` it goes where the program writes), the text written by the program, the labels with
  their values, the last instructions executed.
- **Display and devices**: see "The computer" below, with the number of instructions and clock cycles executed.

## Keys

| Key | Action |
|---|---|
| `F1` | Help: how to use the simulator, the computer, the assembler, the instructions of the CPU. On an instruction: its description |
| `F2` | Reset: loads the program again and starts from the beginning |
| `F4` | Examples |
| `F5` | Run, pause |
| `F6` | Run to the line of the cursor |
| `F7`, `SHIFT+F7` | Step, step back (up to 1000 instructions) |
| `F8`, `SHIFT+F8` | Step over a subroutine, step out of it |
| `F9` | Breakpoint (or a click on the left of the line) |
| `F10`, `ALT` + letter | Menu |
| `F11`, `F12` | Next panel (Memory, Console, Labels, Trace), next window |
| `CTRL` + `+` / `-` | Speed: from 1 instruction per second to REAL (the clock of a computer with that CPU) and MAX |
| `CTRL+N`, `CTRL+O`, `CTRL+S` | New, open, save (`.asm` files on the SD card) |
| `CTRL+F`, `F3` | Find, find next |
| `CTRL+Z`, `CTRL+Y`, `CTRL+X/C/V/A` | Undo, redo, cut, copy, paste, select all |

The menu `View` has the color of the screen (green, amber, cyan, blue, paper), a larger text for the editor, the line
numbers and the keyboard layout. The settings and the last file are remembered.

## The computer

The same simple computer is around every CPU. Its names can be used in the programs:

| Name | Address | Description |
|---|---|---|
| `SCREEN` | E000h | Display of 32 x 32 pixels, one byte per pixel (16 colors) |
| `CONOUT` | F000h | Write: a character on the console |
| `KEY` | F001h | Read: last key pressed, 0 = none. Write 0 to get the next one |
| `RND` | F002h | Read: random number |
| `LEDS` | F003h | 8 leds |
| `TICKS` | F004h | Read: increases 50 times per second |
| `TIMER` | F005h | Write *n*: an interrupt every *n*/50 seconds, 0 = off |

The devices are also at the I/O ports 0 to 5 of the 8080, Z80, 8086 and 80286. The program ends with the return
instruction of the CPU (`RET`, `RTS`). The keys go to the program when the display is selected (`F5` does it).

## The assembler

Each CPU has the syntax of its manufacturer. Labels start in the first column or end with a colon, `.name` is a
local label. Numbers: `100`, `1Fh`, `$1F`, `0x1F`, `%1010`, `1010b`, `'A'`. Directives: `CPU`, `ORG`, `EQU`, `DB`, `DW`, `DD`, `DS`,
`ASCIIZ`, `ALIGN`, `EVEN`, `END` and their common synonyms (`BYTE`, `WORD`, `DEFB`, `DC.B`...). There are no macros and no include files.

## Limits

- On the board MAX is roughly 200,000 to 500,000 instructions per second, depending on the CPU: the 8 bit CPUs
  get to about their real speed, the 8086, the 80286 and the 68000 don't. Time (`TICKS`, `TIMER`) is
  counted in clock cycles of the CPU, so at MAX and at the slow speeds it doesn't follow the clock on the wall.
- The clock cycles of the 8086 and of the 80286 are an average, not the ones of each instruction.
- The coprocessors (8087, 80287) and the protected mode of the 80286 are not available, nor `WAI` and `STP` of the 65C02.

## What it demonstrates

- The CPU cores of the library: `fabgl::MOS65C02`, `fabgl::i8080`, `fabgl::Z80`, `fabgl::i8086`, `fabgl::i80286`, `fabgl::MC68000`,
  with memory and I/O callbacks, reading and changing their registers
- `fabgl::uiCodeEditor` with a margin painted by the application (`onPaintMargin`, `onMarginClick`) and tags on the lines
- Custom controls derived from `uiControl` that repaint only what changes, `uiMenuBar`, `uiDarkTheme` with a custom palette
- A task on the other core that executes the simulated CPU while the user interface shows its state

## Hardware

- ESP32 with **PSRAM** (TTGO VGA32 v1.4, Olimex ESP32-SBC-FabGL...): the memory of the simulated computer and the frame buffer are there
- VGA output, 640x480 with 16 colors (default pins)
- PS/2 keyboard on port 0, PS/2 mouse on port 1 (optional: without it the registers and the flags can't be changed by hand)
- SD card (FAT, optional) to save the programs. Default connections (TTGO VGA32 slot): MISO = GPIO16 (2 on PICO-D4 boards),
  MOSI = GPIO17 (12 on PICO-D4), CLK = GPIO14, CS = GPIO13

### ESP32-S3

On ESP32-S3 (tested on the Freenove ESP32-S3 Display FNK0104S, 480x320; same build for the FNK0115Q, 800x480) the app
uses the whole TFT display (frame buffer in PSRAM) and a Bluetooth LE keyboard and mouse. Select the target in the build
command (see [ESP32 or ESP32-S3](../../../README.md#esp32-or-esp32-s3)); `sdkconfig.defaults.esp32s3` is then applied
automatically:

```bash
idf.py set-target esp32s3 build flash
```

The 480x320 screen has a smaller layout: the registers and the display share the right side, as two pages. A click on their
names, `F12` or `Display` in the menu `View` changes page; the display comes up by itself when a running program draws, the
registers come back at the next step.

## Build

The app ships a `partitions.csv` (one 4 MB flash application partition).
See [Building the apps](../../../README.md#building-the-apps) in the main README.

The examples are the files of the `examples` folder: `tools/make_examples.py` puts them in `main/examples.h`.

To try it without building it, install it from the browser (Chrome or Edge) with the
[FabGL2 Web Flasher](https://www.fabglib.org/flasher/#CPUSimulator).
