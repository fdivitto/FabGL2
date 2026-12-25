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



/*
 * SoundScope: spectrum analyzer, tuner and waveform display of the sound heard by the microphone.
 *
 * ESP32-S3 boards with a touch screen (tested on Freenove FNK0104) and FabGL Emulator, that uses the microphone of the
 * computer and the mouse in place of the finger.
 *
 *   dsp.h        FFT, spectrum, pitch detection
 *   listener.h   microphone and analysis tasks
 *   surface.h    antialiased drawing
 *   texts.h      languages of the interface
 */


#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <functional>
#include <vector>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "fabgl.h"
#include "fabui.h"

#include "listener.h"
#include "surface.h"
#include "texts.h"

using fabgl::uiControl;
using fabgl::uiEvent;
using fabgl::uiOrigin;
using fabgl::uiPageSet;
using fabgl::UIEVT_MOUSEBUTTONDOWN;
using fabgl::UIEVT_MOUSEBUTTONUP;
using fabgl::UIEVT_MOUSEMOVE;
using fabgl::UIEVT_PAINT;


static const char * TAG = "SoundScope";


fabgl::PS2Controller       PS2Controller;
fabgl::Display16Controller DisplayController;

static Listener listener;

// credits (the same in every language)
static char const * const Library   = "FabGL2";
static char const * const Copyright = "© 2026 Fabrizio Di Vittorio";
static char const * const Credits   = "SoundScope · © 2026 Fabrizio Di Vittorio · FabGL2 · www.fabglib.org";


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Options


enum SpectrumView { ViewBars, ViewLine, ViewBoth, ViewSonogram, ViewCascade, ViewHarmonics, SpectrumViews };
enum TunerMode    { TunerSynth, TunerGuitar, TunerBass, TunerModes };
enum WaveView     { ViewScope, ViewEnvelope, ViewPhase, WaveViews };


static const int   FFTSizes[]   = { 4096, 8192, 16384 };
static const int   PerOctave[]  = { 1, 3, 6, 12 };
static const float Responses[]  = { 0.05f, 0.3f, 1.0f };        // the last two are near "fast" and "slow" of the sound level meters
static const int   Ranges[]     = { 60, 80, 100 };
static const float TimeDivs[]   = { 0.1f, 0.2f, 0.5f, 1, 2, 5, 10, 20 };    // milliseconds
static const int   EnvelopeSeconds[] = { 1, 2, 5, 10 };
static const int   Gains[]      = { 0, 1, 2, 5, 10, 20, 50, 100, 200 };     // 0 = automatic


struct Options {
  int language   = 0;
  int italian    = 0;     // names of the notes
  int gain       = 4;     // microphone
  int response   = 0;
  int resolution = 1;
  int octave     = 1;
  int weighting  = 0;
  int peakHold   = 1;
  int range      = 1;
  int fixedTop   = 0;     // 0 = follows the sound, 1 = 0 dB
  int reference  = 440;   // A4
  int spectrum   = ViewBars;
  int tuner      = TunerSynth;
  int wave       = ViewScope;
  int timeDiv    = 4;
  int seconds    = 2;
  int linear     = 0;     // envelope
  int delay      = 1;     // phase: eighths of a period - 1
  int waveGain   = 0;

  void load();
  void save();
  void apply();
} static options;


struct OptionKey { char const * key; int Options::* value; int min; int max; };

static OptionKey const OptionKeys[] = {
  { "language",   &Options::language,   0,   LANGUAGES - 1 },
  { "italian",    &Options::italian,    0,   1 },
  { "gain",       &Options::gain,       0,   4 },
  { "response",   &Options::response,   0,   2 },
  { "resolution", &Options::resolution, 0,   2 },
  { "octave",     &Options::octave,     0,   3 },
  { "weighting",  &Options::weighting,  0,   2 },
  { "peakhold",   &Options::peakHold,   0,   1 },
  { "range",      &Options::range,      0,   2 },
  { "fixedtop",   &Options::fixedTop,   0,   1 },
  { "reference",  &Options::reference,  415, 466 },
  { "spectrum",   &Options::spectrum,   0,   SpectrumViews - 1 },
  { "tuner",      &Options::tuner,      0,   TunerModes - 1 },
  { "wave",       &Options::wave,       0,   WaveViews - 1 },
  { "timediv",    &Options::timeDiv,    0,   7 },
  { "seconds",    &Options::seconds,    0,   3 },
  { "linear",     &Options::linear,     0,   1 },
  { "delay",      &Options::delay,      0,   3 },
  { "wavegain",   &Options::waveGain,   0,   8 },
};


void Options::load()
{
  fabgl::Preferences prefs;
  if (prefs.begin("soundscope", true))
    for (auto & k : OptionKeys)
      this->*k.value = iclamp(prefs.getInt(k.key, this->*k.value), k.min, k.max);
}


void Options::save()
{
  fabgl::Preferences prefs;
  if (prefs.begin("soundscope"))
    for (auto & k : OptionKeys)
      if (prefs.getInt(k.key, -1) != this->*k.value)
        prefs.putInt(k.key, this->*k.value);
}


void Options::apply()
{
  listener.setGain(gain);
  listener.setFFTSize(FFTSizes[resolution]);
  listener.setBands(PerOctave[octave]);
  listener.setResponse(Responses[response]);
  listener.setWeighting((Weighting) weighting);
}


static char const * tr(T text)
{
  return Texts[(int) text][options.language];
}


static char const * tr(T first, int index)
{
  return tr((T) ((int) first + index));
}


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Notes and numbers


// MIDI note with decimals
static float midiNote(float frequency)
{
  return 69.0f + 12.0f * log2f(frequency / options.reference);
}


static char const * pitchName(int midi)
{
  return fabgl::ChordRecognizer::noteName((midi + 120) % 12, options.italian, false);
}


// A4 = 69
static int octaveOf(int midi)
{
  return (midi + 120) / 12 - 11;
}


static void formatFrequency(float f, char * buffer, size_t size)
{
  if (f < 1000)
    snprintf(buffer, size, "%.1f Hz", f);
  else
    snprintf(buffer, size, "%.3f kHz", f / 1000);
}


// "440.2 Hz  A4 +1"
static void formatPitch(float f, char * buffer, size_t size)
{
  char freq[20];
  formatFrequency(f, freq, sizeof(freq));
  float m = midiNote(f);
  int   n = (int) lroundf(m);
  snprintf(buffer, size, "%s  %s%d %+d", freq, pitchName(n), octaveOf(n), (int) lroundf((m - n) * 100));
}


static float toDecibel(float amplitude)
{
  return amplitude > 1e-6f ? 20.0f * log10f(amplitude) : -120.0f;
}


template <typename V>
static V * allocateBuffer(int count)
{
  auto r = (V *) heap_caps_calloc(count, sizeof(V), MALLOC_CAP_SPIRAM);
  if (!r)
    ESP_LOGE(TAG, "not enough memory");
  assert(r);
  return r;
}


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Widget: a control painted on a Surface. The finger is a mouse with only a button


// the ones after UI28 have only the characters of the names of the notes
enum FontIndex { UI15, UI18, UI22, UI28, N36, N46, N60, N78, N100, N128 };


class Widget : public uiControl {

public:

  Widget(uiWindow * parent, int x, int y, int w, int h)
    : uiControl(parent, Point(x, y), Size(w, h), true)
  {
    windowProps().focusable     = false;
    windowProps().activable     = false;
    windowStyle().borderSize    = 0;
    W = w;
    H = h;
  }

  void processEvent(uiEvent * event) override
  {
    uiControl::processEvent(event);
    switch (event->id) {
      case UIEVT_PAINT:
      {
        if (frozen)
          break;
        beginPaint(event, uiControl::clientRect(uiOrigin::Window));
        Surface s(W, H);
        paint(s);
        s.show(canvas());
        break;
      }
      case UIEVT_MOUSEBUTTONDOWN:
        if (event->params.mouse.changedButton == 1) {
          m_down = true;
          touchDown(event->params.mouse.status.X, event->params.mouse.status.Y);
        }
        break;
      case UIEVT_MOUSEMOVE:
        if (m_down)
          touchMove(event->params.mouse.status.X, event->params.mouse.status.Y);
        break;
      case UIEVT_MOUSEBUTTONUP:
        if (event->params.mouse.changedButton == 1 && m_down) {
          m_down = false;
          touchUp(event->params.mouse.status.X, event->params.mouse.status.Y);
        }
        break;
      default:
        break;
    }
  }

  void refresh()
  {
    if (state().visible)
      repaint();
  }

  // true while the page changes: nothing is painted
  static inline bool frozen = false;

  virtual void paint(Surface & s) = 0;
  virtual void touchDown(int x, int y) { }
  virtual void touchMove(int x, int y) { }
  virtual void touchUp(int x, int y)   { }

protected:

  bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < W && y < H; }

  int W, H;

private:

  bool m_down = false;
};


