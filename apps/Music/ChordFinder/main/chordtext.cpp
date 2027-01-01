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


#include <string.h>

#include "chordtext.h"
#include "chordfonts.h"


using fabgl::Chord;
using fabgl::ChordRecognizer;
using fabgl::touch::Font;
using fabgl::touch::Painter;
using fabgl::touch::RGB565;


static_assert(sizeof(ChordFonts) / sizeof(ChordFonts[0]) == ChordText::SizesCount);


// the ASCII signs of the chord names become musical signs
static void toMusic(char const * text, char * buffer, size_t size)
{
  size_t len = 0;
  for (; *text; ++text) {
    char const * sign = nullptr;
    switch (*text) {
      case 'b': sign = "\u266d"; break;
      case '#': sign = "\u266f"; break;
      case '^': sign = "\u25b3"; break;    // major seventh
      case '%': sign = "\u00f8"; break;    // half diminished
      case '*': sign = "\u00b0"; break;    // diminished
      case '-': sign = "\u2013"; break;    // minor
    }
    size_t n = sign ? strlen(sign) : 1;
    if (len + n >= size)
      break;
    memcpy(buffer + len, sign ? sign : text, n);
    len += n;
  }
  buffer[len] = 0;
}


// draws, or only measures when there is no painter. y = baseline
static int runText(Painter * painter, int x, int y, char const * text, Font const & font, RGB565 color, bool music)
{
  char buffer[40];
  if (music) {
    toMusic(text, buffer, sizeof(buffer));
    text = buffer;
  }
  return painter ? painter->text(x, y - font.ascent, text, font, color) : font.textWidth(text);
}


Font const & ChordText::font(int size)
{
  return ChordFonts[size < 0 ? 0 : (size >= SizesCount ? SizesCount - 1 : size)];
}


ChordText::ChordText(Chord const & chord, Naming const & naming, int size)
  : m_chord(chord), m_naming(naming), m_size(size < 0 ? 0 : (size >= SizesCount ? SizesCount - 1 : size))
{
  m_width = run(nullptr, 0, 0, 0);
}


ChordText ChordText::fit(Chord const & chord, Naming const & naming, int maxSize, int width, int height)
{
  while (true) {
    ChordText text(chord, naming, maxSize);
    if (text.m_size == 0 || (font(text.m_size).size * 8 / 10 <= height && text.m_width <= width))
      return text;
    maxSize = text.m_size - 1;
  }
}


int ChordText::draw(Painter & painter, int x, int y, RGB565 color) const
{
  return run(&painter, x, y, color);
}


int ChordText::run(Painter * painter, int x, int y, RGB565 color) const
{
  if (!m_chord.valid())
    return 0;
  int    x0       = x;
  bool   flats    = ChordRecognizer::usesFlats(m_chord);
  auto & rootFont = font(m_size);
  auto & signFont = font(m_size - 1);
  auto & typeFont = font(m_size - 2);

  // letters, then the accidental a bit smaller and raised
  auto writeNote = [&](int pitchClass, Font const & letters, Font const & signs) {
    char name[8];
    strlcpy(name, ChordRecognizer::noteName(pitchClass, m_naming.italian, flats), sizeof(name));
    int  len = strlen(name);
    char accidental[2] = { 0, 0 };
    if (name[len - 1] == 'b' || name[len - 1] == '#') {
      accidental[0] = name[len - 1];
      name[len - 1] = 0;
    }
    x += runText(painter, x, y, name, letters, color, false);
    if (accidental[0])
      x += runText(painter, x, y - (letters.size - signs.size * 8 / 10) * 7 / 10, accidental, signs, color, true);
  };

  writeNote(m_chord.root, rootFont, signFont);
  auto suffix = ChordRecognizer::suffix(m_chord.type, m_naming.style);
  if (suffix[0]) {
    x += rootFont.size / 24;
    x += runText(painter, x, y - (rootFont.size - typeFont.size) * 7 / 10, suffix, typeFont, color, true);
  }
  if (m_chord.bass >= 0 && m_chord.bass != m_chord.root) {
    x += rootFont.size / 20;
    x += runText(painter, x, y, "/", signFont, color, false);
    writeNote(m_chord.bass, signFont, typeFont);
  }
  return x - x0;
}


int ChordText::drawNote(Painter & painter, int x, int y, char const * name, int size, RGB565 color)
{
  return runText(&painter, x, y, name, font(size), color, true);
}


int ChordText::noteWidth(char const * name, int size)
{
  return runText(nullptr, 0, 0, name, font(size), 0, true);
}
