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

#include <math.h>
#include <string.h>

#include "surface.h"
#include "fonts.h"


int const FontsCount = sizeof(Fonts) / sizeof(Fonts[0]);

Font const & fontAt(int index)
{
  return *Fonts[index < 0 ? 0 : (index >= FontsCount ? FontsCount - 1 : index)];
}


Glyph const * Font::find(uint16_t code) const
{
  int a = 0, b = count - 1;
  while (a <= b) {
    int m = (a + b) / 2;
    if (glyphs[m].code == code)
      return glyphs + m;
    if (glyphs[m].code < code)
      a = m + 1;
    else
      b = m - 1;
  }
  return nullptr;
}


uint8_t * Surface::s_pixels;
uint8_t   Surface::s_inkByte[16];
uint8_t   Surface::s_blend[16][16][4];
uint8_t   Surface::s_heat[5];

uint8_t const Surface::s_dither[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };


#if FABGL_HAS_VGA
// VGA (FabGL Emulator): 2 bits per channel
static const RGB888 Palette[16] = {
  RGB888(  0,   0,   0),   // Background
  RGB888(  0,   0,  85),   // Card
  RGB888( 85,  85,  85),   // Raised
  RGB888(  0,  85,  85),   // Line
  RGB888( 85,  85, 170),   // Dim
  RGB888(170, 170, 170),   // Soft
  RGB888( 85,  85,   0),   // AccentDark
  RGB888(170,  85,   0),   // AccentMid
  RGB888(255, 170,   0),   // Accent
  RGB888( 85,   0,   0),   // RedDark
  RGB888(255,  85,  85),   // Red
  RGB888(  0,  85,   0),   // GreenDark
  RGB888( 85, 255,  85),   // Green
  RGB888( 85,   0, 170),   // VioletDark
  RGB888(170,  85, 255),   // Violet
  RGB888(255, 255, 255),   // Text
};
#else
static const RGB888 Palette[16] = {
  RGB888( 10,  13,  20),   // Background
  RGB888( 24,  29,  41),   // Card
  RGB888( 42,  49,  67),   // Raised
  RGB888( 66,  76, 100),   // Line
  RGB888(116, 128, 152),   // Dim
  RGB888(172, 182, 200),   // Soft
  RGB888( 76,  46,  16),   // AccentDark
  RGB888(164,  96,  22),   // AccentMid
  RGB888(255, 152,  30),   // Accent
  RGB888(104,  32,  42),   // RedDark
  RGB888(255,  80,  84),   // Red
  RGB888( 22,  84,  58),   // GreenDark
  RGB888( 62, 220, 136),   // Green
  RGB888( 66,  50, 128),   // VioletDark
  RGB888(158, 128, 255),   // Violet
  RGB888(246, 248, 252),   // Text
};
#endif


// row by row: the external memory is slow with the columns
void Surface::area(int x, float const * y, int count, int bottom, Ink ink)
{
  float highest = bottom;
  for (int i = 0; i < count; ++i)
    highest = fminf(highest, y[i]);
  uint8_t v = s_inkByte[ink];
  for (int r = imax(0, (int) highest); r < bottom; ++r) {
    uint8_t * p = s_pixels + r * m_width + x;
    float     f = r + 1;
    for (int i = 0; i < count; ++i)
      if (y[i] < f)
        p[i] = v;
  }
}


static const Ink HeatInks[5] = { Background, VioletDark, Red, Accent, Text };


void Surface::setupPalette(fabgl::Display16Controller * display)
{
  for (int i = 0; i < 16; ++i) {
    display->setPaletteItem(i, Palette[i]);
    s_inkByte[i] = 0xC0 | RGB888toPackedRGB222(RGB888((Color) i));
  }
  for (int i = 0; i < 5; ++i)
    s_heat[i] = s_inkByte[HeatInks[i]];
  for (int a = 0; a < 16; ++a)
    for (int b = 0; b < 16; ++b)
      for (int l = 0; l < 4; ++l) {
        int r = (Palette[a].R * l + Palette[b].R * (3 - l)) / 3;
        int g = (Palette[a].G * l + Palette[b].G * (3 - l)) / 3;
        int c = (Palette[a].B * l + Palette[b].B * (3 - l)) / 3;
        int best = 0, bestDist = 1 << 30;
        for (int i = 0; i < 16; ++i) {
          int dr = Palette[i].R - r, dg = Palette[i].G - g, db = Palette[i].B - c;
          int d  = 3 * dr * dr + 5 * dg * dg + 2 * db * db;
          if (d < bestDist) {
            bestDist = d;
            best     = i;
          }
        }
        s_blend[a][b][l] = s_inkByte[l == 0 ? b : (l == 3 ? a : best)];
      }
}


