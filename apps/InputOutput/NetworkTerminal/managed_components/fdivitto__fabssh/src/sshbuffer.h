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


#pragma once


/**
 * @file
 *
 * @brief Internal: growable byte buffer and SSH binary encoding (RFC 4251, section 5)
 */


#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <string>

#include "mbedtls/platform_util.h"


namespace fabssh {


// Constant time comparison. Returns true when the buffers are equal.
inline bool equalCT(void const * a, void const * b, size_t len)
{
  auto pa = (uint8_t const volatile *) a;
  auto pb = (uint8_t const volatile *) b;
  uint8_t diff = 0;
  for (size_t i = 0; i < len; ++i)
    diff |= pa[i] ^ pb[i];
  return diff == 0;
}


// Growable buffer. When memory is not enough ok() becomes false, and the buffer stays usable but incomplete.
// The content is wiped before the memory is released.
class Buffer {

public:

  Buffer() { }
  ~Buffer() { release(); }

  Buffer(Buffer const &) = delete;
  Buffer & operator=(Buffer const &) = delete;

  bool ok() const                { return !m_failed; }
  uint8_t * data()               { return m_data; }
  uint8_t const * data() const   { return m_data; }
  size_t size() const            { return m_size; }
  size_t capacity() const        { return m_capacity; }

  void clear()                   { m_size = 0; m_failed = false; }

  void release() {
    if (m_data) {
      mbedtls_platform_zeroize(m_data, m_capacity);
      free(m_data);
    }
    m_data     = nullptr;
    m_size     = 0;
    m_capacity = 0;
    m_failed   = false;
  }

  void swap(Buffer & other) {
    std::swap(m_data, other.m_data);
    std::swap(m_size, other.m_size);
    std::swap(m_capacity, other.m_capacity);
    std::swap(m_failed, other.m_failed);
  }

  bool reserve(size_t capacity) {
    if (capacity <= m_capacity)
      return true;
    capacity = (capacity + 127) & ~(size_t)127;
    auto newData = (uint8_t *) malloc(capacity);
    if (!newData) {
      m_failed = true;
      return false;
    }
    if (m_data) {
      memcpy(newData, m_data, m_size);
      mbedtls_platform_zeroize(m_data, m_capacity);
      free(m_data);
    }
    m_data     = newData;
    m_capacity = capacity;
    return true;
  }

  // changes the size, new bytes are not initialized
  bool resize(size_t size) {
    if (!reserve(size))
      return false;
    m_size = size;
    return true;
  }

  // adds len bytes, returns the pointer to them (nullptr = out of memory)
  uint8_t * extend(size_t len) {
    if (m_size + len > m_capacity && !reserve(m_size + len + m_size / 2))
      return nullptr;
    auto p = m_data + m_size;
    m_size += len;
    return p;
  }

  void put(void const * src, size_t len) {
    if (len > 0) {
      auto p = extend(len);
      if (p)
        memcpy(p, src, len);
    }
  }

  void putU8(uint8_t value)      { put(&value, 1); }
  void putBool(bool value)       { putU8(value ? 1 : 0); }

  void putU32(uint32_t value) {
    uint8_t b[4] = { (uint8_t)(value >> 24), (uint8_t)(value >> 16), (uint8_t)(value >> 8), (uint8_t) value };
    put(b, 4);
  }

  void putString(void const * src, size_t len) {
    putU32((uint32_t) len);
    put(src, len);
  }

  void putString(char const * str)         { putString(str, strlen(str)); }
  void putString(std::string const & str)  { putString(str.data(), str.size()); }
  void putString(Buffer const & buf)       { putString(buf.data(), buf.size()); }

  // positive integer, from big endian bytes
  void putMPInt(uint8_t const * value, size_t len) {
    while (len > 0 && *value == 0) {
      ++value;
      --len;
    }
    bool pad = len > 0 && (*value & 0x80);
    putU32((uint32_t)(len + (pad ? 1 : 0)));
    if (pad)
      putU8(0);
    put(value, len);
  }

private:

  uint8_t * m_data     = nullptr;
  size_t    m_size     = 0;
  size_t    m_capacity = 0;
  bool      m_failed   = false;
};


// Slice of memory owned by someone else
struct Slice {
  uint8_t const * data = nullptr;
  size_t          size = 0;

  bool equals(char const * str) const { return size == strlen(str) && memcmp(data, str, size) == 0; }
  std::string str() const             { return std::string((char const *) data, size); }
};


// Decodes SSH binary data. Reading over the end returns zeros/empty slices, and makes ok() false.
class Reader {

public:

  Reader(void const * data, size_t size) : m_data((uint8_t const *) data), m_left(size), m_ok(true) { }
  Reader(Slice slice) : Reader(slice.data, slice.size) { }

  bool ok() const              { return m_ok; }
  size_t left() const          { return m_left; }
  uint8_t const * pos() const  { return m_data; }

  Slice getBytes(size_t len) {
    Slice r;
    if (!m_ok || len > m_left) {
      m_ok = false;
      return r;
    }
    r.data  = m_data;
    r.size  = len;
    m_data += len;
    m_left -= len;
    return r;
  }

  uint8_t getU8() {
    auto s = getBytes(1);
    return s.data ? s.data[0] : 0;
  }

  bool getBool() { return getU8() != 0; }

  uint32_t getU32() {
    auto s = getBytes(4);
    return s.data ? ((uint32_t) s.data[0] << 24) | ((uint32_t) s.data[1] << 16) | ((uint32_t) s.data[2] << 8) | s.data[3] : 0;
  }

  Slice getString() {
    uint32_t len = getU32();
    return getBytes(len);
  }

  // positive integer, without leading zeros. Negative values are an error.
  Slice getMPInt() {
    auto s = getString();
    if (s.size > 0 && (s.data[0] & 0x80)) {
      m_ok = false;
      return Slice();
    }
    while (s.size > 0 && s.data[0] == 0) {
      ++s.data;
      --s.size;
    }
    return s;
  }

private:

  uint8_t const * m_data;
  size_t          m_left;
  bool            m_ok;
};


} // end of namespace
