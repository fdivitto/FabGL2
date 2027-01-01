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

// Names of chords and notes drawn with FabTouch: large root, smaller and raised quality, musical accidentals

#pragma once

#include <stdint.h>

#include "touch/ftrender.h"
#include "devdrivers/chordrecognizer.h"


class ChordText {

public:

  // how the names are written
  struct Naming {
    bool              italian = false;
    fabgl::ChordStyle style   = fabgl::ChordStyle::Text;
  };

  // sizes of the fonts, from the smallest
  enum Size { S15, S18, S22, S28, S36, S46, S60, S78, S100, S128, SizesCount };

  ChordText() { }

  // size = font of the root
  ChordText(fabgl::Chord const & chord, Naming const & naming, int size);

  // the largest size, not above maxSize, that fits. It measures the name several times: not for draw(), that FabTouch calls
  // for each strip of the screen
  static ChordText fit(fabgl::Chord const & chord, Naming const & naming, int maxSize, int width, int height);

  bool valid() const { return m_chord.valid(); }
  int  size() const  { return m_size; }
  int  width() const { return m_width; }

  // returns the width. y = baseline of the root
  int draw(fabgl::touch::Painter & painter, int x, int y, fabgl::touch::RGB565 color) const;

  // note name, with musical accidentals. y = baseline
  static int drawNote(fabgl::touch::Painter & painter, int x, int y, char const * name, int size, fabgl::touch::RGB565 color);
  static int noteWidth(char const * name, int size);

  static fabgl::touch::Font const & font(int size);

  // baseline of a name centered in a height
  static int baseline(int y, int height, int size) { return y + (height + font(size).size * 7 / 10) / 2; }

private:

  int run(fabgl::touch::Painter * painter, int x, int y, fabgl::touch::RGB565 color) const;

  fabgl::Chord m_chord;
  Naming       m_naming;
  uint8_t      m_size  = 0;
  int16_t      m_width = 0;
};
