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


#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <cmath>

#include "devdrivers/chordrecognizer.h"

#include "views.h"
#include "notefonts.h"


using ft::Align;
using ft::Area;
using ft::Font;
using ft::Paint;
using ft::Painter;
using ft::RGB565;
using ft::Role;
using ft::TextStyle;


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Colors, notes, numbers


static constexpr struct { uint32_t tft, vga; } Inks[(int) Ink::Count] = {
  { 0x9e80ff, 0xaa55ff },      // Violet
  { 0x423280, 0x5500aa },      // VioletDark
  { 0x4c2e10, 0x555500 },      // AccentDark
  { 0xa46016, 0xaa5500 },      // AccentMid
  { 0x16543a, 0x005500 },      // GreenDark
  { 0x424c64, 0x555555 },      // Line
};


RGB565 ink(Ink value)
{
  auto & i = Inks[(int) value];
  return ft::rgb(ft::App::instance()->isVGA() ? i.vga : i.tft);
}


std::vector<uint32_t> vgaInks()
{
  std::vector<uint32_t> r;
  for (auto & i : Inks)
    r.push_back(i.vga);
  return r;
}


float midiNote(float frequency)
{
  return 69.0f + 12.0f * log2f(frequency / options.reference);
}


char const * pitchName(int midi)
{
  return fabgl::ChordRecognizer::noteName((midi + 120) % 12, options.italian, false);
}


int octaveOf(int midi)
{
  return (midi + 120) / 12 - 11;
}


template <typename... Args>
static std::string format(char const * text, Args... args)
{
  char buffer[80];
  snprintf(buffer, sizeof(buffer), text, args...);
  return buffer;
}


// "440.2 Hz  A4 +1"
static std::string formatPitch(float f)
{
  float m = midiNote(f);
  int   n = (int) lroundf(m);
  return format(f < 1000 ? "%.1f Hz" : "%.3f kHz", f < 1000 ? f : f / 1000) + format("  %s%d %+d", pitchName(n), octaveOf(n), (int) lroundf((m - n) * 100));
}


static float toDecibel(float amplitude)
{
  return amplitude > 1e-6f ? 20.0f * log10f(amplitude) : -120.0f;
}


// the smallest of NoteFonts have only the sharp sign
static Font const & signFont(int size)
{
  auto r = &NoteFonts[0];
  for (auto & f : NoteFonts)
    if (f.size <= size && f.find(0x266f))
      r = &f;
  return *r;
}


// text with "#" written as a sharp sign, y = top of the line. Without a painter it only measures. Returns the width
static int noteText(Painter * painter, int x, int y, char const * text, Font const & font, RGB565 color)
{
  auto & signs = signFont(font.size);
  int    x0    = x;
  while (*text) {
    int n = strcspn(text, "#");
    if (n)
      x += painter ? painter->text(x, y, text, font, color, n) : font.textWidth(text, n);
    text += n;
    if (*text == '#') {
      x += painter ? painter->text(x, y + font.ascent - signs.ascent, "\u266f", signs, color) : signs.textWidth("\u266f");
      ++text;
    }
  }
  return x - x0;
}


static void noteTextIn(Painter & painter, Area const & a, char const * text, Font const & font, RGB565 color, Align align = Align::Left)
{
  if (!painter.visible(a))
    return;
  int w = noteText(nullptr, 0, 0, text, font, color);
  int x = align == Align::Left ? a.x : align == Align::Right ? a.right() - w : a.x + (a.w - w) / 2;
  noteText(&painter, x, a.y + (a.h - font.lineHeight) / 2, text, font, color);
}


// fminf() and fmaxf() are slow: they are called for every column and every sample
static inline float least(float a, float b)
{
  return a < b ? a : b;
}


static inline float most(float a, float b)
{
  return a > b ? a : b;
}