// baseline of a text centered in a height
static int middle(int y, int h, Font const & f)
{
  return y + (h + f.size * 7 / 10) / 2;
}


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Buttons


enum class Icon { None, Play, Pause, Plus, Minus, Microphone, Bars, Fork, Wave, Sliders };


static void drawIcon(Surface & s, Icon icon, int cx, int cy, int size, Ink ink, Ink back)
{
  switch (icon) {
    case Icon::Play:
      s.triangle(cx - size * 2 / 5, cy, size, true, ink);
      break;
    case Icon::Pause:
      s.rect(cx - size * 3 / 8, cy - size / 2, size / 4, size, ink);
      s.rect(cx + size / 8, cy - size / 2, size / 4, size, ink);
      break;
    case Icon::Plus:
      s.rect(cx - 1, cy - size / 2, 3, size, ink);
      [[fallthrough]];
    case Icon::Minus:
      s.rect(cx - size / 2, cy - 1, size, 3, ink);
      break;
    case Icon::Microphone:
    {
      int w = size * 2 / 5;
      s.ring(cx, cy - size * 0.08f, size * 0.38f, 2.0f, ink, back);
      s.rect(cx - size / 2, cy - size / 2 - 1, size + 1, size * 4 / 10, back);     // the lower half of the ring
      s.rect(cx - w / 2 - 1, cy - size / 2 - 1, w + 2, size * 6 / 10 + 3, back);
      s.roundRect(cx - w / 2, cy - size / 2 - 1, w, size * 6 / 10 + 1, w / 2, ink, back);
      s.rect(cx - 1, cy + size * 3 / 10, 2, size * 2 / 10, ink);
      s.rect(cx - size / 5, cy + size / 2 - 1, size * 2 / 5, 2, ink);
      break;
    }
    case Icon::Bars:
    {
      static const uint8_t Heights[5] = { 5, 9, 6, 10, 4 };
      int w = imax(2, size / 7), step = (size - w) / 4;
      for (int i = 0; i < 5; ++i) {
        int h = size * Heights[i] / 10;
        s.rect(cx - (4 * step + w) / 2 + i * step, cy + size / 2 - h, w, h, ink);
      }
      break;
    }
    case Icon::Fork:
      // tuning fork
      s.rect(cx - size * 3 / 10, cy - size / 2, 2, size * 4 / 10, ink);
      s.rect(cx + size * 3 / 10 - 2, cy - size / 2, 2, size * 4 / 10, ink);
      s.line(cx - size * 0.3f + 1, cy - size * 0.1f, cx, cy + size * 0.12f, 2.2f, ink, back);
      s.line(cx + size * 0.3f - 1, cy - size * 0.1f, cx, cy + size * 0.12f, 2.2f, ink, back);
      s.rect(cx - 1, cy + size / 10, 2, size * 4 / 10, ink);
      break;
    case Icon::Wave:
    {
      float y[40];
      int   n = imin(size + 2, 40);
      for (int i = 0; i < n; ++i)
        y[i] = cy - size * 0.38f * sinf(i * 2.0f * (float) M_PI / (n - 1));
      s.curve(cx - n / 2, y, n, 2.2f, ink, back);
      break;
    }
    case Icon::Sliders:
    {
      static const float Knob[3] = { 0.22f, -0.25f, 0.05f };
      for (int i = -1; i <= 1; ++i) {
        int y = cy + i * size * 7 / 20;
        s.rect(cx - size / 2, y - 1, size, 2, ink);
        s.circle(cx + Knob[i + 1] * size, y, 3.4f, ink, back);
      }
      break;
    }
    default:
      break;
  }
}


class Button : public Widget {

public:

  Button(uiWindow * parent, int x, int y, int w, int h, Icon icon, char const * text = "")
    : Widget(parent, x, y, w, h), m_icon(icon), m_text(text) { }

  std::function<void()> onTap;

  Ink  face  = Raised;
  Ink  ink   = Text;
  int  font  = UI18;

  void set(char const * text, Icon icon, Ink newFace, Ink newInk)
  {
    m_text = text;
    m_icon = icon;
    face   = newFace;
    ink    = newInk;
    refresh();
  }

  void paint(Surface & s) override
  {
    Ink back = Background;
    Ink f    = m_pressed ? (face == Raised ? Line : AccentMid) : face;
    Ink i    = ink;
    s.fill(back);
    s.roundRect(0, 0, W, H, imin(12, H / 3), f, back);
    int size = imin(H * 9 / 20, 22);
    if (!*m_text) {
      drawIcon(s, m_icon, W / 2, H / 2, size, i, f);
    } else if (m_icon == Icon::None) {
      s.textInRect(6, 0, W - 12, H, m_text, font, i, f);
    } else {
      int tw = Surface::textWidth(m_text, fontAt(font));
      int x  = (W - tw - size - 7) / 2;
      drawIcon(s, m_icon, x + size / 2, H / 2, size, i, f);
      s.text(x + size + 7, middle(0, H, fontAt(font)), m_text, fontAt(font), i, f);
    }
  }

  void touchDown(int x, int y) override
  {
    m_pressed = true;
    refresh();
  }

  void touchMove(int x, int y) override
  {
    if (m_pressed && !inside(x, y)) {
      m_pressed = false;
      refresh();
    }
  }

  void touchUp(int x, int y) override
  {
    if (m_pressed) {
      m_pressed = false;
      refresh();
      if (onTap)
        onTap();
    }
  }

private:

  Icon         m_icon;
  char const * m_text;
  bool         m_pressed = false;
};


// Tab bar

class TabBar : public Widget {

public:

  using Widget::Widget;

  std::function<void(int)> onSelect;

  void select(int index)
  {
    if (m_index != index) {
      m_index = index;
      refresh();
    }
  }

  void paint(Surface & s) override
  {
    static Icon const Icons[4] = { Icon::Bars, Icon::Fork, Icon::Wave, Icon::Sliders };
    s.fill(Card);
    int w = W / 4;
    for (int i = 0; i < 4; ++i) {
      bool sel  = i == m_index;
      int  x    = i * w;
      Ink  ink  = sel ? Accent : Soft;
      bool tall = H >= 60;
      auto & f  = fontAt(tall ? UI18 : UI15);
      if (sel)
        s.roundRect(x + w / 2 - 22, 0, 44, 3, 1, Accent, Card);
      drawIcon(s, Icons[i], x + w / 2, tall ? 23 : 17, tall ? 24 : 19, ink, Card);
      s.text(x + w / 2, H - (tall ? 9 : 6), tr(T::TabSpectrum, i), f, ink, Card, Align::Center);
    }
  }

  // the tabs change when touched: no need to wait for the release
  void touchDown(int x, int y) override
  {
    if (onSelect)
      onSelect(iclamp(x * 4 / W, 0, 3));
  }

private:

  int m_index = 0;
};


// Label with a row of values: a segmented control

class Segments : public Widget {

public:

  Segments(uiWindow * parent, int x, int y, int w, int h, T label, std::vector<char const *> const & items, int * value, int labelWidth)
    : Widget(parent, x, y, w, h), m_label(label), m_items(items), m_value(value), m_labelWidth(labelWidth) { }

  std::function<void()> onChange;

  // the items are a level: the ones below the value are lit too
  bool level = false;

  // texts that depend on the language
  std::function<char const *(int)> itemText;

  void paint(Surface & s) override
  {
    s.fill(Background);
    s.roundRect(0, 0, W, H, 10, Card, Background);
    if (m_labelWidth > 0)
      s.text(10, middle(0, H, fontAt(fits() ? UI18 : UI15)), tr(m_label), fontAt(fits() ? UI18 : UI15), Soft, Card);
    int n = m_items.size();
    for (int i = 0; i < n; ++i) {
      int x1 = left(i), x2 = left(i + 1) - 4;
      bool on = level ? i <= *m_value : i == *m_value;
      Ink face = on ? (level && i == 0 ? Soft : Accent) : Raised;
      if (level) {
        // a bar higher and higher, the first one is "off" or "lowest"
        int h = (H - 12) * (i + 2) / (n + 1);
        s.roundRect(x1, H - 6 - h, x2 - x1, h, 5, face, Card);
      } else {
        s.roundRect(x1, 5, x2 - x1, H - 10, 8, face, Card);
        char const * t = itemText ? itemText(i) : m_items[i];
        int font = textFont();
        int y = middle(5, H - 10, fontAt(font));
        int w = s.note(-1000, y, t, fontAt(font), Text, face);
        s.note((x1 + x2 - w) / 2, y, t, fontAt(font), on ? Background : Text, face);
      }
    }
  }

  void touchDown(int x, int y) override { touchMove(x, y); }

  void touchMove(int x, int y) override
  {
    int n = m_items.size();
    if (x < m_labelWidth - 10)
      return;
    int i = 0;
    while (i < n - 1 && x >= left(i + 1))
      ++i;
    if (i != *m_value) {
      *m_value = i;
      if (onChange)
        onChange();
      refresh();
    }
  }

private:

  int left(int i) const
  {
    int x0 = m_labelWidth > 0 ? m_labelWidth : 6;
    return x0 + (W - x0 - 2) * i / (int) m_items.size();
  }

  bool fits() const { return Surface::textWidth(tr(m_label), fontAt(UI18)) < m_labelWidth - 16; }

  // same font for every item
  int textFont() const
  {
    int font = H >= 44 && m_items.size() > 5 ? UI22 : UI18;
    for (int i = 0; i < (int) m_items.size(); ++i)
      while (font > UI15 && Surface::textWidth(itemText ? itemText(i) : m_items[i], fontAt(font)) > left(1) - left(0) - 10)
        --font;
    return font;
  }

  T                         m_label;
  std::vector<char const *> m_items;
  int *                     m_value;
  int                       m_labelWidth;
};




// Value with a "-" and a "+" zone at the sides

class Stepper : public Widget {

public:

  using Widget::Widget;

  std::function<void(int)> onStep;
  std::function<void(char *, size_t)> onText;

  void paint(Surface & s) override
  {
    char txt[24];
    onText(txt, sizeof(txt));
    s.fill(Background);
    s.roundRect(0, 0, W, H, 10, Card, Background);
    int side = sideWidth();
    s.roundRect(3, 3, side, H - 6, 8, m_side < 0 ? Line : Raised, Card);
    s.roundRect(W - 3 - side, 3, side, H - 6, 8, m_side > 0 ? Line : Raised, Card);
    drawIcon(s, Icon::Minus, 3 + side / 2, H / 2, 11, Text, m_side < 0 ? Line : Raised);
    drawIcon(s, Icon::Plus, W - 3 - side / 2, H / 2, 11, Text, m_side > 0 ? Line : Raised);
    s.textInRect(side + 4, 0, W - 2 * side - 8, H, txt, UI18, Text, Card);
  }

  void touchDown(int x, int y) override
  {
    m_side  = x < W / 2 ? -1 : 1;
    m_since = esp_timer_get_time();
    onStep(m_side);
    refresh();
  }

  void touchUp(int x, int y) override
  {
    m_side = 0;
    refresh();
  }

  // called every 40 ms: repeats while touched
  void tick()
  {
    if (repeat && m_side && esp_timer_get_time() - m_since > 500000) {
      m_since += 80000;
      onStep(m_side);
      refresh();
    }
  }

  bool repeat = false;

private:

  int sideWidth() const { return imin(W * 3 / 10, 44); }

  int     m_side  = 0;
  int64_t m_since = 0;
};

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Bar at the top: microphone and level


class StatusBar : public Widget {

public:

  using Widget::Widget;

  void update()
  {
    // the level falls slowly
    float dB = toDecibel(listener.level() / 32768.0f);
    m_level  = fmaxf(dB, m_level - 2.0f);
    int bars = iclamp((int) ceilf((m_level - LOWEST) / STEP), 0, BARS);
    if (bars != m_bars) {
      m_bars = bars;
      refresh();
    }
  }

  void paint(Surface & s) override
  {
    s.fill(Background);
    bool ok = listener.ready();
    drawIcon(s, Icon::Microphone, 16, H / 2, 18, ok ? Accent : Red, Background);
    if (ok) {
      for (int i = 0; i < BARS; ++i)
        s.rect(34 + i * 7, H / 2 - 6, 4, 12, i < m_bars ? (i >= BARS - 2 ? Red : (i >= BARS - 6 ? Accent : Green)) : Raised);
    } else
      s.text(34, middle(0, H, fontAt(UI18)), tr(T::NoMicrophone), fontAt(UI18), Red, Background);
    s.textInRect(208, 0, W - 208, H, "FabGL SoundScope", UI22, Accent, Background);
  }

private:

  static constexpr int   BARS   = 24;
  static constexpr float STEP   = 3;          // dB
  static constexpr float LOWEST = -72;

  float m_level = -120;
  int   m_bars  = 0;
};


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Spectrum page


class SpectrumGraph : public Widget {

public:

  SpectrumGraph(uiWindow * parent, int x, int y, int w, int h)
    : Widget(parent, x, y, w, h)
  {
    m_plotX = 32;
    m_plotY = 24;
    m_plotW = imin(W - m_plotX - 8, Spectrum::MAXCOLUMNS);
    m_plotH = H - m_plotY - 18;
    m_heard   = allocateBuffer<Heard>(1);
    m_history = allocateBuffer<uint8_t>(m_plotW * m_plotH);
    m_rows    = allocateBuffer<uint8_t>(m_plotW * DEPTH);
  }

  // asks the listener what this view needs
  void start()
  {
    switch (options.spectrum) {
      case ViewHarmonics:
        listener.setAnalysis(Analysis::Harmonics);
        break;
      case ViewSonogram:
        listener.setAnalysis(Analysis::Curve, m_plotH);
        break;
      case ViewCascade:
        listener.setAnalysis(Analysis::Curve, cascadeColumns());
        break;
      default:
        listener.setAnalysis(Analysis::Curve, m_plotW);
        break;
    }
    if (options.spectrum != m_view) {
      m_view   = options.spectrum;
      m_cursor = -1;
      m_valid  = false;
      if (!listener.held())
        clearHistory();
    }
  }

  void clearHistory()
  {
    memset(m_history, 0, m_plotW * m_plotH);
    memset(m_rows, 0, m_plotW * DEPTH);
    m_time = esp_timer_get_time();
  }

  void update()
  {
    if (!listener.heard(m_heard))
      return;
    if (m_view == ViewHarmonics) {
      if (m_heard->pitch > 0) {
        m_pitch = m_heard->pitch;
        m_valid = true;
      }
    } else {
      // results asked by the previous view
      if (m_heard->columns != (m_view == ViewSonogram ? m_plotH : (m_view == ViewCascade ? cascadeColumns() : m_plotW)))
        return;
      m_valid = true;
      updateTop();
      // the cascade takes longer to be drawn: only when it has a new line
      if (!listener.held() && !remember() && m_view == ViewCascade)
        return;
    }
    if (m_cursor >= 0 && !m_touching && esp_timer_get_time() > m_cursorUntil)
      m_cursor = -1;
    refresh();
  }

  void touchDown(int x, int y) override
  {
    m_touching = true;
    touchMove(x, y);
  }

  void touchMove(int x, int y) override
  {
    if (m_view == ViewSonogram)
      m_cursor = iclamp(m_plotY + m_plotH - 1 - y, 0, m_plotH - 1);
    else if (m_view == ViewCascade)
      m_cursor = iclamp(x - m_plotX, 0, cascadeColumns() - 1);
    else
      m_cursor = iclamp(x - m_plotX, 0, m_plotW - 1);
    m_cursorUntil = esp_timer_get_time() + 4000000;
  }

  void touchUp(int x, int y) override { m_touching = false; }

  void paint(Surface & s) override
  {
    s.fill(Background);
    s.roundRect(0, 0, W, H, 10, Card, Background);
    if (!listener.ready()) {
      s.textInRect(10, 0, W - 20, H, tr(T::NoMicrophone), UI28, Dim, Card);
      return;
    }
    if (m_view == ViewHarmonics) {
      paintHarmonics(s);
      return;
    }
    if (!m_valid)
      return;
    paintReadout(s);
    switch (m_view) {
      case ViewSonogram:
        paintSonogram(s);
        break;
      case ViewCascade:
        paintCascade(s);
        break;
      default:
        paintSpectrum(s);
        break;
    }
  }

private:

  static constexpr int DEPTH     = 26;       // lines of the cascade
  static constexpr int COLUMN_US = 40000;    // sonogram

  int cascadeColumns() const { return m_plotW - DEPTH * 2; }

  float range() const { return Ranges[options.range]; }

  // top of the scale: multiples of 10 dB, it goes down only when the sound has been lower for a while
  void updateTop()
  {
    if (options.fixedTop) {
      m_top = 0;
      return;
    }
    float highest = m_heard->peakLevel;
    if (m_view == ViewBars || m_view == ViewBoth)
      for (int i = 0; i < m_heard->bands; ++i)
        highest = fmaxf(highest, m_heard->band[i]);
    float wanted = iclamp((int) ceilf((highest + 4) / 10) * 10, -40, 0);
    if (wanted >= m_top) {
      m_top      = wanted;
      m_lowSince = 0;
    } else if (m_lowSince == 0) {
      m_lowSince = esp_timer_get_time();
    } else if (esp_timer_get_time() - m_lowSince > 4000000) {
      m_top     -= 10;
      m_lowSince = esp_timer_get_time() - 3000000;
    }
  }

  // half dB steps
  static uint8_t pack(float dB) { return iclamp((int) ((dB + 127) * 2), 0, 255); }

