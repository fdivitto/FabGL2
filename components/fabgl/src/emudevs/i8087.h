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

#include <stdint.h>



namespace fabgl {


/**
 * @brief Intel 8087 and 80287 math coprocessor emulator
 *
 * Used by fabgl::i8086 and fabgl::i80286: after setModel() they send the ESC instructions (0xD8..0xDF) here. Without
 * a model (the default) the computer has no coprocessor.
 *
 * The 80 bit arithmetic is made with integers only (no FPU of the host is used, so the code can run in any task):
 * add, subtract, multiply, divide, square root, remainder and conversions are exact, with the four rounding modes, the
 * three precisions and the six exceptions (masked and unmasked response). The transcendental functions are calculated
 * with 128 bit numbers, then rounded.
 *
 * As the real chips, and not as the 80387: infinity is projective after a reset (+inf = -inf), there is only one kind
 * of NaN (every operation with a NaN is an invalid operation), there are no FSIN, FCOS, FPREM1 and FUCOM (the opcodes added
 * by the 80387 do nothing). Arguments outside the range allowed by the 8087 for F2XM1, FPTAN and FPATAN give the
 * results of an 80387.
 *
 * Differences between the two models: FENI, FDISI and the interrupt enable mask exist only on 8087; FSETPM and FSTSW AX only on
 * 80287.
 *
 * The whole state is kept in a single internal structure, so all members are static.
 *
 * @ingroup emulation
 */
class i8087 {

public:

  /** @brief Coprocessor of the emulated computer */
  enum class Model : uint8_t {
    None,       /**< No coprocessor */
    i8087,      /**< 8087 (with a 8086 CPU) */
    i80287,     /**< 80287 (with a 80286 CPU) */
  };

  /** @brief Called when the interrupt output (INT of 8087, ERROR of 80287) becomes active: an unmasked exception */
  typedef void (*InterruptCallback)(void * context);

  /** @brief Selects the coprocessor and resets it */
  static void setModel(Model model);

  static Model model();

  static bool installed();

  static void setInterruptCallback(void * context, InterruptCallback callback);

  /** @brief Hardware reset: like FINIT, and the 80287 goes back to real address mode */
  static void reset();

  /**
   * @brief Memory operand of an instruction
   *
   * @param opcode First byte (0xD8..0xDF)
   * @param modrm Second byte (less than 0xC0)
   *
   * @return Size in bytes: positive = read, negative = written, 0 = the operand is not used
   */
  static int memOperand(uint8_t opcode, uint8_t modrm);

  /**
   * @brief Executes an instruction
   *
   * @param opcode First byte (0xD8..0xDF)
   * @param modrm Second byte
   * @param data Memory operand (see memOperand()): input or output. Unused with register instructions
   *
   * @return False when the memory operand must not be written (unmasked exception)
   */
  static bool execute(uint8_t opcode, uint8_t modrm, uint8_t * data);

  /**
   * @brief Sets the address of the instruction executed next, reported by FSTENV and FSAVE
   *
   * To be called before execute(). Segments are selectors or real mode segments.
   */
  static void setPointers(uint16_t codeSeg, uint16_t codeOffset, uint16_t dataSeg, uint16_t dataOffset);

  static uint16_t controlWord();

  static uint16_t statusWord();

  /** @brief State of the interrupt output */
  static bool interruptRequest();

};


} // namespace fabgl
