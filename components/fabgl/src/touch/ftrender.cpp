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


#include <math.h>
#include <string.h>

#include "ftrender.h"


#pragma GCC optimize ("O2")


namespace fabgl {
namespace touch {


#include "ftfontsdata.h"


static inline int   minOf(int a, int b)     { return a < b ? a : b; }
static inline int   maxOf(int a, int b)     { return a > b ? a : b; }
static inline float unit(float v)           { return v < 0 ? 0 : v > 1 ? 1 : v; }
static inline float root(float v)           { return v <= 0 ? 0 : sqrtf(v); }



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Area


Area Area::clipped(Area const & a) const
{
  int x1 = maxOf(x, a.x), y1 = maxOf(y, a.y);
  int x2 = minOf(right(), a.right()), y2 = minOf(bottom(), a.bottom());
  return Area(x1, y1, maxOf(x2 - x1, 0), maxOf(y2 - y1, 0));
}


Area Area::joined(Area const & a) const
{
  if (empty())
    return a;
  if (a.empty())
    return *this;
  int x1 = minOf(x, a.x), y1 = minOf(y, a.y);
  return Area(x1, y1, maxOf(right(), a.right()) - x1, maxOf(bottom(), a.bottom()) - y1);
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Font


// next character of a UTF-8 text, 0 at the end. An invalid byte becomes '?'
static uint32_t nextChar(char const * & s)
{
  uint8_t c = (uint8_t) *s;
  if (c == 0)
    return 0;
  ++s;
  if (c < 0x80)
    return c;
  int extra = (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : 0;
  if (extra == 0)
    return '?';
  uint32_t v = c & (0x3f >> extra);
  while (extra--) {
    if (((uint8_t) *s & 0xc0) != 0x80)
      return '?';
    v = (v << 6) | (*s++ & 0x3f);
  }
  return v;
}


Glyph const * Font::find(uint32_t code) const
{
  // most of the characters are at their place: the fonts start with the ASCII ones
  uint32_t i = code - glyphs[0].code;
  if (i < count && glyphs[i].code == code)
    return glyphs + i;
  int lo = 0, hi = count - 1;
  while (lo <= hi) {
    int m = (lo + hi) / 2;
    if (glyphs[m].code == code)
      return glyphs + m;
    if (glyphs[m].code < code)
      lo = m + 1;
    else
      hi = m - 1;
  }
  return nullptr;
}


int Font::textWidth(char const * text, int length) const
{
  int w = 0;
  auto end = length < 0 ? nullptr : text + length;
  while (!end || text < end) {
    auto c = nextChar(text);
    if (!c)
      break;
    auto g = find(c);
    if (g)
      w += g->advance;
  }
  return w;
}


int Font::lineLength(char const * text, int width, char const * * next) const
{
  auto s = text;
  char const * space = nullptr;
  int w = 0;
  while (true) {
    auto before = s;
    auto c = nextChar(s);
    if (c == 0 || c == '\n') {
      *next = c ? s : nullptr;
      return before - text;
    }
    if (c == ' ')
      space = before;
    auto g = find(c);
    w += g ? g->advance : 0;
    if (w > width && c != ' ' && before != text) {
      if (space) {
        *next = space;
        while (**next == ' ')
          ++*next;
        return space - text;
      }
      *next = before;            // a word longer than the line
      return before - text;
    }
  }
}


Font const & findFont(FontFamily family, int size)
{
  Font const * list = FontText;
  int count = sizeof(FontText) / sizeof(Font);
  switch (family) {
    case FontFamily::Text:
      break;
    case FontFamily::Bold:
      list = FontBold;   count = sizeof(FontBold) / sizeof(Font);   break;
    case FontFamily::Digits:
      list = FontDigits; count = sizeof(FontDigits) / sizeof(Font); break;
    case FontFamily::Icons:
      list = FontIcons;  count = sizeof(FontIcons) / sizeof(Font);  break;
  }
  int best = 0;
  for (int i = 1; i < count; ++i)
    if (list[i].size <= size)
      best = i;
  return list[best];
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Painter


// part of a pixel covered by a disc, from the square of its distance from the center. Exact at the edge: around it
// R - d is about (R * R - d * d) / 2R, so there is no square root for each pixel
struct Edge {
  float square;
  float scale;
  Edge(float radius) : square(radius * radius), scale(radius > 0 ? .5f / radius : 1000) { }
  float inside(float d2) const  { return .5f + (square - d2) * scale; }
  float outside(float d2) const { return .5f - (square - d2) * scale; }
};


// colors of a Paint for the pixels of a row
struct Shader {
  RGB565 colors[33];
  int    start;
  int    length;
  uint32_t step;         // 16.16
  bool   horizontal;

  Shader(Paint const & p)
  {
    horizontal = p.gradient && !p.vertical;
    if (!horizontal)
      return;
    start  = p.start;
    length = maxOf(p.end - p.start, 1);
    step   = (32 << 16) / length;
    for (int i = 0; i <= 32; ++i)
      colors[i] = mix(p.from, p.to, i);
  }
  RGB565 at(int x) const
  {
    x -= start;
    return colors[x <= 0 ? 0 : x >= length ? 32 : (x * step) >> 16];
  }
};


// fills the columns x1..x2-1 of a row (screen coordinates)
void Painter::span(int y, int x1, int x2, Paint const & paint)
{
  x1 = maxOf(x1, m_clip.x);
  x2 = minOf(x2, m_clip.right());
  if (x1 >= x2)
    return;
  auto d = row(y) + x1;
  int  n = x2 - x1;
  RGB565 c = paint.gradient ? paint.at(y - m_oy) : paint.from;
  if ((uintptr_t) d & 2) {
    *d++ = c;
    --n;
  }
  uint32_t cc = c | ((uint32_t) c << 16);
  auto w = (uint32_t *) d;
  for (; n >= 8; n -= 8, w += 4) {
    w[0] = cc;
    w[1] = cc;
    w[2] = cc;
    w[3] = cc;
  }
  for (; n >= 2; n -= 2)
    *w++ = cc;
  if (n)
    *(RGB565 *) w = c;
}


inline void Painter::dot(int y, int x, float coverage, RGB565 color)
{
  if (x < m_clip.x || x >= m_clip.right())
    return;
  int a = (int) (coverage * 32 + .5f);
  if (a <= 0)
    return;
  auto p = row(y) + x;
  *p = a >= 32 ? color : mix(*p, color, a);
}


void Painter::fill(Area const & a, Paint const & paint)
{
  fillRound(a, 0, paint);
}


// A corner of a rounded rectangle, calculated once for each radius: controls of the same kind share it
struct Corner {
  static constexpr int MaxRadius = 40;
  static constexpr int MaxPixels = MaxRadius * 4;

  int      radius = -1;
  uint8_t  first[MaxRadius];       // for each row: columns from "first" are partially covered...
  uint8_t  full[MaxRadius];        // ...from "full" completely
  uint16_t offset[MaxRadius];
  uint8_t  coverage[MaxPixels];    // 0..32

  void calculate(int r)
  {
    radius = r;
    Edge  edge(r);
    float in = r - .5f, out = r + .5f;
    int   n = 0;
    for (int y = 0; y < r; ++y) {
      float dy = r - y - .5f;
      int f1 = maxOf(0, (int) (r - root(out * out - dy * dy) - .5f));
      int f2 = dy < in ? (int) ceilf(r - root(in * in - dy * dy) - .5f) : r;
      f2 = minOf(f2, f1 + MaxPixels - n);
      first[y]  = f1;
      full[y]   = f2;
      offset[y] = n;
      for (int i = f1; i < f2; ++i) {
        float dx = r - i - .5f;
        coverage[n++] = (int) (unit(edge.inside(dx * dx + dy * dy)) * 32 + .5f);
      }
    }
  }

  // used only by the task of the application
  static Corner const & get(int radius)
  {
    static Corner cache[6];
    static int    next = 0;
    for (auto & c : cache)
      if (c.radius == radius)
        return c;
    auto & c = cache[next];
    next = (next + 1) % 6;
    c.calculate(radius);
    return c;
  }
};


void Painter::fillRound(Area const & a, int radius, Paint const & paint)
{
  Area r = a.moved(m_ox, m_oy);
  if (r.empty() || !r.touches(m_clip))
    return;
  radius = minOf(minOf(radius, Corner::MaxRadius), minOf(r.w, r.h) / 2);
  Shader shader(paint);
  auto corner = radius > 0 ? &Corner::get(radius) : nullptr;
  RGB565 const * done = nullptr;      // row with the colors of an horizontal gradient, from done1 to done2
  int done1 = 0, done2 = 0;
  int y2 = minOf(r.bottom(), m_clip.bottom());
  for (int y = maxOf(r.y, m_clip.y); y < y2; ++y) {
    int ry   = y - r.y;
    int cy   = ry < radius ? ry : ry >= r.h - radius ? r.h - 1 - ry : -1;
    int full = 0;
    RGB565 c = paint.vertical ? paint.at(y - m_oy) : paint.from;
    auto p = row(y);
    if (cy >= 0) {
      auto cov = corner->coverage + corner->offset[cy];
      full = corner->full[cy];
      for (int i = corner->first[cy]; i < full; ++i, ++cov) {
        int xl = r.x + i, xr = r.right() - 1 - i;
        if (xl >= m_clip.x && xl < m_clip.right())
          p[xl] = mix(p[xl], shader.horizontal ? shader.at(xl - m_ox) : c, *cov);
        if (xr >= m_clip.x && xr < m_clip.right())
          p[xr] = mix(p[xr], shader.horizontal ? shader.at(xr - m_ox) : c, *cov);
      }
    }
    if (shader.horizontal) {
      int x1 = maxOf(r.x + full, m_clip.x), x2 = minOf(r.right() - full, m_clip.right());
      if (done && x1 >= done1 && x2 <= done2) {
        if (x2 > x1)
          memcpy(p + x1, done + x1, (x2 - x1) * sizeof(RGB565));
      } else {
        for (int x = x1; x < x2; ++x)
          p[x] = shader.at(x - m_ox);
        done  = p;
        done1 = x1;
        done2 = x2;
      }
    } else
      span(y, r.x + full, r.right() - full, paint);
  }
}


// part of the pixel rx, ry covered by a rounded rectangle of size w, h
static float roundCoverage(int rx, int ry, int w, int h, int radius, Edge const & edge)
{
  if (rx < 0 || ry < 0 || rx >= w || ry >= h)
    return 0;
  float dx = rx < radius ? radius - rx - .5f : rx >= w - radius ? rx + .5f - (w - radius) : 0;
  float dy = ry < radius ? radius - ry - .5f : ry >= h - radius ? ry + .5f - (h - radius) : 0;
  if (dx <= 0 || dy <= 0)
    return 1;
  return unit(edge.inside(dx * dx + dy * dy));
}


void Painter::frameRound(Area const & a, int radius, int width, RGB565 color)
{
  Area r = a.moved(m_ox, m_oy);
  if (r.empty() || width <= 0 || !r.touches(m_clip))
    return;
  radius = minOf(radius, minOf(r.w, r.h) / 2);
  int inner = maxOf(radius - width, 0);
  int side  = minOf(maxOf(radius, width), (r.w + 1) / 2);
  Edge outerEdge(radius), innerEdge(inner);
  Paint paint(color);
  int y2 = minOf(r.bottom(), m_clip.bottom());
  for (int y = maxOf(r.y, m_clip.y); y < y2; ++y) {
    int ry = y - r.y;
    bool corner = ry < maxOf(radius, width) || ry >= r.h - maxOf(radius, width);
    if (corner) {
      for (int i = 0; i < side; ++i) {
        float cov = roundCoverage(i, ry, r.w, r.h, radius, outerEdge) -
                    roundCoverage(i - width, ry - width, r.w - 2 * width, r.h - 2 * width, inner, innerEdge);
        if (cov <= 0)
          continue;
        dot(y, r.x + i, cov, color);
        if (r.right() - 1 - i != r.x + i)
          dot(y, r.right() - 1 - i, cov, color);
      }
      if (ry < width || ry >= r.h - width)
        span(y, r.x + side, r.right() - side, paint);
    } else {
      span(y, r.x, r.x + width, paint);
      span(y, r.right() - width, r.right(), paint);
    }
  }
}


void Painter::shadow(Area const & a, int radius, int blur, int offset, RGB565 color, int strength)
{
  Area card = a.moved(m_ox, m_oy);
  Area s    = card.moved(0, offset);
  Area all  = s.inset(-blur).clipped(m_clip);
  if (all.empty() || blur <= 0 || strength <= 0)
    return;
  radius = minOf(radius, minOf(s.w, s.h) / 2);
  // opacity from the square of the distance from the inner rectangle: no square root for each pixel
  constexpr int STEPS = 64;
  uint8_t alpha[STEPS + 1];
  int const near = radius * radius, far = (radius + blur) * (radius + blur);
  for (int i = 0; i <= STEPS; ++i) {
    float d = (sqrtf(near + (float) (far - near) * i / STEPS) - radius) / blur;
    alpha[i] = (int) (strength * (1 - d) * (1 - d) + .5f);
  }
  auto opacity = [&] (int d2) { return d2 <= near ? alpha[0] : d2 >= far ? 0 : alpha[(d2 - near) * STEPS / (far - near)]; };
  int const ix1 = s.x + radius, ix2 = s.right() - radius;       // columns where only the vertical distance counts
  int const iy1 = s.y + radius, iy2 = s.bottom() - radius;
  for (int y = all.y; y < all.bottom(); ++y) {
    auto p  = row(y);
    int dy  = y < iy1 ? iy1 - y : y >= iy2 ? y - iy2 + 1 : 0;
    int dy2 = dy * dy;
    int k   = opacity(dy2);
    // rows crossed by the card: its straight part covers the middle
    bool covered = y >= card.y && y < card.bottom();
    bool corner  = covered && (y < card.y + radius || y >= card.bottom() - radius);
    int  skip1   = covered ? card.x + (corner ? radius : 0) : ix1;
    int  skip2   = covered ? card.right() - (corner ? radius : 0) : ix1;
    auto side = [&] (int x1, int x2) {
      for (int x = maxOf(x1, all.x), e = minOf(x2, all.right()); x < e; ++x) {
        int dx = x < ix1 ? ix1 - x : x >= ix2 ? x - ix2 + 1 : 0;
        int o  = dx ? opacity(dx * dx + dy2) : k;
        if (o)
          p[x] = mix(p[x], color, o);
      }
    };
    side(all.x, skip1);
    side(maxOf(skip1, skip2), all.right());
  }
}


void Painter::circle(float cx, float cy, float radius, Paint const & paint)
{
  arc(cx, cy, radius / 2, radius, 0, 360, paint);
}


void Painter::arc(float cx, float cy, float radius, float thickness, float start, float sweep, Paint const & paint)
{
  cx += m_ox;
  cy += m_oy;
  float half = thickness / 2;
  float out  = radius + half + .5f;
  float hole = radius - half - .5f;
  if (cy + out < m_clip.y || cy - out > m_clip.bottom() || cx + out < m_clip.x || cx - out > m_clip.right())
    return;
  sweep = sweep < 0 ? 0 : sweep > 360 ? 360 : sweep;
  constexpr float RAD = 3.14159265f / 180;
  bool  all = sweep >= 360, wide = sweep > 180;
  float ax = 0, ay = 0, bx = 0, by = 0;
  if (!all) {
    ax = cosf(start * RAD);
    ay = sinf(start * RAD);
    bx = cosf((start + sweep) * RAD);
    by = sinf((start + sweep) * RAD);
  }
  bool   disc = radius <= half;      // no hole
  Shader shader(paint);
  Edge   outer(radius + half), inner(disc ? 0 : radius - half), cap(half);
  float  capLimit = (half + .5f) * (half + .5f);
  int y1 = maxOf((int) floorf(cy - out), m_clip.y);
  int y2 = minOf((int) ceilf(cy + out), m_clip.bottom());
  for (int y = y1; y < y2; ++y) {
    float dy = y + .5f - cy;
    float h  = out * out - dy * dy;
    if (h <= 0)
      continue;
    h = sqrtf(h);
    float skip = hole > 0 ? root(hole * hole - dy * dy) : 0;
    int x1 = maxOf((int) floorf(cx - h), m_clip.x), x2 = minOf((int) ceilf(cx + h), m_clip.right());
    int s1 = (int) ceilf(cx - skip), s2 = (int) floorf(cx + skip);
    // distance from the center of the columns completely covered: solid1..solid2
    float solid2 = radius + half - .5f, solid1 = disc ? 0 : radius - half + .5f;
    solid2 = solid2 > 0 ? root(solid2 * solid2 - dy * dy) : 0;
    solid1 = root(solid1 * solid1 - dy * dy);
    auto p = row(y);
    RGB565 c = paint.vertical ? paint.at(y - m_oy) : paint.from;
    float ady = ax * dy, bdy = dy * bx, dy2 = dy * dy;
    for (int x = x1; x < x2; ++x) {
      if (x >= s1 && x < s2) {
        x = s2 - 1;
        continue;
      }
      float dx = x + .5f - cx;
      bool inside = all;
      if (!inside) {
        bool afterStart = ady >= ay * dx;
        bool beforeEnd  = dx * by >= bdy;
        inside = wide ? afterStart || beforeEnd : afterStart && beforeEnd;
      }
      float cov;
      if (inside) {
        float ad = fabsf(dx);
        if (ad >= solid1 && ad <= solid2) {
          p[x] = shader.horizontal ? shader.at(x - m_ox) : c;
          continue;
        }
        float d2 = dx * dx + dy2;
        cov = outer.inside(d2);
        if (!disc) {
          float k = inner.outside(d2);
          if (k < cov)
            cov = k;
        }
      } else {
        float ux = dx - ax * radius, uy = dy - ay * radius;
        float vx = dx - bx * radius, vy = dy - by * radius;
        float u = ux * ux + uy * uy, v = vx * vx + vy * vy;
        float m = u < v ? u : v;
        if (m > capLimit)
          continue;
        cov = cap.inside(m);
      }
      int k = (int) (cov * 32 + .5f);
      if (k <= 0)
        continue;
      RGB565 color = shader.horizontal ? shader.at(x - m_ox) : c;
      p[x] = k >= 32 ? color : mix(p[x], color, k);
    }
  }
}


void Painter::line(float x1, float y1, float x2, float y2, float thickness, RGB565 color)
{
  // in the coordinates of the widget: the same pixels wherever it is on the screen
  auto const clip = clipArea();
  float half = thickness / 2, reach = half + .5f;
  float dx = x2 - x1, dy = y2 - y1;
  float square = dx * dx + dy * dy;
  Edge  edge(half);
  int top  = maxOf((int) floorf(fminf(y1, y2) - reach), clip.y), bottom = minOf((int) ceilf(fmaxf(y1, y2) + reach), clip.bottom());
  int left = maxOf((int) floorf(fminf(x1, x2) - reach), clip.x), right  = minOf((int) ceilf(fmaxf(x1, x2) + reach), clip.right());
  for (int y = top; y < bottom; ++y)
    for (int x = left; x < right; ++x) {
      float px = x + .5f - x1, py = y + .5f - y1;
      float t = square > 0 ? unit((px * dx + py * dy) / square) : 0;
      float ex = px - t * dx, ey = py - t * dy;
      float d2 = ex * ex + ey * ey;
      if (d2 < reach * reach)
        dot(y + m_oy, x + m_ox, unit(edge.inside(d2)), color);
    }
}


// ends(i, top, bottom) gives the ends of the line i
template <typename Ends>
void Painter::verticals(int x, int count, Paint const & paint, Ends ends)
{
  auto const clip = clipArea();
  int const first = maxOf(clip.x - x, 0), last = minOf(clip.right() - x, count);
  // a group of rows at a time, to calculate only once the colors of a gradient
  constexpr int ROWS = 32;
  RGB565 colors[ROWS];
  for (int y0 = clip.y; y0 < clip.bottom() && first < last; y0 += ROWS) {
    int const y1 = minOf(y0 + ROWS, clip.bottom());
    for (int y = y0; y < y1; ++y)
      colors[y - y0] = paint.at(paint.vertical ? y : paint.start);
    for (int i = first; i < last; ++i) {
      float top, bottom;
      ends(i, top, bottom);
      // comparisons: fminf() and fmaxf() are slow. Nothing is drawn where a value isn't a number
      if (top < y0)
        top = y0;
      if (bottom > y1)
        bottom = y1;
      if (!(top < bottom))
        continue;
      int  a = (int) top, b = (int) bottom;        // not negative: inside the group
      if (top < 0)
        a = (int) floorf(top), b = (int) floorf(bottom);
      auto p = row(a + m_oy) + m_ox + x + i;
      // rows partially covered at the ends
      auto blend = [&] (int y, float coverage) {
        int alpha = (int) (coverage * 32 + .5f);
        *p = alpha >= 32 ? colors[y - y0] : mix(*p, colors[y - y0], alpha);
      };
      if (a == b) {
        blend(a, bottom - top);
        continue;
      }
      if (top > a) {
        blend(a, a + 1 - top);
        ++a;
        p += m_strip.w;
      }
      for (; a < b; ++a, p += m_strip.w)
        *p = colors[a - y0];
      if (bottom > b)
        blend(b, bottom - b);
    }
  }
}


void Painter::columns(int x, float const * top, float const * bottom, int count, Paint const & paint)
{
  verticals(x, count, paint, [=] (int i, float & t, float & b) { t = top[i]; b = bottom[i]; });
}


void Painter::curve(int x, float const * y, int count, float thickness, Paint const & paint)
{
  float const half = thickness / 2;
  verticals(x, count, paint, [=] (int i, float & t, float & b) {
    // from the middle point with the previous column to the one with the next column
    float v = y[i], m1 = i ? .5f * (v + y[i - 1]) : v, m2 = i < count - 1 ? .5f * (v + y[i + 1]) : v;
    t = (m1 < m2 ? minOf(v, m1) : minOf(v, m2)) - half;
    b = (m1 < m2 ? maxOf(v, m2) : maxOf(v, m1)) + half;
  });
}


void Painter::fillBelow(int x, float const * y, int count, float bottom, Paint const & paint)
{
  verticals(x, count, paint, [=] (int i, float & t, float & b) { t = y[i]; b = bottom; });
}


void Painter::pixels(Area const & a, std::function<void(int, int, int, RGB565 *)> const & function)
{
  Area r = a.clipped(clipArea());
  for (int y = r.y; y < r.bottom() && r.w > 0; ++y)
    function(r.x, y, r.w, row(y + m_oy) + m_ox + r.x);
}


void Painter::picture(int x, int y, Picture const & p)
{
  x += m_ox;
  y += m_oy;
  Area r = Area(x, y, p.width, p.height).clipped(m_clip);
  for (int j = r.y; j < r.bottom() && r.w > 0; ++j) {
    int  i = (j - y) * p.width + r.x - x;
    auto d = row(j) + r.x;
    if (!p.alpha)
      memcpy(d, p.pixels + i, r.w * sizeof(RGB565));
    else
      for (int n = 0; n < r.w; ++n)
        d[n] = mix(d[n], p.pixels[i + n], p.alpha[i + n]);
  }
}


void Painter::darken(Area const & a, int strength)
{
  Area r = a.moved(m_ox, m_oy).clipped(m_clip);
  for (int y = r.y; y < r.bottom(); ++y) {
    auto d = row(y);
    for (int x = r.x; x < r.right(); ++x)
      d[x] = mix(d[x], 0, strength);
  }
}


void Painter::mesh(Area const & a)
{
  Area r = a.moved(m_ox, m_oy).clipped(m_clip);
  for (int y = r.y; y < r.bottom(); ++y) {
    auto d = row(y);
    for (int x = r.x + ((r.x + y) & 1); x < r.right(); x += 2)
      d[x] = 0;
  }
}


void Painter::colorSquare(Area const & a, uint32_t color)
{
  Area r = a.moved(m_ox, m_oy), c = r.clipped(m_clip);
  int const red = (color >> 16) & 255, green = (color >> 8) & 255, blue = color & 255;
  for (int y = c.y; y < c.bottom(); ++y) {
    auto d = row(y);
    int  v = 256 - (y - r.y) * 256 / maxOf(r.h - 1, 1);
    for (int x = c.x; x < c.right(); ++x) {
      int  s = (x - r.x) * 256 / maxOf(r.w - 1, 1);
      auto level = [&] (int k) { return (uint32_t) ((255 - (((255 - k) * s) >> 8)) * v) >> 8; };
      d[x] = rgb((level(red) << 16) | (level(green) << 8) | level(blue));
    }
  }
}


// x, y = screen coordinates of the character
void Painter::glyph(int x, int y, Glyph const & g, uint8_t const * data, RGB565 color)
{
  x += g.left;
  y += g.top;
  int x1 = maxOf(x, m_clip.x), x2 = minOf(x + g.width, m_clip.right());
  int y1 = maxOf(y, m_clip.y), y2 = minOf(y + g.height, m_clip.bottom());
  if (x1 >= x2 || y1 >= y2)
    return;
  int stride = (g.width + 1) / 2;
  for (int j = y1; j < y2; ++j) {
    auto src = data + g.offset + (j - y) * stride;
    auto d   = row(j);
    for (int i = x1; i < x2; ++i) {
      int k = i - x;
      int a = (k & 1) ? src[k >> 1] & 15 : src[k >> 1] >> 4;
      if (a == 15)
        d[i] = color;
      else if (a)
        d[i] = mix(d[i], color, (a * 34) >> 4);
    }
  }
}


int Painter::text(int x, int y, char const * text, Font const & font, RGB565 color, int length)
{
  int start = x;
  auto end = length < 0 ? nullptr : text + length;
  bool draw = y + m_oy < m_clip.bottom() && y + m_oy + font.lineHeight > m_clip.y;
  while (!end || text < end) {
    auto c = nextChar(text);
    if (!c)
      break;
    auto g = font.find(c);
    if (!g)
      continue;
    if (draw)
      glyph(x + m_ox, y + m_oy, *g, font.data, color);
    x += g->advance;
  }
  return x - start;
}


void Painter::textIn(Area const & a, char const * str, Font const & font, RGB565 color, Align align)
{
  if (!visible(a))
    return;
  int w = font.textWidth(str);
  int y = a.y + (a.h - font.lineHeight) / 2;
  if (w <= a.w) {
    int x = align == Align::Left ? a.x : align == Align::Right ? a.right() - w : a.x + (a.w - w) / 2;
    text(x, y, str, font, color);
    return;
  }
  // too long: the characters that fit, then three dots
  auto point = font.find('.');
  int dots = point ? 3 * point->advance : 0;
  int x = a.x;
  while (auto c = nextChar(str)) {
    auto g = font.find(c);
    if (!g)
      continue;
    if (x + g->advance + dots > a.right())
      break;
    glyph(x + m_ox, y + m_oy, *g, font.data, color);
    x += g->advance;
  }
  if (dots && dots <= a.w)
    text(x, y, "...", font, color);
}


void Painter::icon(int x, int y, Icon icon, int size, RGB565 color)
{
  if (icon == Icon::None)
    return;
  auto const & font = findFont(FontFamily::Icons, size);
  auto g = font.find((int) icon);
  int d = (size - font.size) / 2;
  if (g)
    glyph(x + d + m_ox, y + d + m_oy, *g, font.data, color);
}


void Painter::pointer(int x, int y)
{
  static char const * const SHAPE[PointerHeight] = {
    "#",
    "##",
    "#.#",
    "#..#",
    "#...#",
    "#....#",
    "#.....#",
    "#......#",
    "#.......#",
    "#........#",
    "#.........#",
    "#......#####",
    "#...#..#",
    "#..# #..#",
    "#.#  #..#",
    "##    #..#",
    "#     #..#",
    "       #..#",
    "       ##",
  };
  x += m_ox;
  y += m_oy;
  for (int j = 0; j < PointerHeight; ++j) {
    if (y + j < m_clip.y || y + j >= m_clip.bottom())
      continue;
    auto d = row(y + j);
    for (int i = 0; SHAPE[j][i]; ++i)
      if (SHAPE[j][i] != ' ' && x + i >= m_clip.x && x + i < m_clip.right())
        d[x + i] = SHAPE[j][i] == '#' ? 0x0000 : 0xffff;
  }
}



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// VGAQuantizer


VGAQuantizer::VGAQuantizer()
{
  static const uint8_t BAYER[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
  auto level = [] (float v, int bayer) {
    // v = 0..3. Within 0.1 of a level it is that level (the 64 colors, rounded by RGB565, stay flat)
    float n = floorf(v + .5f);
    if (fabsf(v - n) < .1f)
      return (uint8_t) n;
    return (uint8_t) floorf(v + (bayer + .5f) / 16);
  };
  for (int i = 0; i < 16; ++i) {
    for (int v = 0; v < 32; ++v)
      m_level5[i][v] = level(v * 3 / 31.0f, BAYER[i]);
    for (int v = 0; v < 64; ++v)
      m_level6[i][v] = level(v * 3 / 63.0f, BAYER[i]);
  }
  memset(m_index, 0, sizeof(m_index));
}


uint8_t VGAQuantizer::pack(RGB565 color)
{
  int r = ((color >> 11) * 3 + 15) / 31;
  int g = (((color >> 5) & 63) * 3 + 31) / 63;
  int b = ((color & 31) * 3 + 15) / 31;
  return r | (g << 2) | (b << 4);
}


void VGAQuantizer::setPalette(uint8_t const * colors, int count)
{
  for (int c = 0; c < 64; ++c) {
    int best = 0, bestDistance = 1000;
    for (int i = 0; i < count; ++i) {
      int dr = (c & 3) - (colors[i] & 3);
      int dg = ((c >> 2) & 3) - ((colors[i] >> 2) & 3);
      int db = ((c >> 4) & 3) - ((colors[i] >> 4) & 3);
      int d  = 3 * dr * dr + 6 * dg * dg + 2 * db * db;
      if (d < bestDistance) {
        best         = i;
        bestDistance = d;
      }
    }
    m_index[c] = best;
  }
}


void VGAQuantizer::convert(RGB565 const * src, uint8_t * dest, int x, int y, int count) const
{
  // src is aligned to 4 bytes: the strips start at even columns
  int const base = (y & 3) * 4;
  // runs of the same color are common: the last pair is remembered (the matrix has a period of 4 columns)
  uint32_t last[2] = { 0, 0 };
  uint8_t  out[2]  = { 0, 0 };
  bool     valid[2] = { false, false };
  for (int i = 0; i < count; i += 2) {
    // flat parts: 8 pixels at a time, after the first ones have given the bytes of both phases
    if (i >= 4 && ((uintptr_t) dest & 3) == 0 && valid[0] && valid[1] && last[0] == last[1]) {
      int phase = ((x + i) >> 1) & 1;
      uint32_t c     = last[0];
      uint32_t bytes = (out[phase] | (out[phase ^ 1] << 8)) * 0x10001u;
      auto s32 = (uint32_t const *) (src + i);
      while (i + 8 <= count && s32[0] == c && s32[1] == c && s32[2] == c && s32[3] == c) {
        *(uint32_t *) dest = bytes;
        dest += 4;
        s32  += 4;
        i    += 8;
      }
      if (i >= count)
        break;
    }
    uint32_t pair  = src[i] | ((uint32_t) src[i + 1] << 16);
    int      phase = ((x + i) >> 1) & 1;
    if (!valid[phase] || last[phase] != pair) {
      int     m = base + phase * 2;
      RGB565  a = src[i], b = src[i + 1];
      uint8_t p = m_level5[m][a >> 11]     | (m_level6[m][(a >> 5) & 63] << 2)     | (m_level5[m][a & 31] << 4);
      uint8_t q = m_level5[m + 1][b >> 11] | (m_level6[m + 1][(b >> 5) & 63] << 2) | (m_level5[m + 1][b & 31] << 4);
      last[phase]  = pair;
      out[phase]   = (m_index[p] << 4) | m_index[q];
      valid[phase] = true;
    }
    *dest++ = out[phase];
  }
}


} } // end of namespaces