  // adds the last curve to the sonogram or to the cascade
  bool remember()
  {
    int64_t now = esp_timer_get_time();
    if (m_view == ViewSonogram) {
      int columns = (now - m_time) / COLUMN_US;
      if (columns > 50) {
        // the page was hidden
        m_time  = now - COLUMN_US;
        columns = 1;
      }
      m_time += (int64_t) columns * COLUMN_US;
      while (columns-- > 0) {
        for (int r = 0; r < m_plotH; ++r)
          m_history[(m_plotH - 1 - r) * m_plotW + m_next] = pack(m_heard->curve[r]);
        m_next = (m_next + 1) % m_plotW;
      }
    } else if (m_view == ViewCascade && now - m_time > 110000) {
      m_time = now;
      m_row  = (m_row + 1) % DEPTH;
      auto dst = m_rows + m_row * m_plotW;
      for (int c = 0; c < cascadeColumns(); ++c)
        dst[c] = pack(m_heard->curve[c]);
    } else
      return false;
    return true;
  }

  float yOf(float dB) const { return m_plotY + fminf(fmaxf((m_top - dB) / range(), 0), 1) * m_plotH; }

  void paintReadout(Surface & s)
  {
    char txt[64], pitch[40];
    auto & f = fontAt(UI18);
    int  x = 12;
    float freq = m_heard->peakFrequency, dB = m_heard->peakLevel;
    Ink  ink = Text;
    if (m_cursor >= 0) {
      int count = m_heard->columns;
      freq = Spectrum::columnFrequency(m_cursor, count);
      dB   = m_heard->curve[imin(m_cursor, count - 1)];
      if (m_view == ViewBars) {
        int b = bandAt(freq);
        freq = Spectrum::bandCenter(b, m_heard->perOctave);
        dB   = m_heard->band[b];
      }
      ink = Violet;
    } else {
      x += s.text(x, 18, tr(T::Peak), f, Soft, Card) + 8;
      // only noise
      if (dB < -100)
        return;
    }
    formatPitch(freq, pitch, sizeof(pitch));
    s.note(x, 18, pitch, f, ink, Card);
    snprintf(txt, sizeof(txt), "%.1f dB%s", dB, options.weighting == 1 ? " (A)" : (options.weighting == 2 ? " (C)" : ""));
    s.text(W - 12, 18, txt, f, ink, Card, Align::Right);
  }

  int bandAt(float freq) const
  {
    int n = m_heard->bands, best = 0;
    for (int i = 1; i < n; ++i)
      if (fabsf(log2f(Spectrum::bandCenter(i, m_heard->perOctave) / freq)) < fabsf(log2f(Spectrum::bandCenter(best, m_heard->perOctave) / freq)))
        best = i;
    return best;
  }

  struct Mark { int frequency; char const * text; };
  static inline Mark const Marks[] = { { 30, "30" }, { 60, "60" }, { 125, "125" }, { 250, "250" }, { 500, "500" }, { 1000, "1k" }, { 2000, "2k" },
                                       { 4000, "4k" }, { 8000, "8k" }, { 16000, "16k" } };

  void paintFrequencies(Surface & s, int columns, bool lines)
  {
    for (auto & m : Marks) {
      int x = m_plotX + (int) lroundf(Spectrum::frequencyColumn(m.frequency, columns));
      if (lines)
        s.rect(x, m_plotY, 1, m_plotH, Raised);
      s.text(x, H - 4, m.text, fontAt(UI15), Dim, Card, Align::Center);
    }
  }

  void paintLevels(Surface & s)
  {
    int step = range() > 60 ? 20 : 10;
    for (int d = 0; d <= range(); d += step) {
      int y = m_plotY + d * m_plotH / (int) range();
      s.rect(m_plotX, y, m_plotW, 1, Raised);
      char txt[16];
      snprintf(txt, sizeof(txt), "%d", (int) m_top - d);
      if (d < range())
        s.text(m_plotX - 4, y + (d ? 5 : 9), txt, fontAt(UI15), Dim, Card, Align::Right);
    }
  }

  void paintSpectrum(Surface & s)
  {
    int  columns = m_heard->columns;
    int  bottom  = m_plotY + m_plotH;
    bool bars    = m_view != ViewLine;
    paintLevels(s);
    paintFrequencies(s, columns, true);

    if (bars) {
      int   n     = m_heard->bands;
      float ratio = exp2f(0.5f / m_heard->perOctave);
      Ink   ink   = m_view == ViewBoth ? VioletDark : Accent;
      int   lit   = m_cursor >= 0 && m_view == ViewBars ? bandAt(Spectrum::columnFrequency(m_cursor, columns)) : -1;
      for (int i = 0; i < n; ++i) {
        float f  = Spectrum::bandCenter(i, m_heard->perOctave);
        int   x1 = imax(0, (int) lroundf(Spectrum::frequencyColumn(f / ratio, columns)));
        int   x2 = imin(columns, (int) lroundf(Spectrum::frequencyColumn(f * ratio, columns)));
        int   gap = x2 - x1 > 6 ? 2 : 1;
        int   y  = (int) yOf(m_heard->band[i]);
        s.rect(m_plotX + x1, y, x2 - x1 - gap, bottom - y, i == lit ? Violet : ink);
        if (options.peakHold) {
          y = (int) yOf(m_heard->bandHold[i]);
          if (y < bottom - 1)
            s.rect(m_plotX + x1, y - 1, x2 - x1 - gap, 2, m_view == ViewBoth ? Violet : Soft);
        }
      }
    }

    if (m_view != ViewBars) {
      static float y[Spectrum::MAXCOLUMNS];
      if (options.peakHold && m_view == ViewLine) {
        for (int c = 0; c < columns; ++c)
          y[c] = yOf(m_heard->curveHold[c]);
        s.curve(m_plotX, y, columns, 1.0f, Dim, Card);
      }
      for (int c = 0; c < columns; ++c)
        y[c] = yOf(m_heard->curve[c]);
      if (m_view == ViewLine)
        s.area(m_plotX, y, columns, bottom, AccentDark);
      s.curve(m_plotX, y, columns, 2.0f, Accent, m_view == ViewLine ? AccentDark : Card);
      if (m_cursor >= 0) {
        s.rect(m_plotX + m_cursor, m_plotY, 1, m_plotH, Violet);
        s.circle(m_plotX + m_cursor + 0.5f, y[imin(m_cursor, columns - 1)], 4, Violet, Card);
      }
    }
  }

  // time to the right, frequency upwards
  void paintSonogram(Surface & s)
  {
    uint8_t lut[256];
    for (int i = 0; i < 256; ++i)
      lut[i] = iclamp((int) ((i * 0.5f - 127 - m_top + range()) / range() * (Surface::HEATLEVELS - 1)), 0, Surface::HEATLEVELS - 1);
    for (int r = 0; r < m_plotH; ++r) {
      auto row = m_history + r * m_plotW;
      int  x   = m_plotX, y = m_plotY + r;
      for (int i = m_next; i < m_plotW; ++i)
        s.heat(x++, y, lut[row[i]]);
      for (int i = 0; i < m_next; ++i)
        s.heat(x++, y, lut[row[i]]);
    }
    for (auto & m : Marks) {
      int y = m_plotY + m_plotH - 1 - (int) lroundf(Spectrum::frequencyColumn(m.frequency, m_plotH));
      s.rect(m_plotX - 3, y, 3, 1, Dim);
      // room for one label every two
      if (y > m_plotY + 4 && (m_plotH > 240 || ((&m - Marks) & 1)))
        s.text(m_plotX - 5, y + 5, m.text, fontAt(UI15), Dim, Card, Align::Right);
    }
    for (int sec = 0; sec * 1000000 / COLUMN_US < m_plotW; sec += 2) {
      char txt[16];
      snprintf(txt, sizeof(txt), sec ? "-%d s" : "0", sec);
      int x = m_plotX + m_plotW - 1 - sec * 1000000 / COLUMN_US;
      s.rect(x, m_plotY + m_plotH, 1, 3, Dim);
      if (sec && x > m_plotX + 12)
        s.text(x, H - 3, txt, fontAt(UI15), Dim, Card, Align::Center);
    }
    if (m_cursor >= 0)
      s.rect(m_plotX, m_plotY + m_plotH - 1 - m_cursor, m_plotW, 1, Violet);
  }

