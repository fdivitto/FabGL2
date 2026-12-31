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


#include <string.h>

// Internal: memory access of MC68000.cpp and MC68000_rare.cpp

#pragma once


#ifdef ESP_PLATFORM
  #include "sdkconfig.h"
#endif

#include "MC68000.h"


#pragma GCC optimize ("O2")

#if defined(__GNUC__) && !defined(__clang__)
  #define MC68K_INLINE __attribute__((always_inline)) inline
#else
  #define MC68K_INLINE inline
#endif

#define MC68K_LIKELY(x) __builtin_expect(!!(x), 1)

// ESP32 before revision 3: with the memory in PSRAM a load that follows a store may read the old value. The compiler
// option that avoids this (CONFIG_SPIRAM_CACHE_WORKAROUND) would slow down every access to the internal RAM too
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32
  #define MC68K_STORED() asm volatile("memw")
#else
  #define MC68K_STORED()
#endif


namespace fabgl {


MC68K_INLINE uint16_t loadBE16(uint8_t const * p)              { return __builtin_bswap16(*(uint16_t const *) p); }
MC68K_INLINE void     storeBE16(uint8_t * p, uint16_t v)       { *(uint16_t *) p = __builtin_bswap16(v); }


MC68K_INLINE uint8_t MC68000::read8(uint32_t a)
{
  m_cyclesLeft -= 4;
  a &= 0xffffff;
  auto p = m_rdPage[a >> 16];
  return p ? p[a & 0xffff] : m_read8(m_context, a);
}


MC68K_INLINE uint16_t MC68000::read16(uint32_t a)
{
  if (a & 1)
    addressError(a, true, false);
  m_cyclesLeft -= 4;
  a &= 0xffffff;
  auto p = m_rdPage[a >> 16];
  if (p)
    return loadBE16(p + (a & 0xffff));
  return m_read16(m_context, a);
}


MC68K_INLINE uint32_t MC68000::read32(uint32_t a)
{
  uint32_t h = read16(a);
  return (h << 16) | read16(a + 2);
}


MC68K_INLINE void MC68000::write8(uint32_t a, uint8_t v)
{
  m_cyclesLeft -= 4;
  a &= 0xffffff;
  auto p = m_wrPage[a >> 16];
  if (p) {
    p[a & 0xffff] = v;
    MC68K_STORED();
  } else
    m_write8(m_context, a, v);
}


MC68K_INLINE void MC68000::write16(uint32_t a, uint16_t v)
{
  if (a & 1)
    addressError(a, false, false);
  m_cyclesLeft -= 4;
  a &= 0xffffff;
  auto p = m_wrPage[a >> 16];
  if (p) {
    storeBE16(p + (a & 0xffff), v);
    MC68K_STORED();
  } else
    m_write16(m_context, a, v);
}


MC68K_INLINE void MC68000::write32(uint32_t a, uint32_t v)
{
  write16(a, v >> 16);
  write16(a + 2, v);
}


MC68K_INLINE uint16_t MC68000::fetch16()
{
  uint32_t a = m_PC;
  if (a & 1)
    addressError(a, true, true);
  m_PC += 2;
  m_cyclesLeft -= 4;
  a &= 0xffffff;
  auto p = m_rdPage[a >> 16];
  if (p)
    return loadBE16(p + (a & 0xffff));
  return m_read16(m_context, a);
}


MC68K_INLINE uint32_t MC68000::fetch32()
{
  uint32_t h = fetch16();
  return (h << 16) | fetch16();
}


MC68K_INLINE uint32_t MC68000::indexed(uint32_t base)
{
  uint16_t ext = fetch16();
  int r = (ext >> 12) & 7;
  uint32_t idx = (ext & 0x8000) ? m_A[r] : m_D[r];
  if (!(ext & 0x800))
    idx = (int32_t)(int16_t) idx;
  m_cyclesLeft -= 2;
  return base + (int8_t)(ext & 0xff) + idx;
}


} // namespace fabgl
