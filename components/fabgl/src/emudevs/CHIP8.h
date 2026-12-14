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
 * @brief This file contains fabgl::CHIP8 (CHIP-8, SUPER-CHIP and XO-CHIP interpreter) and fabgl::CHIP8Sound.
 */


#include <stdint.h>

#include "devdrivers/soundgen.h"



namespace fabgl {


/** \ingroup Enumerations
 * @brief CHIP-8 variant
 */
enum class CHIP8Platform : uint8_t {
  CHIP8,      /**< Original CHIP-8 (COSMAC VIP): 64x32, 4 KB of memory */
  SCHIP,      /**< SUPER-CHIP 1.1: 128x64 high resolution, scrolling, big font, 4 KB of memory */
  XOCHIP,     /**< XO-CHIP (Octo): SUPER-CHIP plus 64 KB of memory, two bit planes (4 colors), audio patterns */
};


/**
 * @brief Behaviors that differ between the CHIP-8 interpreters ("quirks")
 *
 * The names follow Octo, the reference of the modern CHIP-8 programs. platformDefaults() gives the behavior of each
 * platform, programs written with Octo usually need all of them off.
 */
struct CHIP8Quirks {
  bool logic;       /**< 8XY1, 8XY2, 8XY3 set VF to 0 (COSMAC VIP) */
  bool shift;       /**< 8XY6, 8XYE shift VX and ignore VY (SUPER-CHIP) */
  bool loadStore;   /**< FX55, FX65 leave I unchanged (SUPER-CHIP), otherwise I is incremented by X + 1 */
  bool jump;        /**< BXNN jumps to XNN + VX (SUPER-CHIP), otherwise BNNN jumps to NNN + V0 */
  bool clip;        /**< Sprites are clipped at the edges of the screen, otherwise they wrap around */
  bool vblank;      /**< DXYN waits for the next frame (COSMAC VIP): at most one sprite per frame */

  /**
   * @brief Behavior of the original interpreter of a platform
   *
   * @param platform The platform
   *
   * @return CHIP8: logic, clip, vblank. SCHIP: shift, loadStore, jump, clip. XOCHIP: none
   */
  static CHIP8Quirks platformDefaults(CHIP8Platform platform);

  /**
   * @brief Parses quirks from letters: "v" logic (VF reset), "s" shift, "l" loadStore, "j" jump, "c" clip, "w" vblank
   *
   * @param letters The letters of the quirks that are on, other characters are ignored
   *
   * @return The quirks
   */
  static CHIP8Quirks fromLetters(char const * letters);
};


/** \ingroup Enumerations
 * @brief State of the CHIP-8 interpreter
 */
enum class CHIP8State : uint8_t {
  Running,    /**< Executing the program */
  Exited,     /**< The program executed 00FD (SUPER-CHIP exit) */
  Error,      /**< Invalid instruction or stack overflow (see CHIP8::errorAddress(), CHIP8::errorOpcode()) */
  OutOfMemory,/**< A page of the XO-CHIP memory could not be allocated */
};


/**
 * @brief CHIP-8, SUPER-CHIP and XO-CHIP interpreter
 *
 * CHIP-8 is the virtual machine created by Joseph Weisbecker in 1977 for the COSMAC VIP: 35 instructions, 16 8-bit
 * registers, a 64x32 monochrome screen drawn with XOR sprites, a 16 key hexadecimal keypad, a delay timer and a sound
 * timer at 60 Hz. SUPER-CHIP added the 128x64 high resolution, scrolling and a big font; XO-CHIP (Octo) two bit planes
 * (4 colors), 64 KB of memory and programmable audio.
 *
 * The screen is always 128x64 bytes, one byte per pixel (bit 0 = plane 1, bit 1 = plane 2): in low resolution each
 * pixel is a 2x2 block. Pure software: it runs on every target. The application calls runFrame() 60 times per second,
 * shows screen() (for example with GraphicsAdapter::Emulation::CHIP8) and plays the sound with fabgl::CHIP8Sound.
 *
 * @ingroup emulation
 *
 * Example:
 *
 *     fabgl::CHIP8 chip8;
 *     chip8.begin();
 *     chip8.setPlatform(fabgl::CHIP8Platform::SCHIP);
 *     chip8.setQuirks(fabgl::CHIP8Quirks::platformDefaults(fabgl::CHIP8Platform::SCHIP));
 *     chip8.setInstructionsPerFrame(30);
 *     chip8.load(rom, romSize);
 *     while (true) {
 *       chip8.setKey(5, isUpPressed());
 *       chip8.runFrame();
 *       // wait 1/60 s
 *     }
 */
class CHIP8 {

public:

  /** @brief Width of screen() */
  static constexpr int ScreenWidth    = 128;
  /** @brief Height of screen() */
  static constexpr int ScreenHeight   = 64;
  /** @brief Address where the program is loaded */
  static constexpr int ProgramAddress = 0x200;
  /** @brief Memory size of XO-CHIP (the other platforms have 4 KB) */
  static constexpr int MemorySize     = 65536;

  CHIP8();
  ~CHIP8();

  // unwanted methods
  CHIP8(CHIP8 const&)            = delete;
  void operator=(CHIP8 const&)   = delete;

  /**
   * @brief Allocates the memory and the screen (8 KB)
   *
   * The memory size follows the platform: 4 KB, 64 KB for XO-CHIP (reallocated by load() and reset() when the
   * platform changes), in pages of 4 KB allocated when first written (XO-CHIP programs rarely use all of it: a page
   * never written reads as zero). The screen is always in internal RAM (it is read by the video interrupt). The
   * memory is in internal RAM when possible, otherwise in PSRAM.
   *
   * @return False if out of memory
   */
  bool begin();

  /** @brief Frees the memory */
  void end();

  /**
   * @brief Sets the platform (memory size and initial state). Call reset() or load() after it
   *
   * @param value The platform
   */
  void setPlatform(CHIP8Platform value)                    { m_platform = value; }

  /** @brief The platform */
  CHIP8Platform platform() const                           { return m_platform; }

  /**
   * @brief Sets the behaviors that differ between interpreters
   *
   * @param value The quirks
   */
  void setQuirks(CHIP8Quirks const & value)                { m_quirks = value; }

  /** @brief The quirks */
  CHIP8Quirks const & quirks() const                       { return m_quirks; }

  /**
   * @brief Sets the speed: instructions executed by each runFrame() (Octo "tickrate")
   *
   * Typical values: 7-15 for CHIP-8 games, 30 for SUPER-CHIP games, 100-1000 for XO-CHIP programs.
   *
   * @param value Instructions per frame (1..100000)
   */
  void setInstructionsPerFrame(int value);

  /** @brief Instructions executed by each runFrame() */
  int instructionsPerFrame() const                         { return m_ipf; }

  /**
   * @brief Loads a program at 0x200 and resets the machine
   *
   * The program is copied, but its pointer is kept: reset() copies it again (it must stay valid).
   *
   * @param program The program
   * @param size Size in bytes
   *
   * @return False if it doesn't fit in the memory of the platform
   */
  bool load(void const * program, int size);

  /** @brief Restarts the program: registers, timers, screen and memory (the program is copied again) */
  void reset();

  /**
   * @brief Executes the instructions of one frame (1/60 s) and decrements the timers
   *
   * The frame ends earlier on DXYN with the vblank quirk and while waiting for a key (FX0A).
   */
  void runFrame();

  /**
   * @brief Sets the state of a key of the hexadecimal keypad
   *
   * Layout of the COSMAC VIP keypad:
   *
   *     1 2 3 C
   *     4 5 6 D
   *     7 8 9 E
   *     A 0 B F
   *
   * @param key Key 0..15
   * @param down True when pressed
   */
  void setKey(int key, bool down);

  /** @brief Releases every key */
  void releaseAllKeys();

  /** @brief The screen: 128x64 bytes, bit 0 = plane 1, bit 1 = plane 2 (low resolution: 2x2 blocks) */
  uint8_t const * screen() const                           { return m_screen; }

  /** @brief True in high resolution (00FF) */
  bool isHighRes() const                                   { return m_hires; }

  /** @brief True while the sound timer is running (the buzzer sounds) */
  bool isSoundOn() const                                   { return m_ST > 0; }

  /** @brief The 16 bytes (128 one bit samples) of the XO-CHIP audio pattern (F002) */
  uint8_t const * audioPattern() const                     { return m_pattern; }

  /** @brief The XO-CHIP audio pitch (FX3A): the pattern plays at 4000 * 2 ^ ((pitch - 64) / 48) samples per second */
  int audioPitch() const                                   { return m_pitch; }