  // the last spectra one behind the other, the newest in front
  void paintCascade(Surface & s)
  {
    static float y[Spectrum::MAXCOLUMNS];
    int   columns = cascadeColumns();
    int   rise    = m_plotH * 45 / 100;                 // of the last line
    float height  = m_plotH - rise;
    int   bottom  = m_plotY + m_plotH;
    // from the front: "horizon" is the highest row already drawn in a column, only what is above it is visible
    static float horizon[Spectrum::MAXCOLUMNS];
    for (int c = 0; c < m_plotW; ++c)
      horizon[c] = bottom;
    paintFrequencies(s, columns, false);
    for (int age = 0; age < DEPTH; ++age) {
      auto row  = m_rows + ((m_row - age + DEPTH) % DEPTH) * m_plotW;
      int  x    = age * 2;
      int  base = bottom - age * rise / DEPTH;
      for (int c = 0; c < columns; ++c) {
        float v = (row[c] * 0.5f - 127 - m_top + range()) / range();
        v    = fminf(fmaxf(v, 0), 1);
        y[c] = base - 1 - v * height;
      }
      for (int c = 0; c < columns; ++c) {
        float a = c > 0 ? 0.5f * (y[c] + y[c - 1]) : y[c], b = c < columns - 1 ? 0.5f * (y[c] + y[c + 1]) : y[c];
        float v = (base - 1 - y[c]) / height;
        Ink ink = v < 0.03f ? Raised : (v < 0.3f ? VioletDark : (v < 0.5f ? Violet : (v < 0.7f ? Red : (v < 0.9f ? Accent : Text))));
        float & h = horizon[x + c];
        float   y1 = fminf(y[c], fminf(a, b)) - 0.6f, y2 = fminf(fmaxf(y[c], fmaxf(a, b)) + 0.6f, h);
        if (y1 < y2) {
          s.bar(m_plotX + x + c, y1, y2, ink, Card);
          h = y1;
        }
      }
    }
    if (m_cursor >= 0)
      s.rect(m_plotX + m_cursor, m_plotY + rise, 1, m_plotH - rise, Violet);
  }

  void paintHarmonics(Surface & s)
  {
    static constexpr int N = Spectrum::HARMONICS;
    static constexpr float RANGE = 60;
    if (!m_valid) {
      s.textInRect(10, 0, W - 20, H, tr(T::PlayANote), UI28, Dim, Card);
      return;
    }
    char txt[64], pitch[40];
    auto & f  = fontAt(UI18);
    bool now  = m_heard->pitch > 0;
    int  left = 8, w = W - 16;
    int  lit  = m_cursor >= 0 ? iclamp((m_cursor + m_plotX - left) * N / w, 0, N - 1) : -1;
    formatPitch(m_pitch * (lit > 0 ? lit + 1 : 1), pitch, sizeof(pitch));
    s.note(12, 18, pitch, f, lit >= 0 ? Violet : (now ? Text : Dim), Card);
    snprintf(txt, sizeof(txt), "THD %.1f%%", m_heard->distortion * 100);
    s.text(W - 12, 18, txt, f, now ? Text : Dim, Card, Align::Right);
    float highest = -200;
    for (int i = 0; i < N; ++i)
      highest = fmaxf(highest, m_heard->harmonics[i]);
    int top = m_plotY + 16, bottom = H - 18;
    for (int d = 0; d <= RANGE; d += 20)
      s.rect(left, top + d * (bottom - top) / (int) RANGE, w, 1, Raised);
    for (int i = 0; i < N; ++i) {
      int   x1 = left + w * i / N, x2 = left + w * (i + 1) / N - 4;
      float dB = m_heard->harmonics[i] - highest;
      int   y  = top + (int) (fminf(-dB, RANGE) / RANGE * (bottom - top));
      Ink   ink = i == lit ? Violet : (!now ? Line : (i == 0 ? Accent : (i & 1 ? VioletDark : AccentMid)));
      s.rect(x1 + 2, y, x2 - x1, bottom - y, ink);
      if (dB > -RANGE) {
        snprintf(txt, sizeof(txt), "%d", (int) lroundf(dB));
        s.text((x1 + x2) / 2 + 2, y - 3, txt, fontAt(UI15), now ? Soft : Dim, Card, Align::Center);
      }
      snprintf(txt, sizeof(txt), "%d", i + 1);
      s.text((x1 + x2) / 2 + 2, H - 4, txt, fontAt(UI15), Dim, Card, Align::Center);
    }
  }

  int       m_plotX, m_plotY, m_plotW, m_plotH;
  Heard *   m_heard;
  uint8_t * m_history;            // sonogram: rows of a circular buffer, the highest frequency first
  uint8_t * m_rows;               // cascade
  int       m_next        = 0;
  int       m_row         = 0;
  int64_t   m_time        = 0;
  int       m_view        = -1;
  bool      m_valid       = false;
  float     m_top         = 0;
  int64_t   m_lowSince    = 0;
  float     m_pitch       = 0;
  int       m_cursor      = -1;
  bool      m_touching    = false;
  int64_t   m_cursorUntil = 0;
};


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Tuner page


class TunerView : public Widget {

public:

  TunerView(uiWindow * parent, int x, int y, int w, int h)
    : Widget(parent, x, y, w, h)
  {
    m_heard = allocateBuffer<Heard>(1);
    m_drift = allocateBuffer<float>(W);
    reset();
  }

  void reset()
  {
    m_count  = 0;
    m_active = false;
    m_locked = -1;
    m_target = -1;
    for (int i = 0; i < W; ++i)
      m_drift[i] = NAN;
    refresh();
  }

  void update()
  {
    if (!listener.heard(m_heard) || listener.held())
      return;
    int64_t now = esp_timer_get_time();
    float   f   = m_heard->pitch;
    bool    was = m_active;
    if (f > 0) {
      add(midiNote(f) * 100);
      m_lastTime = now;
    } else if (now - m_lastTime > 400000) {
      m_active = false;
      m_count  = 0;
    }
    memmove(m_drift, m_drift + 1, (W - 1) * sizeof(float));
    m_drift[W - 1] = m_active && f > 0 ? deviation() : NAN;
    if (m_active || was || (++m_idle & 3) == 0)
      refresh();
  }

  void touchDown(int x, int y) override
  {
    // a string: the others are ignored until it is touched again
    if (options.tuner != TunerSynth && y >= m_stripY) {
      int i = iclamp(x * stringsCount() / W, 0, stringsCount() - 1);
      m_locked = m_locked == i ? -1 : i;
      choose();
      refresh();
    }
  }

  void paint(Surface & s) override
  {
    bool big = H >= 240;
    int  noteH = H * 52 / 100, scaleH = H * 20 / 100;
    m_stripY = noteH + scaleH;
    s.fill(Background);
    s.roundRect(0, 0, W, H, 12, Card, Background);
    if (!listener.ready() || m_target < 0) {
      s.textInRect(10, 0, W - 20, noteH, tr(listener.ready() ? T::PlayANote : T::NoMicrophone), UI28, Dim, Card);
    } else {
      float cents = deviation();
      Ink   ink   = !m_active ? Dim : inkOf(cents);
      // note, with a smaller octave
      int   font  = big ? N128 : N100;
      auto & nf = fontAt(font);
      auto & of = fontAt(big ? N46 : N36);
      char  oct[12];
      snprintf(oct, sizeof(oct), "%d", octaveOf(m_target));
      auto name = pitchName(m_target);
      int  w1   = Surface::noteWidth(name, nf), w2 = Surface::textWidth(oct, of);
      int  y    = middle(0, noteH + 4, nf);
      int  x    = (W - w1 - w2 - 4) / 2;
      s.note(x, y, name, nf, ink, Card);
      s.text(x + w1 + 4, y, oct, of, m_active ? Soft : Dim, Card);
      // frequency at the left, cents at the right
      char txt[24];
      float freq = options.reference * exp2f((m_cents / 100 - 69) / 12);
      snprintf(txt, sizeof(txt), freq < 1000 ? "%.2f" : "%.1f", freq);
      auto & vf = fontAt(UI28);
      s.text(14, noteH / 2 + 4, txt, vf, m_active ? Text : Dim, Card);
      s.text(14, noteH / 2 + 24, "Hz", fontAt(UI18), Dim, Card);
      snprintf(txt, sizeof(txt), fabsf(cents) < 100 ? "%+.1f" : "%+.0f", cents);
      s.text(W - 14, noteH / 2 + 4, txt, vf, ink, Card, Align::Right);
      s.text(W - 14, noteH / 2 + 24, "cent", fontAt(UI18), Dim, Card, Align::Right);
    }
    paintScale(s, noteH, scaleH);
    if (options.tuner == TunerSynth)
      paintDrift(s, m_stripY + 4, H - m_stripY - 10);
    else
      paintStrings(s, m_stripY + 4, H - m_stripY - 10);
  }

private:

  static constexpr int MEDIAN = 5;

  static int stringsCount() { return options.tuner == TunerBass ? 4 : 6; }

  static int stringNote(int i)
  {
    static const uint8_t Guitar[6] = { 40, 45, 50, 55, 59, 64 };       // E2 A2 D3 G3 B3 E4
    static const uint8_t Bass[4]   = { 28, 33, 38, 43 };               // E1 A1 D2 G2
    return options.tuner == TunerBass ? Bass[i] : Guitar[i];
  }

  static Ink inkOf(float cents) { return fabsf(cents) < 3 ? Green : (fabsf(cents) < 15 ? Accent : Red); }

  float deviation() const { return m_cents - m_target * 100; }

