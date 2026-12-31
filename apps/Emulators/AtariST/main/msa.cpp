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


#include <stdlib.h>
#include <string.h>

#include "msa.h"


namespace st {


MSAImage::MSAImage(FILE * file)
  : m_file(file),
    m_sectors(0),
    m_sides(0),
    m_tracks(0),
    m_data(nullptr),
    m_current(-1)
{
  memset(m_pos, 0, sizeof(m_pos));
  memset(m_size, 0, sizeof(m_size));
}


MSAImage::~MSAImage()
{
  free(m_data);
}


MSAImage * MSAImage::open(FILE * file)
{
  auto image = new MSAImage(file);
  if (image->readIndex()) {
    image->m_data = (uint8_t *) malloc(image->m_sectors * 512);
    if (image->m_data)
      return image;
  }
  delete image;
  return nullptr;
}


// header: 0E0F, sectors per track, sides - 1, first track, last track. Then each track: size of its data and the data
// (words are big endian)
bool MSAImage::readIndex()
{
  uint8_t h[10];
  if (fseek(m_file, 0, SEEK_END))
    return false;
  long fileSize = ftell(m_file);
  if (fseek(m_file, 0, SEEK_SET) || fread(h, 1, sizeof(h), m_file) != sizeof(h) || h[0] != 0x0e || h[1] != 0x0f)
    return false;
  m_sectors = h[2] << 8 | h[3];
  m_sides   = (h[4] << 8 | h[5]) + 1;
  int first = h[6] << 8 | h[7];
  m_tracks  = (h[8] << 8 | h[9]) + 1;
  if (m_sectors < 1 || m_sectors > MAX_SECTORS || m_sides > 2 || m_tracks > MAX_TRACKS || first >= m_tracks)
    return false;

  long pos = sizeof(h);
  for (int i = first * m_sides; i < m_tracks * m_sides; ++i) {
    uint8_t s[2];
    if (fseek(m_file, pos, SEEK_SET) || fread(s, 1, 2, m_file) != 2)
      return false;
    int size  = s[0] << 8 | s[1];
    m_pos[i]  = pos + 2;
    m_size[i] = size;
    pos      += 2 + size;
    if (size == 0 || size > m_sectors * 512 || pos > fileSize)
      return false;
  }
  return true;
}


// a track as long as its sectors isn't compressed. Otherwise E5, value, count (16 bit) = a run of bytes
bool MSAImage::decode(int index)
{
  m_current = -1;
  int length = m_sectors * 512;
  int left   = m_size[index];
  if (!m_pos[index] || fseek(m_file, m_pos[index], SEEK_SET))
    return false;
  if (left == length) {
    if (fread(m_data, 1, length, m_file) != (size_t) length)
      return false;
  } else {
    uint8_t buffer[512];
    int     count = 0, next = 0;
    // next byte of the file, -1 at the end of the track
    auto get = [&]() -> int {
      if (next == count) {
        count = left < (int) sizeof(buffer) ? left : (int) sizeof(buffer);
        next  = 0;
        if (count == 0 || fread(buffer, 1, count, m_file) != (size_t) count) {
          count = left = 0;
          return -1;
        }
        left -= count;
      }
      return buffer[next++];
    };
    int out = 0;
    while (out < length) {
      int value = get();
      int run   = 1;
      if (value == 0xe5) {
        value  = get();
        int hi = get();
        int lo = get();
        if (lo < 0)
          return false;
        run = hi << 8 | lo;
      }
      if (value < 0 || run > length - out)
        return false;
      memset(m_data + out, value, run);
      out += run;
    }
  }
  m_current = index;
  return true;
}


bool MSAImage::read(int track, int side, int sector, uint8_t * dest)
{
  if (track < 0 || track >= m_tracks || side < 0 || side >= m_sides || sector < 1 || sector > m_sectors)
    return false;
  int index = track * m_sides + side;
  if (index != m_current && !decode(index))
    return false;
  memcpy(dest, m_data + (sector - 1) * 512, 512);
  return true;
}


} // namespace st
