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


// Atari ST floppy disk images in MSA format (Magic Shadow Archiver): the tracks may be compressed. Read only: a track
// is decoded when one of its sectors is read, and kept until another track is needed


#include <stdint.h>
#include <stdio.h>


namespace st {


class MSAImage {

public:

  ~MSAImage();

  // file: open for reading, it must stay open. Returns nullptr if it isn't a valid MSA image
  static MSAImage * open(FILE * file);

  int sectors()                 { return m_sectors; }   // per track
  int sides()                   { return m_sides; }
  int tracks()                  { return m_tracks; }

  // reads a sector of 512 bytes (sector: from 1)
  bool read(int track, int side, int sector, uint8_t * dest);


private:

  static constexpr int MAX_SECTORS = 21;
  static constexpr int MAX_TRACKS  = 86;

  MSAImage(FILE * file);

  bool readIndex();
  bool decode(int index);

  FILE *    m_file;
  int       m_sectors;
  int       m_sides;
  int       m_tracks;
  uint32_t  m_pos[MAX_TRACKS * 2];      // position of the data of each track in the file, 0 = not in the image
  uint16_t  m_size[MAX_TRACKS * 2];     // size of these data
  uint8_t * m_data;                     // decoded track
  int       m_current;                  // its index, -1 = none
};


} // namespace st
