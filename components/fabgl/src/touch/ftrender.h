/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2027 Fabrizio Di Vittorio.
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


/**
 * @file
 *
 * @brief FabTouch renderer: antialiased drawing into RGB565 strips. No dependency on ESP-IDF nor on the rest of FabGL
 */


#include <stdint.h>
#include <functional>


namespace fabgl {
namespace touch {


/** @addtogroup touch
 *  @{ */


/** @brief A RGB565 color, in the byte order of the CPU */
typedef uint16_t RGB565;


/** @brief Converts a 0xRRGGBB color to RGB565 */
constexpr RGB565 rgb(uint32_t v)
{
  return (RGB565) (((v >> 8) & 0xf800) | ((v >> 5) & 0x07e0) | ((v >> 3) & 0x001f));
}


/** @brief Mixes two colors: alpha 0 = back ... 32 = fore */
inline __attribute__((always_inline)) RGB565 mix(RGB565 back, RGB565 fore, uint32_t alpha)
{
  uint32_t b = (back | ((uint32_t) back << 16)) & 0x07e0f81f;
  uint32_t f = (fore | ((uint32_t) fore << 16)) & 0x07e0f81f;
  uint32_t m = ((((f - b) * alpha) >> 5) + b) & 0x07e0f81f;
  return (RGB565) (m | (m >> 16));
}


/** @brief A rectangle: position and size, in pixels */
struct Area {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;

  constexpr Area() { }
  constexpr Area(int x_, int y_, int w_, int h_) : x(x_), y(y_), w(w_), h(h_) { }

  int  right() const                 { return x + w; }
  int  bottom() const                { return y + h; }
  bool empty() const                 { return w <= 0 || h <= 0; }
  bool contains(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
  Area moved(int dx, int dy) const   { return Area(x + dx, y + dy, w, h); }
  Area inset(int d) const            { return Area(x + d, y + d, w - 2 * d, h - 2 * d); }
  Area clipped(Area const & a) const;
  Area joined(Area const & a) const;
  bool contains(Area const & a) const { return a.x >= x && a.y >= y && a.right() <= right() && a.bottom() <= bottom(); }
  bool operator==(Area const & a) const { return x == a.x && y == a.y && w == a.w && h == a.h; }
  bool touches(Area const & a) const { return !clipped(a).empty(); }
};


/** @brief One character of a font (4 bits per pixel, rows aligned to bytes) */
struct Glyph {
  uint16_t code;
  uint32_t offset;
  uint8_t  width;
  uint8_t  height;
  int8_t   left;
  int8_t   top;        /**< Rows from the top of the line */
  uint8_t  advance;
};


/** @brief An antialiased font */
struct Font {
  uint8_t         size;
  uint8_t         ascent;
  uint8_t         lineHeight;
  uint8_t         count;
  Glyph const *   glyphs;
  uint8_t const * data;

  Glyph const * find(uint32_t code) const;

  /** @brief Width of a UTF-8 text, in pixels. length = bytes to measure, -1 = all */
  int textWidth(char const * text, int length = -1) const;

  /**
   * @brief Part of a text that fits in a line: it ends at a space or at a line feed when possible
   *
   * @param text UTF-8 text
   * @param width Pixels available
   * @param next Set to the start of the next line, nullptr at the end of the text
   *
   * @return Bytes of the line
   */
  int lineLength(char const * text, int width, char const * * next) const;
};


/** @brief Families of the included fonts */
enum class FontFamily : uint8_t {
  Text,      /**< Medium weight */
  Bold,      /**< Semibold */
  Digits,    /**< Large numbers: digits and a few signs */
  Icons,     /**< See Icon */
};


/** @brief Included icons */
enum class Icon : uint8_t {
  Home, Sliders, Lamp, Fan, Lock, Music, Wifi, Check, Close, Plus, Minus, Back, Forward, Menu, Sun,
  Up, Down, Gear, Bell, Search, Heart, Star, Trash, Edit, User, Power, Play, Pause, Stop, Clock, Calendar, Info, Warning, Moon,
  Drop, Palette, Shift, Backspace, Return, Eye, KeyboardDown, Microphone, Record,
  Previous, Next, List, Notes, Mixer, Folder, Spectrum, TuningFork, Wave,
  None = 255
};


/** @brief Returns the included font with the largest size not above the requested one (or the smallest) */
Font const & findFont(FontFamily family, int size);


/** @brief Fill: a color or a linear gradient */
struct Paint {
  RGB565 from;
  RGB565 to;
  int16_t start    = 0;       // gradient coordinates
  int16_t end      = 0;
  bool    vertical = false;
  bool    gradient = false;

