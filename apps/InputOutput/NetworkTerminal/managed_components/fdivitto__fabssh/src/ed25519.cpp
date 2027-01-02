/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
  All rights reserved.


* Please contact fdivitto2013@gmail.com if you need a commercial license.


* This library and related software is available under GPL v3.

  FabSSH is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  FabSSH is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with FabSSH.  If not, see <https://www.gnu.org/licenses/>.
 */


#include <string.h>

#include "psa/crypto.h"
#include "mbedtls/platform_util.h"

#include "ed25519.h"


// Field elements are 8 words of 32 bit, little endian, partially reduced (any value below 2^256): the 32x32->64
// multiplier of the ESP32 makes this faster than the representations with unsaturated limbs.
// There are no branches and no table lookups which depend on secret data.


namespace fabssh {


struct Fe {
  uint32_t v[8];
};


// extended coordinates: x = X/Z, y = Y/Z, x*y = T/Z
struct Point {
  Fe X, Y, Z, T;
};


static const Fe FE_ZERO   = { { 0, 0, 0, 0, 0, 0, 0, 0 } };
static const Fe FE_ONE    = { { 1, 0, 0, 0, 0, 0, 0, 0 } };
static const Fe FE_D      = { { 0x135978a3, 0x75eb4dca, 0x4141d8ab, 0x00700a4d, 0x7779e898, 0x8cc74079, 0x2b6ffe73, 0x52036cee } };
static const Fe FE_2D     = { { 0x26b2f159, 0xebd69b94, 0x8283b156, 0x00e0149a, 0xeef3d130, 0x198e80f2, 0x56dffce7, 0x2406d9dc } };
static const Fe FE_SQRTM1 = { { 0x4a0ea0b0, 0xc4ee1b27, 0xad2fe478, 0x2f431806, 0x3dfbd7a7, 0x2b4d0099, 0x4fc1df0b, 0x2b832480 } };

static const Point BASE = {
  { { 0x8f25d51a, 0xc9562d60, 0x9525a7b2, 0x692cc760, 0xfdd6dc5c, 0xc0a4e231, 0xcd6e53fe, 0x216936d3 } },
  { { 0x66666658, 0x66666666, 0x66666666, 0x66666666, 0x66666666, 0x66666666, 0x66666666, 0x66666666 } },
  { { 1, 0, 0, 0, 0, 0, 0, 0 } },
  { { 0xa5b7dda3, 0x6dde8ab3, 0x775152f5, 0x20f09f80, 0x64abe37d, 0x66ea4e8e, 0xd78b7665, 0x67875f0f } },
};

// order of the base point
static const uint32_t ORDER[8] = { 0x5cf5d3ed, 0x5812631a, 0xa2f79cd6, 0x14def9de, 0x00000000, 0x00000000, 0x00000000, 0x10000000 };


///////////////////////////////////////////////////////////////////////////////////
// Field arithmetic, modulo 2^255 - 19


// r += value * 38 (2^256 = 38), value is small
static void feFold(Fe & r, uint32_t value)
{
  for (int pass = 0; pass < 2; ++pass) {
    uint64_t c = (uint64_t) value * 38;
    for (int i = 0; i < 8; ++i) {
      c += r.v[i];
      r.v[i] = (uint32_t) c;
      c >>= 32;
    }
    value = (uint32_t) c;
  }
}


static void feAdd(Fe & r, Fe const & a, Fe const & b)
{
  uint64_t c = 0;
  for (int i = 0; i < 8; ++i) {
    c += (uint64_t) a.v[i] + b.v[i];
    r.v[i] = (uint32_t) c;
    c >>= 32;
  }
  feFold(r, (uint32_t) c);
}


static void feSub(Fe & r, Fe const & a, Fe const & b)
{
  uint32_t borrow = 0;
  for (int i = 0; i < 8; ++i) {
    uint64_t d = (uint64_t) a.v[i] - b.v[i] - borrow;
    r.v[i] = (uint32_t) d;
    borrow = (uint32_t)(d >> 32) & 1;
  }
  for (int pass = 0; pass < 2; ++pass) {
    uint32_t sub = borrow * 38;
    borrow = 0;
    for (int i = 0; i < 8; ++i) {
      uint64_t d = (uint64_t) r.v[i] - sub - borrow;
      r.v[i] = (uint32_t) d;
      borrow = (uint32_t)(d >> 32) & 1;
      sub = 0;
    }
  }
}


static void feMul(Fe & r, Fe const & a, Fe const & b)
{
  uint32_t t[16] = { 0 };
  for (int i = 0; i < 8; ++i) {
    uint64_t c = 0;
    uint32_t ai = a.v[i];
    for (int j = 0; j < 8; ++j) {
      c += (uint64_t) ai * b.v[j] + t[i + j];
      t[i + j] = (uint32_t) c;
      c >>= 32;
    }
    t[i + 8] = (uint32_t) c;
  }
  uint64_t c = 0;
  for (int i = 0; i < 8; ++i) {
    c += (uint64_t) t[i + 8] * 38 + t[i];
    r.v[i] = (uint32_t) c;
    c >>= 32;
  }
  feFold(r, (uint32_t) c);
}


static inline void feSqr(Fe & r, Fe const & a)
{
  feMul(r, a, a);
}


static void feSqrN(Fe & r, Fe const & a, int n)
{
  r = a;
  while (n-- > 0)
    feSqr(r, r);
}


// a^(2^250 - 1), and a^11
static void fePow250(Fe & r, Fe & a11, Fe const & a)
{
  Fe t, a2, a9, p5, p10, p20, p50, p100;
  feSqr(a2, a);
  feSqrN(t, a2, 2);
  feMul(a9, t, a);
  feMul(a11, a9, a2);
  feSqr(t, a11);
  feMul(p5, t, a9);         // 2^5 - 1
  feSqrN(t, p5, 5);
  feMul(p10, t, p5);        // 2^10 - 1
  feSqrN(t, p10, 10);
  feMul(p20, t, p10);       // 2^20 - 1
  feSqrN(t, p20, 20);
  feMul(t, t, p20);         // 2^40 - 1
  feSqrN(t, t, 10);
  feMul(p50, t, p10);       // 2^50 - 1
  feSqrN(t, p50, 50);
  feMul(p100, t, p50);      // 2^100 - 1
  feSqrN(t, p100, 100);
  feMul(t, t, p100);        // 2^200 - 1
  feSqrN(t, t, 50);
  feMul(r, t, p50);         // 2^250 - 1
}


// a^(p - 2)
static void feInvert(Fe & r, Fe const & a)
{
  Fe t, a11;
  fePow250(t, a11, a);
  feSqrN(t, t, 5);
  feMul(r, t, a11);
}


// a^((p - 5) / 8)
static void fePow2523(Fe & r, Fe const & a)
{
  Fe t, a11;
  fePow250(t, a11, a);
  feSqrN(t, t, 2);
  feMul(r, t, a);
}


// full reduction, little endian bytes
static void feToBytes(uint8_t out[32], Fe const & a)
{
  Fe t = a;
  // bit 255 = 19
  for (int pass = 0; pass < 2; ++pass) {
    uint64_t c = (uint64_t)(t.v[7] >> 31) * 19;
    t.v[7] &= 0x7fffffff;
    for (int i = 0; i < 8; ++i) {
      c += t.v[i];
      t.v[i] = (uint32_t) c;
      c >>= 32;
    }
  }
  // now t < 2^255: subtract p when t >= p, that is when t + 19 overflows 2^255
  Fe u;
  uint64_t c = 19;
  for (int i = 0; i < 8; ++i) {
    c += t.v[i];
    u.v[i] = (uint32_t) c;
    c >>= 32;
  }
  uint32_t mask = 0 - (u.v[7] >> 31);
  u.v[7] &= 0x7fffffff;
  for (int i = 0; i < 8; ++i) {
    uint32_t w = (t.v[i] & ~mask) | (u.v[i] & mask);
    out[i * 4 + 0] = (uint8_t) w;
    out[i * 4 + 1] = (uint8_t)(w >> 8);
    out[i * 4 + 2] = (uint8_t)(w >> 16);
    out[i * 4 + 3] = (uint8_t)(w >> 24);
  }
}


static uint32_t loadLE(uint8_t const * p)
{
  return p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24);
}


