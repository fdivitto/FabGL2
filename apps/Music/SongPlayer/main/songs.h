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


// Songs included in the firmware, and names of the songs

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <string>


struct IncludedSong {
  char const *    title;
  char const *    author;
  uint8_t const * data;
  size_t          size;
  bool            module;      // MOD
};


extern IncludedSong const IncludedSongs[];
extern int const          IncludedSongsCount;

extern uint8_t const *    IncludedBank;
extern size_t const       IncludedBankSize;


// A song is identified by its path: "@name" for the included ones (title without spaces), else a file of the SD card

std::string          songPath(IncludedSong const & song);
IncludedSong const * includedSong(std::string const & path);      // nullptr = it is a file
std::string          songTitle(std::string const & path);
bool                 isModule(std::string const & path);


// UTF-8 text from the text of a song (often Latin-1), without control characters
std::string cleanText(char const * text);