  Paint(RGB565 color) : from(color), to(color) { }

  static Paint horizontal(RGB565 from, RGB565 to, int x1, int x2) { return Paint(from, to, x1, x2, false); }
  static Paint vertically(RGB565 from, RGB565 to, int y1, int y2) { return Paint(from, to, y1, y2, true); }

  RGB565 at(int pos) const
  {
    int a = pos <= start ? 0 : pos >= end ? 32 : (pos - start) * 32 / (end - start);
    return mix(from, to, a);
  }

private:
  Paint(RGB565 f, RGB565 t, int s, int e, bool v) : from(f), to(t), start(s), end(e), vertical(v), gradient(true) { }
};


/** @brief A picture in memory. See tools/fabtouch/make_picture.py */
struct Picture {
  int16_t         width;
  int16_t         height;
  RGB565 const *  pixels;
  uint8_t const * alpha;       /**< Opacity of each pixel, 0..32. nullptr = opaque */
};


/** @brief Alignment of a text */
enum class Align : uint8_t { Left, Center, Right };


/**
 * @brief Draws into a strip of the screen
 *
 * Controls draw with their own coordinates (0, 0 = top left corner of the control): what falls outside of the strip or
 * of the clipping area is discarded.
 */
class Painter {

public:

  /** @brief strip = area of the screen, pixels = strip.w * strip.h colors */
  Painter(RGB565 * pixels, Area const & strip) : m_pixels(pixels), m_strip(strip), m_clip(strip), m_ox(0), m_oy(0) { }

  /** @brief Coordinates and clipping area, to restore them with setState() */
  struct State { Area clip; int ox; int oy; };
  State state() const              { return { m_clip, m_ox, m_oy }; }
  void setState(State const & s)   { m_clip = s.clip; m_ox = s.ox; m_oy = s.oy; }

  /** @brief Moves the origin, relative to the current one */
  void translate(int dx, int dy)   { m_ox += dx; m_oy += dy; }

  /** @brief Restricts the clipping area */
  void clip(Area const & a)        { m_clip = m_clip.clipped(a.moved(m_ox, m_oy)); }

  // area where the drawing is visible, in the coordinates of the widget
  Area clipArea() const            { return m_clip.moved(-m_ox, -m_oy); }

  /** @brief True when a part of the area must be drawn */
  bool visible(Area const & a) const { return a.moved(m_ox, m_oy).touches(m_clip); }

  void fill(Area const & a, Paint const & paint);

  void fillRound(Area const & a, int radius, Paint const & paint);

  /** @brief Border inside the area */
  void frameRound(Area const & a, int radius, int width, RGB565 color);

  /**
   * @brief Soft shadow (or glow) around a rounded rectangle, which must be drawn after it
   *
   * @param a The rectangle
   * @param radius Its radius
   * @param blur Width of the shadow
   * @param offset The shadow is moved down by these pixels
   * @param color Color of the shadow
   * @param strength 0..32: how much of the color near the rectangle
   */
  void shadow(Area const & a, int radius, int blur, int offset, RGB565 color, int strength);

  void circle(float cx, float cy, float radius, Paint const & paint);

  /**
   * @brief Arc with round ends
   *
   * @param cx Center
   * @param cy Center
   * @param radius Radius of the middle line
   * @param thickness Width of the line
   * @param start Start angle: degrees, clockwise, 0 = 3 o'clock
   * @param sweep Length in degrees (0..360)
   * @param paint Color or gradient
   */
  void arc(float cx, float cy, float radius, float thickness, float start, float sweep, Paint const & paint);