  // new pitch, in cents from the MIDI note 0
  void add(float cents)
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
    int   n = imin(m_count, MEDIAN);
    memcpy(sorted, m_last, n * sizeof(float));
    for (int i = 1; i < n; ++i)
      for (int j = i; j > 0 && sorted[j] < sorted[j - 1]; --j)
        std::swap(sorted[j], sorted[j - 1]);
    float median = n & 1 ? sorted[n / 2] : 0.5f * (sorted[n / 2 - 1] + sorted[n / 2]);
    m_cents = n == 1 ? cents : m_cents + (median - m_cents) * 0.35f;
    // the first period of a note is not stable
    if (m_count >= 2)
      m_active = true;
    if (m_active)
      choose();
  }

  void choose()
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

  void paintScale(Surface & s, int y, int h)
  {
    int cx = W / 2, half = W / 2 - 24;
    int base = y + h - 12;
    for (int c = -50; c <= 50; c += 5) {
      int  x    = cx + c * half / 50;
      bool main = c % 10 == 0;
      s.rect(x - (c == 0), base - (c == 0 ? h - 16 : (main ? 9 : 5)), c == 0 ? 3 : 1, c == 0 ? h - 16 : (main ? 9 : 5), c == 0 ? Green : (main ? Soft : Dim));
      if (c % 25 == 0 && c) {
        char txt[12];
        snprintf(txt, sizeof(txt), "%+d", c);
        s.text(x, base + 12, txt, fontAt(UI15), Dim, Card, Align::Center);
      }
    }
    // range considered in tune
    s.rect(cx - 3 * half / 50, base, 6 * half / 50 + 1, 3, Green);
    if (m_target >= 0) {
      float cents = deviation();
      float x     = cx + fminf(fmaxf(cents, -52), 52) * half / 50;
      Ink   ink   = m_active ? inkOf(cents) : Dim;
      s.roundRect((int) lroundf(x) - 4, base - h + 14, 9, h - 14, 4, ink, Card);
    }
  }

  // deviation in the last seconds: oscillators that drift, vibrato
  void paintDrift(Surface & s, int y, int h)
  {
    static constexpr float RANGE = 20;
    int x0 = 8, w = W - 16;
    s.rect(x0, y, w, h, Background);
    s.rect(x0, y + h / 2, w, 1, Raised);
    char txt[32];
    snprintf(txt, sizeof(txt), "%s +/-20 cent", tr(T::Drift));
    s.text(x0 + 4, y + 13, txt, fontAt(UI15), Dim, Background);
    for (int i = 1; i < w; ++i) {
      float a = m_drift[W - w + i - 1], b = m_drift[W - w + i];
      if (isnan(a) || isnan(b))
        continue;
      float ya = y + h * 0.5f - fminf(fmaxf(a / RANGE, -1), 1) * (h * 0.5f - 2);
      float yb = y + h * 0.5f - fminf(fmaxf(b / RANGE, -1), 1) * (h * 0.5f - 2);
      s.bar(x0 + i, fminf(ya, yb) - 0.9f, fmaxf(ya, yb) + 0.9f, inkOf(b), Background);
    }
  }

  void paintStrings(Surface & s, int y, int h)
  {
    int n = stringsCount();
    for (int i = 0; i < n; ++i) {
      int  x1  = 8 + (W - 16) * i / n, x2 = 8 + (W - 16) * (i + 1) / n - 6;
      int  m   = stringNote(i);
      bool sel = m == m_target && (m_active || m_locked >= 0);
      Ink  face = sel ? (m_active && fabsf(deviation()) < 3 ? GreenDark : AccentDark) : Raised;
      if (m_locked == i)
        s.roundRect(x1 - 2, y - 2, x2 - x1 + 4, h + 4, 10, Accent, Card);
      s.roundRect(x1, y, x2 - x1, h, 8, face, m_locked == i ? Accent : Card);
      char txt[12];
      snprintf(txt, sizeof(txt), "%s%d", pitchName(m), octaveOf(m));
      s.textInRect(x1, y, x2 - x1, h, txt, UI22, sel ? Text : Soft, face);
    }
  }

  Heard * m_heard;
  float * m_drift;
  float   m_last[MEDIAN];
  int     m_count     = 0;
  int     m_different = 0;
  float   m_cents     = 0;
  int     m_target    = -1;       // MIDI note
  int     m_locked    = -1;       // string
  bool    m_active    = false;
  int64_t m_lastTime  = 0;
  int     m_stripY    = 0;
  int     m_idle      = 0;
};


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Waveform page


class WaveGraph : public Widget {

public:

  WaveGraph(uiWindow * parent, int x, int y, int w, int h)
    : Widget(parent, x, y, w, h)
  {
    m_plotX   = 8;
    m_plotY   = 24;
    m_plotW   = imin(W - 16, MAXWIDTH);
    m_plotH   = H - m_plotY - 8;
    m_heard   = allocateBuffer<Heard>(1);
    m_samples = allocateBuffer<int16_t>(MAXSAMPLES);
  }

  void start()
  {
    listener.setAnalysis(Analysis::Pitch);
    m_hasShape = false;
    refresh();
  }

  void update()
  {
    if (!listener.heard(m_heard))
      return;
    if (m_heard->pitch > 0) {
      m_pitch     = m_heard->pitch;
      m_pitchTime = esp_timer_get_time();
    } else if (esp_timer_get_time() - m_pitchTime > 300000)
      m_pitch = 0;
    refresh();
  }

  void paint(Surface & s) override
  {
    s.fill(Background);
    s.roundRect(0, 0, W, H, 10, Card, Background);
    if (!listener.ready()) {
      s.textInRect(10, 0, W - 20, H, tr(T::NoMicrophone), UI28, Dim, Card);
      return;
    }
    s.rect(m_plotX, m_plotY, m_plotW, m_plotH, Background);
    switch (options.wave) {
      case ViewScope:    paintScope(s);     break;
      case ViewEnvelope: paintEnvelope(s);  break;
      case ViewPhase:    paintPhase(s);     break;
    }
  }

private:

  static constexpr int MAXWIDTH   = 800;
  static constexpr int SEARCH     = 4096;        // samples where the trigger is looked for: two periods of 24 Hz
  static constexpr int MAXSAMPLES = SEARCH + 20 * 10 * Listener::SAMPLERATE / 1000 + 8;
  static constexpr int SHAPE      = 128;

  void paintReadout(Surface & s, float peak, float rms)
  {
    char txt[64];
    auto & f = fontAt(UI18);
    if (m_pitch > 0) {
      formatPitch(m_pitch, txt, sizeof(txt));
      s.note(12, 18, txt, f, Text, Card);
    }
    // crest factor: 3 dB = sine, 0 = square, more than 10 = percussive sounds
    snprintf(txt, sizeof(txt), "%.1f dB   RMS %.1f   Crest %.1f", toDecibel(peak), toDecibel(rms), toDecibel(peak) - toDecibel(rms));
    s.text(W - 12, 18, txt, f, Soft, Card, Align::Right);
  }

  // full scale of the display, as amplitude
  float scale(float peak)
  {
    if (options.waveGain)
      return 1.0f / Gains[options.waveGain];
    // at once when it grows, slowly when it falls
    float wanted = fmaxf(peak * 1.12f, 0.001f);
    m_scale = wanted > m_scale || listener.held() ? wanted : m_scale + (wanted - m_scale) * 0.08f;
    return m_scale;
  }