// bit 255 is ignored
static void feFromBytes(Fe & r, uint8_t const in[32])
{
  for (int i = 0; i < 8; ++i)
    r.v[i] = loadLE(in + i * 4);
  r.v[7] &= 0x7fffffff;
}


static bool feEqual(Fe const & a, Fe const & b)
{
  uint8_t ba[32], bb[32];
  feToBytes(ba, a);
  feToBytes(bb, b);
  return memcmp(ba, bb, 32) == 0;
}


static int feParity(Fe const & a)
{
  uint8_t b[32];
  feToBytes(b, a);
  return b[0] & 1;
}


///////////////////////////////////////////////////////////////////////////////////
// Points of the curve -x^2 + y^2 = 1 + d*x^2*y^2


// complete addition law: valid also for doubling and for the neutral element
static void pointAdd(Point & r, Point const & p, Point const & q)
{
  Fe a, b, c, d, e, f, g, h, t;
  feSub(a, p.Y, p.X);
  feSub(t, q.Y, q.X);
  feMul(a, a, t);
  feAdd(b, p.X, p.Y);
  feAdd(t, q.X, q.Y);
  feMul(b, b, t);
  feMul(c, p.T, q.T);
  feMul(c, c, FE_2D);
  feMul(d, p.Z, q.Z);
  feAdd(d, d, d);
  feSub(e, b, a);
  feSub(f, d, c);
  feAdd(g, d, c);
  feAdd(h, b, a);
  feMul(r.X, e, f);
  feMul(r.Y, h, g);
  feMul(r.Z, g, f);
  feMul(r.T, e, h);
}