  /** @brief Line with round ends */
  void line(float x1, float y1, float x2, float y2, float thickness, RGB565 color);

  void picture(int x, int y, Picture const & picture);

  /** @brief Darkens what has already been drawn. strength = 0..32 */
  void darken(Area const & a, int strength);

  /** @brief Darkens what has already been drawn with a black pixel every two: on a VGA there are no darker colors */
  void mesh(Area const & a);

  /** @brief Square of a color picker: from white to the color along x, to black along y. color = 0xRRGGBB */
  void colorSquare(Area const & a, uint32_t color);

  /**
   * @brief Vertical lines one pixel wide, side by side: each one with its own ends, with fractions of pixel
   *
   * @param x First column
   * @param top Upper end of each line
   * @param bottom Lower end of each line. Nothing is drawn where it isn't below the upper one
   * @param count Number of lines
   * @param paint Color, or gradient from the top to the bottom
   */
  void columns(int x, float const * top, float const * bottom, int count, Paint const & paint);

  /** @brief Curve with a value for each column. y = middle of the line, in pixels from the top */
  void curve(int x, float const * y, int count, float thickness, Paint const & paint);

  /** @brief Fills from a curve down to the row "bottom" */
  void fillBelow(int x, float const * y, int count, float bottom, Paint const & paint);

  /**
   * @brief Pixels calculated by the application: for each visible row calls function(x, y, count, colors)
   *
   * "colors" are the "count" pixels from the column x of the row y, to be written. They contain what has already been drawn.
   */
  void pixels(Area const & a, std::function<void(int, int, int, RGB565 *)> const & function);

  /** @brief UTF-8 text on one line, y = top of the line. length = bytes to draw, -1 = all. Returns the width */
  int text(int x, int y, char const * text, Font const & font, RGB565 color, int length = -1);

  /** @brief Text on one line, centered vertically in an area. Cut with "..." when it is too long */
  void textIn(Area const & a, char const * text, Font const & font, RGB565 color, Align align = Align::Left);

  void icon(int x, int y, Icon icon, int size, RGB565 color);

  /** @brief Mouse pointer */
  void pointer(int x, int y);

  static constexpr int PointerWidth  = 12;
  static constexpr int PointerHeight = 19;

private:

  RGB565 * row(int y) { return m_pixels + (y - m_strip.y) * m_strip.w - m_strip.x; }
  void span(int y, int x1, int x2, Paint const & paint);
  void dot(int y, int x, float coverage, RGB565 color);
  template <typename Ends> void verticals(int x, int count, Paint const & paint, Ends ends);
  void glyph(int x, int y, Glyph const & g, uint8_t const * data, RGB565 color);

  RGB565 * m_pixels;
  Area     m_strip;
  Area     m_clip;     // screen coordinates, always inside m_strip
  int      m_ox;
  int      m_oy;
};


/**
 * @brief Converts RGB565 pixels to a palette of 16 colors taken from the 64 of the VGA (2 bits per channel)
 *
 * Gradients and antialiased edges are dithered; the colors that are already among the 64 are never dithered.
 */
class VGAQuantizer {

public:

  VGAQuantizer();

  /** @brief Sets the palette (packed as 0bBBGGRR) */
  void setPalette(uint8_t const * colors, int count);

  /** @brief Converts a row: two pixels per byte, the first in the high nibble. x and count must be even */
  void convert(RGB565 const * src, uint8_t * dest, int x, int y, int count) const;

  /** @brief Nearest of the 64 colors, packed as 0bBBGGRR */
  static uint8_t pack(RGB565 color);

private:

  uint8_t m_level5[16][32];    // level of a 5 bit channel for each position of the 4x4 dithering matrix
  uint8_t m_level6[16][64];
  uint8_t m_index[64];
};


/** @} */


} } // end of namespaces
