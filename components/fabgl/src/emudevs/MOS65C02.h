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


/**
 * @file
 *
 * @brief This file contains the fabgl::MOS65C02 definition.
 */


#include <stdint.h>
#include <string.h>


namespace fabgl {


/**
 * @brief Cycle exact MOS 6502 / 65C02 CPU emulator
 *
 * Every clock cycle of a 6502 is a bus access: this core makes all of them, in the right order, including the dummy
 * reads and the double writes of the read-modify-write instructions. Hardware whose behaviour depends on the exact
 * cycle of an access (soft switches, disk controllers, speakers) reads cycles() inside the I/O callbacks.
 * fabgl::MOS6502 is simpler (instruction granularity).
 *
 * The memory is described by 256 pages of 256 bytes: a page is read and written directly through a pointer
 * (setReadPage(), setWritePage()), or through the I/O callbacks when its pointer is nullptr.
 *
 * Models: NMOS 6502 (with the undocumented instructions and the JMP ($xxFF) bug) and CMOS 65C02 (without the bit
 * instructions of the Rockwell and WDC versions, like the CPU of the enhanced Apple IIe).
 *
 * @ingroup emulation
 */
class MOS65C02 {

public:

  /** @brief CPU model */
  enum class Model : uint8_t {
    NMOS,   /**< MOS 6502 */
    CMOS,   /**< 65C02 */
  };

  typedef uint8_t (*ReadCallback)(void * context, uint16_t addr);
  typedef void    (*WriteCallback)(void * context, uint16_t addr, uint8_t value);

  MOS65C02();

  /** @brief Sets the CPU model */
  void setModel(Model value)                               { m_model = value; }

  /** @brief Gets the CPU model */
  Model model() const                                      { return m_model; }

  /**
   * @brief Sets the callbacks of the pages without memory
   *
   * @param context First parameter of the callbacks
   * @param read Reads a byte
   * @param write Writes a byte
   */
  void setCallbacks(void * context, ReadCallback read, WriteCallback write) {
    m_context = context;
    m_ioRead  = read;
    m_ioWrite = write;
  }

  /**
   * @brief Sets the memory read by a page
   *
   * @param page Page number (high byte of the address)
   * @param data 256 bytes, nullptr = the read callback is called
   */
  void setReadPage(int page, uint8_t const * data)         { m_rd[page] = data; }

  /**
   * @brief Sets the memory written by a page
   *
   * @param page Page number (high byte of the address)
   * @param data 256 bytes, nullptr = the write callback is called
   */
  void setWritePage(int page, uint8_t * data)              { m_wr[page] = data; }

  /** @brief Reset sequence (7 cycles): registers are kept, like the real CPU */
  void reset();

  /** @brief Level of the IRQ line, true = active */
  void setIRQ(bool value)                                  { m_irq = value; }

  /** @brief Requests a non maskable interrupt */
  void NMI()                                               { m_nmi = true; }

  /**
   * @brief Runs instructions until the cycle counter reaches a value
   *
   * @param until Value of cycles() to reach (the last instruction may pass it)
   */
  void run(uint32_t until) {
    while ((int32_t) (until - m_cycles) > 0)
      step();
  }

  /** @brief Runs an instruction or an interrupt sequence */
  void step();

  /**
   * @brief Cycle counter. It wraps around: use differences
   *
   * Inside a callback the current access is already counted.
   */
  uint32_t cycles() const                                  { return m_cycles; }

  /** @brief True when an undocumented NMOS instruction has stopped the CPU (only a reset restarts it) */
  bool jammed() const                                      { return m_jammed; }

  uint16_t PC() const                                      { return m_PC; }
  uint8_t A() const                                        { return m_A; }
  uint8_t X() const                                        { return m_X; }
  uint8_t Y() const                                        { return m_Y; }
  uint8_t S() const                                        { return m_S; }
  uint8_t P() const                                        { return 0x20 | (m_n & 0x80) | (m_v << 6) | (m_d << 3) | (m_i << 2) | (m_z ? 0 : 2) | m_c; }

  void setPC(uint16_t value)                               { m_PC = value; }
  void setA(uint8_t value)                                 { m_A = value; }
  void setX(uint8_t value)                                 { m_X = value; }
  void setY(uint8_t value)                                 { m_Y = value; }
  void setS(uint8_t value)                                 { m_S = value; }
  void setP(uint8_t value) {
    m_n = value;
    m_v = (value >> 6) & 1;
    m_d = (value >> 3) & 1;
    m_i = (value >> 2) & 1;
    m_z = ~value & 2;
    m_c = value & 1;
  }


private:

  uint8_t rd(uint16_t addr);
  void wr(uint16_t addr, uint8_t value);

  uint8_t fetch()                                          { return rd(m_PC++); }
  void push(uint8_t value)                                 { wr(0x100 | m_S--, value); }
  uint8_t pop()                                            { return rd(0x100 | ++m_S); }
  void setNZ(uint8_t value)                                { m_n = m_z = value; }

  uint16_t adrZPX(uint8_t index);
  uint16_t adrAbs();
  uint16_t adrAbsX(uint8_t index, bool always);
  uint16_t adrIndX();
  uint16_t adrIndY(bool always);
  uint16_t adrZPInd();

  void interrupt(uint16_t vector, uint8_t status);
  void branch(bool taken);
  void adc(uint8_t value);
  void sbc(uint8_t value);
  void compare(uint8_t reg, uint8_t value);
  void alu(int op, uint8_t value);
  uint8_t shift(int op, uint8_t value);
  void rmw(int op, uint16_t addr);
  void rmwIllegal(int op, uint16_t addr);
  void unstableStore(uint16_t base, uint8_t index, uint8_t value);
  bool stepCMOS(uint8_t opcode);
  void stepIllegal(uint8_t opcode);

  uint8_t const * m_rd[256];
  uint8_t *       m_wr[256];
  void *          m_context;
  ReadCallback    m_ioRead;
  WriteCallback   m_ioWrite;

  uint32_t        m_cycles;
  uint16_t        m_PC;
  uint8_t         m_A;
  uint8_t         m_X;
  uint8_t         m_Y;
  uint8_t         m_S;

  // flags: N = bit 7 of m_n, Z = (m_z == 0), the others are 0 or 1
  uint8_t         m_n;
  uint8_t         m_z;
  uint8_t         m_c;
  uint8_t         m_v;
  uint8_t         m_d;
  uint8_t         m_i;

  Model           m_model;
  bool            m_irq;
  bool            m_nmi;
  bool            m_jammed;
};


}  // namespace fabgl
