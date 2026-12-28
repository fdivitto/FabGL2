/*
 * CPU Simulator: kinds of instructions (Instruction::kind), used by the assembler of each CPU
 */

#pragma once


#include "assembler.h"


// Intel 8080
enum K80 : uint8_t {
  K80_NONE,        // no operands
  K80_MOV,         // r, r
  K80_MVI,         // r, data
  K80_LXI,         // rp, data16
  K80_DST,         // r in bits 3..5
  K80_SRC,         // r in bits 0..2
  K80_RP,          // B D H SP
  K80_PUSH,        // B D H PSW
  K80_BD,          // B D
  K80_IMM8,        // data
  K80_PORT,
  K80_IMM16,       // address
  K80_RST,
};

// Zilog Z80
enum KZ80 : uint8_t {
  KZ_NONE,         // code: opcode, with the prefix ED in the high byte
  KZ_LD,
  KZ_PUSH,         // PUSH, POP
  KZ_EX,
  KZ_ADD,          // ADD, ADC, SBC: 8 and 16 bit
  KZ_ALU,          // SUB AND XOR OR CP
  KZ_INCDEC,
  KZ_ROT,          // RLC..SRL: CB
  KZ_BIT,          // BIT RES SET: CB
  KZ_JP,
  KZ_JR,
  KZ_DJNZ,
  KZ_CALL,
  KZ_RET,
  KZ_RST,
  KZ_IM,
  KZ_IN,
  KZ_OUT,
};

// Intel 8086, 80286
enum K86 : uint8_t {
  K86_NONE,        // code: opcode (two bytes when > 255)
  K86_STRING,      // like NONE, operands ignored
  K86_PREFIX,      // REP, LOCK
  K86_ALU,         // code: operation 0..7
  K86_SHIFT,       // code: operation 0..7
  K86_UNARY,       // NOT NEG MUL DIV IDIV: operation in F6
  K86_IMUL,
  K86_INCDEC,      // code: 0 INC, 1 DEC
  K86_MOV,
  K86_TEST,
  K86_XCHG,
  K86_LEA,         // LEA LDS LES BOUND: reg16, mem
  K86_PUSH,
  K86_POP,
  K86_JMP,
  K86_CALL,
  K86_SHORT,       // conditional jumps, LOOP, JCXZ
  K86_RET,         // code: opcode without operand
  K86_INT,
  K86_IN,
  K86_OUT,
  K86_AAM,         // AAM AAD
  K86_ENTER,
  K86_SYS,         // 0F xx /n: code = xx << 8 | n (memory or register operand)
  K86_LAR,         // LAR LSL: reg16, r/m16
  K86_ARPL,
};

// Motorola 68000
enum K68 : uint8_t {
  K68_NONE,        // code: opcode
  K68_MOVE,
  K68_MOVEA,
  K68_MOVEQ,
  K68_MOVEM,
  K68_MOVEP,
  K68_ARITH,       // ADD SUB CMP AND OR EOR: code = opcode
  K68_ADDA,        // ADDA SUBA CMPA
  K68_IMM,         // ADDI SUBI CMPI ANDI ORI EORI
  K68_QUICK,       // ADDQ SUBQ
  K68_EXTEND,      // ADDX SUBX ABCD SBCD
  K68_CMPM,
  K68_UNARY,       // CLR NEG NEGX NOT TST
  K68_BYTE,        // NBCD TAS Scc: byte, data alterable
  K68_CONTROL,     // PEA JSR JMP
  K68_LEA,
  K68_WORD,        // CHK MULx DIVx: EA, Dn
  K68_SWAP,
  K68_EXT,
  K68_EXG,
  K68_LINK,
  K68_UNLK,
  K68_TRAP,
  K68_STOP,
  K68_BRANCH,
  K68_DBCC,
  K68_SHIFT,       // code: kind << 1 | left
  K68_BIT,         // code: 0 BTST, 1 BCHG, 2 BCLR, 3 BSET
};
