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


// Correction of a defect of picolibc, the C library of ESP-IDF 6.1.1.
//
// fwrite() may leave the buffer of a FILE (128 bytes) completely full. The function that adds a single character, used by
// fprintf(), fputc() and fputs(), looks at the free space only after having stored it: in that case it writes one byte out of
// the buffer, and the program crashes later, in another place, because the heap is damaged.
// GCC turns fprintf() and fputs() of a constant text into fwrite(), so a file written only with fprintf() is affected too.
//
// The linker redirects here every use of that function (option --wrap in CMakeLists.txt), as ESP-IDF itself does for
// setvbuf(): a full buffer is written to the file before adding the character. It applies to the whole application, and it
// does nothing if the library gets corrected.


#include "sdkconfig.h"


#if CONFIG_LIBC_PICOLIBC


#include <stdio.h>


extern "C" {


#include <stdio-bufio.h>  // made for C only


int __real___bufio_put(char c, FILE * f);


// the caller holds the lock of the file
int __wrap___bufio_put(char c, FILE * f)
{
  auto bf = (struct __file_bufio *) f;
  if (bf->dir == __SWR && bf->buf && bf->len >= bf->size && __bufio_flush_locked(f) < 0)
    return EOF;
  return __real___bufio_put(c, f);
}


}


#endif  // CONFIG_LIBC_PICOLIBC