bool Surface::allocate(int pixels)
{
  s_pixels = (uint8_t *) heap_caps_malloc(pixels, MALLOC_CAP_SPIRAM);
  return s_pixels != nullptr;
}


Surface::Surface(int width, int height)
  : m_width(width),
    m_height(height)
{
}


void Surface::fill(Ink ink)
{
  memset(s_pixels, s_inkByte[ink], m_width * m_height);
}


void Surface::rect(int x, int y, int w, int h, Ink ink)
{
  int x2 = imin(x + w, m_width), y2 = imin(y + h, m_height);
  x = imax(x, 0);
  y = imax(y, 0);
  if (x < x2)
    for (; y < y2; ++y)
      memset(s_pixels + y * m_width + x, s_inkByte[ink], x2 - x);
}


void Surface::coverage(int x, int y, float c, Ink ink, Ink back)
{
  int level = (int) (c * 3.0f + 0.5f);
  if (level > 0 && x >= 0 && y >= 0 && x < m_width && y < m_height)
    s_pixels[y * m_width + x] = blend(ink, back, level > 3 ? 3 : level);
}


void Surface::roundRect(int x, int y, int w, int h, int radius, Ink ink, Ink outside)
{
  radius = imin(radius, imin(w, h) / 2);
  rect(x, y + radius, w, h - 2 * radius, ink);
  for (int j = 0; j < radius; ++j) {
    rect(x + radius, y + j, w - 2 * radius, 1, ink);
    rect(x + radius, y + h - 1 - j, w - 2 * radius, 1, ink);
    for (int i = 0; i < radius; ++i) {
      float dx = radius - i - 0.5f, dy = radius - j - 0.5f;
      float c  = radius + 0.5f - sqrtf(dx * dx + dy * dy);
      if (c <= 0)
        continue;
      coverage(x + i,         y + j,         c, ink, outside);
      coverage(x + w - 1 - i, y + j,         c, ink, outside);
      coverage(x + i,         y + h - 1 - j, c, ink, outside);
      coverage(x + w - 1 - i, y + h - 1 - j, c, ink, outside);
    }
  }
}


void Surface::circle(float cx, float cy, float radius, Ink ink, Ink outside)
{
  ring(cx, cy, radius, radius + 1, ink, outside);
}


void Surface::ring(float cx, float cy, float radius, float thickness, Ink ink, Ink outside)
{
  for (int y = (int) (cy - radius) - 1; y <= (int) (cy + radius) + 1; ++y)
    for (int x = (int) (cx - radius) - 1; x <= (int) (cx + radius) + 1; ++x) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      float d  = sqrtf(dx * dx + dy * dy);
      coverage(x, y, fminf(radius + 0.5f - d, d - (radius - thickness) + 0.5f), ink, outside);
    }
}


// segment with round ends
void Surface::line(float x1, float y1, float x2, float y2, float thickness, Ink ink, Ink outside)
{
  float r  = thickness * 0.5f;
  float vx = x2 - x1, vy = y2 - y1;
  float vv = vx * vx + vy * vy;
  for (int y = (int) (fminf(y1, y2) - r) - 1; y <= (int) (fmaxf(y1, y2) + r) + 1; ++y)
    for (int x = (int) (fminf(x1, x2) - r) - 1; x <= (int) (fmaxf(x1, x2) + r) + 1; ++x) {
      float px = x + 0.5f - x1, py = y + 0.5f - y1;
      float t  = vv > 0 ? (px * vx + py * vy) / vv : 0;
      t = t < 0 ? 0 : (t > 1 ? 1 : t);
      float dx = px - t * vx, dy = py - t * vy;
      coverage(x, y, r + 0.5f - sqrtf(dx * dx + dy * dy), ink, outside);
    }
}


void Surface::triangle(int x, int y, int size, bool right, Ink ink)
{
  for (int i = 0; i < size; ++i) {
    int half = right ? (size - i) / 2 : i / 2;
    rect(x + i, y - half, 1, 2 * half + 1, ink);
  }
}


static uint16_t nextCode(char const * & s)
{
  uint8_t c = *s++;
  if (c < 0x80)
    return c;
  int      more = c >= 0xE0 ? 2 : 1;
  uint16_t code = c & (more == 2 ? 0x0F : 0x1F);
  while (more-- && *s)
    code = (code << 6) | (*s++ & 0x3F);
  return code;
}


