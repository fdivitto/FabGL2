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

// A song: the chords recognized while the metronome was playing, one position per beat

#pragma once

#include <stdint.h>
#include <stdio.h>

#include <vector>

#include "devdrivers/chordrecognizer.h"

using fabgl::Chord;
using fabgl::ChordRecognizer;
using fabgl::ChordStyle;
using fabgl::ChordType;


// time signatures
struct Meter {
  uint8_t beats;
  uint8_t unit;      // 4 = quarter note, 8 = eighth note
  uint8_t group;     // beats between two accents
};

static constexpr Meter Meters[] = { { 2, 4, 2 }, { 3, 4, 3 }, { 4, 4, 4 }, { 5, 4, 5 }, { 6, 8, 3 }, { 7, 8, 7 }, { 12, 8, 3 } };
static constexpr int   MetersCount = sizeof(Meters) / sizeof(Meters[0]);


struct SongChord {
  int   beat;        // from the first beat of the first bar
  Chord chord;
};


struct Song {

  static constexpr int MAXCHORDS = 1000;

  int                    number = 0;     // 0 = not saved
  int                    bpm    = 120;
  int                    meter  = 2;     // index in Meters
  int                    bars   = 0;
  std::vector<SongChord> chords;         // sorted by beat, a chord lasts until the next one

  void clear() { number = 0; bars = 0; chords.clear(); }

  int beatsPerBar() const { return Meters[meter].beats; }

  // adds the chord of a beat (from the last chord on): replaces the one already there, skips repetitions
  void add(int beat, Chord const & chord);

  // chord that starts on a beat, nullptr = none
  Chord const * at(int beat) const;

  // chords that start in a bar
  int countInBar(int bar) const;

  // false for the empty bars at the beginning
  bool hasChordBefore(int bar) const;

  // end of the recording: number of bars from the last beat played, without empty bars at the end
  void close(int lastBeat);


  // the same song with ChordRecognizer::simplify() applied to the chords, repetitions removed
  Song simplified() const;

  bool write(FILE * file) const;
  bool read(FILE * file);

  // exports. "title" is UTF-8
  void writeText(FILE * file, char const * title, bool italian) const;
  void writeMusicXML(FILE * file, char const * title) const;
  void writePDF(FILE * file, char const * title, bool italian) const;
};