static inline float clampTo(float v, float min, float max)
{
  return v < min ? min : v > max ? max : v;
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// StatusBar


Area StatusBar::barsArea() const
{
  return Area(dp(30), m_area.h / 2 - dp(6), dp(6) * BARS, dp(12));
}


void StatusBar::update(bool ready, int level)
{
  if (ready != m_ready) {
    m_ready = ready;
    invalidate();
  }
  // the level falls slowly
  m_level  = most(toDecibel(level / 32768.0f), m_level - 2);
  int bars = std::clamp((int) ceilf((m_level - LOWEST) / STEP), 0, BARS);
  if (bars != m_bars) {
    m_bars = bars;
    invalidate(barsArea());
  }
}


void StatusBar::draw(Painter & painter)
{
  auto & a    = app();
  int    size = dp(20);
  auto   bars = barsArea();
  painter.icon(dp(2), (m_area.h - size) / 2, ft::Icon::Microphone, size, a.color(m_ready ? Role::Accent : Role::Danger));
  if (m_ready)
    for (int i = 0; i < BARS; ++i) {
      auto role = i >= m_bars ? Role::Raised : i >= BARS - 2 ? Role::Danger : i >= BARS - 6 ? Role::Accent : Role::Ok;
      painter.fill(Area(bars.x + i * dp(6), bars.y, dp(4), bars.h), a.color(role));
    }
  else
    painter.textIn(Area(bars.x, 0, bars.w, m_area.h), tr(T::NoMicrophone), a.font(TextStyle::Body), a.color(Role::Danger));
  painter.textIn(Area(bars.right(), 0, m_area.w - bars.right(), m_area.h), "FabGL SoundScope", a.font(TextStyle::Title), a.color(Role::Accent), Align::Center);
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SoundView


bool SoundView::drawCard(Painter & painter)
{
  auto & a = app();
  Area all(0, 0, m_area.w, m_area.h);
  painter.fillRound(all, dp(a.theme().radius), a.color(Role::Card));
  if (!m_ready)
    painter.textIn(all, tr(T::NoMicrophone), a.font(TextStyle::Title), a.color(Role::Dim), Align::Center);
  return m_ready;
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// SpectrumView


static constexpr struct { int frequency; char const * text; } Marks[] = {
  { 30, "30" }, { 60, "60" }, { 125, "125" }, { 250, "250" }, { 500, "500" }, { 1000, "1k" }, { 2000, "2k" }, { 4000, "4k" }, { 8000, "8k" }, { 16000, "16k" }
};


// half dB steps
static uint8_t pack(float dB)    { return std::clamp((int) ((dB + 127) * 2), 0, 255); }
static float   unpack(uint8_t v) { return v * .5f - 127; }


// from the lowest to the highest level: black, violet, red, orange, white
// "steps": only these colors, without the ones between them
static RGB565 heatColor(float v, RGB565 lowest, bool steps = false)
{
  auto & a = *ft::App::instance();
  RGB565 const colors[6] = { lowest, ink(Ink::VioletDark), ink(Ink::Violet), a.color(Role::Danger), a.color(Role::Accent), a.color(Role::Text) };
  static constexpr float At[6] = { 0, .22f, .42f, .62f, .82f, 1 };
  int i = 0;
  while (i < 4 && v > At[i + 1])
    ++i;
  int level = (int) (clampTo((v - At[i]) / (At[i + 1] - At[i]), 0, 1) * 32 + .5f);
  return ft::mix(colors[i], colors[i + 1], steps ? level < 16 ? 0 : 32 : level);
}


void SpectrumView::layout()
{
  Area plot(dp(30), dp(25), 0, 0);
  plot.w = std::clamp(m_area.w - plot.x - dp(8), DEPTH * 2 + 2, Spectrum::MAXCOLUMNS);
  plot.h = std::max(m_area.h - plot.y - dp(18), 2);
  if (plot == m_plot)
    return;
  m_plot  = plot;
  m_view  = -1;
  m_valid = false;
  m_rows.assign(m_plot.w * DEPTH, 0);
  m_history.assign(m_plot.w * m_plot.h, 0);
  m_picture.assign(m_plot.w * m_plot.h, 0);
  m_next = 0;
}


// points of the curve asked to the listener
int SpectrumView::columns() const
{
  return m_view == ViewSonogram ? m_plot.h : m_view == ViewCascade ? cascadeColumns() : m_plot.w;
}


void SpectrumView::start()
{
  if (m_plot.empty())
    return;       // update() calls it again
  if (options.spectrum != m_view) {
    m_view   = options.spectrum;
    m_cursor = -1;
    m_valid  = false;
    if (!m_sound.held())
      clearHistory();
  }
  if (m_view == ViewHarmonics)
    m_sound.setAnalysis(Analysis::Harmonics);
  else
    m_sound.setAnalysis(Analysis::Curve, columns());
  invalidate();
}


void SpectrumView::clearHistory()
{
  std::fill(m_history.begin(), m_history.end(), 0);
  std::fill(m_rows.begin(), m_rows.end(), 0);
  m_time = app().time();
}


void SpectrumView::update()
{
  if (m_ready != m_sound.ready()) {
    m_ready = m_sound.ready();
    invalidate();
  }
  if (m_view != options.spectrum)
    start();
  bool changed = false;
  if (m_cursor >= 0 && !m_touching && !m_sound.held() && (int32_t) (app().time() - m_cursorUntil) > 0) {
    m_cursor = -1;
    changed  = true;
  }
  auto heard = m_sound.heard();
  if (heard) {
    if (m_view == ViewHarmonics) {
      m_heard = heard;
      if (heard->pitch > 0) {
        m_pitch = heard->pitch;
        m_valid = true;
      }
      changed = true;
    } else if (heard->columns == columns()) {      // else: results asked by the previous view
      m_heard = heard;
      // the cascade takes longer to be drawn: only when it has a new line
      bool first = !m_valid;
      m_valid = true;
      updateTop();
      changed |= m_sound.held() || remember() || m_view != ViewCascade || first;
    } else
      m_valid = false;
  }
  if (changed) {
    arrange();
    invalidate();
  }
}


void SpectrumView::moved(int x, int y)
{
  m_cursor = m_view == ViewSonogram ? std::clamp(m_plot.bottom() - 1 - y, 0, m_plot.h - 1) : std::clamp(x - m_plot.x, 0, columns() - 1);
  m_cursorUntil = app().time() + 4000;
  if (m_valid)
    arrange();
  invalidate();
}


float SpectrumView::yOf(float dB) const
{
  return m_plot.y + clampTo((m_top - dB) / range(), 0, 1) * m_plot.h;
}


// top of the scale: multiples of 10 dB, it goes down only when the sound has been lower for a while
void SpectrumView::updateTop()
{
  if (options.fixedTop) {
    m_top = 0;
    return;
  }
  float highest = m_heard->peakLevel;
  if (m_view == ViewBars || m_view == ViewBoth)
    for (int i = 0; i < m_heard->bands; ++i)
      highest = most(highest, m_heard->band[i]);
  float wanted = std::clamp((int) ceilf((highest + 4) / 10) * 10, -40, 0);
  auto  now    = app().time();
  if (wanted >= m_top) {
    m_top      = wanted;
    m_lowSince = now;
  } else if (now - m_lowSince > 4000) {
    m_top     -= 10;
    m_lowSince = now - 3000;
  }
}


// adds the last curve to the sonogram or to the cascade
bool SpectrumView::remember()
{
  auto now = app().time();
  if (m_view == ViewSonogram) {
    int count = (now - m_time) / COLUMN_MS;
    if (count > 50) {
      // the page was hidden
      m_time = now - COLUMN_MS;
      count  = 1;
    }
    m_time += count * COLUMN_MS;
    for (int i = count; i > 0; --i) {
      for (int r = 0; r < m_plot.h; ++r)
        m_history[(m_plot.h - 1 - r) * m_plot.w + m_next] = pack(m_heard->curve[r]);
      m_next = (m_next + 1) % m_plot.w;
    }
    return count > 0;
  }
  if (m_view != ViewCascade || now - m_time <= 110)
    return false;
  m_time = now;
  m_row  = (m_row + 1) % DEPTH;
  auto dst = &m_rows[m_row * m_plot.w];
  for (int c = 0; c < cascadeColumns(); ++c)
    dst[c] = pack(m_heard->curve[c]);
  return true;
}


int SpectrumView::bandAt(float frequency) const
{
  int best = 0;
  float nearest = 1000;
  for (int i = 0; i < m_heard->bands; ++i) {
    float d = fabsf(log2f(Spectrum::bandCenter(i, m_heard->perOctave) / frequency));
    if (d < nearest) {
      nearest = d;
      best    = i;
    }
  }
  return best;
}


void SpectrumView::arrange()
{
  if (!m_valid)
    return;
  arrangeReadout();
  switch (m_view) {
    case ViewBars:
    case ViewLine:
    case ViewBoth:
      if (m_view != ViewLine)
        arrangeBars();
      if (m_view != ViewBars) {
        m_curve.resize(m_plot.w);
        m_curveHold.resize(m_plot.w);
        for (int c = 0; c < m_plot.w; ++c) {
          m_curve[c]     = yOf(m_heard->curve[c]);
          m_curveHold[c] = yOf(m_heard->curveHold[c]);
        }
      }
      break;
    case ViewSonogram:
      m_heat.resize(256);
      for (int i = 0; i < 256; ++i)
        m_heat[i] = heatColor((unpack(i) - m_top) / range() + 1, app().color(Role::Background));
      break;
    case ViewCascade:
      arrangeCascade();
      break;
  }
}


void SpectrumView::arrangeReadout()
{
  m_left.clear();
  m_right.clear();
  if (m_view == ViewHarmonics) {
    int n   = m_cursor >= 0 ? std::clamp((m_cursor + m_plot.x - dp(8)) * Spectrum::HARMONICS / (m_area.w - dp(16)), 0, Spectrum::HARMONICS - 1) : 0;
    m_left  = formatPitch(m_pitch * (n + 1));
    m_right = format("THD %.1f%%", m_heard->distortion * 100);
    return;
  }
  float frequency = m_heard->peakFrequency, dB = m_heard->peakLevel;
  if (m_cursor >= 0) {
    frequency = Spectrum::columnFrequency(m_cursor, m_heard->columns);
    dB        = m_heard->curve[m_cursor];
    if (m_view == ViewBars) {
      int b     = bandAt(frequency);
      frequency = Spectrum::bandCenter(b, m_heard->perOctave);
      dB        = m_heard->band[b];
    }
  } else if (dB < -100)
    return;       // only noise
  static char const * const Weights[] = { "", " (A)", " (C)" };
  m_left  = formatPitch(frequency);
  m_right = format("%.1f dB%s", dB, Weights[options.weighting]);
}


void SpectrumView::arrangeBars()
{
  int const columns = m_heard->columns, perOctave = m_heard->perOctave;
  float const ratio = exp2f(0.5f / perOctave);
  m_bars.resize(m_heard->bands);
  for (int i = 0; i < m_heard->bands; ++i) {
    float f  = Spectrum::bandCenter(i, perOctave);
    int   x1 = std::max(0, (int) lroundf(Spectrum::frequencyColumn(f / ratio, columns)));
    int   x2 = std::min(columns, (int) lroundf(Spectrum::frequencyColumn(f * ratio, columns)));
    m_bars[i] = { (int16_t) x1, (int16_t) (x2 - x1 - (x2 - x1 > 6 ? 2 : 1)), (int16_t) yOf(m_heard->band[i]), (int16_t) yOf(m_heard->bandHold[i]) };
  }
}


// the last spectra one behind the other, the newest in front
void SpectrumView::arrangeCascade()
{
  auto & a = app();
  int   const w = m_plot.w, h = m_plot.h, columns = cascadeColumns();
  int   const rise   = h * 45 / 100;                 // of the last line
  float const height = h - rise;
  auto  const card   = a.color(Role::Card);
  std::fill(m_picture.begin(), m_picture.end(), card);
  RGB565 colors[65];
  for (int i = 0; i <= 64; ++i)
    colors[i] = heatColor(i / 64.0f, a.color(Role::Raised), a.isVGA());      // on a VGA a mixed color is made of dots: too much for thin lines
  // from the front: "horizon" is the highest row already drawn in a column, only what is above it is visible
  std::vector<float> horizon(w, h), y(columns);
  for (int age = 0; age < DEPTH; ++age) {
    auto  row  = &m_rows[((m_row - age + DEPTH) % DEPTH) * w];
    int   x    = age * 2;
    float base = h - 1 - age * rise / DEPTH;
    for (int c = 0; c < columns; ++c)
      y[c] = base - clampTo((unpack(row[c]) - m_top) / range() + 1, 0, 1) * height;
    for (int c = 0; c < columns; ++c) {
      float v1 = c ? .5f * (y[c] + y[c - 1]) : y[c], v2 = c < columns - 1 ? .5f * (y[c] + y[c + 1]) : y[c];
      float top = most(least(y[c], least(v1, v2)) - .6f, 0), bottom = least(most(y[c], most(v1, v2)) + .6f, horizon[x + c]);
      if (top >= bottom)
        continue;
      horizon[x + c] = top;
      auto color = colors[(int) ((base - y[c]) / height * 64)];
      int  r1 = (int) top, r2 = (int) bottom;
      auto p  = &m_picture[r1 * w + x + c];
      if (r1 == r2) {
        *p = ft::mix(*p, color, (int) ((bottom - top) * 32));
        continue;
      }
      *p = ft::mix(*p, color, (int) ((r1 + 1 - top) * 32));
      for (int r = r1 + 1; r < r2; ++r)
        *(p += w) = color;
      if (bottom > r2) {
        p += w;
        *p = ft::mix(*p, color, (int) ((bottom - r2) * 32));
      }
    }
  }
}


void SpectrumView::draw(Painter & painter)
{
  if (!drawCard(painter))
    return;
  auto & a = app();
  if (!m_valid) {
    if (m_view == ViewHarmonics)
      painter.textIn(Area(0, 0, m_area.w, m_area.h), tr(T::PlayANote), a.font(TextStyle::Title), a.color(Role::Dim), Align::Center);
    return;
  }
  drawReadout(painter);
  switch (m_view) {
    case ViewHarmonics:
      drawHarmonics(painter);
      break;
    case ViewSonogram:
      drawSonogram(painter);
      break;
    case ViewCascade:
      drawFrequencies(painter, cascadeColumns(), false);
      painter.picture(m_plot.x, m_plot.y, ft::Picture { (int16_t) m_plot.w, (int16_t) m_plot.h, m_picture.data(), nullptr });
      if (m_cursor >= 0) {
        int rise = m_plot.h * 45 / 100;
        painter.fill(Area(m_plot.x + m_cursor, m_plot.y + rise, 1, m_plot.h - rise), ink(Ink::Violet));
      }
      break;
    default:
      drawSpectrum(painter);
      break;
  }
}


void SpectrumView::drawReadout(Painter & painter)
{
  auto & a = app();
  auto & f = a.font(TextStyle::Strong);
  Area line(dp(12), dp(2), m_area.w - dp(24), m_plot.y - dp(2));
  bool harmonics = m_view == ViewHarmonics, now = !harmonics || m_heard->pitch > 0;
  auto color = m_cursor >= 0 ? ink(Ink::Violet) : a.color(now ? Role::Text : Role::Dim);
  painter.textIn(line, m_right.c_str(), f, harmonics ? a.color(now ? Role::Text : Role::Dim) : color, Align::Right);
  if (m_cursor < 0 && !harmonics) {
    painter.textIn(line, tr(T::Peak), f, a.color(Role::Dim));
    line.x += f.textWidth(tr(T::Peak)) + dp(8);
  }
  noteTextIn(painter, line, m_left.c_str(), f, color);
}


void SpectrumView::drawFrequencies(Painter & painter, int columns, bool lines)
{
  auto & a = app();
  auto & f = a.font(TextStyle::Small);
  for (auto & m : Marks) {
    int x = m_plot.x + (int) lroundf(Spectrum::frequencyColumn(m.frequency, columns));
    if (lines)
      painter.fill(Area(x, m_plot.y, 1, m_plot.h), a.color(Role::Raised));
    painter.textIn(Area(x - dp(20), m_plot.bottom(), dp(40), m_area.h - m_plot.bottom()), m.text, f, a.color(Role::Dim), Align::Center);
  }
}


void SpectrumView::drawSpectrum(Painter & painter)
{
  auto & a      = app();
  auto & small  = a.font(TextStyle::Small);
  int    bottom = m_plot.bottom();
  // levels
  int step = range() > 60 ? 20 : 10;
  for (int d = 0; d <= range(); d += step) {
    int y = m_plot.y + d * m_plot.h / (int) range();
    painter.fill(Area(m_plot.x, y, m_plot.w, 1), a.color(Role::Raised));
    if (d < range())
      painter.textIn(Area(0, y - (d ? small.lineHeight / 2 : dp(4)), m_plot.x - dp(4), small.lineHeight), format("%d", (int) m_top - d).c_str(), small, a.color(Role::Dim), Align::Right);
  }
  drawFrequencies(painter, m_plot.w, true);

  if (m_view != ViewLine) {
    bool both = m_view == ViewBoth;
    auto from = both ? ink(Ink::VioletDark) : a.color(Role::Accent2), to = both ? from : a.color(Role::Accent);
    // on a VGA the gradient would be made of dots
    auto paint = a.isVGA() || both ? Paint(to) : Paint::vertically(from, to, m_plot.y, m_plot.y + m_plot.h * 2 / 3);
    auto hold  = both ? ink(Ink::Violet) : a.color(Role::Text);
    int  lit   = m_cursor >= 0 && !both ? bandAt(Spectrum::columnFrequency(m_cursor, m_plot.w)) : -1;
    for (int i = 0; i < (int) m_bars.size(); ++i) {
      auto & b = m_bars[i];
      painter.fill(Area(m_plot.x + b.x, b.y, b.w, bottom - b.y), i == lit ? Paint(ink(Ink::Violet)) : paint);
      if (options.peakHold && b.hold < bottom - 1)
        painter.fill(Area(m_plot.x + b.x, b.hold - dp(1), b.w, dp(2)), hold);
    }
  }

  if (m_view != ViewBars) {
    if (m_view == ViewLine) {
      auto accent = a.color(Role::Accent), card = a.color(Role::Card);
      painter.fillBelow(m_plot.x, m_curve.data(), m_plot.w, bottom,
                        a.isVGA() ? Paint(ink(Ink::AccentDark)) : Paint::vertically(ft::mix(card, accent, 16), ft::mix(card, accent, 3), m_plot.y, bottom));
      if (options.peakHold)
        painter.curve(m_plot.x, m_curveHold.data(), m_plot.w, 1, a.color(Role::Dim));
    }
    painter.curve(m_plot.x, m_curve.data(), m_plot.w, dp(1.6f), a.color(Role::Accent));
    if (m_cursor >= 0) {
      painter.fill(Area(m_plot.x + m_cursor, m_plot.y, 1, m_plot.h), ink(Ink::Violet));
      painter.circle(m_plot.x + m_cursor + .5f, m_curve[m_cursor], dp(4), ink(Ink::Violet));
    }
  }
}


// time to the right, frequency upwards
void SpectrumView::drawSonogram(Painter & painter)
{
  auto & a     = app();
  auto & small = a.font(TextStyle::Small);
  auto   dim   = a.color(Role::Dim);
  painter.pixels(m_plot, [this] (int x, int y, int count, RGB565 * colors) {
    auto row = &m_history[(y - m_plot.y) * m_plot.w];
    int  i   = (m_next + x - m_plot.x) % m_plot.w;
    while (count > 0) {
      int n = std::min(count, m_plot.w - i);
      for (auto p = row + i, end = p + n; p < end; ++p)
        *colors++ = m_heat[*p];
      count -= n;
      i      = 0;
    }
  });
  // every other label when there isn't room for all of them
  bool all = m_plot.h > small.lineHeight * 10;
  for (int i = all ? 0 : 1; i < (int) std::size(Marks); i += all ? 1 : 2) {
    int y = m_plot.bottom() - 1 - (int) lroundf(Spectrum::frequencyColumn(Marks[i].frequency, m_plot.h));
    painter.fill(Area(m_plot.x - dp(3), y, dp(3), 1), dim);
    painter.textIn(Area(0, y - small.lineHeight / 2, m_plot.x - dp(4), small.lineHeight), Marks[i].text, small, dim, Align::Right);
  }
  for (int sec = 0; sec * 1000 / COLUMN_MS < m_plot.w; sec += 2) {
    int x = m_plot.right() - 1 - sec * 1000 / COLUMN_MS;
    painter.fill(Area(x, m_plot.bottom(), 1, dp(3)), dim);
    if (sec && x > m_plot.x + dp(12))
      painter.textIn(Area(x - dp(20), m_plot.bottom() + dp(2), dp(40), m_area.h - m_plot.bottom() - dp(2)), format("-%d s", sec).c_str(), small, dim, Align::Center);
  }
  if (m_cursor >= 0)
    painter.fill(Area(m_plot.x, m_plot.bottom() - 1 - m_cursor, m_plot.w, 1), ink(Ink::Violet));
}


void SpectrumView::drawHarmonics(Painter & painter)
{
  static constexpr int   N     = Spectrum::HARMONICS;
  static constexpr float RANGE = 60;
  auto & a     = app();
  auto & small = a.font(TextStyle::Small);
  bool   now   = m_heard->pitch > 0;
  int    left  = dp(8), w = m_area.w - 2 * left, top = m_plot.y + small.lineHeight, bottom = m_plot.bottom();
  int    lit   = m_cursor >= 0 ? std::clamp((m_cursor + m_plot.x - left) * N / w, 0, N - 1) : -1;
  float  highest = -200;
  for (float v : m_heard->harmonics)
    highest = most(highest, v);
  for (int d = 0; d <= RANGE; d += 20)
    painter.fill(Area(left, top + d * (bottom - top) / (int) RANGE, w, 1), a.color(Role::Raised));
  for (int i = 0; i < N; ++i) {
    int   x1 = left + w * i / N + dp(2), x2 = left + w * (i + 1) / N - dp(2);
    float dB = m_heard->harmonics[i] - highest;
    int   y  = top + (int) (least(-dB, RANGE) / RANGE * (bottom - top));
    auto  color = i == lit ? ink(Ink::Violet) : !now ? ink(Ink::Line) : i == 0 ? a.color(Role::Accent) : ink(i & 1 ? Ink::VioletDark : Ink::AccentMid);
    painter.fill(Area(x1, y, x2 - x1, bottom - y), color);
    Area text(x1 - dp(6), 0, x2 - x1 + dp(12), small.lineHeight);
    if (dB > -RANGE)
      painter.textIn(text.moved(0, y - small.lineHeight), format("%d", (int) lroundf(dB)).c_str(), small, a.color(now ? Role::Text : Role::Dim), Align::Center);
    painter.textIn(text.moved(0, bottom + (m_area.h - bottom - small.lineHeight) / 2), format("%d", i + 1).c_str(), small, a.color(Role::Dim), Align::Center);
  }
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// TunerView


void TunerView::layout()
{
  int h = m_area.h, w = m_area.w;
  m_note  = Area(0, 0, w, h * 52 / 100);
  m_scale = Area(0, m_note.bottom(), w, h * 20 / 100);
  m_strip = Area(dp(8), m_scale.bottom() + dp(4), w - dp(16), h - m_scale.bottom() - dp(12));
  if ((int) m_drift.size() != m_strip.w)
    m_drift.assign(std::max(m_strip.w, 1), NAN);
}


void TunerView::start()
{
  m_sound.setAnalysis(Analysis::Pitch);
  m_count  = 0;
  m_active = false;
  m_locked = -1;
  m_target = -1;
  m_state  = State();
  std::fill(m_drift.begin(), m_drift.end(), NAN);
  invalidate();
}


void TunerView::refresh()
{
  m_state = State();
  show();
  invalidate();
}


void TunerView::update()
{
  if (m_ready != m_sound.ready()) {
    m_ready = m_sound.ready();
    invalidate();
  }
  auto heard = m_sound.heard();
  if (!heard || m_sound.held() || m_drift.empty())
    return;
  auto  now = app().time();
  float f   = heard->pitch;
  if (f > 0) {
    add(midiNote(f) * 100);
    m_lastTime = now;
  } else if (now - m_lastTime > 400) {
    m_active = false;
    m_count  = 0;
  }
  bool empty = std::all_of(m_drift.begin(), m_drift.end(), [] (float v) { return std::isnan(v); });
  m_drift.erase(m_drift.begin());
  m_drift.push_back(m_active && f > 0 ? deviation() : NAN);
  if (options.tuner == TunerSynth && (!empty || !std::isnan(m_drift.back())))
    invalidate(m_strip);
  show();
}


// invalidates only what is different from what is on the screen
void TunerView::show()
{
  State s;
  s.target = m_target;
  s.active = m_active;
  if (m_target >= 0) {
    float cents = deviation(), frequency = options.reference * exp2f((m_cents / 100 - 69) / 12);
    s.color     = m_active ? colorOf(cents) : app().color(Role::Dim);
    s.needle    = needle();
    s.frequency = format(frequency < 1000 ? "%.2f" : "%.1f", frequency);
    s.cents     = format(fabsf(cents) < 100 ? "%+.1f" : "%+.0f", cents);
  }
  int side = m_note.w / 4;
  if (s.target != m_state.target || s.active != m_state.active || s.color != m_state.color) {
    invalidate(m_note);
    invalidate(m_scale);
    if (options.tuner != TunerSynth)
      invalidate(m_strip.inset(-dp(2)));
  } else {
    if (s.frequency != m_state.frequency)
      invalidate(Area(0, 0, side, m_note.h));
    if (s.cents != m_state.cents)
      invalidate(Area(m_note.w - side, 0, side, m_note.h));
    if (s.needle != m_state.needle) {
      int x = std::min(s.needle, m_state.needle) - dp(6);
      invalidate(Area(x, m_scale.y, abs(s.needle - m_state.needle) + dp(12), m_scale.h));
    }
  }
  m_state = std::move(s);
}


int TunerView::touchDistance(int x, int y) const
{
  return options.tuner != TunerSynth && m_ready && m_strip.contains(x, y) ? 0 : -1;
}


// a string: the others are ignored until it is touched again
void TunerView::pressed(int x, int)
{
  int i    = std::clamp((x - m_strip.x) * stringsCount() / m_strip.w, 0, stringsCount() - 1);
  m_locked = m_locked == i ? -1 : i;
  choose();
  show();
  invalidate(m_strip.inset(-dp(2)));
}


int TunerView::stringNote(int i)
{
  static const uint8_t Guitar[6] = { 40, 45, 50, 55, 59, 64 };       // E2 A2 D3 G3 B3 E4
  static const uint8_t Bass[4]   = { 28, 33, 38, 43 };               // E1 A1 D2 G2
  return options.tuner == TunerBass ? Bass[i] : Guitar[i];
}


RGB565 TunerView::colorOf(float cents) const
{
  return app().color(fabsf(cents) < 3 ? Role::Ok : fabsf(cents) < 15 ? Role::Accent : Role::Danger);
}


// new pitch, in cents from the MIDI note 0
void TunerView::add(float cents)
{
  if (m_count > 0 && fabsf(cents - m_cents) > 70) {
    // another note, or a mistake: it must be heard twice
    if (++m_different < 2)
      return;
    m_count = 0;
  }
  m_different = 0;
  m_last[m_count % MEDIAN] = cents;
  ++m_count;
  float sorted[MEDIAN] = { };
  int   n = std::min(m_count, MEDIAN);
  for (int i = 0; i < n; ++i) {
    int k = i;
    for (; k > 0 && sorted[k - 1] > m_last[i]; --k)
      sorted[k] = sorted[k - 1];
    sorted[k] = m_last[i];
  }
  float median = n & 1 ? sorted[n / 2] : 0.5f * (sorted[n / 2 - 1] + sorted[n / 2]);
  m_cents = n == 1 ? cents : m_cents + (median - m_cents) * 0.35f;
  // the first period of a note is not stable
  if (m_count >= 2)
    m_active = true;
  if (m_active)
    choose();
}


void TunerView::choose()
{
  if (m_count == 0 && m_target < 0)
    return;
  if (options.tuner == TunerSynth) {
    if (m_target < 0 || fabsf(deviation()) > 55)
      m_target = (int) lroundf(m_cents / 100);
  } else if (m_locked >= 0) {
    m_target = stringNote(m_locked);
  } else {
    int best = 0;
    for (int i = 1; i < stringsCount(); ++i)
      if (fabsf(m_cents - stringNote(i) * 100) < fabsf(m_cents - stringNote(best) * 100))
        best = i;
    m_target = stringNote(best);
  }
}


// column of the middle of the needle
int TunerView::needle() const
{
  return m_scale.w / 2 + (int) lroundf(clampTo(deviation(), -52, 52) * (m_scale.w / 2 - dp(24)) / 50);
}


void TunerView::draw(Painter & painter)
{
  bool ready = drawCard(painter);
  if (!ready)
    return;
  if (painter.visible(m_note))
    drawNote(painter);
  if (painter.visible(m_scale))
    drawScale(painter);
  if (!painter.visible(m_strip.inset(-dp(2))))
    return;
  if (options.tuner == TunerSynth)
    drawDrift(painter);
  else
    drawStrings(painter);
}


void TunerView::drawNote(Painter & painter)
{
  auto & a = app();
  auto & s = m_state;
  if (s.target < 0) {
    painter.textIn(m_note, tr(T::PlayANote), a.font(TextStyle::Title), a.color(Role::Dim), Align::Center);
    return;
  }
  // note, with a smaller octave
  int const count   = std::size(NoteFonts);
  bool   big     = m_note.h >= 124;
  auto & letters = NoteFonts[count - (big ? 1 : 2)];
  auto & digits  = NoteFonts[count - (big ? 3 : 4)];
  auto   name    = pitchName(s.target);
  auto   octave  = format("%d", octaveOf(s.target));
  int    w1      = noteText(nullptr, 0, 0, name, letters, 0), w2 = digits.textWidth(octave.c_str());
  int    x       = (m_note.w - w1 - w2 - dp(4)) / 2;
  int    base    = m_note.y + (m_note.h + dp(4) + letters.size * 7 / 10) / 2;
  noteText(&painter, x, base - letters.ascent, name, letters, s.color);
  painter.text(x + w1 + dp(4), base - digits.ascent, octave.c_str(), digits, a.color(Role::Dim));
  // frequency at the left, cents at the right
  auto & f = a.font(TextStyle::Title);
  auto & u = a.font(TextStyle::Small);
  Area line(dp(14), m_note.h / 2 - f.lineHeight + dp(4), m_note.w - dp(28), f.lineHeight), unit(line.x, line.bottom(), line.w, u.lineHeight);
  painter.textIn(line, s.frequency.c_str(), f, a.color(s.active ? Role::Text : Role::Dim));
  painter.textIn(line, s.cents.c_str(), f, s.color, Align::Right);
  painter.textIn(unit, "Hz", u, a.color(Role::Dim));
  painter.textIn(unit, "cent", u, a.color(Role::Dim), Align::Right);
}


void TunerView::drawScale(Painter & painter)
{
  auto & a    = app();
  auto & u    = a.font(TextStyle::Small);
  int    cx   = m_scale.w / 2, half = m_scale.w / 2 - dp(24);
  int    base = m_scale.bottom() - u.lineHeight + dp(2), high = base - m_scale.y - dp(4);
  auto   ok   = a.color(Role::Ok);
  for (int c = -50; c <= 50; c += 5) {
    int x = cx + c * half / 50, h = c == 0 ? high : dp(c % 10 == 0 ? 9 : 5), w = c == 0 ? dp(3) : dp(1);
    painter.fill(Area(x - w / 2, base - h, w, h), c == 0 ? ok : a.color(c % 10 == 0 ? Role::Text : Role::Dim));
    if (c && c % 25 == 0)
      painter.textIn(Area(x - dp(20), base + dp(1), dp(40), u.lineHeight), format("%+d", c).c_str(), u, a.color(Role::Dim), Align::Center);
  }
  // range considered in tune
  painter.fill(Area(cx - 3 * half / 50, base, 6 * half / 50 + 1, dp(3)), ok);
  if (m_state.target >= 0)
    painter.fillRound(Area(m_state.needle - dp(4), m_scale.y + dp(2), dp(9), base - m_scale.y - dp(2)), dp(4), m_state.color);
}


// deviation in the last seconds: oscillators that drift, vibrato
void TunerView::drawDrift(Painter & painter)
{
  static constexpr float RANGE = 20;
  auto & a = app();
  auto & u = a.font(TextStyle::Small);
  auto & s = m_strip;
  painter.fillRound(s, dp(4), a.color(Role::Background));
  painter.fill(Area(s.x, s.y + s.h / 2, s.w, 1), a.color(Role::Raised));
  painter.textIn(Area(s.x + dp(5), s.y + dp(1), s.w, u.lineHeight), format("%s +/-20 cent", tr(T::Drift)).c_str(), u, a.color(Role::Dim));
  auto const visible = painter.clipArea();
  float const middle = s.y + s.h * .5f, unit = (s.h * .5f - dp(2)) / RANGE, half = dp(1.8f) * .5f;
  for (int i = std::max(1, visible.x - s.x); i < std::min(s.w, visible.right() - s.x); ++i) {
    if (std::isnan(m_drift[i - 1]) || std::isnan(m_drift[i]))
      continue;
    float y1 = middle - clampTo(m_drift[i - 1], -RANGE, RANGE) * unit, y2 = middle - clampTo(m_drift[i], -RANGE, RANGE) * unit;
    float top = least(y1, y2) - half, bottom = most(y1, y2) + half;
    if (bottom > visible.y && top < visible.bottom())
      painter.columns(s.x + i, &top, &bottom, 1, colorOf(m_drift[i]));
  }
}


void TunerView::drawStrings(Painter & painter)
{
  auto & a = app();
  int    n = stringsCount();
  for (int i = 0; i < n; ++i) {
    int  m    = stringNote(i);
    int  x1   = m_strip.x + m_strip.w * i / n, x2 = m_strip.x + m_strip.w * (i + 1) / n - (i < n - 1 ? dp(6) : 0);
    Area b(x1, m_strip.y, x2 - x1, m_strip.h);
    bool sel  = m == m_state.target && (m_state.active || m_locked >= 0);
    bool tune = m_state.color == a.color(Role::Ok);
    painter.fillRound(b, dp(8), sel ? ink(tune ? Ink::GreenDark : Ink::AccentDark) : a.color(Role::Raised));
    if (m_locked == i)
      painter.frameRound(b.inset(-dp(1)), dp(9), dp(2), a.color(Role::Accent));
    painter.textIn(b, format("%s%d", pitchName(m), octaveOf(m)).c_str(), a.font(TextStyle::Title), a.color(sel ? Role::Text : Role::Dim), Align::Center);
  }
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// WaveView


void WaveView::layout()
{
  Area plot(dp(8), dp(25), m_area.w - dp(16), m_area.h - dp(33));
  if (plot == m_plot)
    return;
  m_plot = plot;
  m_samples.resize(MAXSAMPLES);
  m_a.assign(std::max(m_plot.w, 1), m_plot.bottom());
  m_b.assign(std::max(m_plot.w, 1), m_plot.bottom());
  m_half = std::max(m_plot.h / 2 - 2, 1);
  m_figure.assign((2 * m_half + 1) * (2 * m_half + 1), 0);
}


void WaveView::start()
{
  m_sound.setAnalysis(Analysis::Pitch);
  m_hasShape = false;
  arrange();
}


void WaveView::update()
{
  if (m_ready != m_sound.ready()) {
    m_ready = m_sound.ready();
    invalidate();
  }
  auto heard = m_sound.heard();
  if (!heard)
    return;
  if (heard->pitch > 0) {
    m_pitch     = heard->pitch;
    m_pitchTime = app().time();
  } else if (app().time() - m_pitchTime > 300)
    m_pitch = 0;
  arrange();
}


void WaveView::arrange()
{
  if (m_plot.empty())
    return;
  switch (options.wave) {
    case ViewScope:    arrangeScope();     break;
    case ViewEnvelope: arrangeEnvelope();  break;
    case ViewPhase:    arrangePhase();     break;
  }
  invalidate();
}


void WaveView::setReadout(float peak, float rms)
{
  m_left = m_pitch > 0 ? formatPitch(m_pitch) : "";
  // crest factor: 3 dB = sine, 0 = square, more than 10 = percussive sounds
  m_right = format("%.1f dB   RMS %.1f   Crest %.1f", toDecibel(peak), toDecibel(rms), toDecibel(peak) - toDecibel(rms));
}


// full scale of the display, as amplitude
float WaveView::scale(float peak)
{
  if (options.waveGain)
    return 1.0f / Gains[options.waveGain];
  // at once when it grows, slowly when it falls
  float wanted = most(peak * 1.12f, 0.001f);
  m_scale = wanted > m_scale || m_sound.held() ? wanted : m_scale + (wanted - m_scale) * 0.08f;
  return m_scale;
}


void WaveView::measure(int count, float mean, float * peak, float * rms) const
{
  float high = 0, sum = 0;
  for (int i = 0; i < count; ++i) {
    float v = m_samples[i] - mean;
    high = most(high, fabsf(v));
    sum += v * v;
  }
  *peak = high / 32768;
  *rms  = sqrtf(sum / count) / 32768;
}


static float average(int16_t const * samples, int count)
{
  int64_t sum = 0;
  for (int i = 0; i < count; ++i)
    sum += samples[i];
  return (float) sum / count;
}


// the wave must not move: among the points where it goes up through zero chooses the one after which it is most
// similar to the wave already on the screen
int WaveView::trigger(int span, float mean, float peak)
{
  float level = peak * 32768 * 0.15f;
  int   step  = std::max(1, std::min(span, 4096) / SHAPE);
  int   best  = -1;
  float bestValue = -2;
  bool  armed = false;
  for (int i = 0; i < SEARCH; ++i) {
    float v = m_samples[i] - mean;
    if (v < -level)
      armed = true;
    if (armed && v >= 0) {
      armed = false;
      if (!m_hasShape || m_shapeStep != step) {
        best = i;
        break;
      }
      float xy = 0, xx = 1, yy = 1;
      for (int k = 0; k < SHAPE; ++k) {
        float a = m_samples[i + k * step] - mean, b = m_shape[k];
        xy += a * b;
        xx += a * a;
        yy += b * b;
      }
      float c = xy / sqrtf(xx * yy);
      if (c > bestValue + 0.002f) {
        bestValue = c;
        best      = i;
      }
    }
  }
  m_hasShape = best >= 0;
  if (best < 0)
    return 0;
  m_shapeStep = step;
  for (int k = 0; k < SHAPE; ++k)
    m_shape[k] = m_samples[best + k * step] - mean;
  return best;
}


void WaveView::arrangeScope()
{
  int const w = m_plot.w;
  float perColumn = TimeDivs[options.timeDiv] * 10 * Sound::SAMPLERATE / 1000 / w;
  int   span  = (int) (perColumn * w) + 1;
  int   total = SEARCH + span + 4;
  m_sound.samples(m_samples.data(), total);
  float mean = average(m_samples.data(), total), peak, rms;
  measure(total, mean, &peak, &rms);
  setReadout(peak, rms);
  int   start = trigger(span, mean, peak);
  float half  = m_plot.h * .5f, cy = m_plot.y + half, k = half / (scale(peak) * 32768);
  auto  yOf   = [&] (float v) { return cy - clampTo((v - mean) * k, -half + 1, half - 1); };
  m_dense = perColumn >= 1.5f;
  for (int c = 0; c < w; ++c) {
    if (m_dense) {
      int i1 = start + (int) (c * perColumn), i2 = start + (int) ((c + 1) * perColumn);
      auto [low, high] = std::minmax_element(&m_samples[i1], &m_samples[i2] + 1);
      m_a[c] = yOf(*high) - .9f;
      m_b[c] = yOf(*low) + .9f;
    } else {
      float pos = start + 1 + c * perColumn;
      int   i   = (int) pos;
      float t   = pos - i;
      float y0 = m_samples[i - 1], y1 = m_samples[i], y2 = m_samples[i + 1], y3 = m_samples[i + 2];
      m_a[c] = yOf(y1 + .5f * t * (y2 - y0 + t * (2 * y0 - 5 * y1 + 4 * y2 - y3 + t * (3 * (y1 - y2) + y3 - y0))));
    }
  }
}


// level in time: attack and decay of a sound, reverberation of a room
void WaveView::arrangeEnvelope()
{
  static_assert(sizeof(Envelope) == 2 * sizeof(int16_t) && Sound::ENVELOPE_SIZE * 2 <= MAXSAMPLES);
  auto  env   = (Envelope *) m_samples.data();
  int   count = EnvelopeSeconds[options.seconds] * Sound::ENVELOPE_RATE, w = m_plot.w;
  m_sound.envelope(env, count);
  int   high = 0;
  float sum  = 0;
  for (int i = 0; i < count; ++i) {
    high = std::max<int>(high, env[i].peak);
    sum += (float) env[i].rms * env[i].rms;
  }
  float peak = high / 32768.0f;
  setReadout(peak, sqrtf(sum / count) / 32768);
  float full = options.linear ? scale(peak) : 1;
  auto  yOf  = [&] (float v) {
    float a = v / 32768;
    return m_plot.bottom() - clampTo(options.linear ? a / full : 1 + toDecibel(a) / RANGE, 0, 1) * m_plot.h;
  };
  for (int c = 0; c < w; ++c) {
    int i1 = c * count / w, i2 = std::max(i1 + 1, (c + 1) * count / w), p = 0, n = 0;
    for (int i = i1; i < i2; ++i)
      p = std::max<int>(p, env[i].peak);
    // RMS of 50 ms: less than a period of the low notes in 10 ms
    float sum = 0;
    for (int i = std::max(0, i1 - 2); i <= std::min(count - 1, i1 + 2); ++i, ++n)
      sum += (float) env[i].rms * env[i].rms;
    m_a[c] = yOf(p);
    m_b[c] = yOf(sqrtf(sum / n));
  }
}


// the wave against itself delayed: a closed figure for each timbre, a circle for a sine
void WaveView::arrangePhase()
{
  float period = m_pitch > 0 ? Sound::SAMPLERATE / m_pitch : 200;
  int   delay  = std::max(1, (int) lroundf(period * (options.delay + 1) / 8));
  int   count  = std::clamp((int) (period * 6), 1024, SEARCH);
  m_sound.samples(m_samples.data(), count + delay);
  float mean = average(m_samples.data(), count + delay), peak, rms;
  measure(count + delay, mean, &peak, &rms);
  setReadout(peak, rms);
  std::fill(m_figure.begin(), m_figure.end(), 0);
  float half = m_half, k = half / (scale(peak) * 32768);
  float px = 0, py = 0;
  for (int i = 0; i < count; ++i) {
    float x = half + clampTo((m_samples[i] - mean) * k, -half, half);
    float y = half - clampTo((m_samples[i + delay] - mean) * k, -half, half);
    // the oldest part is darker
    if (i)
      segment(px, py, x, y, i < count / 3 ? 10 : i < count * 2 / 3 ? 20 : 32);
    px = x;
    py = y;
  }
}


// line of the figure, with its brightness. Where the lines cross the brightest one remains
void WaveView::segment(float x1, float y1, float x2, float y2, int level)
{
  int const size = 2 * m_half + 1;
  bool steep = fabsf(y2 - y1) > fabsf(x2 - x1);
  if (steep) {
    std::swap(x1, y1);
    std::swap(x2, y2);
  }
  if (x1 > x2) {
    std::swap(x1, x2);
    std::swap(y1, y2);
  }
  float slope = x2 > x1 ? (y2 - y1) / (x2 - x1) : 0;
  int   first = (int) lroundf(x1), last = (int) lroundf(x2);
  // on a VGA the brightness of the edges would be made of dots
  bool  sharp = app().isVGA();
  for (int u = first; u <= last; ++u) {
    float v = clampTo(y1 + slope * (u - x1), least(y1, y2), most(y1, y2));
    int   i = (int) v, f = (int) ((v - i) * 32);
    auto  dot = [&] (int w, int c) {
      if (w < size) {
        auto & p = m_figure[steep ? u * size + w : w * size + u];
        p = std::max<int>(p, c);
      }
    };
    if (sharp)
      dot(f < 16 ? i : i + 1, level);
    else {
      dot(i, level * (32 - f) / 32);
      dot(i + 1, level * f / 32);
    }
  }
}


void WaveView::draw(Painter & painter)
{
  if (!drawCard(painter))
    return;
  auto & a      = app();
  auto & strong = a.font(TextStyle::Strong);
  auto & p      = m_plot;
  auto   back   = a.color(Role::Background), raised = a.color(Role::Raised), accent = a.color(Role::Accent);
  Area line(dp(12), dp(2), m_area.w - dp(24), p.y - dp(2));
  noteTextIn(painter, line, m_left.c_str(), strong, a.color(Role::Text));
  painter.textIn(line, m_right.c_str(), a.font(TextStyle::Body), a.color(Role::Dim), Align::Right);
  painter.fill(p, back);

  auto vertical   = [&] (int i, int n, RGB565 color) { painter.fill(Area(p.x + p.w * i / n, p.y, 1, p.h), color); };
  auto horizontal = [&] (int i, int n, RGB565 color) { painter.fill(Area(p.x, p.y + p.h * i / n, p.w, 1), color); };

  if (options.wave == ViewScope) {
    for (int i = 1; i < 10; ++i)
      vertical(i, 10, i == 5 ? ink(Ink::Line) : raised);
    for (int i = 1; i < 8; ++i)
      horizontal(i, 8, i == 4 ? ink(Ink::Line) : raised);
    if (m_dense)
      painter.columns(p.x, m_a.data(), m_b.data(), p.w, accent);
    else
      painter.curve(p.x, m_a.data(), p.w, dp(1.8f), accent);

  } else if (options.wave == ViewEnvelope) {
    int seconds = EnvelopeSeconds[options.seconds];
    int parts   = seconds == 1 ? 10 : seconds == 2 ? 4 : seconds;
    for (int i = 1; i < parts; ++i)
      vertical(i, parts, raised);
    int rows = options.linear ? 4 : 6;
    for (int i = 1; i < rows; ++i)
      horizontal(i, rows, raised);
    painter.fillBelow(p.x, m_a.data(), p.w, p.bottom(), ink(Ink::AccentDark));
    painter.fillBelow(p.x, m_b.data(), p.w, p.bottom(), ink(Ink::AccentMid));
    painter.curve(p.x, m_a.data(), p.w, dp(1.6f), accent);
    auto & u = a.font(TextStyle::Small);
    if (!options.linear)
      for (int d = 12; d < RANGE; d += 24) {
        int y = p.y + (int) (d * p.h / RANGE);
        Area label(p.x, y - u.lineHeight, dp(26), u.lineHeight);
        painter.fill(label, back);
        painter.textIn(label, format("-%d", d).c_str(), u, a.color(Role::Dim), Align::Center);
      }

  } else {
    int  size = 2 * m_half + 1, cx = p.x + p.w / 2, cy = p.y + p.h / 2;
    Area figure(cx - m_half, cy - m_half, size, size);
    painter.fill(Area(figure.x, cy, size, 1), raised);
    painter.fill(Area(cx, figure.y, 1, size), raised);
    bool vga = a.isVGA();
    painter.pixels(figure, [&] (int x, int y, int count, RGB565 * colors) {
      auto src = &m_figure[(y - figure.y) * size + x - figure.x];
      for (int i = 0; i < count; ++i)
        if (src[i])
          colors[i] = vga ? src[i] > 20 ? accent : ink(src[i] > 10 ? Ink::AccentMid : Ink::AccentDark) : ft::mix(colors[i], accent, src[i]);
    });
  }
}