static void pointDouble(Point & r, Point const & p)
{
  Fe a, b, c, e, f, g, h, t;
  feSqr(a, p.X);
  feSqr(b, p.Y);
  feSqr(c, p.Z);
  feAdd(c, c, c);
  feAdd(h, a, b);
  feAdd(t, p.X, p.Y);
  feSqr(t, t);
  feSub(e, h, t);
  feSub(g, a, b);
  feAdd(f, c, g);
  feMul(r.X, e, f);
  feMul(r.Y, g, h);
  feMul(r.Z, f, g);
  feMul(r.T, e, h);
}


static void pointSwap(Point & a, Point & b, uint32_t swap)
{
  uint32_t mask = 0 - swap;
  Fe * fa[4] = { &a.X, &a.Y, &a.Z, &a.T };
  Fe * fb[4] = { &b.X, &b.Y, &b.Z, &b.T };
  for (int k = 0; k < 4; ++k)
    for (int i = 0; i < 8; ++i) {
      uint32_t t = mask & (fa[k]->v[i] ^ fb[k]->v[i]);
      fa[k]->v[i] ^= t;
      fb[k]->v[i] ^= t;
    }
}


// r = scalar * p (Montgomery ladder, constant time)
static void pointMul(Point & r, Point const & p, uint8_t const scalar[32])
{
  Point q = p;
  r = { FE_ZERO, FE_ONE, FE_ONE, FE_ZERO };
  for (int i = 255; i >= 0; --i) {
    uint32_t bit = (scalar[i >> 3] >> (i & 7)) & 1;
    pointSwap(r, q, bit);
    pointAdd(q, q, r);
    pointDouble(r, r);
    pointSwap(r, q, bit);
  }
  mbedtls_platform_zeroize(&q, sizeof(q));
}


static void pointToBytes(uint8_t out[32], Point const & p)
{
  Fe zi, x, y;
  feInvert(zi, p.Z);
  feMul(x, p.X, zi);
  feMul(y, p.Y, zi);
  feToBytes(out, y);
  out[31] ^= feParity(x) << 7;
}


