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


#include <stdlib.h>
#include <vector>

#include "esp_heap_caps.h"


/*
 * The internal RAM is short: the memory of the simulated computer, the assembled program and the history stay in PSRAM
 */


// filled with zeros, nullptr = no memory
inline void * bigAlloc(size_t size)
{
  void * p = heap_caps_calloc(1, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : calloc(1, size);
}


// memory used at every instruction: in the internal RAM, much faster, when there is room
inline void * fastAlloc(size_t size)
{
  void * p = heap_caps_calloc(1, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  return p ? p : bigAlloc(size);
}


template <typename T>
struct BigAllocator {
  using value_type = T;

  BigAllocator() = default;
  template <typename U> BigAllocator(BigAllocator<U> const &) { }

  T * allocate(size_t n) {
    void * p = heap_caps_malloc(n * sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p)
      p = malloc(n * sizeof(T));
    if (!p)
      abort();
    return (T *) p;
  }

  void deallocate(T * p, size_t) { heap_caps_free(p); }

  template <typename U> bool operator==(BigAllocator<U> const &) const { return true; }
  template <typename U> bool operator!=(BigAllocator<U> const &) const { return false; }
};


template <typename T> using BigVector = std::vector<T, BigAllocator<T>>;