  void measure(int from, int count, float mean, float * peak, float * rms) const
  {
    float high = 0, sum = 0;
    for (int i = from; i < from + count; ++i) {
      float v = m_samples[i] - mean;
      high = fmaxf(high, fabsf(v));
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
  int trigger(int span, float mean, float peak)
  {
    float level = peak * 32768 * 0.15f;
    int   step  = imax(1, imin(span, 4096) / SHAPE);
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

  void paintScope(Surface & s)
  {
    float perColumn = TimeDivs[options.timeDiv] * 10 * Listener::SAMPLERATE / 1000 / m_plotW;
    int   span  = (int) (perColumn * m_plotW) + 1;
    int   total = SEARCH + span + 4;
    listener.samples(m_samples, total);
    float mean = average(m_samples, total), peak, rms;
    measure(0, total, mean, &peak, &rms);
    paintReadout(s, peak, rms);
    int   start = trigger(span, mean, peak);
    float full  = scale(peak);

    for (int i = 1; i < 10; ++i)
      s.rect(m_plotX + m_plotW * i / 10, m_plotY, 1, m_plotH, i == 5 ? Line : Raised);
    for (int i = 1; i < 8; ++i)
      s.rect(m_plotX, m_plotY + m_plotH * i / 8, m_plotW, 1, i == 4 ? Line : Raised);

    float half = m_plotH * 0.5f, cy = m_plotY + half, k = half / (full * 32768);
    auto  yOf  = [&](float v) { return cy - fminf(fmaxf((v - mean) * k, -half + 1), half - 1); };
    if (perColumn < 1.5f) {
      static float y[MAXWIDTH];
      for (int c = 0; c < m_plotW; ++c) {
        float pos = start + 1 + c * perColumn;
        int   i   = (int) pos;
        float t   = pos - i;
        float y0 = m_samples[i - 1], y1 = m_samples[i], y2 = m_samples[i + 1], y3 = m_samples[i + 2];
        y[c] = yOf(y1 + 0.5f * t * (y2 - y0 + t * (2 * y0 - 5 * y1 + 4 * y2 - y3 + t * (3 * (y1 - y2) + y3 - y0))));
      }
      s.curve(m_plotX, y, m_plotW, 2.0f, Accent, Background);
    } else {
      // many samples in a column
      for (int c = 0; c < m_plotW; ++c) {
        int i1 = start + (int) (c * perColumn), i2 = start + (int) ((c + 1) * perColumn);
        int lo = m_samples[i1], hi = lo;
        for (int i = i1 + 1; i <= i2; ++i) {
          lo = imin(lo, m_samples[i]);
          hi = imax(hi, m_samples[i]);
        }
        s.bar(m_plotX + c, yOf(hi) - 0.9f, yOf(lo) + 0.9f, Accent, Background);
      }
    }
  }

  // level in time: attack and decay of a sound, reverberation of a room
  void paintEnvelope(Surface & s)
  {
    static Envelope env[Listener::ENVELOPE_SIZE];
    int   seconds = EnvelopeSeconds[options.seconds];
    int   count   = seconds * Listener::ENVELOPE_RATE;
    listener.envelope(env, count);
    int   high = 0;
    float sum  = 0;
    for (int i = 0; i < count; ++i) {
      high = imax(high, env[i].peak);
      sum += (float) env[i].rms * env[i].rms;
    }
    float peak = high / 32768.0f;
    paintReadout(s, peak, sqrtf(sum / count) / 32768);

    static constexpr float RANGE = 72;
    int  bottom = m_plotY + m_plotH;
    char txt[12];
    int  parts = seconds == 1 ? 10 : (seconds == 2 ? 4 : seconds);
    for (int i = 1; i < parts; ++i)
      s.rect(m_plotX + m_plotW * i / parts, m_plotY, 1, m_plotH, Raised);
    float full = options.linear ? scale(peak) : 1;
    if (options.linear) {
      for (int i = 1; i < 4; ++i)
        s.rect(m_plotX, m_plotY + m_plotH * i / 4, m_plotW, 1, Raised);
    } else {
      for (int d = 12; d < RANGE; d += 12)
        s.rect(m_plotX, m_plotY + (int) (d * m_plotH / RANGE), m_plotW, 1, Raised);
    }
    auto yOf = [&](float v) {
      float a = v / 32768.0f;
      float r = options.linear ? a / full : 1 + toDecibel(a) / RANGE;
      return bottom - fminf(fmaxf(r, 0), 1) * m_plotH;
    };
    static float y[MAXWIDTH], yr[MAXWIDTH];
    for (int c = 0; c < m_plotW; ++c) {
      int i1 = c * count / m_plotW, i2 = imax(i1 + 1, (c + 1) * count / m_plotW);
      int p = 0;
      for (int i = i1; i < i2; ++i)
        p = imax(p, env[i].peak);
      // RMS of 50 ms: less than a period of the low notes in 10 ms
      float sum = 0;
      int   n   = 0;
      for (int i = imax(0, i1 - 2); i <= imin(count - 1, i1 + 2); ++i, ++n)
        sum += (float) env[i].rms * env[i].rms;
      y[c]  = yOf(p);
      yr[c] = yOf(sqrtf(sum / n));
    }
    s.area(m_plotX, y, m_plotW, bottom, AccentDark);
    s.area(m_plotX, yr, m_plotW, bottom, AccentMid);
    s.curve(m_plotX, y, m_plotW, 1.6f, Accent, Background);
    if (!options.linear)
      for (int d = 12; d < RANGE; d += 24) {
        snprintf(txt, sizeof(txt), "-%d", d);
        int y = m_plotY + (int) (d * m_plotH / RANGE);
        s.rect(m_plotX, y - 15, 26, 15, Background);
        s.text(m_plotX + 3, y - 2, txt, fontAt(UI15), Soft, Background);
      }
  }

  // the wave against itself delayed: a closed figure for each timbre, a circle for a sine
  void paintPhase(Surface & s)
  {
    float period = m_pitch > 0 ? Listener::SAMPLERATE / m_pitch : 200;
    int   delay  = imax(1, (int) lroundf(period * (options.delay + 1) / 8));
    int   count  = iclamp((int) (period * 6), 1024, SEARCH);
    int   total  = count + delay;
    listener.samples(m_samples, total);
    float mean = average(m_samples, total), peak, rms;
    measure(0, total, mean, &peak, &rms);
    paintReadout(s, peak, rms);
    float full = scale(peak);
    int   cx = W / 2, cy = m_plotY + m_plotH / 2, half = m_plotH / 2 - 2;
    s.rect(cx - half, cy, 2 * half, 1, Raised);
    s.rect(cx, cy - half, 1, 2 * half, Raised);
    float k = half / (full * 32768);
    int   px = 0, py = 0;
    for (int i = 0; i < count; ++i) {
      int x = cx + (int) lroundf(fminf(fmaxf((m_samples[i] - mean) * k, -half), half));
      int y = cy - (int) lroundf(fminf(fmaxf((m_samples[i + delay] - mean) * k, -half), half));
      // the oldest part is darker
      if (i)
        s.segment(px, py, x, y, i < count / 3 ? AccentDark : (i < count * 2 / 3 ? AccentMid : Accent));
      px = x;
      py = y;
    }
  }

  int       m_plotX, m_plotY, m_plotW, m_plotH;
  Heard *   m_heard;
  int16_t * m_samples;
  float     m_pitch     = 0;
  int64_t   m_pitchTime = 0;
  float     m_scale     = 0.001f;
  bool      m_hasShape  = false;
  int       m_shapeStep = 0;
  float     m_shape[SHAPE];
};


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Main frame


// one line of small text
class Label : public Widget {

public:

  Label(uiWindow * parent, int x, int y, int w, int h, char const * text)
    : Widget(parent, x, y, w, h), m_text(text)
  {
  }

  void paint(Surface & s) override
  {
    s.fill(Background);
    s.textInRect(0, 0, W, H, m_text, UI15, Soft, Background);
  }

private:

  char const * m_text;
};


enum Page { PageSpectrum, PageTuner, PageWave, PageOptions };


class MainFrame : public uiFrame {

public:

  MainFrame(uiWindow * parent, Size const & size)
    : uiFrame(parent, "", Point(0, 0), size, false),
      m_pages(this)
  {
    frameProps().resizeable = false;
    frameProps().moveable   = false;
    windowStyle().borderSize      = 0;
    frameStyle().backgroundColor  = Surface::canvasColor(Background);

    W    = size.width;
    H    = size.height;
    big  = H >= 400;
    m    = big ? 12 : 8;
    tabH = big ? 66 : 48;
    rowH = big ? 56 : 42;
    top  = big ? 46 : 36;
    pageH = H - tabH - top;

    int holdW = big ? 130 : 96;
    m_status = new StatusBar(this, 0, 0, W - holdW - m, top);
    m_hold   = new Button(this, W - holdW - m, 3, holdW, top - 5, Icon::Pause);
    m_hold->onTap = [this] {
      listener.hold(!listener.held());
      updateHold();
    };

    createSpectrum();
    createTuner();
    createWave();
    createOptions();

    m_tabs = new TabBar(this, 0, H - tabH, W, tabH);
    m_tabs->onSelect = [this](int tab) { showPage(tab); };

    m_pages.onPageChange = [this](int page) { m_tabs->select(page); };
    updateHold();
    showPage(PageSpectrum);
    onTimer = [this](uiTimerHandle) { tick(); };
  }

  void processEvent(uiEvent * event) override
  {
    if (event->id == UIEVT_PAINT && Widget::frozen)
      return;
    uiFrame::processEvent(event);
    if (event->id == fabgl::UIEVT_USER) {
      Widget::frozen = false;
      repaint();
    }
  }

  // uiPageSet repaints for every control shown or hidden: here the page is painted once, after those events
  void showPage(int page)
  {
    Widget::frozen = true;
    m_pages.showPage(page);
    switch (page) {
      case PageSpectrum:
        m_spectrum->start();
        break;
      case PageTuner:
        m_tuner->reset();
        listener.setAnalysis(Analysis::Pitch);
        break;
      case PageWave:
        m_wave->start();
        break;
      default:
        listener.setAnalysis(Analysis::Idle);
        break;
    }
    uiEvent evt(this, fabgl::UIEVT_USER);
    app()->postEvent(&evt);
  }

private:

  int rowY() const { return top + pageH - rowH - 4; }

  void createSpectrum()
  {
    m_pages.beginPage();
    m_spectrum = new SpectrumGraph(this, m, top + 2, W - 2 * m, pageH - rowH - 12);
    auto view = new Segments(this, m, rowY(), W - 2 * m, rowH, T::Bars, { "", "", "", "", "", "" }, &options.spectrum, 0);
    view->itemText = [](int i) { return tr(T::Bars, i); };
    view->onChange = [this] {
      optionsChanged();
      m_spectrum->start();
    };
    m_pages.endPage();
  }

  void createTuner()
  {
    int refW = big ? 220 : 170;
    m_pages.beginPage();
    m_tuner = new TunerView(this, m, top + 2, W - 2 * m, pageH - rowH - 12);
    auto mode = new Segments(this, m, rowY(), W - 3 * m - refW, rowH, T::Synth, { "", "", "" }, &options.tuner, 0);
    mode->itemText = [](int i) { return tr(T::Synth, i); };
    mode->onChange = [this] {
      optionsChanged();
      m_tuner->reset();
    };
    m_reference = new Stepper(this, W - m - refW, rowY(), refW, rowH);
    m_reference->repeat = true;
    m_reference->onText = [](char * txt, size_t size) { snprintf(txt, size, "%s4 = %d", pitchName(69), options.reference); };
    m_reference->onStep = [this](int d) {
      options.reference = iclamp(options.reference + d, 415, 466);
      optionsChanged();
    };
    m_pages.endPage();
  }

  void createWave()
  {
    int stepW = big ? 170 : 122;
    m_pages.beginPage();
    m_wave = new WaveGraph(this, m, top + 2, W - 2 * m, pageH - rowH - 12);
    auto view = new Segments(this, m, rowY(), W - 4 * m - 2 * stepW, rowH, T::Scope, { "", "", "" }, &options.wave, 0);
    view->itemText = [](int i) { return tr(T::Scope, i); };
    view->onChange = [this] {
      optionsChanged();
      m_wave->start();
      m_time->refresh();
      m_gain->refresh();
    };
    m_time = new Stepper(this, W - 2 * (m + stepW), rowY(), stepW, rowH);
    m_time->onText = [](char * txt, size_t size) {
      if (options.wave == ViewScope)
        snprintf(txt, size, "%g ms", TimeDivs[options.timeDiv]);
      else if (options.wave == ViewEnvelope)
        snprintf(txt, size, "%d s", EnvelopeSeconds[options.seconds]);
      else {
        static char const * const Fractions[4] = { "1/8", "1/4", "3/8", "1/2" };
        snprintf(txt, size, "%s", Fractions[options.delay]);
      }
    };
    m_time->onStep = [this](int d) {
      if (options.wave == ViewScope)
        options.timeDiv = iclamp(options.timeDiv + d, 0, 7);
      else if (options.wave == ViewEnvelope)
        options.seconds = iclamp(options.seconds + d, 0, 3);
      else
        options.delay = iclamp(options.delay + d, 0, 3);
      optionsChanged();
    };
    m_gain = new Stepper(this, W - m - stepW, rowY(), stepW, rowH);
    m_gain->onText = [](char * txt, size_t size) {
      if (options.wave == ViewEnvelope)
        snprintf(txt, size, "%s", options.linear ? "Lin" : "dB");
      else if (options.waveGain)
        snprintf(txt, size, "x%d", Gains[options.waveGain]);
      else
        snprintf(txt, size, "%s", tr(T::Auto));
    };
    m_gain->onStep = [this](int d) {
      if (options.wave == ViewEnvelope)
        options.linear = !options.linear;
      else
        options.waveGain = iclamp(options.waveGain + d, 0, 8);
      optionsChanged();
    };
    m_pages.endPage();
  }

  void createOptions()
  {
    static constexpr int ROWS = 5;
    int gap = big ? 8 : 4, creditsH = big ? 22 : 18;
    int h   = (pageH - creditsH - (ROWS + 1) * gap) / ROWS;
    int w   = (W - 3 * m) / 2, label = big ? 150 : 96;
    int index = 0;
    m_pages.beginPage();
    auto add = [&](T text, std::vector<char const *> const & items, int * value) {
      auto r = new Segments(this, m + index % 2 * (w + m), top + gap + index / 2 * (h + gap), w, h, text, items, value, label);
      r->onChange = [this] {
        optionsChanged();
        options.apply();
      };
      ++index;
      return r;
    };
    auto language = add(T::Language, { LanguageNames[0], LanguageNames[1], LanguageNames[2], LanguageNames[3] }, &options.language);
    language->onChange = [this] {
      optionsChanged();
      updateHold();
      Widget::frozen = false;
      repaint();
    };
    add(T::Notes, { "C D E", "DO RE MI" }, &options.italian);
    add(T::Microphone, { "", "", "", "", "" }, &options.gain)->level = true;
    add(T::Response, { "0.05 s", "0.3 s", "1 s" }, &options.response);
    add(T::Resolution, { "12 Hz", "6 Hz", "3 Hz" }, &options.resolution);
    add(T::Octave, { "1", "3", "6", "12" }, &options.octave);
    add(T::Weighting, { "Z", "A", "C" }, &options.weighting);
    add(T::PeakHold, { "", "" }, &options.peakHold)->itemText = [](int i) { return tr(i ? T::On : T::Off); };
    add(T::Range, { "60 dB", "80 dB", "100 dB" }, &options.range);
    add(T::Scale, { "", "" }, &options.fixedTop)->itemText = [](int i) { return i ? "0 dB" : tr(T::Auto); };
    new Label(this, m, top + pageH - creditsH, W - 2 * m, creditsH, Credits);
    m_pages.endPage();
  }

  void updateHold()
  {
    bool held = listener.held();
    m_hold->set(tr(T::Hold), held ? Icon::Play : Icon::Pause, held ? Accent : Raised, held ? Background : Text);
  }

  // written to the flash memory a while after the last change
  void optionsChanged() { m_saveOptionsAt = esp_timer_get_time() + 1500000; }

  // ---- 40 ms timer

  void tick()
  {
    if (Widget::frozen)
      return;
    if (++m_ticks & 1)
      m_status->update();
    switch (m_pages.currentPage()) {
      case PageSpectrum:
        m_spectrum->update();
        break;
      case PageTuner:
        m_tuner->update();
        m_reference->tick();
        break;
      case PageWave:
        m_wave->update();
        break;
    }
    if (m_saveOptionsAt && esp_timer_get_time() > m_saveOptionsAt) {
      m_saveOptionsAt = 0;
      options.save();
    }
  }

  int  W, H, m, tabH, rowH, top, pageH;
  bool big;

  uiPageSet       m_pages;
  StatusBar *     m_status;
  Button *        m_hold;
  TabBar *        m_tabs;
  SpectrumGraph * m_spectrum;
  TunerView *     m_tuner;
  Stepper *       m_reference;
  WaveGraph *     m_wave;
  Stepper *       m_time;
  Stepper *       m_gain;
  int             m_ticks         = 0;
  int64_t         m_saveOptionsAt = 0;
};


class SoundScopeApp : public uiApp {

  void init() override
  {
    rootWindow()->frameStyle().backgroundColor = Surface::canvasColor(Background);
    appProps().holdDrawingWhilePainting = true;

    auto frame = new MainFrame(rootWindow(), rootWindow()->size());
    showWindow(frame, true);
    setActiveWindow(frame);
    setTimer(frame, 40);
  }

};


extern "C" void app_main()
{
  options.load();

  // mouse of the FabGL Emulator; the ESP32-S3 boards use the touch screen
  #if FABGL_HAS_PS2_PORTS
  PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1, KbdMode::GenerateVirtualKeys);
  #endif

  #if FABGL_HAS_VGA
  fabgl::beginDisplay16(&DisplayController, VGA_640x480_60Hz);
  #else
  fabgl::beginDisplay16(&DisplayController, nullptr);     // the whole panel
  #endif
  Surface::setupPalette(&DisplayController);
  if (!Surface::allocate(DisplayController.getViewPortWidth() * DisplayController.getViewPortHeight())) {
    ESP_LOGE(TAG, "this application needs PSRAM");
    return;
  }

  {
    fabgl::Canvas canvas(&DisplayController);
    canvas.setBrushColor(Surface::canvasColor(Background));
    canvas.clear();
    Surface splash(DisplayController.getViewPortWidth(), DisplayController.getViewPortHeight());
    splash.fill(Background);
    int w = splash.width(), h = splash.height();
    splash.textInRect(0, h / 2 - 50, w, 40, "SoundScope", UI28, Accent, Background);
    splash.textInRect(0, h / 2, w, 30, Library, UI22, Text, Background);
    splash.textInRect(0, h / 2 + 30, w, 24, Copyright, UI18, Soft, Background);
    splash.show(&canvas);
  }

  listener.begin();
  options.apply();
  vTaskDelay(pdMS_TO_TICKS(1000));       // time to read the first page

  fabgl::beginTouchScreen(&DisplayController);

  ESP_LOGI(TAG, "%dx%d, free internal memory %d KB", DisplayController.getViewPortWidth(), DisplayController.getViewPortHeight(),
           (int) heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024);

  static SoundScopeApp app;
  app.run(&DisplayController);
}
