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

// Songs in the flash memory (SPIFFS) and exports to the SD card

#pragma once

#include <vector>

#include "song.h"


enum class ExportResult { Done, NoCard, Error };


class Storage {

public:

  void begin();

  // numbers of the saved songs, the last one first
  std::vector<int> const & songs() const { return m_songs; }

  // gives a number to a new song
  bool save(Song & song);
  bool load(int number, Song & song);
  bool remove(int number);

  // writes ChordFinder/song_NNN.txt, .musicxml and .pdf
  // useCard = false when the pins of the card are used by the microphone: only on the serial console
  ExportResult exportSong(Song const & song, char const * title, bool italian, bool useCard);

private:

  static void path(char * buffer, size_t size, int number);

  std::vector<int> m_songs;
  bool             m_mounted = false;
};
