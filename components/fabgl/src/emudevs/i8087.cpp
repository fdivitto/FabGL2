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



// Implementation notes:
//   - registers are kept in the 80 bit format, unpacked (sign, exponent, normalized 64 bit significand) to calculate
//   - every result goes through roundTo(), which receives 64 bit of significand plus 64 bit of rest (only its first bit
//     and whether the others are zero matter), so it is rounded once from the exact value
//   - memory operands are copied by the CPU, which checks segments and rights before: an instruction never faults after
//     it changed something
//   - transcendental functions: argument reduction with small tables, then series, with 128 bit significands (W). The
//     error before the last rounding is below 2^-75, so the result is the correctly rounded one but in rare cases


#include <string.h>

#include "i8087.h"


namespace fabgl {


#pragma GCC optimize ("O2")


// exceptions (status word and control word bits)
#define X_IE 0x01     // invalid operation
#define X_DE 0x02     // denormal operand
#define X_ZE 0x04     // divide by zero
#define X_OE 0x08     // overflow
#define X_UE 0x10     // underflow
#define X_PE 0x20     // precision

// status word
#define SW_ES 0x0080
#define SW_C0 0x0100
#define SW_C1 0x0200
#define SW_C2 0x0400
#define SW_C3 0x4000
#define SW_CC (SW_C0 | SW_C1 | SW_C2 | SW_C3)

// control word
#define CW_IEM    0x0080    // interrupt enable mask (8087)
#define CW_AFFINE 0x1000

// rounding control
enum { RC_NEAREST, RC_DOWN, RC_UP, RC_CHOP };

// exponent adjustment of the unmasked overflow and underflow
#define EXP_ADJUST 24576


namespace {


// register
struct F80 {
  uint64_t m;
  uint16_t se;
};

struct FPUState {
  F80      r[8];
  uint8_t  used;          // bit N = 1: register N is not empty
  uint8_t  top;
  uint8_t  exc;           // exception flags
  uint16_t cc;            // condition codes (status word bits)
  uint16_t cw;
  uint16_t opcode;        // 11 bits
  uint16_t cs, ip, ds, dp;
  uint16_t newCS, newIP, newDS, newDP;
  bool     pmode;         // 80287: FSETPM executed
  i8087::Model model;
  bool     intLine;
  void *   context;
  i8087::InterruptCallback callback;
};

enum Class : uint8_t { Zero, Norm, Inf, NaN };

// unpacked number: (-1)^s * m / 2^63 * 2^e
struct Num {
  Class    c;
  bool     s;
  bool     den;
  int      e;
  uint64_t m;
};

// number with 128 bit significand: (-1)^s * h:l / 2^127 * 2^e (h = 0: zero)
struct W {
  bool     s;
  int      e;
  uint64_t h, l;
};

enum Kind : uint8_t { KNorm, KDenorm, KInf };

// rounded number
struct Rounded {
  Kind     k;
  uint8_t  exc;
  int      e;
  uint64_t m;
};

}


static FPUState f;


static const F80 INDEFINITE = { 0xc000000000000000ULL, 0xffff };


#include "i8087_tables.h"



/////////////////////////////////////////////////////////////////////////////
// 64 and 128 bit integers


static inline int clz64(uint64_t v)
{
  return __builtin_clzll(v);
}


static inline void mul64(uint64_t a, uint64_t b, uint64_t & hi, uint64_t & lo)
{
  uint32_t a0 = (uint32_t)a, a1 = a >> 32, b0 = (uint32_t)b, b1 = b >> 32;
  uint64_t p00 = (uint64_t)a0 * b0;
  uint64_t p01 = (uint64_t)a0 * b1;
  uint64_t p10 = (uint64_t)a1 * b0;
  uint64_t p11 = (uint64_t)a1 * b1;
  uint64_t mid = (p00 >> 32) + (uint32_t)p01 + (uint32_t)p10;
  lo = (mid << 32) | (uint32_t)p00;
  hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
}


// (hi:lo) / d, with hi < d and d normalized (bit 63 set)
static uint64_t div128(uint64_t hi, uint64_t lo, uint64_t d, uint64_t & rem)
{
  uint32_t const d1 = d >> 32, d0 = (uint32_t)d;
  uint64_t q = 0;
  for (int i = 0; i < 2; ++i) {
    uint32_t next = i == 0 ? lo >> 32 : (uint32_t)lo;
    uint64_t qh, r;
    if ((hi >> 32) >= d1) {
      qh = 0xffffffff;
      r  = hi - qh * d1;
    } else {
      qh = hi / d1;
      r  = hi - qh * d1;
    }
    while ((r >> 32) == 0 && qh * d0 > ((r << 32) | next)) {
      --qh;
      r += d1;
    }
    hi = ((hi << 32) | next) - qh * d;
    q  = (q << 32) | qh;
  }
  rem = hi;
  return q;
}


// h:l >> n, the bits lost are kept in the lowest one
static inline void shiftRightJam(uint64_t & h, uint64_t & l, int n)
{
  if (n <= 0)
    return;
  if (n < 64) {
    uint64_t lost = l << (64 - n);
    l = (h << (64 - n)) | (l >> n) | (lost != 0);
    h >>= n;
  } else if (n == 64) {
    l = h | (l != 0);
    h = 0;
  } else if (n < 128) {
    uint64_t lost = (h << (128 - n)) | l;
    l = (h >> (n - 64)) | (lost != 0);
    h = 0;
  } else {
    l = (h | l) != 0;
    h = 0;
  }
}



/////////////////////////////////////////////////////////////////////////////
// Exceptions


// sets the flags, returns true when one of them is unmasked
static inline bool raise(int flags)
{
  f.exc |= flags;
  return flags & ~f.cw;
}


static inline bool unmasked(int flag)
{
  return (f.cw & flag) == 0;
}



/////////////////////////////////////////////////////////////////////////////
// Rounding, packing


static inline int roundingControl()
{
  return (f.cw >> 10) & 3;
}


static inline int precisionControl()
{
  static const uint8_t PREC[4] = { 24, 64, 53, 64 };
  return PREC[(f.cw >> 8) & 3];
}


// rounds m:lo to prec bits, returns true when inexact
static bool roundBits(bool s, uint64_t & m, uint64_t lo, int prec, bool & carry)
{
  int  const sh = 64 - prec;
  bool half, rest;
  if (sh == 0) {
    half = lo >> 63;
    rest = lo << 1;
  } else {
    uint64_t t = m & ((1ULL << sh) - 1);
    half = (t >> (sh - 1)) & 1;
    rest = (t & ((1ULL << (sh - 1)) - 1)) | lo;
    m   -= t;
  }
  carry = false;
  if (!half && !rest)
    return false;
  bool inc;
  switch (roundingControl()) {
    case RC_NEAREST: inc = half && (rest || ((m >> sh) & 1)); break;
    case RC_DOWN:    inc = s;                                 break;
    case RC_UP:      inc = !s;                                break;
    default:         inc = false;                             break;
  }
  if (inc) {
    m += 1ULL << sh;
    carry = m < (1ULL << sh);
  }
  return true;
}


// Rounds a non zero number, m normalized, to a format with prec bits of significand and exponents emin..emax.
// Overflow and underflow give the masked result (infinity or biggest number, denormal), when unmasked the exponent is
// not limited (a register gets it with the adjusted exponent, a memory operand is not written)
static Rounded roundTo(bool s, int e, uint64_t m, uint64_t lo, int prec, int emin, int emax)
{
  Rounded r;
  r.k   = KNorm;
  r.exc = 0;
  r.e   = e;
  r.m   = m;
  bool carry;
  bool inexact = roundBits(s, r.m, lo, prec, carry);
  if (carry) {
    r.m = 1ULL << 63;
    ++r.e;
  }

  if (e < emin) {
    bool tiny = r.e < emin;
    if (tiny && unmasked(X_UE)) {
      r.exc = X_UE | (inexact ? X_PE : 0);
      return r;
    }
    // denormal
    r.m = m;
    shiftRightJam(r.m, lo, emin - e);
    inexact = roundBits(s, r.m, lo, prec, carry);
    r.e = emin;
    r.k = (r.m >> 63) ? KNorm : KDenorm;
    // 8087 and 80287: with chop rounding the flag reports every tiny result, else only when precision is lost
    if (tiny && (inexact || roundingControl() == RC_CHOP))
      r.exc |= X_UE;
  } else if (r.e > emax) {
    r.exc = X_OE;
    if (unmasked(X_OE)) {
      r.exc |= inexact ? X_PE : 0;
      return r;
    }
    inexact = true;
    int rc = roundingControl();
    if (rc == RC_NEAREST || rc == (s ? RC_DOWN : RC_UP))
      r.k = KInf;
    else {
      r.e = emax;
      r.m = ~0ULL << (64 - prec);
    }
  }

  if (inexact)
    r.exc |= X_PE;
  return r;
}


static inline F80 packZero(bool s)
{
  return { 0, (uint16_t)(s << 15) };
}


static inline F80 packInf(bool s)
{
  return { 1ULL << 63, (uint16_t)((s << 15) | 0x7fff) };
}


// rounds and packs a register, setting the exception flags
static F80 roundPack(bool s, int e, uint64_t m, uint64_t lo, int prec)
{
  Rounded r = roundTo(s, e, m, lo, prec, -16382, 16383);
  f.exc |= r.exc;
  if (r.k == KInf)
    return packInf(s);
  if (r.k == KDenorm)
    return { r.m, (uint16_t)(s << 15) };
  if (r.exc & X_OE & ~f.cw)
    r.e -= EXP_ADJUST;
  else if (r.exc & X_UE & ~f.cw)
    r.e += EXP_ADJUST;
  return { r.m, (uint16_t)((s << 15) | ((r.e + 16383) & 0x7fff)) };
}


static Num unpack(F80 const & v)
{
  Num n;
  n.s   = v.se >> 15;
  n.e   = v.se & 0x7fff;
  n.m   = v.m;
  n.den = false;
  if (n.e == 0x7fff)
    n.c = (v.m << 1) ? NaN : Inf;
  else if (v.m == 0)
    n.c = Zero;
  else {
    n.c = Norm;
    if (n.e == 0) {
      n.den = true;
      n.e   = 1;
    }
    // denormals, and the unnormals of 8087
    int z = clz64(n.m);
    n.m <<= z;
    n.e  -= z + 16383;
  }
  return n;
}


static inline F80 packExact(Num const & n)
{
  switch (n.c) {
    case Zero: return packZero(n.s);
    case Inf:  return packInf(n.s);
    default:   return { n.m, (uint16_t)((n.s << 15) | (n.e + 16383)) };
  }
}



/////////////////////////////////////////////////////////////////////////////
// Registers stack


static inline int phys(int i)
{
  return (f.top + i) & 7;
}


static inline F80 & ST(int i)
{
  return f.r[phys(i)];
}


static inline bool isEmpty(int i)
{
  return ((f.used >> phys(i)) & 1) == 0;
}


static inline void setST(int i, F80 const & v)
{
  int p = phys(i);
  f.r[p]  = v;
  f.used |= 1 << p;
}


static inline void pop()
{
  f.used &= ~(1 << f.top);
  f.top   = (f.top + 1) & 7;
}


static void push(F80 const & v)
{
  if (!isEmpty(7)) {
    if (raise(X_IE))
      return;
    f.top = (f.top - 1) & 7;
    setST(0, INDEFINITE);
  } else {
    f.top = (f.top - 1) & 7;
    setST(0, v);
  }
}


// checks an operand: when it is empty its value becomes indefinite. Returns false when the instruction must stop
static bool need(int i)
{
  if (isEmpty(i)) {
    if (raise(X_IE))
      return false;
    ST(i) = INDEFINITE;   // still empty, unless the instruction writes it
  }
  return true;
}



/////////////////////////////////////////////////////////////////////////////
// Arithmetic
// These functions return false when an unmasked exception stops the instruction before the result is calculated


static bool invalid(F80 & res)
{
  res = INDEFINITE;
  return !raise(X_IE);
}


// a or b (or both) are NaN: the result is the NaN with the greater significand
static bool propagateNaN(F80 const & a, F80 const & b, F80 & res)
{
  bool an = unpack(a).c == NaN;
  bool bn = unpack(b).c == NaN;
  res = (an && (!bn || a.m >= b.m)) ? a : b;
  return !raise(X_IE);
}


static bool affine()
{
  return f.cw & CW_AFFINE;
}


// a + b, or a - b
static bool add(F80 const & fa, F80 const & fb, bool subtract, F80 & res)
{
  Num a = unpack(fa), b = unpack(fb);
  if (a.c == NaN || b.c == NaN)
    return propagateNaN(fa, fb, res);
  b.s ^= subtract;
  if (a.c == Inf && b.c == Inf && (!affine() || a.s != b.s))
    return invalid(res);
  if ((a.den || b.den) && raise(X_DE))
    return false;
  if (a.c == Inf || b.c == Inf) {
    res = packInf(a.c == Inf ? a.s : b.s);
    return true;
  }
  int const prec = precisionControl();
  if (b.c == Zero) {
    if (a.c == Zero)
      res = packZero(a.s == b.s ? a.s : roundingControl() == RC_DOWN);
    else
      res = roundPack(a.s, a.e, a.m, 0, prec);
    return true;
  }
  if (a.c == Zero) {
    res = roundPack(b.s, b.e, b.m, 0, prec);
    return true;
  }
  if (a.e < b.e || (a.e == b.e && a.m < b.m)) {
    Num t = a;
    a = b;
    b = t;
  }
  uint64_t bh = b.m, bl = 0;
  shiftRightJam(bh, bl, a.e - b.e);
  uint64_t h, l;
  int e = a.e;
  if (a.s == b.s) {
    h = a.m + bh;
    l = bl;
    if (h < bh) {
      shiftRightJam(h, l, 1);
      h |= 1ULL << 63;
      ++e;
    }
  } else {
    l = 0 - bl;
    h = a.m - bh - (bl != 0);
    if ((h | l) == 0) {
      res = packZero(roundingControl() == RC_DOWN);
      return true;
    }
    if (h == 0) {
      h  = l;
      l  = 0;
      e -= 64;
    }
    int z = clz64(h);
    if (z) {
      h  = (h << z) | (l >> (64 - z));
      l <<= z;
      e -= z;
    }
  }
  res = roundPack(a.s, e, h, l, prec);
  return true;
}


static bool mul(F80 const & fa, F80 const & fb, F80 & res)
{
  Num a = unpack(fa), b = unpack(fb);
  if (a.c == NaN || b.c == NaN)
    return propagateNaN(fa, fb, res);
  bool s = a.s ^ b.s;
  if ((a.c == Inf && b.c == Zero) || (a.c == Zero && b.c == Inf))
    return invalid(res);
  if ((a.den || b.den) && raise(X_DE))
    return false;
  if (a.c == Inf || b.c == Inf)
    res = packInf(s);
  else if (a.c == Zero || b.c == Zero)
    res = packZero(s);
  else {
    uint64_t h, l;
    mul64(a.m, b.m, h, l);
    int e = a.e + b.e + 1;
    if ((h >> 63) == 0) {
      h = (h << 1) | (l >> 63);
      l <<= 1;
      --e;
    }
    res = roundPack(s, e, h, l, precisionControl());
  }
  return true;
}


// a / b
static bool div(F80 const & fa, F80 const & fb, F80 & res)
{
  Num a = unpack(fa), b = unpack(fb);
  if (a.c == NaN || b.c == NaN)
    return propagateNaN(fa, fb, res);
  bool s = a.s ^ b.s;
  if (a.c == b.c && a.c != Norm)
    return invalid(res);    // 0 / 0, inf / inf
  int exc = (a.den || b.den) ? X_DE : 0;
  if (b.c == Zero && a.c == Norm)
    exc |= X_ZE;
  if (raise(exc))
    return false;
  if (a.c == Inf || b.c == Zero)
    res = packInf(s);
  else if (a.c == Zero || b.c == Inf)
    res = packZero(s);
  else {
    int e = a.e - b.e;
    uint64_t h = a.m, l = 0;
    if (h >= b.m) {
      l = h << 63;
      h >>= 1;
    } else
      --e;
    uint64_t rem;
    uint64_t q = div128(h, l, b.m, rem);
    // rest: first bit and the others
    uint64_t rest = 0;
    if (rem) {
      uint64_t c = b.m - rem;   // rem * 2 compared with b
      rest = rem > c ? 0xc000000000000000ULL : (rem == c ? 0x8000000000000000ULL : 1);
    }
    res = roundPack(s, e, q, rest, precisionControl());
  }
  return true;
}


// operation of the ModRM reg field: add, mul, com, comp, sub, subr, div, divr
static bool arith(int op, F80 const & a, F80 const & b, F80 & res)
{
  switch (op) {
    case 0:  return add(a, b, false, res);
    case 1:  return mul(a, b, res);
    case 4:  return add(a, b, true, res);
    case 5:  return add(b, a, true, res);
    case 6:  return div(a, b, res);
    default: return div(b, a, res);
  }
}


static bool sqrt(F80 const & fa, F80 & res)
{
  Num a = unpack(fa);
  if (a.c == NaN)
    return propagateNaN(fa, fa, res);
  if (a.c == Zero) {
    res = fa;
    return true;
  }
  if (a.s || (a.c == Inf && !affine()))
    return invalid(res);
  if (a.den && raise(X_DE))
    return false;
  if (a.c == Inf) {
    res = fa;
    return true;
  }
  // two bits of the argument for each bit of the root. Root in [2^63, 2^64), argument * 2^126 or 2^127
  uint64_t h = a.m, l = 0;
  if ((a.e & 1) == 0) {
    l = h << 63;
    h >>= 1;
  }
  uint64_t root = 0, rem = 0;   // rem <= 2 * root: 65 bits
  bool     remHi = false;
  for (int i = 0; i < 64; ++i) {
    bool r2  = rem >> 62 & 1;
    bool r3  = rem >> 63;
    rem   = (rem << 2) | (h >> 62);
    h     = (h << 2) | (l >> 62);
    l   <<= 2;
    // the 66 bit remainder is r3:r2:rem (before the shift the remainder has up to 65 bits)
    uint64_t t   = (root << 2) | 1;
    int      thi = root >> 62;
    int      rhi = (remHi << 2) | (r3 << 1) | r2;
    root <<= 1;
    if (rhi > thi || (rhi == thi && rem >= t)) {
      rhi  = rhi - thi - (rem < t);
      rem -= t;
      root |= 1;
    }
    remHi = rhi;
  }
  // the next bit of the root is 1 when rem > root
  uint64_t rest = 0;
  if (remHi || rem)
    rest = (remHi || rem > root) ? 0xc000000000000000ULL : 1;
  res = roundPack(false, a.e >> 1, root, rest, precisionControl());
  return true;
}


// sets the condition codes
static bool compare(F80 const & fa, F80 const & fb)
{
  Num a = unpack(fa), b = unpack(fb);
  f.cc &= ~(SW_C0 | SW_C2 | SW_C3);
  if (a.c == NaN || b.c == NaN || ((a.c == Inf) != (b.c == Inf) && !affine())) {
    // not comparable (projective infinity and a number too)
    f.cc |= SW_C0 | SW_C2 | SW_C3;
    return !raise(X_IE);
  }
  if ((a.den || b.den) && raise(X_DE))
    return false;
  int r;    // -1, 0, 1
  if (a.c == Inf && b.c == Inf)
    r = affine() ? b.s - a.s : 0;
  else if (a.c == Zero && b.c == Zero)
    r = 0;
  else if (a.c == Zero)
    r = b.s ? 1 : -1;
  else if (b.c == Zero || a.s != b.s)
    r = a.s ? -1 : 1;
  else {
    int ea = a.c == Inf ? 32767 : a.e, eb = b.c == Inf ? 32767 : b.e;
    r = ea != eb ? (ea > eb ? 1 : -1) : (a.m == b.m ? 0 : (a.m > b.m ? 1 : -1));
    if (a.s)
      r = -r;
  }
  if (r < 0)
    f.cc |= SW_C0;
  else if (r == 0)
    f.cc |= SW_C3;
  return true;
}


static void examine()
{
  F80 const & v = ST(0);
  Num n = unpack(v);
  int cc;
  if (isEmpty(0))
    cc = SW_C3 | SW_C0;
  else if (n.c == NaN)
    cc = SW_C0;
  else if (n.c == Inf)
    cc = SW_C2 | SW_C0;
  else if ((v.se & 0x7fff) == 0)
    cc = n.c == Zero ? SW_C3 : (SW_C3 | SW_C2);
  else
    cc = (v.m >> 63) ? SW_C2 : 0;   // normal, unnormal
  f.cc = cc | (n.s ? SW_C1 : 0);
}


// integer part of |n| using the rounding control. Returns false when it doesn't need 64 bits or less
static bool toInteger(Num const & n, uint64_t & v, bool & inexact)
{
  v = 0;
  inexact = false;
  if (n.c == Zero)
    return true;
  if (n.e > 63)
    return false;
  uint64_t l = 0;
  v = n.m;
  shiftRightJam(v, l, 63 - n.e);
  bool carry;
  inexact = roundBits(n.s, v, l, 64, carry);
  return !carry;
}


static bool roundToInteger(F80 const & fa, F80 & res)
{
  Num a = unpack(fa);
  if (a.c == NaN)
    return propagateNaN(fa, fa, res);
  if (a.den && raise(X_DE))
    return false;
  res = fa;
  if (a.c != Norm || a.e >= 63)
    return true;
  uint64_t v;
  bool inexact;
  toInteger(a, v, inexact);     // v <= 2^63
  if (v == 0)
    res = packZero(a.s);
  else {
    int z = clz64(v);
    res = { v << z, (uint16_t)((a.s << 15) | (16383 + 63 - z)) };
  }
  if (inexact)
    raise(X_PE);
  return true;
}


// a * 2^(integer part of b)
static bool scale(F80 const & fa, F80 const & fb, F80 & res)
{
  Num a = unpack(fa), b = unpack(fb);
  if (a.c == NaN || b.c == NaN)
    return propagateNaN(fa, fb, res);
  if (b.c == Inf && ((a.c == Zero && !b.s) || (a.c == Inf && b.s)))
    return invalid(res);
  if ((a.den || b.den) && raise(X_DE))
    return false;
  if (a.c != Norm)
    res = fa;
  else if (b.c == Inf)
    res = b.s ? packZero(a.s) : packInf(a.s);
  else {
    int n = 0;
    if (b.c == Norm && b.e >= 0)
      n = b.e > 15 ? 0x10000 : (int)(b.m >> (63 - b.e));
    res = roundPack(a.s, a.e + (b.s ? -n : n), a.m, 0, 64);
  }
  return true;
}


// partial remainder. C2 = 1: incomplete, else C0 C3 C1 = low 3 bits of the quotient
static bool remainder(F80 const & fa, F80 const & fb, F80 & res)
{
  Num a = unpack(fa), b = unpack(fb);
  if (a.c == NaN || b.c == NaN)
    return propagateNaN(fa, fb, res);
  if (a.c == Inf || b.c == Zero)
    return invalid(res);
  if ((a.den || b.den) && raise(X_DE))
    return false;
  uint32_t q = 0;
  f.cc &= ~SW_CC;
  if (a.c == Zero || b.c == Inf || a.e < b.e) {
    res = a.den ? roundPack(a.s, a.e, a.m, 0, 64) : fa;
    return true;
  }
  int d = a.e - b.e;
  if (d >= 64) {
    // reduces the exponent by 32..63
    d = 32 + (d & 31);
    f.cc |= SW_C2;
  }
  uint64_t r = a.m;
  bool hi = false;
  for (int i = 0; ; ++i) {
    q <<= 1;
    if (hi || r >= b.m) {
      r -= b.m;
      q |= 1;
    }
    if (i == d)
      break;
    hi = r >> 63;
    r <<= 1;
  }
  if (r == 0)
    res = packZero(a.s);
  else {
    int z = clz64(r);
    res = roundPack(a.s, a.e - d - z, r << z, 0, 64);
  }
  if ((f.cc & SW_C2) == 0)
    f.cc |= ((q & 4) ? SW_C0 : 0) | ((q & 2) ? SW_C3 : 0) | ((q & 1) ? SW_C1 : 0);
  return true;
}



/////////////////////////////////////////////////////////////////////////////
// 128 bit significand numbers


static W wnum(Num const & n)
{
  return { n.s, n.e, n.c == Zero ? 0 : n.m, 0 };
}


static W wint(int v)
{
  if (v == 0)
    return { false, 0, 0, 0 };
  uint32_t a = v < 0 ? -v : v;
  int z = __builtin_clz(a);
  return { v < 0, 31 - z, (uint64_t)(a << z) << 32, 0 };
}


static W wmul(W const & a, W const & b)
{
  if (a.h == 0 || b.h == 0)
    return { false, 0, 0, 0 };
  uint64_t h, l, xh, xl;
  mul64(a.h, b.h, h, l);
  if (b.l) {
    mul64(a.h, b.l, xh, xl);
    l += xh;
    h += l < xh;
  }
  if (a.l) {
    mul64(a.l, b.h, xh, xl);
    l += xh;
    h += l < xh;
  }
  int e = a.e + b.e + 1;
  if ((h >> 63) == 0) {
    h = (h << 1) | (l >> 63);
    l <<= 1;
    --e;
  }
  return { a.s != b.s, e, h, l };
}


static W wadd(W a, W b)
{
  if (a.h == 0)
    return b;
  if (b.h == 0)
    return a;
  if (a.e < b.e || (a.e == b.e && (a.h < b.h || (a.h == b.h && a.l < b.l)))) {
    W t = a;
    a = b;
    b = t;
  }
  shiftRightJam(b.h, b.l, a.e - b.e);
  if (a.s == b.s) {
    uint64_t l = a.l + b.l;
    uint64_t c = l < a.l;
    uint64_t h = a.h + b.h;
    bool carry = h < a.h;
    h += c;
    carry |= h < c;
    if (carry) {
      l = (l >> 1) | (h << 63);
      h = (h >> 1) | (1ULL << 63);
      ++a.e;
    }
    a.h = h;
    a.l = l;
  } else {
    uint64_t l = a.l - b.l;
    uint64_t h = a.h - b.h - (a.l < b.l);
    if (h == 0) {
      h = l;
      l = 0;
      a.e -= 64;
      if (h == 0)
        return { false, 0, 0, 0 };
    }
    int z = clz64(h);
    if (z) {
      h  = (h << z) | (l >> (64 - z));
      l <<= z;
      a.e -= z;
    }
    a.h = h;
    a.l = l;
  }
  return a;
}


static inline W wneg(W a)
{
  a.s = !a.s;
  return a;
}


// a / b, 64 bit quotient
static W wdiv64(W const & a, W const & b)
{
  if (a.h == 0)
    return a;
  uint64_t h = a.h, l = a.l;
  int e = a.e - b.e;
  if (h >= b.h) {
    l = (l >> 1) | (h << 63);
    h >>= 1;
  } else
    --e;
  uint64_t rem;
  return { a.s != b.s, e, div128(h, l, b.h, rem), 0 };
}


static W wdiv(W const & a, W const & b)
{
  // the rest divided again: every step gives about 62 bits
  W q = wdiv64(a, b);
  W r = wadd(a, wneg(wmul(q, b)));
  return wadd(q, wdiv64(r, b));
}


// c[0] + x (c[1] + x (c[2] + ...))
static W wpoly(W const & x, W const * c, int count)
{
  W r = c[count - 1];
  for (int i = count - 2; i >= 0; --i)
    r = wadd(wmul(r, x), c[i]);
  return r;
}


// rounded with the rounding control, always 64 bit of precision and always inexact
static F80 wpack(W const & a)
{
  if (a.h == 0)
    return packZero(a.s);
  return roundPack(a.s, a.e, a.h, a.l | 1, 64);
}


// atanh(x), |x| < 2^-6
static W watanh(W const & x)
{
  return wmul(x, wpoly(wmul(x, x), ATANH_C, 8));
}


// log2(1 + z), |z| < 2^-5
static W wlog2p1(W const & z)
{
  W r = wmul(watanh(wdiv(z, wadd(z, wint(2)))), W_LOG2E);
  if (r.h)
    ++r.e;
  return r;
}


// log2(x), x > 0
static W wlog2(W x)
{
  int e = x.e;
  int i = (x.h >> 58) & 31;     // interval of the significand
  x.e = 0;
  W z = wadd(wmul(x, wint(LOG_RC[i])), wint(-128));
  if (z.h)
    z.e -= 7;
  W r = wlog2p1(z);
  if (i == 31)
    ++e;                        // divided by 2: the constant is 1
  else
    r = wadd(r, LOG2_RC[i]);
  return wadd(r, wint(e));
}



/////////////////////////////////////////////////////////////////////////////
// Transcendental functions


// 2^x - 1
static bool f2xm1(F80 const & fa, F80 & res)
{
  Num a = unpack(fa);
  if (a.c == NaN)
    return propagateNaN(fa, fa, res);
  if (a.den && raise(X_DE))
    return false;
  res = fa;
  if (a.c == Zero)
    return true;
  if (a.c == Inf) {
    if (a.s)
      res = { 1ULL << 63, 0xbfff };
    return true;
  }
  if (a.e > 0 || (a.e == 0 && a.m != 1ULL << 63))
    return true;    // |x| > 1: undefined
  // x = k / 16 + r, |r| <= 1 / 32
  int k = a.e < -6 ? 0 : (int)((a.m >> 32) >> (31 - 4 - 1 - a.e));
  k = (k + 1) >> 1;
  if (a.s)
    k = -k;
  W r = wnum(a);
  if (k) {
    W t = wint(k);
    t.e -= 4;
    r = wadd(r, wneg(t));
  }
  r = wmul(r, W_LN2);
  W y = wmul(r, wpoly(r, EXPM1_C, 10));   // e^r - 1
  if (k) {
    W const & t = EXP2_TAB[k + 16];       // 2^(k/16) - 1
    y = wadd(wadd(y, wmul(y, t)), t);
  }
  res = wpack(y);
  return true;
}


// y * log2(x), or y * log2(x + 1)
static bool fyl2x(F80 const & fx, F80 const & fy, bool plus1, F80 & res)
{
  Num x = unpack(fx), y = unpack(fy);
  if (x.c == NaN || y.c == NaN)
    return propagateNaN(fx, fy, res);

  // sign of the logarithm, with 0 and infinity as special results
  bool logS, logZero, logInf = x.c == Inf;
  if (plus1) {
    if (x.s && (x.c == Inf || (x.c == Norm && x.e >= 0)))
      return invalid(res);      // x <= -1
    logS    = x.s;
    logZero = x.c == Zero;
  } else {
    if (x.s && x.c != Zero)
      return invalid(res);
    logS    = x.c == Zero || (x.c == Norm && x.e < 0);
    logZero = x.c == Norm && x.e == 0 && x.m == 1ULL << 63;
    logInf |= x.c == Zero;
  }

  if ((logInf && y.c == Zero) || (logZero && y.c == Inf) || (x.c == Inf && !affine()))
    return invalid(res);
  int exc = (x.den || y.den) ? X_DE : 0;
  if (!plus1 && x.c == Zero && y.c == Norm)
    exc |= X_ZE;
  if (raise(exc))
    return false;
  bool s = y.s ^ logS;
  if (logInf || y.c == Inf) {
    res = packInf(s);
    return true;
  }
  if (logZero || y.c == Zero) {
    res = packZero(s);
    return true;
  }

  W l;
  if (!plus1) {
    if (x.m == 1ULL << 63) {
      // power of 2: exact
      l = wmul(wint(x.e), wnum(y));
      res = roundPack(l.s, l.e, l.h, l.l, 64);
      return true;
    }
    l = wlog2(wnum(x));
  } else if (x.e < -6)
    l = wlog2p1(wnum(x));
  else
    l = wlog2(wadd(wnum(x), wint(1)));
  res = wpack(wmul(l, wnum(y)));
  return true;
}


// tan(x)
static bool ftan(F80 const & fa, F80 & res)
{
  Num a = unpack(fa);
  if (a.c == NaN)
    return propagateNaN(fa, fa, res);
  if (a.c == Inf)
    return invalid(res);
  if (a.den && raise(X_DE))
    return false;
  if (a.c == Zero) {
    res = fa;
    return true;
  }
  W x = wnum(a);
  bool odd = false;
  if (a.e >= 0 || (a.e == -1 && a.m > W_PI_2.h)) {
    // x = k * pi/2 + r, |r| <= pi/4
    W q = wmul(x, W_2_PI);
    q.s = false;
    uint64_t k = 0;
    if (q.e >= -1) {
      uint64_t l = 0;
      k = q.h;
      shiftRightJam(k, l, 63 - q.e);
      k += l >> 63;
    }
    if (k) {
      odd = k & 1;
      int z = clz64(k);
      x = wadd(x, wneg(wmul({ a.s, 63 - z, k << z, 0 }, W_PI_2)));
    }
  }
  W x2 = wmul(x, x);
  W s  = wmul(x, wpoly(x2, SIN_C, 12));
  W c  = wpoly(x2, COS_C, 13);
  res = wpack(odd ? wneg(wdiv(c, s)) : wdiv(s, c));
  return true;
}


// arc tangent of y / x, all the quadrants
static bool fatan(F80 const & fy, F80 const & fx, F80 & res)
{
  Num y = unpack(fy), x = unpack(fx);
  if (x.c == NaN || y.c == NaN)
    return propagateNaN(fy, fx, res);
  if ((x.den || y.den) && raise(X_DE))
    return false;
  W r;
  bool swap = false;
  if (x.c == Inf && y.c == Inf) {
    r = W_PI_2;     // pi / 4
    --r.e;
  } else if (y.c == Zero || x.c == Inf) {
    if (!x.s) {
      res = packZero(y.s);
      return true;
    }
    r = { false, 0, 0, 0 };
  } else if (x.c == Zero || y.c == Inf) {
    r = W_PI_2;
    r.s = y.s;
    res = wpack(r);
    return true;
  } else {
    W a = wnum(y), b = wnum(x);
    a.s = b.s = false;
    swap = a.e > b.e || (a.e == b.e && a.h > b.h);
    if (swap) {
      W t = a;
      a = b;
      b = t;
    }
    // atan(a / b) = atan(i / 16) + atan((a - b i / 16) / (b + a i / 16))
    int d = b.e - a.e;
    int i = 0;
    if (d <= 6)
      i = (((uint32_t)(a.h >> 40) >> d) * 16 + (uint32_t)(b.h >> 41)) / (uint32_t)(b.h >> 40);
    if (i) {
      W t = wint(i);
      t.e -= 4;
      W n = wadd(a, wneg(wmul(b, t)));
      b = wadd(b, wmul(a, t));
      a = n;
    }
    W u  = wdiv(a, b);
    if (i == 0 && !swap && !x.s) {
      // the result can be tiny
      if (u.e < -40 && u.l == 0) {
        W c = u;    // atan(u) is a bit smaller than u
        c.l = ~0ULL;
        --c.h;
        if (c.h >> 63 == 0) {
          c.h = ~0ULL;
          --c.e;
        }
        u = c;
      }
    }
    W u2 = wneg(wmul(u, u));
    r = wmul(u, wpoly(u2, ATANH_C, 9));
    if (i)
      r = wadd(r, ATAN_TAB[i]);
  }
  if (swap)
    r = wadd(W_PI_2, wneg(r));
  if (x.s)
    r = wadd(W_PI, wneg(r));
  r.s = y.s;
  res = wpack(r);
  return true;
}



/////////////////////////////////////////////////////////////////////////////
// Memory operands


static uint16_t get16(uint8_t const * p)
{
  return p[0] | (p[1] << 8);
}


static uint32_t get32(uint8_t const * p)
{
  return get16(p) | ((uint32_t)get16(p + 2) << 16);
}


static uint64_t get64(uint8_t const * p)
{
  return get32(p) | ((uint64_t)get32(p + 4) << 32);
}


static void put16(uint8_t * p, uint16_t v)
{
  p[0] = v;
  p[1] = v >> 8;
}


static void put64(uint8_t * p, uint64_t v, int size = 8)
{
  for (int i = 0; i < size; ++i, v >>= 8)
    p[i] = v;
}


static F80 get80(uint8_t const * p)
{
  return { get64(p), get16(p + 8) };
}


static void put80(uint8_t * p, F80 const & v)
{
  put64(p, v.m);
  put16(p + 8, v.se);
}


// single or double precision number. den is set for a denormal
static F80 loadReal(uint8_t const * p, bool dbl, bool & den)
{
  uint64_t v = dbl ? get64(p) : (uint64_t)get32(p) << 32;
  int  ebits = dbl ? 11 : 8;
  bool s = v >> 63;
  int  e = (v << 1) >> (64 - ebits);
  uint64_t m = v << (1 + ebits);    // fraction, left aligned
  den = false;
  if (e == (1 << ebits) - 1)
    return { (1ULL << 63) | (m >> 1), (uint16_t)((s << 15) | 0x7fff) };
  int bias = (1 << (ebits - 1)) - 1;
  if (e == 0) {
    if (m == 0)
      return packZero(s);
    den = true;
    int z = clz64(m);
    return { m << z, (uint16_t)((s << 15) | (16383 - bias - z)) };
  }
  return { (1ULL << 63) | (m >> 1), (uint16_t)((s << 15) | (16383 + e - bias)) };
}


// returns false when an unmasked exception prevents the store
static bool storeReal(uint8_t * p, bool dbl, F80 const & v)
{
  int const ebits = dbl ? 11 : 8;
  int const fbits = dbl ? 52 : 23;
  int const bias  = (1 << (ebits - 1)) - 1;
  uint64_t  e = 0, m = 0;
  Num n = unpack(v);
  switch (n.c) {
    case Zero:
      break;
    case Inf:
      e = (1 << ebits) - 1;
      break;
    case NaN:
      e = (1 << ebits) - 1;
      m = (v.m << 1) >> (64 - fbits);
      if (m == 0)
        m = 1ULL << (fbits - 1);
      break;
    case Norm:
    {
      Rounded r = roundTo(n.s, n.e, n.m, 0, fbits + 1, 1 - bias, bias);
      if (raise(r.exc & (X_OE | X_UE)))
        return false;
      raise(r.exc);
      if (r.k == KInf)
        e = (1 << ebits) - 1;
      else {
        e = r.k == KDenorm ? 0 : r.e + bias;
        m = (r.m << 1) >> (64 - fbits);
      }
      break;
    }
  }
  put64(p, ((uint64_t)n.s << (ebits + fbits)) | (e << fbits) | m, dbl ? 8 : 4);
  return true;
}


static F80 fromInteger(int64_t v)
{
  if (v == 0)
    return packZero(false);
  bool s = v < 0;
  uint64_t a = s ? 0 - (uint64_t)v : v;
  int z = clz64(a);
  return { a << z, (uint16_t)((s << 15) | (16383 + 63 - z)) };
}


static bool storeInteger(uint8_t * p, int size, F80 const & v)
{
  Num n = unpack(v);
  uint64_t a = 0;
  uint64_t const maxNeg = 1ULL << (size * 8 - 1);
  bool inexact = false;
  if (n.c == NaN || n.c == Inf || !toInteger(n, a, inexact) || a > maxNeg - !n.s) {
    if (raise(X_IE))
      return false;
    put64(p, maxNeg, size);   // indefinite
    return true;
  }
  if (inexact)
    raise(X_PE);
  put64(p, n.s ? 0 - a : a, size);
  return true;
}


static F80 loadBCD(uint8_t const * p)
{
  uint64_t v = 0;
  for (int i = 8; i >= 0; --i)
    v = v * 100 + (p[i] >> 4) * 10 + (p[i] & 0x0f);
  F80 r = fromInteger(v);
  r.se |= (p[9] & 0x80) << 8;
  return r;
}


static bool storeBCD(uint8_t * p, F80 const & v)
{
  Num n = unpack(v);
  uint64_t a = 0;
  bool inexact = false;
  if (n.c == NaN || n.c == Inf || !toInteger(n, a, inexact) || a > 999999999999999999ULL) {
    if (raise(X_IE))
      return false;
    memset(p, 0, 7);
    p[7] = 0xc0;
    p[8] = p[9] = 0xff;
    return true;
  }
  if (inexact)
    raise(X_PE);
  // two groups of 9 digits
  uint32_t part[2] = { (uint32_t)(a % 1000000000), (uint32_t)(a / 1000000000) };
  uint8_t digits[18];
  for (int i = 0; i < 18; ++i) {
    digits[i] = part[i / 9] % 10;
    part[i / 9] /= 10;
  }
  for (int i = 0; i < 9; ++i)
    p[i] = digits[i * 2] | (digits[i * 2 + 1] << 4);
  p[9] = n.s ? 0x80 : 0;
  return true;
}


static uint16_t tagWord()
{
  uint16_t t = 0;
  for (int i = 0; i < 8; ++i) {
    int tag = 3;
    if ((f.used >> i) & 1) {
      F80 const & v = f.r[i];
      int e = v.se & 0x7fff;
      if (v.m == 0 && e == 0)
        tag = 1;
      else
        tag = (e == 0 || e == 0x7fff || (v.m >> 63) == 0) ? 2 : 0;
    }
    t |= tag << (i * 2);
  }
  return t;
}


static void storeEnv(uint8_t * p)
{
  put16(p, f.cw);
  put16(p + 2, i8087::statusWord());
  put16(p + 4, tagWord());
  if (f.pmode) {
    put16(p + 6, f.ip);
    put16(p + 8, f.cs);
    put16(p + 10, f.dp);
    put16(p + 12, f.ds);
  } else {
    uint32_t i = ((uint32_t)f.cs << 4) + f.ip;
    uint32_t d = ((uint32_t)f.ds << 4) + f.dp;
    put16(p + 6, i);
    put16(p + 8, ((i >> 4) & 0xf000) | f.opcode);
    put16(p + 10, d);
    put16(p + 12, (d >> 4) & 0xf000);
  }
}


static void loadEnv(uint8_t const * p)
{
  f.cw = get16(p);
  uint16_t sw = get16(p + 2);
  f.exc = sw & 0x3f;
  f.cc  = sw & SW_CC;
  f.top = (sw >> 11) & 7;
  uint16_t t = get16(p + 4);
  f.used = 0;
  for (int i = 0; i < 8; ++i)
    if (((t >> (i * 2)) & 3) != 3)
      f.used |= 1 << i;
  f.ip = get16(p + 6);
  f.dp = get16(p + 10);
  if (f.pmode) {
    f.cs = get16(p + 8);
    f.ds = get16(p + 12);
  } else {
    f.cs     = get16(p + 8) & 0xf000;
    f.opcode = get16(p + 8) & 0x07ff;
    f.ds     = get16(p + 12) & 0xf000;
  }
}


static void init()
{
  f.cw     = f.model == i8087::Model::i8087 ? 0x03ff : 0x037f;
  f.exc    = 0;
  f.cc     = 0;
  f.top    = 0;
  f.used   = 0;
  f.opcode = 0;
  f.cs = f.ip = f.ds = f.dp = 0;
}



/////////////////////////////////////////////////////////////////////////////
// Instructions


// FCOM, FCOMP, FCOMPP
static void opCompare(F80 const & b, int pops)
{
  if (compare(ST(0), b))
    while (pops--)
      pop();
}


static void opExchange(int i)
{
  if (isEmpty(0) || isEmpty(i)) {
    if (raise(X_IE))
      return;
    if (isEmpty(0))
      setST(0, INDEFINITE);
    if (isEmpty(i))
      setST(i, INDEFINITE);
  }
  F80 t = ST(0);
  ST(0) = ST(i);
  ST(i) = t;
}


// FST, FSTP to a register
static void opStore(int i, bool andPop)
{
  if (!need(0))
    return;
  setST(i, ST(0));
  if (andPop)
    pop();
}


// D9 E0..FF
static void opD9(uint8_t modrm)
{
  static const F80 CONSTANTS[7] = {
    { 0x8000000000000000ULL, 0x3fff },    // 1
    { 0xd49a784bcd1b8afeULL, 0x4000 },    // log2(10)
    { 0xb8aa3b295c17f0bcULL, 0x3fff },    // log2(e)
    { 0xc90fdaa22168c235ULL, 0x4000 },    // pi
    { 0x9a209a84fbcff799ULL, 0x3ffd },    // log10(2)
    { 0xb17217f7d1cf79acULL, 0x3ffe },    // ln(2)
    { 0, 0 },                             // 0
  };

  F80 res;

  switch (modrm) {

    case 0xe0:  // FCHS
      if (need(0)) {
        ST(0).se ^= 0x8000;
        setST(0, ST(0));
      }
      break;

    case 0xe1:  // FABS
      if (need(0)) {
        ST(0).se &= 0x7fff;
        setST(0, ST(0));
      }
      break;

    case 0xe4:  // FTST
      if (need(0))
        compare(ST(0), packZero(false));
      break;

    case 0xe5:  // FXAM
      examine();
      break;

    case 0xe8 ... 0xee: // FLD1, FLDL2T, FLDL2E, FLDPI, FLDLG2, FLDLN2, FLDZ
      push(CONSTANTS[modrm - 0xe8]);
      break;

    case 0xf0:  // F2XM1
      if (need(0) && f2xm1(ST(0), res))
        setST(0, res);
      break;

    case 0xf1:  // FYL2X
    case 0xf9:  // FYL2XP1
      if (need(0) && need(1) && fyl2x(ST(0), ST(1), modrm == 0xf9, res)) {
        setST(1, res);
        pop();
      }
      break;

    case 0xf2:  // FPTAN
    {
      if (!need(0))
        break;
      if (!isEmpty(7)) {
        if (!raise(X_IE)) {
          setST(0, INDEFINITE);
          f.top = (f.top - 1) & 7;
          setST(0, INDEFINITE);
        }
        break;
      }
      int e = ST(0).se & 0x7fff;
      if (e != 0x7fff && e >= 16383 + 63) {
        f.cc |= SW_C2;    // too big
        break;
      }
      f.cc &= ~SW_C2;
      if (ftan(ST(0), res)) {
        setST(0, res);
        // tan(x) = ST(1) / ST(0)
        push(unpack(res).c == NaN ? res : CONSTANTS[0]);
      }
      break;
    }

    case 0xf3:  // FPATAN
      if (need(0) && need(1) && fatan(ST(1), ST(0), res)) {
        setST(1, res);
        pop();
      }
      break;

    case 0xf4:  // FXTRACT
    {
      if (!need(0))
        break;
      if (!isEmpty(7)) {
        if (!raise(X_IE)) {
          setST(0, INDEFINITE);
          f.top = (f.top - 1) & 7;
          setST(0, INDEFINITE);
        }
        break;
      }
      F80 v = ST(0);
      Num n = unpack(v);
      if (n.c == NaN || n.c == Inf) {
        if (raise(X_IE))
          break;
        if (n.c == Inf)
          v = INDEFINITE;
        setST(0, v);
        push(v);
      } else if (n.c == Zero) {
        // both zero, with the sign of the operand
        setST(0, packZero(n.s));
        push(packZero(n.s));
      } else {
        if (n.den && raise(X_DE))
          break;
        setST(0, fromInteger(n.e));
        n.e = 0;
        push(packExact(n));
      }
      break;
    }

    case 0xf6:  // FDECSTP
      f.top = (f.top - 1) & 7;
      break;

    case 0xf7:  // FINCSTP
      f.top = (f.top + 1) & 7;
      break;

    case 0xf8:  // FPREM
      if (need(0) && need(1) && remainder(ST(0), ST(1), res))
        setST(0, res);
      break;

    case 0xfa:  // FSQRT
      if (need(0) && sqrt(ST(0), res))
        setST(0, res);
      break;

    case 0xfc:  // FRNDINT
      if (need(0) && roundToInteger(ST(0), res))
        setST(0, res);
      break;

    case 0xfd:  // FSCALE
      if (need(0) && need(1) && scale(ST(0), ST(1), res))
        setST(0, res);
      break;

  }
}


static void executeReg(uint8_t opcode, uint8_t modrm)
{
  int const op = (modrm >> 3) & 7;
  int const i  = modrm & 7;

  switch (opcode) {

    case 0xd8:  // op ST, ST(i)
    case 0xdc:  // op ST(i), ST
    case 0xde:  // op ST(i), ST and pop
    {
      if (opcode == 0xde && op == 3 && modrm != 0xd9)
        break;
      if (!need(0) || !need(i))
        break;
      if (op == 2 || op == 3) {
        // FCOM, FCOMP (DE D0+i too), FCOMPP (DE D9)
        opCompare(ST(i), opcode == 0xde ? op - 1 : op - 2);
        break;
      }
      // the second byte of subtract and divide is swapped in the DC and DE forms: the operation is the same
      F80 res;
      if (arith(op, ST(0), ST(i), res)) {
        setST(opcode == 0xd8 ? 0 : i, res);
        if (opcode == 0xde)
          pop();
      }
      break;
    }

    case 0xd9:
      switch (op) {
        case 0:   // FLD ST(i)
          if (need(i)) {
            F80 v = ST(i);
            push(v);
          }
          break;
        case 1:   // FXCH
          opExchange(i);
          break;
        case 3:   // FSTP (alias)
          opStore(i, true);
          break;
        case 2:   // FNOP
          break;
        default:
          opD9(modrm);
          break;
      }
      break;

    case 0xdb:
      switch (modrm) {
        case 0xe0:  // FENI
          if (f.model == i8087::Model::i8087)
            f.cw &= ~CW_IEM;
          break;
        case 0xe1:  // FDISI
          if (f.model == i8087::Model::i8087)
            f.cw |= CW_IEM;
          break;
        case 0xe2:  // FCLEX
          f.exc = 0;
          break;
        case 0xe3:  // FINIT
          init();
          break;
        case 0xe4:  // FSETPM
          if (f.model == i8087::Model::i80287)
            f.pmode = true;
          break;
      }
      break;

    case 0xdd:
    case 0xdf:
      switch (op) {
        case 0:   // FFREE, FFREE and pop (DF, alias)
          f.used &= ~(1 << phys(i));
          if (opcode == 0xdf)
            pop();
          break;
        case 1:   // FXCH (alias)
          opExchange(i);
          break;
        case 2:   // FST ST(i), FSTP (DF, alias)
        case 3:   // FSTP ST(i)
          opStore(i, op == 3 || opcode == 0xdf);
          break;
      }
      break;

  }
}


// returns false when the memory operand must not be written
static bool executeMem(uint8_t opcode, uint8_t modrm, uint8_t * data)
{
  int const op = (modrm >> 3) & 7;

  switch (opcode) {

    // op ST, memory
    case 0xd8:    // single
    case 0xda:    // 32 bit integer
    case 0xdc:    // double
    case 0xde:    // 16 bit integer
    {
      bool den = false;
      F80 b;
      if (opcode == 0xda)
        b = fromInteger((int32_t)get32(data));
      else if (opcode == 0xde)
        b = fromInteger((int16_t)get16(data));
      else
        b = loadReal(data, opcode == 0xdc, den);
      if (!need(0) || (den && raise(X_DE)))
        break;
      F80 res;
      if (op == 2 || op == 3)
        opCompare(b, op - 2);
      else if (arith(op, ST(0), b, res))
        setST(0, res);
      break;
    }

    case 0xd9:
      switch (op) {
        case 4:   // FLDENV
          loadEnv(data);
          return true;
        case 5:   // FLDCW
          f.cw = get16(data);
          return true;
        case 6:   // FSTENV: then all the exceptions are masked
          storeEnv(data);
          f.cw |= 0x3f;
          return true;
        case 7:   // FSTCW
          put16(data, f.cw);
          return true;
      }
      // fall through
    case 0xdd:
      switch (op) {
        case 0:   // FLD
        {
          bool den;
          F80 v = loadReal(data, opcode == 0xdd, den);
          if (!den || !raise(X_DE))
            push(v);
          return true;
        }
        case 2:   // FST
        case 3:   // FSTP
          if (!need(0) || !storeReal(data, opcode == 0xdd, ST(0)))
            return false;
          if (op == 3)
            pop();
          return true;
        case 4:   // FRSTOR
          loadEnv(data);
          for (int i = 0; i < 8; ++i)
            ST(i) = get80(data + 14 + i * 10);
          return true;
        case 6:   // FSAVE
          storeEnv(data);
          for (int i = 0; i < 8; ++i)
            put80(data + 14 + i * 10, ST(i));
          init();
          return true;
        case 7:   // FSTSW
          put16(data, i8087::statusWord());
          return true;
      }
      break;

    case 0xdb:
    case 0xdf:
      switch (op) {
        case 0:   // FILD 32, FILD 16
          push(fromInteger(opcode == 0xdb ? (int32_t)get32(data) : (int16_t)get16(data)));
          break;
        case 2:   // FIST
        case 3:   // FISTP
          if (!need(0) || !storeInteger(data, opcode == 0xdb ? 4 : 2, ST(0)))
            return false;
          if (op == 3)
            pop();
          break;
        case 4:   // FBLD
          if (opcode == 0xdf)
            push(loadBCD(data));
          break;
        case 5:   // FLD 80, FILD 64
          push(opcode == 0xdb ? get80(data) : fromInteger((int64_t)get64(data)));
          break;
        case 6:   // FBSTP
          if (opcode == 0xdf) {
            if (!need(0) || !storeBCD(data, ST(0)))
              return false;
            pop();
          }
          break;
        case 7:   // FSTP 80, FISTP 64
          if (!need(0))
            return false;
          if (opcode == 0xdb)
            put80(data, ST(0));
          else if (!storeInteger(data, 8, ST(0)))
            return false;
          pop();
          break;
      }
      break;

  }
  return true;
}


// control instructions don't change the instruction and operand addresses
static bool isControl(uint8_t opcode, uint8_t modrm)
{
  if (modrm >= 0xc0)
    return opcode == 0xdb || (opcode == 0xdf && modrm >= 0xe0);
  int op = (modrm >> 3) & 7;
  return (opcode == 0xd9 && op >= 4) || (opcode == 0xdd && op >= 4);
}



/////////////////////////////////////////////////////////////////////////////
// Public interface


void i8087::setModel(Model model)
{
  f.model = model;
  reset();
}


i8087::Model i8087::model()       { return f.model; }

bool i8087::installed()           { return f.model != Model::None; }

uint16_t i8087::controlWord()     { return f.cw; }

bool i8087::interruptRequest()    { return f.intLine; }


void i8087::setInterruptCallback(void * context, InterruptCallback callback)
{
  f.context  = context;
  f.callback = callback;
}


void i8087::reset()
{
  memset(f.r, 0, sizeof(f.r));
  init();
  f.pmode   = false;
  f.intLine = false;
}


uint16_t i8087::statusWord()
{
  return f.exc | (f.exc & ~f.cw & 0x3f ? SW_ES : 0) | f.cc | (f.top << 11);
}


void i8087::setPointers(uint16_t codeSeg, uint16_t codeOffset, uint16_t dataSeg, uint16_t dataOffset)
{
  f.newCS = codeSeg;
  f.newIP = codeOffset;
  f.newDS = dataSeg;
  f.newDP = dataOffset;
}


int i8087::memOperand(uint8_t opcode, uint8_t modrm)
{
  static const int8_t SIZE[8][8] = {
    { 4,  4,  4,  4,  4,  4,   4,   4 },     // D8: single
    { 4,  0, -4, -4, 14,  2, -14,  -2 },     // D9: FLD, -, FST, FSTP, FLDENV, FLDCW, FSTENV, FSTCW
    { 4,  4,  4,  4,  4,  4,   4,   4 },     // DA: 32 bit integer
    { 4,  0, -4, -4,  0, 10,   0, -10 },     // DB: FILD, -, FIST, FISTP, -, FLD 80, -, FSTP 80
    { 8,  8,  8,  8,  8,  8,   8,   8 },     // DC: double
    { 8,  0, -8, -8, 94,  0, -94,  -2 },     // DD: FLD, -, FST, FSTP, FRSTOR, -, FSAVE, FSTSW
    { 2,  2,  2,  2,  2,  2,   2,   2 },     // DE: 16 bit integer
    { 2,  0, -2, -2, 10,  8, -10,  -8 },     // DF: FILD, -, FIST, FISTP, FBLD, FILD 64, FBSTP, FISTP 64
  };
  return SIZE[opcode & 7][(modrm >> 3) & 7];
}


bool i8087::execute(uint8_t opcode, uint8_t modrm, uint8_t * data)
{
  if (!isControl(opcode, modrm)) {
    f.opcode = ((opcode & 7) << 8) | modrm;
    f.cs = f.newCS;
    f.ip = f.newIP;
    if (modrm < 0xc0) {
      f.ds = f.newDS;
      f.dp = f.newDP;
    }
  }

  bool r = true;
  if (modrm >= 0xc0)
    executeReg(opcode, modrm);
  else
    r = executeMem(opcode, modrm, data);

  bool line = (f.exc & ~f.cw & 0x3f) && (f.model == Model::i80287 || (f.cw & CW_IEM) == 0);
  bool edge = line && !f.intLine;
  f.intLine = line;
  if (edge && f.callback)
    f.callback(f.context);
  return r;
}



}   // namespace fabgl
