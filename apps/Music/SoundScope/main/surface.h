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

  // note name with musical accidentals
  int  note(int x, int y, char const * name, Font const & font, Ink ink, Ink back);
  static int noteWidth(char const * name, Font const & font);

  void pixel(int x, int y, Ink ink)
  {
    if (x >= 0 && y >= 0 && x < m_width && y < m_height)
      s_pixels[y * m_width + x] = s_inkByte[ink];
  }

  // thin line without antialiasing
  void segment(int x1, int y1, int x2, int y2, Ink ink);

  // antialiased curve: one y (rows, 0 = top) for each column starting from x
  void curve(int x, float const * y, int count, float thickness, Ink ink, Ink back);

  // a column between two rows, with fractions of pixel at the ends
  void bar(int x, float y1, float y2, Ink ink, Ink back);

  // fills from the curve down to the row "bottom"
  void area(int x, float const * y, int count, int bottom, Ink ink);

  // color scale of the levels: black, violet, red, orange, white. The steps between the inks are dithered
  static constexpr int HEATLEVELS = 65;
  void heat(int x, int y, int level)
  {
    s_pixels[y * m_width + x] = s_heat[(level + s_dither[y & 3][x & 3]) >> 4];
  }
  static Ink heatInk(int level);

  // shows the surface at 0, 0 of the canvas
  void show(fabgl::Canvas * canvas);

private:

  static uint8_t blend(Ink ink, Ink back, int level) { return s_blend[ink][back][level]; }

  void coverage(int x, int y, float c, Ink ink, Ink back);

  static int run(Surface * s, int x, int y, char const * text, Font const & font, Ink ink, Ink back, bool music);

  static uint8_t * s_pixels;
  static uint8_t   s_inkByte[16];         // RGBA2222 value that selects a slot
  static uint8_t   s_blend[16][16][4];    // nearest slot between two inks: 0 = back, 3 = ink

  static uint8_t   s_heat[5];
  static uint8_t const s_dither[4][4];

  int m_width;
  int m_height;
};


extern int const FontsCount;
Font const & fontAt(int index);