// draws (s != nullptr) or measures a string. "music": the ASCII signs of the note names become musical signs
int Surface::run(Surface * s, int x, int y, char const * text, Font const & font, Ink ink, Ink back, bool music)
{
  int x0 = x;
  while (*text) {
    uint16_t code = nextCode(text);
    if (music) {
      switch (code) {
        case 'b': code = 0x266D; break;
        case '#': code = 0x266F; break;
        case '^': code = 0x25B3; break;
        case '%': code = 0x00F8; break;
        case '*': code = 0x00B0; break;
        case '-': code = 0x2013; break;
      }
    }
    auto g = font.find(code);
    if (!g)
      continue;
    if (s) {
      int             stride = (g->width + 3) / 4;
      uint8_t const * src    = font.data + g->offset;
      uint8_t const * lut    = s_blend[ink][back];
      for (int j = 0; j < g->height; ++j, src += stride) {
        int yy = y - g->top + j;
        if (yy < 0 || yy >= s->m_height)
          continue;
        uint8_t * dst = s_pixels + yy * s->m_width;
        for (int i = 0; i < g->width; ++i) {
          int v  = (src[i >> 2] >> (6 - 2 * (i & 3))) & 3;
          int xx = x + g->left + i;
          if (v && xx >= 0 && xx < s->m_width)
            dst[xx] = lut[v];
        }
      }
    }
    x += g->advance;
  }
  return x - x0;
}


int Surface::textWidth(char const * utf8, Font const & font)
{
  return run(nullptr, 0, 0, utf8, font, Text, Background, false);
}


int Surface::text(int x, int y, char const * utf8, Font const & font, Ink ink, Ink back, Align align)
{
  if (align != Align::Left) {
    int w = textWidth(utf8, font);
    x -= align == Align::Center ? w / 2 : w;
  }
  return run(this, x, y, utf8, font, ink, back, false);
}


void Surface::textInRect(int x, int y, int w, int h, char const * utf8, int maxFont, Ink ink, Ink back)
{
  while (maxFont > 0 && textWidth(utf8, fontAt(maxFont)) > w)
    --maxFont;
  auto & f = fontAt(maxFont);
  text(x + w / 2, y + (h + f.size * 7 / 10) / 2, utf8, f, ink, back, Align::Center);
}


int Surface::note(int x, int y, char const * name, Font const & font, Ink ink, Ink back)
{
  return run(this, x, y, name, font, ink, back, true);
}


int Surface::noteWidth(char const * name, Font const & font)
{
  return run(nullptr, 0, 0, name, font, Text, Background, true);
}


void Surface::segment(int x1, int y1, int x2, int y2, Ink ink)
{
  int dx = abs(x2 - x1), dy = -abs(y2 - y1);
  int sx = x1 < x2 ? 1 : -1, sy = y1 < y2 ? 1 : -1;
  int err = dx + dy;
  while (true) {
    pixel(x1, y1, ink);
    if (x1 == x2 && y1 == y2)
      break;
    int e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      x1  += sx;
    }
    if (e2 <= dx) {
      err += dx;
      y1  += sy;
    }
  }
}


void Surface::bar(int x, float y1, float y2, Ink ink, Ink back)
{
  if (x < 0 || x >= m_width)
    return;
  y1 = fmaxf(y1, 0);
  y2 = fminf(y2, m_height);
  int a = (int) y1, b = (int) y2;
  if (y2 <= y1)
    return;
  if (a == b) {
    coverage(x, a, y2 - y1, ink, back);
    return;
  }
  coverage(x, a, a + 1 - y1, ink, back);
  uint8_t   v = s_inkByte[ink];
  uint8_t * p = s_pixels + (a + 1) * m_width + x;
  for (int y = a + 1; y < b; ++y, p += m_width)
    *p = v;
  coverage(x, b, y2 - b, ink, back);
}


void Surface::curve(int x, float const * y, int count, float thickness, Ink ink, Ink back)
{
  float half = thickness * 0.5f;
  for (int i = 0; i < count; ++i) {
    // from the middle point with the previous column to the one with the next column
    float a  = i > 0 ? 0.5f * (y[i] + y[i - 1]) : y[i];
    float b  = i < count - 1 ? 0.5f * (y[i] + y[i + 1]) : y[i];
    float lo = fminf(y[i], fminf(a, b)), hi = fmaxf(y[i], fmaxf(a, b));
    bar(x + i, lo - half, hi + half, ink, back);
  }
}


Ink Surface::heatInk(int level)
{
  return HeatInks[iclamp((level + 8) >> 4, 0, 4)];
}


void Surface::show(fabgl::Canvas * canvas)
{
  Bitmap bitmap(m_width, m_height, s_pixels, PixelFormat::RGBA2222);
  canvas->drawBitmap(0, 0, &bitmap);
  // the pixels are used again by the next control
  canvas->waitCompletion(false);
}
