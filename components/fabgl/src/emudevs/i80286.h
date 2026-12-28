/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
  All rights reserved.


* Please contact fdivitto2013@gmail.com if you need a commercial license.


* This library and related software is available under GPL v3.

  FabGL is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  FabGL is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with FabGL.  If not, see <http://www.gnu.org/licenses/>.
 */


#pragma once

#include "fabgl.h"

#include <stdint.h>



namespace fabgl {


/**
 * @brief Intel 80286 CPU emulator
 *
 * Real address mode and protected mode: descriptor tables, privilege levels, call/task/interrupt/trap gates,
 * task switching, restartable faults with error codes, LOADALL, A20 gate. Not cycle exact.
 *
 * The physical address space is 16 MB (24 bit). RAM starts at 0 and is a single contiguous block (see setMemory()).
 * Addresses 0xA0000-0xBFFFF go through the video memory callbacks; the top 128 KB (0xFE0000-0xFFFFFF) mirror
 * 0xE0000-0xFFFFF (ROM BIOS), so the reset vector (0xFFFFF0) reaches the BIOS. 0xF0000-0xFFFFF is read-only
 * (the CPU ignores writes there) except for the code running from it (CS base 0xF0000), so the BIOS can keep its
 * variables in its own segment.
 *
 * The CPU starts at F000:FFF0 (CS base 0xFF0000) after reset(). ESC opcodes are executed by the 80287 math coprocessor
 * when it is installed (see i8087), else they are NOPs. MSW.EM or MSW.TS raise \#NM.
 *
 * The whole CPU state is kept in a single internal structure (see i80286.cpp), so all members are static.
 *
 * @ingroup emulation
 */
class i80286 {

public:

  // callbacks

  typedef void (*WritePort)(void * context, int address, uint8_t value);
  typedef uint8_t (*ReadPort)(void * context, int address);
  typedef void (*WriteVideoMemory8)(void * context, int address, uint8_t value);
  typedef void (*WriteVideoMemory16)(void * context, int address, uint16_t value);
  typedef uint8_t (*ReadVideoMemory8)(void * context, int address);
  typedef uint16_t (*ReadVideoMemory16)(void * context, int address);

  // Called on every real mode INT (software, exceptions and hardware interrupts). Returns true when handled
  // by the host (the CPU then doesn't call the interrupt vector).
  typedef bool (*Interrupt)(void * context, int num);

  // Called after each instruction by run(). Returns false to make run() return.
  typedef bool (*Tick)(void * context);

  // Called on shutdown (triple fault, or exception while delivering a double fault). The CPU stays halted until
  // reset() (a PC/AT resets the CPU).
  typedef void (*Shutdown)(void * context);


  static void setCallbacks(void * context, ReadPort readPort, WritePort writePort, WriteVideoMemory8 writeVideoMemory8, WriteVideoMemory16 writeVideoMemory16, ReadVideoMemory8 readVideoMemory8, ReadVideoMemory16 readVideoMemory16, Interrupt interrupt);

  static void setShutdownCallback(Shutdown shutdown);

  /**
   * @brief Sets the physical memory
   *
   * @param memory Memory block, mapped at physical address 0
   * @param size Size in bytes (multiple of 64 KB, at least 1 MB, at most 16 MB - 128 KB)
   */
  static void setMemory(uint8_t * memory, uint32_t size = 1048576);

  /** @brief Enables (true) or disables (false, address bit 20 forced to 0) the A20 gate */
  static void setA20(bool value);

  static bool A20();

  /**
   * @brief CPU reset: real mode, CS:IP = F000:FFF0
   *
   * Memory, A20 gate and callbacks are not changed. A pending interrupt request (see IRQ()) is kept and served
   * when the software enables interrupts.
   */
  static void reset();

  /**
   * @brief Runs instructions until the tick callback returns false
   *
   * The tick callback is called after every block of instructions (see setTickInterval()), as soon as an instruction
   * enables the interrupts (so an interrupt request held by the interrupt controller is delivered at once), and
   * while the CPU is halted.
   */
  static void run(Tick tick);

  /**
   * @brief Sets how many instructions run() executes between two calls of the tick callback
   *
   * The default is 1 (a call after every instruction). A larger interval makes the emulation faster: the tick
   * callback (peripherals, interrupt controller) costs as much as several instructions. Interrupt requests passed
   * with IRQ() are delivered as before (before the next instruction, when interrupts are enabled), only the devices
   * polled by the tick callback see the time in blocks of instructions.
   *
   * @param instructions Instructions between two tick callbacks (1 or more)
   */
  static void setTickInterval(int instructions);

  /** @brief Executes a single instruction, or enters one interrupt (slower than run()) */
  static void step();

  static void setAL(uint8_t value);
  static void setAH(uint8_t value);
  static void setBL(uint8_t value);
  static void setBH(uint8_t value);
  static void setCL(uint8_t value);
  static void setCH(uint8_t value);
  static void setDL(uint8_t value);
  static void setDH(uint8_t value);

  static uint8_t AL();
  static uint8_t AH();
  static uint8_t BL();
  static uint8_t BH();
  static uint8_t CL();
  static uint8_t CH();
  static uint8_t DL();
  static uint8_t DH();

  static void setAX(uint16_t value);
  static void setBX(uint16_t value);
  static void setCX(uint16_t value);
  static void setDX(uint16_t value);
  static void setSI(uint16_t value);
  static void setDI(uint16_t value);
  static void setBP(uint16_t value);
  static void setSP(uint16_t value);
  static void setIP(uint16_t value);

  // real mode only: base = value * 16
  static void setCS(uint16_t value);
  static void setDS(uint16_t value);
  static void setSS(uint16_t value);
  static void setES(uint16_t value);

  static uint16_t AX();
  static uint16_t BX();
  static uint16_t CX();
  static uint16_t DX();
  static uint16_t BP();
  static uint16_t SI();
  static uint16_t DI();
  static uint16_t SP();

  // selectors
  static uint16_t CS();
  static uint16_t ES();
  static uint16_t DS();
  static uint16_t SS();

  // segment bases (24 bit)
  static uint32_t CSBase();
  static uint32_t DSBase();
  static uint32_t ESBase();
  static uint32_t SSBase();

  static uint16_t IP();

  static uint16_t flags();
  static void setFlags(uint16_t value);
  static uint16_t MSW();
  static bool protectedMode();
  static int CPL();

  static bool flagIF();
  static bool flagTF();
  static bool flagCF();
  static bool flagZF();
  static bool flagOF();
  static bool flagDF();
  static bool flagSF();
  static bool flagAF();
  static bool flagPF();

  static void setFlagZF(bool value);
  static void setFlagCF(bool value);

  static bool halted();

  /** @brief Requests a maskable interrupt. Returns false (request not taken, it stays in the interrupt controller) if interrupts are disabled or another one is still pending. */
  static bool IRQ(uint8_t interrupt_num);

};


} // namespace fabgl
