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

// Offscreen drawing: antialiased text and rounded shapes with the 16 colors of the display.
//
// A control draws itself into a Surface (one byte per pixel) and then sends it to the canvas as a single bitmap: the
// display never shows a control half drawn.

#pragma once

#include <stdint.h>

#include "fabgl.h"
#include "devdrivers/chordrecognizer.h"

using fabgl::Chord;
using fabgl::ChordRecognizer;
using fabgl::ChordStyle;
using fabgl::iclamp;
using fabgl::imax;
using fabgl::imin;


// Palette slots. Canvas colors select a slot through the default color of the slot (see Synth)
enum Ink : uint8_t {
  Background,
  Card,
  Raised,         // buttons
  Line,
  Dim,
  Soft,
  AccentDark,
  AccentMid,
  Accent,
  RedDark,
  Red,
  GreenDark,
  Green,
  VioletDark,
  Violet,
  Text,           // white: the mouse pointer of the emulator uses it
};


struct Glyph {
  uint16_t code;
  uint32_t offset;
  uint8_t  width;
  uint8_t  height;
  int8_t   left;
  int16_t  top;       // rows above the baseline
  uint8_t  advance;
};


struct Font {
  int             size;
  int             ascent;
  int             descent;
  int             count;
  Glyph const *   glyphs;
  uint8_t const * data;    // 2 bits per pixel, rows aligned to bytes

  Glyph const * find(uint16_t code) const;
};


enum class Align { Left, Center, Right };


// how the chord names are written
struct ChordNaming {
  bool              italian = false;
  fabgl::ChordStyle style   = fabgl::ChordStyle::Text;
};


class Surface {

public:

  // sets the palette of the display
  static void setupPalette(fabgl::Display16Controller * display);

  // allocates the pixels: size of the largest control
  static bool allocate(int pixels);

  // color to use with the canvas
  static RGB888 canvasColor(Ink ink) { return RGB888((Color) ink); }

  Surface(int width, int height);

  int width() const  { return m_width; }
  int height() const { return m_height; }

  void fill(Ink ink);
  void rect(int x, int y, int w, int h, Ink ink);
  void roundRect(int x, int y, int w, int h, int radius, Ink ink, Ink outside);
  void circle(float cx, float cy, float radius, Ink ink, Ink outside);
  void ring(float cx, float cy, float radius, float thickness, Ink ink, Ink outside);
  void line(float x1, float y1, float x2, float y2, float thickness, Ink ink, Ink outside);
  void triangle(int x, int y, int size, bool right, Ink ink);

  // text on a single background color, y = baseline. Returns the width
  int  text(int x, int y, char const * utf8, Font const & font, Ink ink, Ink back, Align align = Align::Left);
  static int textWidth(char const * utf8, Font const & font);

  // text centered in a rectangle, with the largest font not above maxFont that fits
  void textInRect(int x, int y, int w, int h, char const * utf8, int maxFont, Ink ink, Ink back);

  // chord name: large root, small raised quality. fontIndex = index in Fonts of the root, y = baseline
  int  chord(int x, int y, Chord const & chord, ChordNaming const & naming, int fontIndex, Ink ink, Ink back);
  static int chordWidth(Chord const & chord, ChordNaming const & naming, int fontIndex);
  static int fitChord(Chord const & chord, ChordNaming const & naming, int maxFont, int width, int height);

  // note name with musical accidentals
  int  note(int x, int y, char const * name, Font const & font, Ink ink, Ink back);

  // shows the surface at 0, 0 of the canvas
  void show(fabgl::Canvas * canvas);

private:

  static uint8_t blend(Ink ink, Ink back, int level) { return s_blend[ink][back][level]; }

  void coverage(int x, int y, float c, Ink ink, Ink back);

  static int run(Surface * s, int x, int y, char const * text, Font const & font, Ink ink, Ink back, bool music);
  static int drawChord(Surface * s, int x, int y, Chord const & chord, ChordNaming const & naming, int fontIndex, Ink ink, Ink back);

  static uint8_t * s_pixels;
  static uint8_t   s_inkByte[16];         // RGBA2222 value that selects a slot
  static uint8_t   s_blend[16][16][4];    // nearest slot between two inks: 0 = back, 3 = ink

  int m_width;
  int m_height;
};


extern int const FontsCount;
Font const & fontAt(int index);