// decodes the point and changes its sign: r = -p
static bool pointNegFromBytes(Point & r, uint8_t const in[32])
{
  // y must be fully reduced
  uint8_t check[32];
  feFromBytes(r.Y, in);
  feToBytes(check, r.Y);
  check[31] |= in[31] & 0x80;
  if (memcmp(check, in, 32) != 0)
    return false;

  // x = u*v^3 * (u*v^7)^((p-5)/8), with u = y^2 - 1, v = d*y^2 + 1
  Fe u, v, v3, t, vx2;
  r.Z = FE_ONE;
  feSqr(t, r.Y);
  feSub(u, t, FE_ONE);
  feMul(v, t, FE_D);
  feAdd(v, v, FE_ONE);
  feSqr(v3, v);
  feMul(v3, v3, v);
  feSqr(t, v3);
  feMul(t, t, v);
  feMul(t, t, u);
  fePow2523(t, t);
  feMul(t, t, v3);
  feMul(r.X, t, u);

  feSqr(vx2, r.X);
  feMul(vx2, vx2, v);
  if (!feEqual(vx2, u)) {
    feMul(r.X, r.X, FE_SQRTM1);
    feSqr(vx2, r.X);
    feMul(vx2, vx2, v);
    if (!feEqual(vx2, u))
      return false;
  }

  int sign = in[31] >> 7;
  if (feEqual(r.X, FE_ZERO) && sign)
    return false;
  if (feParity(r.X) == sign)
    feSub(r.X, FE_ZERO, r.X);
  feMul(r.T, r.X, r.Y);
  return true;
}


///////////////////////////////////////////////////////////////////////////////////
// Scalars, modulo the order of the base point


// r = value mod ORDER, value = 16 words (little endian). Constant time.
static void scalarReduce(uint8_t r[32], uint32_t const value[16])
{
  uint32_t rem[8] = { 0 };
  for (int i = 511; i >= 0; --i) {
    // rem < ORDER < 2^253: the shift doesn't overflow
    uint32_t in = (value[i >> 5] >> (i & 31)) & 1;
    for (int k = 0; k < 8; ++k) {
      uint32_t out = rem[k] >> 31;
      rem[k] = (rem[k] << 1) | in;
      in = out;
    }
    uint32_t sub[8];
    uint32_t borrow = 0;
    for (int k = 0; k < 8; ++k) {
      uint64_t d = (uint64_t) rem[k] - ORDER[k] - borrow;
      sub[k] = (uint32_t) d;
      borrow = (uint32_t)(d >> 32) & 1;
    }
    uint32_t keep = 0 - borrow;
    for (int k = 0; k < 8; ++k)
      rem[k] = (rem[k] & keep) | (sub[k] & ~keep);
  }
  for (int i = 0; i < 32; ++i)
    r[i] = (uint8_t)(rem[i >> 2] >> ((i & 3) * 8));
  mbedtls_platform_zeroize(rem, sizeof(rem));
}


static void scalarFromHash(uint8_t r[32], uint8_t const hash[64])
{
  uint32_t w[16];
  for (int i = 0; i < 16; ++i)
    w[i] = loadLE(hash + i * 4);
  scalarReduce(r, w);
  mbedtls_platform_zeroize(w, sizeof(w));
}


// r = a * b + c
static void scalarMulAdd(uint8_t r[32], uint8_t const a[32], uint8_t const b[32], uint8_t const c[32])
{
  uint32_t t[16] = { 0 };
  for (int i = 0; i < 8; ++i)
    t[i] = loadLE(c + i * 4);
  for (int i = 0; i < 8; ++i) {
    uint64_t carry = 0;
    uint32_t ai = loadLE(a + i * 4);
    for (int j = 0; j < 8; ++j) {
      carry += (uint64_t) ai * loadLE(b + j * 4) + t[i + j];
      t[i + j] = (uint32_t) carry;
      carry >>= 32;
    }
    // no overflow: a * b + c < 2^512
    for (int k = i + 8; k < 16; ++k) {
      carry += t[k];
      t[k] = (uint32_t) carry;
      carry >>= 32;
    }
  }
  scalarReduce(r, t);
  mbedtls_platform_zeroize(t, sizeof(t));
}