  /** @brief State of the interpreter */
  CHIP8State state() const                                 { return m_state; }

  /** @brief Address of the instruction that caused CHIP8State::Error */
  int errorAddress() const                                 { return m_errorPC; }

  /** @brief Opcode that caused CHIP8State::Error */
  int errorOpcode() const                                  { return m_errorOpcode; }

  /** @brief Number of frames run since the last reset */
  uint32_t frameCount() const                              { return m_frames; }

private:

  void execute(int count);
  void draw(int x, int y, int n);
  void clearPlanes();
  void scrollDown(int lines);
  void scrollUp(int lines);
  void scrollRight(int pixels);
  void scrollLeft(int pixels);
  void skip();
  void setError(int pc, int opcode);
  bool allocMemory();

  // the memory is in pages of 4 KB: they fit in the small free blocks and leave the large ones to the display
  static constexpr int PageSize   = 4096;
  static constexpr int PagesCount = MemorySize / PageSize;

  uint8_t rd(uint32_t addr) const                          { addr &= m_addrMask; auto p = m_pages[addr / PageSize]; return p ? p[addr % PageSize] : 0; }
  void wr(uint32_t addr, uint8_t value)                    { addr &= m_addrMask; if (auto p = m_pages[addr / PageSize]) p[addr % PageSize] = value; else wrNewPage(addr, value); }
  void wrNewPage(uint32_t addr, uint8_t value);
  static uint8_t * allocPage();
  void freeMemory();
  uint8_t random();

  CHIP8Platform    m_platform;
  CHIP8Quirks      m_quirks;
  int              m_ipf;

  uint8_t *        m_pages[PagesCount];
  int              m_memSize;   // 0 = not allocated
  uint8_t *        m_screen;
  uint32_t         m_addrMask;

  void const *     m_program;
  int              m_programSize;

  // registers
  uint8_t          m_V[16];
  uint16_t         m_I;
  uint16_t         m_PC;
  uint16_t         m_stack[16];
  uint8_t          m_SP;
  uint8_t          m_DT;
  uint8_t          m_ST;
  bool             m_hires;
  uint8_t          m_planes;       // selected planes (XO-CHIP), 1 by default
  uint8_t          m_pattern[16];
  uint8_t          m_pitch;
  uint8_t          m_flags[16];    // SUPER-CHIP / XO-CHIP user flags (FX75, FX85), kept by reset()

  // keypad
  uint16_t         m_keys;         // bit n = key n down
  uint16_t         m_released;     // keys released while waiting (FX0A)
  bool             m_waitingKey;
  int8_t           m_waitReg;

  bool             m_frameEnd;     // the current frame ends (vblank quirk, waiting for a key)

  CHIP8State       m_state;
  int              m_errorPC;
  int              m_errorOpcode;

  uint32_t         m_frames;
  uint32_t         m_rnd;
};



/**
 * @brief Sound of a fabgl::CHIP8 (buzzer, XO-CHIP audio patterns), for fabgl::SoundGenerator
 *
 * The CHIP-8 has a buzzer that sounds while the sound timer runs. XO-CHIP programs play a pattern of 128 one bit samples
 * at a programmable pitch: the other programs get a default pattern (a 500 Hz square wave).
 *
 * Example:
 *
 *     fabgl::SoundGenerator soundGenerator;
 *     fabgl::CHIP8Sound sound;
 *     soundGenerator.attach(&sound);
 *     sound.enable(true);
 *     soundGenerator.play(true);
 *     // after every CHIP8::runFrame():
 *     sound.update(&chip8);
 */
class CHIP8Sound : public WaveformGenerator {

public:

  CHIP8Sound();

  void setFrequency(int value) { }

  /**
   * @brief Takes the state of the sound of the interpreter (call it after every frame)
   *
   * @param chip8 The interpreter
   */
  void update(CHIP8 const * chip8);

  /** @brief Stops the sound (for example while the emulation is paused) */
  void silence()                                           { m_on = false; }

  int getSample();

private:

  uint8_t           m_pattern[16];
  volatile uint32_t m_increment;
  uint32_t          m_phase;
  volatile bool     m_on;
  int               m_lastPitch;
  int               m_lastRate;
};


} // end of namespace
