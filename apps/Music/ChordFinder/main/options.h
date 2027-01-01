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


// Options of the application, and the texts that depend on them

#pragma once


#include "chordtext.h"
#include "song.h"
#include "texts.h"


struct Options {
  int language    = 0;
  int italian     = 0;     // names of the notes
  int source      = 0;     // 0 = one instrument, 1 = song
  int simplified  = 0;     // 1 = only major, minor, diminished and dominant seventh chords
  int followKey   = 0;     // 1 = the tonality of the last chords decides when two chords are almost equally likely
  int symbols     = 0;     // 0 = maj7 m7 m7(b5) dim7, 1 = triangle, minus...
  int sensitivity = 3;
  int volume      = 3;     // metronome
  int countIn     = 1;
  int bpm         = 90;
  int meter       = 2;
};

extern Options options;


inline char const * tr(T text)
{
  return Texts[(int) text][options.language];
}


// chords as they are shown: the songs always keep the complete ones, so the option can be changed at any time
inline fabgl::Chord shown(fabgl::Chord const & chord)
{
  return options.simplified ? fabgl::ChordRecognizer::simplify(chord) : chord;
}


inline Song shown(Song const & song)
{
  return options.simplified ? song.simplified() : song;
}


inline ChordText::Naming naming()
{
  return { options.italian != 0, options.symbols ? fabgl::ChordStyle::Symbols : fabgl::ChordStyle::Text };
}
