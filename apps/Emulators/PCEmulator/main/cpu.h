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


#include "emudevs/i8086.h"
#include "emudevs/i80286.h"
#include "emudevs/i8087.h"


// Registers access of the emulated CPU (8086 or 80286, selected when the machine starts).
// Used by the BIOS helpers and the machine, not by the instructions execution.
struct CPU {

  static bool is286;

  #define CPU_GET(type, name) static type name() { return is286 ? fabgl::i80286::name() : fabgl::i8086::name(); }
  #define CPU_SET(type, name) static void name(type value) { if (is286) fabgl::i80286::name(value); else fabgl::i8086::name(value); }

  CPU_GET(uint8_t, AL)
  CPU_GET(uint8_t, AH)
  CPU_GET(uint8_t, BL)
  CPU_GET(uint8_t, BH)
  CPU_GET(uint8_t, CL)
  CPU_GET(uint8_t, CH)
  CPU_GET(uint8_t, DL)
  CPU_GET(uint8_t, DH)

  CPU_GET(uint16_t, AX)
  CPU_GET(uint16_t, BX)
  CPU_GET(uint16_t, CX)
  CPU_GET(uint16_t, DX)
  CPU_GET(uint16_t, SI)
  CPU_GET(uint16_t, DI)
  CPU_GET(uint16_t, BP)
  CPU_GET(uint16_t, SP)
  CPU_GET(uint16_t, IP)

  CPU_GET(uint16_t, CS)
  CPU_GET(uint16_t, DS)
  CPU_GET(uint16_t, ES)
  CPU_GET(uint16_t, SS)

  CPU_GET(bool, flagIF)
  CPU_GET(bool, flagTF)
  CPU_GET(bool, flagCF)
  CPU_GET(bool, flagZF)
  CPU_GET(bool, flagOF)
  CPU_GET(bool, flagDF)
  CPU_GET(bool, flagSF)
  CPU_GET(bool, flagAF)
  CPU_GET(bool, flagPF)

  CPU_SET(uint8_t, setAL)
  CPU_SET(uint8_t, setAH)
  CPU_SET(uint8_t, setBL)
  CPU_SET(uint8_t, setBH)
  CPU_SET(uint8_t, setCL)
  CPU_SET(uint8_t, setCH)
  CPU_SET(uint8_t, setDL)
  CPU_SET(uint8_t, setDH)

  CPU_SET(uint16_t, setAX)
  CPU_SET(uint16_t, setBX)
  CPU_SET(uint16_t, setCX)
  CPU_SET(uint16_t, setDX)
  CPU_SET(uint16_t, setSI)
  CPU_SET(uint16_t, setDI)
  CPU_SET(uint16_t, setBP)
  CPU_SET(uint16_t, setDS)
  CPU_SET(uint16_t, setES)

  CPU_SET(bool, setFlagCF)
  CPU_SET(bool, setFlagZF)

  #undef CPU_GET
  #undef CPU_SET

  static bool IRQ(uint8_t num) { return is286 ? fabgl::i80286::IRQ(num) : fabgl::i8086::IRQ(num); }

};