static bool scalarIsReduced(uint8_t const s[32])
{
  for (int i = 7; i >= 0; --i) {
    uint32_t w = loadLE(s + i * 4);
    if (w != ORDER[i])
      return w < ORDER[i];
  }
  return false;
}


///////////////////////////////////////////////////////////////////////////////////
// Signatures


// SHA-512 of up to three blocks
static bool sha512(uint8_t out[64], void const * a, size_t alen, void const * b, size_t blen, void const * c, size_t clen)
{
  size_t len = 0;
  psa_hash_operation_t op = PSA_HASH_OPERATION_INIT;
  bool ok = psa_crypto_init() == PSA_SUCCESS &&
            psa_hash_setup(&op, PSA_ALG_SHA_512) == PSA_SUCCESS &&
            (alen == 0 || psa_hash_update(&op, (uint8_t const *) a, alen) == PSA_SUCCESS) &&
            (blen == 0 || psa_hash_update(&op, (uint8_t const *) b, blen) == PSA_SUCCESS) &&
            (clen == 0 || psa_hash_update(&op, (uint8_t const *) c, clen) == PSA_SUCCESS) &&
            psa_hash_finish(&op, out, 64, &len) == PSA_SUCCESS;
  if (!ok)
    psa_hash_abort(&op);
  return ok;
}


// secret scalar (first 32 bytes) and prefix (last 32 bytes)
static bool expandSeed(uint8_t out[64], uint8_t const seed[32])
{
  if (!sha512(out, seed, 32, nullptr, 0, nullptr, 0))
    return false;
  out[0]  &= 0xf8;
  out[31] &= 0x7f;
  out[31] |= 0x40;
  return true;
}


bool ed25519PublicKey(uint8_t const seed[32], uint8_t publicKey[32])
{
  uint8_t az[64];
  if (!expandSeed(az, seed))
    return false;
  Point p;
  pointMul(p, BASE, az);
  pointToBytes(publicKey, p);
  mbedtls_platform_zeroize(az, sizeof(az));
  mbedtls_platform_zeroize(&p, sizeof(p));
  return true;
}


bool ed25519Sign(uint8_t const seed[32], uint8_t const publicKey[32], void const * message, size_t length, uint8_t signature[64])
{
  uint8_t az[64], hash[64], r[32], k[32];
  Point p;
  bool ok = false;
  if (expandSeed(az, seed) && sha512(hash, az + 32, 32, message, length, nullptr, 0)) {
    scalarFromHash(r, hash);
    pointMul(p, BASE, r);
    pointToBytes(signature, p);
    if (sha512(hash, signature, 32, publicKey, 32, message, length)) {
      scalarFromHash(k, hash);
      scalarMulAdd(signature + 32, k, az, r);
      ok = true;
    }
  }
  mbedtls_platform_zeroize(az, sizeof(az));
  mbedtls_platform_zeroize(hash, sizeof(hash));
  mbedtls_platform_zeroize(r, sizeof(r));
  mbedtls_platform_zeroize(&p, sizeof(p));
  return ok;
}


bool ed25519Verify(uint8_t const publicKey[32], void const * message, size_t length, uint8_t const signature[64])
{
  Point negA, sB, kA;
  uint8_t hash[64], k[32], check[32];
  if (!scalarIsReduced(signature + 32) || !pointNegFromBytes(negA, publicKey))
    return false;
  if (!sha512(hash, signature, 32, publicKey, 32, message, length))
    return false;
  // R = s*B - k*A
  scalarFromHash(k, hash);
  pointMul(sB, BASE, signature + 32);
  pointMul(kA, negA, k);
  pointAdd(sB, sB, kA);
  pointToBytes(check, sB);
  return memcmp(check, signature, 32) == 0;
}


} // end of namespace
