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
 * ChordFinder: shows the chord played near the microphone, and writes the chords of a song played on the metronome.
 *
 * ESP32-S3 boards with a touch screen (tested on Freenove FNK0104) and FabGL Emulator, that uses the microphone of the
 * computer and the mouse in place of the finger.
 *
 *   listener.h   microphone, chord recognizer and metronome
 *   song.h       chords of a song and exports (text, MusicXML, PDF)
 *   storage.h    songs in the flash memory, exports to the SD card
 *   surface.h    antialiased drawing
 *   texts.h      languages of the interface
 */


#include <math.h>
#include <stdio.h>
#include <string.h>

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
#include "song.h"
#include "storage.h"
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


static const char * TAG = "ChordFinder";


fabgl::PS2Controller       PS2Controller;
fabgl::Display16Controller DisplayController;

static Listener listener;
static Storage  storage;

// credits (the same in every language)
static char const * const Library   = "FabGL2";
static char const * const Copyright = "© 2026 Fabrizio Di Vittorio";
static char const * const Credits   = "ChordFinder · © 2026 Fabrizio Di Vittorio · FabGL2 · www.fabglib.org";


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Options


struct Options {
  int language    = 0;
  int italian     = 0;     // names of the notes
  int source      = 0;     // 0 = one instrument, 1 = song
  int simplified  = 0;     // 1 = only major, minor, diminished and dominant seventh chords
  int followKey   = 0;     // 1 = the tonality of the last chords decides when two chords are almost equally likely
  int symbols     = 0;     // 0 = maj7 m7 m7(b5) dim7, 1 = triangle, minus...
  int sensitivity = 3;
  int volume      = 3;     // metronome
  int countIn     = 1;
  int bpm         = 90;
  int meter       = 2;

  void load();
  void save();
} static options;


struct OptionKey { char const * key; int Options::* value; int min; int max; };

static OptionKey const OptionKeys[] = {
  { "language", &Options::language,    0,  LANGUAGES - 1 },
  { "italian",  &Options::italian,     0,  1 },
  { "source",   &Options::source,      0,  1 },
  { "simple",   &Options::simplified,  0,  1 },
  { "key",      &Options::followKey,   0,  1 },
  { "symbols",  &Options::symbols,     0,  1 },
  { "sens",     &Options::sensitivity, 0,  4 },
  { "volume",   &Options::volume,      0,  4 },
  { "countin",  &Options::countIn,     0,  1 },
  { "bpm",      &Options::bpm,         30, 240 },
  { "meter",    &Options::meter,       0,  MetersCount - 1 },
};


void Options::load()
{
  fabgl::Preferences prefs;
  if (prefs.begin("chordfinder", true))
    for (auto & k : OptionKeys)
      this->*k.value = iclamp(prefs.getInt(k.key, this->*k.value), k.min, k.max);
}


void Options::save()
{
  fabgl::Preferences prefs;
  if (prefs.begin("chordfinder"))
    for (auto & k : OptionKeys)
      if (prefs.getInt(k.key, -1) != this->*k.value)
        prefs.putInt(k.key, this->*k.value);
}


static char const * tr(T text)
{
  return Texts[(int) text][options.language];
}


// chords as they are shown: the songs always keep the complete ones, so the option can be changed at any time
static Chord shown(Chord const & chord)
{
  return options.simplified ? ChordRecognizer::simplify(chord) : chord;
}


static std::vector<Chord> shown(std::vector<Chord> const & chords)
{
  if (!options.simplified)
    return chords;
  std::vector<Chord> r;
  for (auto & c : chords) {
    auto s = shown(c);
    if (r.empty() || r.back() != s)
      r.push_back(s);
  }
  return r;
}


static Song shown(Song const & song)
{
  return options.simplified ? song.simplified() : song;
}


static ChordNaming naming()
{
  return { options.italian != 0, options.symbols ? ChordStyle::Symbols : ChordStyle::Text };
}


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Widget: a control painted on a Surface. The finger is a mouse with only a button


enum FontIndex { UI15, UI18, UI22, UI28, C36, C46, C60, C78, C100, C128 };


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


enum class Icon { None, Play, Stop, Back, Plus, Minus, Microphone, Record, List, Sliders };


static void drawIcon(Surface & s, Icon icon, int cx, int cy, int size, Ink ink, Ink back)
{
  float r = size / 2.0f;
  switch (icon) {
    case Icon::Play:
      s.triangle(cx - size * 2 / 5, cy, size, true, ink);
      break;
    case Icon::Stop:
      s.roundRect(cx - size / 2, cy - size / 2, size, size, 3, ink, back);
      break;
    case Icon::Back:
      s.line(cx + r * 0.35f, cy - r * 0.8f, cx - r * 0.45f, cy, 2.6f, ink, back);
      s.line(cx - r * 0.45f, cy, cx + r * 0.35f, cy + r * 0.8f, 2.6f, ink, back);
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
    case Icon::Record:
      s.ring(cx, cy, r, 2.0f, ink, back);
      s.circle(cx, cy, r * 0.52f, ink, back);
      break;
    case Icon::List:
      for (int i = -1; i <= 1; ++i) {
        s.rect(cx - size / 2, cy + i * size * 3 / 10 - 1, 3, 3, ink);
        s.rect(cx - size / 2 + 6, cy + i * size * 3 / 10 - 1, size - 6, 3, ink);
      }
      break;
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
  std::function<void()> onHold;        // repeated while held

  Ink  face  = Raised;
  Ink  ink   = Text;
  int  font  = UI18;
  bool enabled = true;
  bool repeat  = true;                 // onHold is repeated

  void set(char const * text, Ink newFace)
  {
    if (strcmp(text, m_text) != 0 || face != newFace) {
      m_text = text;
      face   = newFace;
      refresh();
    }
  }

  void paint(Surface & s) override
  {
    Ink back = Background;
    Ink f    = m_pressed ? (face == Raised ? Line : AccentMid) : face;
    Ink i    = enabled ? ink : Dim;
    s.fill(back);
    s.roundRect(0, 0, W, H, imin(12, H / 3), f, back);
    int size = imin(H * 2 / 5, 26);
    if (!*m_text) {
      drawIcon(s, m_icon, W / 2, H / 2, size, i, f);
    } else if (m_icon == Icon::None) {
      s.textInRect(6, 0, W - 12, H, m_text, font, i, f);
    } else if (H > W * 2 / 3) {
      // icon above the text
      drawIcon(s, m_icon, W / 2, H * 2 / 5, imin(H * 3 / 10, 64), i, f);
      s.textInRect(8, H * 2 / 3 - 4, W - 16, H / 3, m_text, font, i, f);
    } else {
      int tw = Surface::textWidth(m_text, fontAt(font));
      int x  = (W - tw - size - 10) / 2;
      drawIcon(s, m_icon, x + size / 2, H / 2, size, i, f);
      s.text(x + size + 10, middle(0, H, fontAt(font)), m_text, fontAt(font), i, f);
    }
  }

  void touchDown(int x, int y) override
  {
    if (!enabled)
      return;
    m_pressed = true;
    m_since   = esp_timer_get_time();
    if (onHold)
      onHold();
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

  // called every 40 ms: repeats onHold, faster after a while
  void tick()
  {
    if (m_pressed && onHold && repeat) {
      int ms = (esp_timer_get_time() - m_since) / 1000;
      if (ms > 450) {
        int n = ms > 2000 ? 3 : 1;
        while (n--)
          onHold();
      }
    }
  }

private:

  Icon         m_icon;
  char const * m_text;
  bool         m_pressed = false;
  int64_t      m_since   = 0;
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
    static Icon const Icons[4] = { Icon::Microphone, Icon::Record, Icon::List, Icon::Sliders };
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
      s.text(x + w / 2, H - (tall ? 9 : 6), tr((T) ((int) T::TabLive + i)), f, ink, Card, Align::Center);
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

  // texts that depend on the language and on the names of the notes
  std::function<char const *(int)> itemText;

  void paint(Surface & s) override
  {
    s.fill(Background);
    s.roundRect(0, 0, W, H, 10, Card, Background);
    if (m_labelWidth > 0)
      s.text(12, middle(0, H, fontAt(UI18)), tr(m_label), fontAt(fits() ? UI18 : UI15), Soft, Card);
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


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Live page


// microphone state, level and tuning
class StatusBar : public Widget {

public:

  using Widget::Widget;

  void update(Heard const & h)
  {
    // the level falls slowly
    int level = imax(h.level, m_level - 4);
    int bars  = level * BARS / 100;
    int cents = lroundf(h.tuning);
    bool changed = bars != m_level * BARS / 100 || (h.active && abs(cents - m_cents) > 1) || m_first;
    m_level = level;
    if (changed) {
      if (h.active)
        m_cents = cents;
      m_first = false;
      refresh();
    }
  }

  void paint(Surface & s) override
  {
    s.fill(Background);
    auto & f = fontAt(UI18);
    int y = middle(0, H, f);
    // between the level and the tuning
    s.textInRect(208, 0, W - 208 - 112, H, "FabGL ChordFinder", UI22, Accent, Background);
    bool ok = listener.ready();
    drawIcon(s, Icon::Microphone, 16, H / 2, 18, ok ? Accent : Red, Background);
    if (!ok) {
      s.text(34, y, tr(T::NoMicrophone), f, Red, Background);
      return;
    }
    int on = m_level * BARS / 100;
    for (int i = 0; i < BARS; ++i)
      s.rect(34 + i * 7, H / 2 - 6, 4, 12, i < on ? (i >= BARS - 3 ? Red : (i >= BARS - 7 ? Accent : Green)) : Raised);
    char txt[32];
    snprintf(txt, sizeof(txt), "La = %.1f Hz", 440.0 * exp2(m_cents / 1200.0));
    if (!options.italian)
      memcpy(txt, "A ", 2), memmove(txt + 1, txt + 2, strlen(txt + 2) + 1);
    s.text(W - 10, y, txt, f, Soft, Background, Align::Right);
  }

private:

  static constexpr int BARS = 24;

  int  m_level = 0;
  int  m_cents = 0;
  bool m_first = true;
};


// name of a note of a chord, written on its degree: the b9 of A is Bb, the #9 of C is D#
static void spell(Chord const & chord, int interval, char * buffer, size_t size)
{
  static uint8_t const Natural[7] = { 0, 2, 4, 5, 7, 9, 11 };                        // C D E F G A B
  int has    = ChordRecognizer::intervals(chord.type);
  int degree = 0;                                                                    // 0 = root ... 6 = seventh
  switch (interval % 12) {
    case 0:           degree = 0;                                       break;
    case 1: case 2:   degree = 1;                                       break;
    case 3:           degree = has & (1 << 4) ? 1 : 2;                  break;       // #9 or minor third
    case 4:           degree = 2;                                       break;
    case 5:           degree = 3;                                       break;
    case 6:           degree = has & (1 << 7) ? 3 : 4;                  break;       // #11 or b5
    case 7:           degree = 4;                                       break;
    case 8:           degree = has & (1 << 1) ? 5 : 4;                  break;       // b13 or #5
    case 9:           degree = 5;                                       break;
    case 10: case 11: degree = 6;                                       break;
  }
  bool flats = ChordRecognizer::usesFlats(chord);
  int  root  = 0;
  char const * rootName = ChordRecognizer::noteName(chord.root, false, flats);
  while ("CDEFGAB"[root] != rootName[0])
    ++root;
  int letter = (root + degree) % 7;
  int pc     = (chord.root + interval) % 12;
  int sign   = (pc - Natural[letter] + 18) % 12 - 6;
  if (sign < -1 || sign > 1)
    // double sharps and flats: the simple name is easier to read
    snprintf(buffer, size, "%s", ChordRecognizer::noteName(pc, options.italian, flats));
  else
    snprintf(buffer, size, "%s%s", ChordRecognizer::noteName(Natural[letter], options.italian, flats), sign < 0 ? "b" : (sign > 0 ? "#" : ""));
}


// the chord, as large as possible, and its notes
class ChordCard : public Widget {

public:

  using Widget::Widget;

  bool showNotes = true;

  void set(Chord const & chord, bool sounding)
  {
    if (chord != m_chord || sounding != m_sounding) {
      m_chord    = chord;
      m_sounding = sounding;
      refresh();
    }
  }

  void clear() { set(Chord(), false); }

  void paint(Surface & s) override
  {
    s.fill(Background);
    s.roundRect(0, 0, W, H, 14, Card, Background);
    if (!m_chord.valid()) {
      s.textInRect(10, 0, W - 20, H, tr(hint), UI28, Dim, Card);
      if (showNotes)
        s.textInRect(10, H - 30, W - 20, 24, Copyright, UI15, Soft, Card);
      return;
    }
    if (m_sounding)
      s.roundRect(0, H / 5, 4, H - 2 * (H / 5), 2, Accent, Card);
    auto nm = naming();
    int notesH = showNotes ? (H >= 170 ? 44 : 32) : 0;
    int chordH = H - notesH;
    int font   = Surface::fitChord(m_chord, nm, C128, W - 32, chordH * 3 / 4);
    int width  = Surface::chordWidth(m_chord, nm, font);
    // the "/" of the bass goes below the baseline
    s.chord((W - width) / 2, middle(0, chordH + (showNotes ? 4 : 0), fontAt(font)), m_chord, nm, font, m_sounding ? Text : Soft, Card);
    if (showNotes) {
      auto & f = fontAt(H >= 170 ? UI28 : UI22);
      int  mask = ChordRecognizer::intervals(m_chord.type);
      for (int pass = 0, x = 0; pass < 2; ++pass) {
        int start = x;
        for (int i = 0; i < 24; ++i)
          if ((mask >> i) & 1) {
            // out of the surface: only measures
            char name[8];
            spell(m_chord, i, name, sizeof(name));
            x += s.note(pass ? x : -1000, pass ? H - notesH / 3 : -1000, name, f, i == 0 ? Accent : Soft, Card) + 22;
          }
        x = (W - (x - start - 22)) / 2;
      }
    }
  }

  T hint = T::PlayAChord;

private:

  Chord m_chord;
  bool  m_sounding = false;
};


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


// last chords
class History : public Widget {

public:

  using Widget::Widget;

  void add(Chord const & chord, bool replaceLast)
  {
    if (replaceLast && !m_chords.empty())
      m_chords.pop_back();
    m_chords.push_back(chord);
    if (m_chords.size() > 12)
      m_chords.erase(m_chords.begin());
    refresh();
  }

  void paint(Surface & s) override
  {
    s.fill(Background);
    // from the last one, at the right
    int x = W;
    auto nm = naming();
    auto chords = shown(m_chords);
    for (int i = chords.size() - 1; i >= 0; --i) {
      int font = Surface::fitChord(chords[i], nm, H >= 44 ? UI28 : UI22, 200, H);
      int w    = Surface::chordWidth(chords[i], nm, font) + 22;
      if (x - w < 0)
        break;
      bool last = i == (int) chords.size() - 1;
      s.roundRect(x - w, 0, w, H, H / 2, last ? AccentDark : Card, Background);
      s.chord(x - w + 11, middle(0, H, fontAt(font)), chords[i], nm, font, last ? Text : Soft, last ? AccentDark : Card);
      x -= w + 6;
    }
  }

private:

  std::vector<Chord> m_chords;
};


// notes heard
class Keyboard : public Widget {

public:

  using Widget::Widget;

  void set(uint64_t notes, int bass)
  {
    if (notes != m_notes || bass != m_bass) {
      m_notes = notes;
      m_bass  = bass;
      refresh();
    }
  }

  void paint(Surface & s) override
  {
    // A1 to C7
    static constexpr int First = ChordRecognizer::FIRST_NOTE, Count = ChordRecognizer::NOTES_COUNT;
    static constexpr int Whites = 38;
    static uint8_t const Black[12] = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 };
    s.fill(Background);
    int lowest = m_notes ? __builtin_ctzll(m_notes) : -1;
    for (int pass = 0; pass < 2; ++pass)
      for (int i = 0, white = 0; i < Count; ++i) {
        bool black = Black[(First + i) % 12];
        bool on    = (m_notes >> i) & 1;
        Ink  lit   = i == lowest && (First + i) % 12 == m_bass ? Violet : Accent;
        int  x1 = W * white / Whites, x2 = W * (white + 1) / Whites;
        if (!black) {
          if (pass == 0)
            s.roundRect(x1, 0, x2 - x1 - 1, H, 2, on ? lit : Soft, Background);
          ++white;
        } else if (pass == 1) {
          int w = W * 6 / Whites / 10;
          s.rect(x1 - w / 2 - 1, 0, w + 2, H * 6 / 10 + 1, Background);
          if (on)
            s.rect(x1 - w / 2, 0, w, H * 6 / 10, lit);
        }
      }
  }

private:

  uint64_t m_notes = 0;
  int      m_bass  = -1;
};


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Record page


class TempoCard : public Widget {

public:

  using Widget::Widget;

  void paint(Surface & s) override
  {
    s.fill(Background);
    s.roundRect(0, 0, W, H, 14, Card, Background);
    s.text(14, 24, tr(T::Tempo), fontAt(UI18), Soft, Card);
    s.text(W - 14, 24, "bpm", fontAt(UI18), Dim, Card, Align::Right);
    char txt[12];
    snprintf(txt, sizeof(txt), "%d", options.bpm);
    auto & f = fontAt(H >= 130 ? C78 : C60);
    s.text(W / 2, middle(24, H - 24, f), txt, f, Text, Card, Align::Center);
  }

  // moving the finger to the right increases the tempo
  std::function<void(int)> onDrag;
  void touchDown(int x, int y) override { m_x = x; }
  void touchMove(int x, int y) override
  {
    int d = (x - m_x) / 5;
    if (d && onDrag) {
      m_x += d * 5;
      onDrag(d);
    }
  }

private:

  int m_x = 0;
};


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Score


class ScoreView : public Widget {

public:

  using Widget::Widget;

  void setSong(Song const * song)
  {
    m_source = song;
    m_scroll = 0;
    m_beat   = -1;
    update();
  }

  // the song or the options have changed
  void update()
  {
    if (m_source)
      m_view = shown(*m_source);
    m_song = m_source ? &m_view : nullptr;
    refresh();
  }

  // while recording: the beat being played, always visible
  void setBeat(int beat)
  {
    m_beat = beat;
    m_scroll = imin(0x7fffffff, imax(0, (beat / m_song->beatsPerBar() / perRow() + 1) * rowH() + 8 - H));
    update();
  }

  void paint(Surface & s) override
  {
    s.fill(Background);
    if (!m_song)
      return;
    auto nm    = naming();
    int  beats = m_song->beatsPerBar();
    int  n     = perRow(), rh = rowH();
    int  bars  = barsCount();
    int  now   = m_beat >= 0 ? m_beat / beats : -1;
    for (int bar = m_scroll / rh * n; bar < bars; ++bar) {
      int x = 6 + (W - 14) * (bar % n) / n;
      int w = 6 + (W - 14) * (bar % n + 1) / n - x;
      int y = bar / n * rh - m_scroll;
      if (y >= H)
        break;
      bool cur  = bar == now;
      Ink  back = cur ? Raised : Card;
      s.rect(x, y + 4, w, rh - 8, back);
      s.rect(x, y + 4, 2, rh - 8, Dim);
      if (bar % n == n - 1 || bar == bars - 1)
        s.rect(x + w - 2, y + 4, 2, rh - 8, Dim);
      if (bar % n == 0) {
        char txt[12];
        snprintf(txt, sizeof(txt), "%d", bar + 1);
        s.text(x + 5, y + 17, txt, fontAt(UI15), Dim, back);
      }
      if (cur && m_beat >= 0)
        s.rect(x + 2 + (w - 4) * (m_beat % beats) / beats, y + rh - 8, (w - 4) / beats, 3, Accent);

      // chords at the position of their beat, moved to the right when the previous one is too long
      int count = m_song->countInBar(bar);
      if (count == 0) {
        if (m_song->hasChordBefore(bar) && (m_beat < 0 || bar < now)) {
          // same chord as before
          int cx = x + w / 2, cy = y + rh / 2;
          s.line(cx - 6, cy + 8, cx + 6, cy - 8, 2.5f, Dim, back);
          s.circle(cx - 6, cy - 5, 2.4f, Dim, back);
          s.circle(cx + 6, cy + 5, 2.4f, Dim, back);
        }
        continue;
      }
      int area = w - 14, x0 = x + 9;
      int font = C46;
      // same size for the whole bar
      for (auto & c : m_song->chords)
        if (c.beat / beats == bar)
          font = Surface::fitChord(c.chord, nm, font, count == 1 ? area : area / count - 6, rh - 22);
      int minX = x0, left = count;
      for (auto & c : m_song->chords) {
        if (c.beat / beats != bar)
          continue;
        --left;
        int cw = Surface::chordWidth(c.chord, nm, font);
        int cx = x0 + area * (c.beat % beats) / beats;
        cx = imax(minX, imin(cx, x0 + area - cw - left * (area / count)));
        s.chord(cx, middle(y + 8, rh - 12, fontAt(font)), c.chord, nm, font, Text, back);
        minX = cx + cw + 6;
      }
    }
    // scroll bar
    int total = contentHeight();
    if (total > H && m_beat < 0) {
      int h = imax(20, H * H / total);
      s.rect(W - 4, 0, 3, H, Card);
      s.rect(W - 4, (H - h) * m_scroll / (total - H), 3, h, Soft);
    }
  }

  void touchDown(int x, int y) override { m_dragY = y; m_dragScroll = m_scroll; }

  void touchMove(int x, int y) override
  {
    if (m_beat >= 0)
      return;
    int scroll = iclamp(m_dragScroll + m_dragY - y, 0, imax(0, contentHeight() - H));
    if (scroll != m_scroll) {
      m_scroll = scroll;
      refresh();
    }
  }

private:

  int barsCount() const { return m_beat >= 0 ? m_beat / m_song->beatsPerBar() + 1 : m_song->bars; }

  // fewer bars per row when they are full of chords
  int perRow() const
  {
    int most = 0;
    for (size_t i = 0, bar = 0, n = 0; i < m_song->chords.size(); ++i) {
      size_t b = m_song->chords[i].beat / m_song->beatsPerBar();
      n = i > 0 && b == bar ? n + 1 : 1;
      bar = b;
      most = imax(most, n);
    }
    return most > (W >= 600 ? 2 : 1) ? 2 : 4;
  }

  int rowH() const          { return W >= 600 ? 74 : 60; }
  int contentHeight() const { return (barsCount() + perRow() - 1) / perRow() * rowH(); }

  Song const * m_source     = nullptr;
  Song const * m_song       = nullptr;    // m_view
  Song         m_view;                    // as it is shown
  int          m_scroll     = 0;
  int          m_beat       = -1;
  int          m_dragY      = 0;
  int          m_dragScroll = 0;
};


// title and details of the song, or a message
class TitleBar : public Widget {

public:

  using Widget::Widget;

  void set(char const * title, char const * details)
  {
    snprintf(m_title, sizeof(m_title), "%s", title);
    snprintf(m_details, sizeof(m_details), "%s", details);
    m_message = nullptr;
    refresh();
  }

  void message(char const * text, bool error)
  {
    m_message = text;
    m_error   = error;
    m_until   = esp_timer_get_time() + 3000000;
    refresh();
  }

  void tick()
  {
    if (m_message && esp_timer_get_time() > m_until) {
      m_message = nullptr;
      refresh();
    }
  }

  void paint(Surface & s) override
  {
    s.fill(Background);
    if (m_message) {
      Ink back = m_error ? RedDark : GreenDark;
      s.roundRect(0, 2, W, H - 4, 10, back, Background);
      s.textInRect(8, 2, W - 16, H - 4, m_message, UI18, Text, back);
      return;
    }
    int w = s.text(4, middle(0, H, fontAt(UI22)), m_title, fontAt(UI22), Text, Background);
    s.text(W - 4, middle(0, H, fontAt(UI18)), m_details, fontAt(w + Surface::textWidth(m_details, fontAt(UI18)) + 16 < W ? UI18 : UI15), Soft, Background, Align::Right);
  }

private:

  char         m_title[40]   = "";
  char         m_details[64] = "";
  char const * m_message     = nullptr;
  bool         m_error       = false;
  int64_t      m_until       = 0;
};


// beats of the bar and number of the bar
class BeatBar : public Widget {

public:

  using Widget::Widget;

  // beat < 0 = count-in, without a bar number
  void set(int beat, int bar)
  {
    if (beat != m_beat || bar != m_bar) {
      m_beat = beat;
      m_bar  = bar;
      refresh();
    }
  }

  void paint(Surface & s) override
  {
    s.fill(Background);
    auto & m = Meters[options.meter];
    int step = imin(38, (W - 150) / m.beats);
    float r  = imin(H, step) * 0.36f;
    for (int i = 0; i < m.beats; ++i) {
      bool on = i == m_beat, strong = i % m.group == 0;
      Ink ink = on ? (m_bar == 0 ? Violet : Accent) : Raised;
      s.circle(step / 2 + 4 + i * step, H / 2, on ? r : (strong ? r * 0.8f : r * 0.55f), ink, Background);
    }
    char txt[40];
    if (m_bar > 0)
      snprintf(txt, sizeof(txt), "%s %d", tr(T::Bar), m_bar);
    else
      snprintf(txt, sizeof(txt), "%s", tr(T::GetReady));
    s.text(W - 8, middle(0, H, fontAt(UI22)), txt, fontAt(UI22), m_bar > 0 ? Text : Violet, Background, Align::Right);
  }

private:

  int m_beat = -1;
  int m_bar  = 0;
};


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Songs


class SongList : public Widget {

public:

  using Widget::Widget;

  std::function<void(int)> onOpen;

  void reload()
  {
    m_items.clear();
    for (int number : storage.songs()) {
      Song song;
      Item item;
      if (!storage.load(number, song))
        continue;
      item.number = number;
      item.bpm    = song.bpm;
      item.meter  = song.meter;
      item.bars   = song.bars;
      for (size_t i = 0; i < song.chords.size() && i < 24; ++i)
        item.chords.push_back(song.chords[i].chord);
      m_items.push_back(item);
    }
    m_scroll = iclamp(m_scroll, 0, maxScroll());
    refresh();
  }

  void paint(Surface & s) override
  {
    s.fill(Background);
    if (m_items.empty()) {
      s.textInRect(10, 0, W - 20, H, tr(T::NoSongs), UI28, Dim, Background);
      return;
    }
    auto nm = naming();
    for (int i = m_scroll / ROW; i < (int) m_items.size(); ++i) {
      int y = i * ROW - m_scroll;
      if (y >= H)
        break;
      auto & it = m_items[i];
      Ink back = i == m_pressed ? Raised : Card;
      s.roundRect(0, y + 3, W - 8, ROW - 6, 12, back, Background);
      char txt[64];
      snprintf(txt, sizeof(txt), "%s %d", tr(T::SongName), it.number);
      s.text(14, y + 25, txt, fontAt(UI22), Text, back);
      snprintf(txt, sizeof(txt), "%d/%d · %d bpm · %d %s", Meters[it.meter].beats, Meters[it.meter].unit, it.bpm, it.bars, tr(T::Bars));
      s.text(W - 24, y + 24, txt, fontAt(UI18), Soft, back, Align::Right);
      int x = 14;
      for (auto & c : shown(it.chords)) {
        int w = Surface::chordWidth(c, nm, UI22);
        if (x + w > W - 40)
          break;
        s.chord(x, y + ROW - 15, c, nm, UI22, Accent, back);
        x += w + 16;
      }
    }
    if (maxScroll() > 0) {
      int total = m_items.size() * ROW, h = imax(20, H * H / total);
      s.rect(W - 4, (H - h) * m_scroll / maxScroll(), 3, h, Soft);
    }
  }

  void touchDown(int x, int y) override
  {
    m_dragY      = y;
    m_dragScroll = m_scroll;
    int i = (y + m_scroll) / ROW;
    m_pressed = i < (int) m_items.size() ? i : -1;
    if (m_pressed >= 0)
      refresh();
  }

  void touchMove(int x, int y) override
  {
    if (abs(y - m_dragY) < 8 && m_scroll == m_dragScroll)
      return;
    int scroll = iclamp(m_dragScroll + m_dragY - y, 0, maxScroll());
    if (scroll != m_scroll || m_pressed >= 0) {
      m_pressed = -1;
      m_scroll  = scroll;
      refresh();
    }
  }

  void touchUp(int x, int y) override
  {
    int i = m_pressed;
    m_pressed = -1;
    if (i >= 0) {
      refresh();
      if (onOpen)
        onOpen(m_items[i].number);
    }
  }

private:

  static constexpr int ROW = 64;

  struct Item {
    int number, bpm, meter, bars;
    std::vector<Chord> chords;
  };

  int maxScroll() const { return imax(0, (int) m_items.size() * ROW - H); }

  std::vector<Item> m_items;
  int m_scroll     = 0;
  int m_pressed    = -1;
  int m_dragY      = 0;
  int m_dragScroll = 0;
};


//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Main frame


enum Page { PageLive, PageSetup, PageRecording, PageScore, PageSongs, PageOptions };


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

    W     = size.width;
    H     = size.height;
    big   = H >= 400;
    tabH  = big ? 66 : 48;
    pageH = H - tabH;

    createLive();
    createSetup();
    createRecording();
    createScore();
    createSongs();
    createOptions();

    m_tabs = new TabBar(this, 0, pageH, W, tabH);
    m_tabs->onSelect = [this](int tab) { selectTab(tab); };

    m_pages.onPageChange = [this](int page) {
      app()->showWindow(m_tabs, page != PageRecording);
      static uint8_t const Tab[] = { 0, 1, 1, 1, 2, 3 };
      m_tabs->select(page == PageScore && m_score == &m_opened ? 2 : Tab[page]);
    };
    showPage(PageLive);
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

private:

  // ---- pages

  // uiPageSet repaints for every control shown or hidden: here the page is painted once, after those events
  void showPage(int page)
  {
    Widget::frozen = true;
    m_pages.showPage(page);
    uiEvent evt(this, fabgl::UIEVT_USER);
    app()->postEvent(&evt);
  }

  void createLive()
  {
    int m = big ? 12 : 8;
    int statusH = big ? 38 : 30, historyH = big ? 48 : 36, keysH = big ? 108 : 66;
    int cardH = pageH - statusH - historyH - keysH - 3 * m + (big ? 0 : 4);
    m_pages.beginPage();
    int y = 0;
    m_status  = new StatusBar(this, 0, y, W, statusH);             y += statusH;
    m_card    = new ChordCard(this, m, y, W - 2 * m, cardH);       y += cardH + m;
    m_history = new History(this, m, y, W - 2 * m, historyH);      y += historyH + m;
    m_keys    = new Keyboard(this, m, y, W - 2 * m, keysH);
    m_pages.endPage();
  }

  void createSetup()
  {
    int m  = big ? 12 : 8;
    int cw = (W - 3 * m) / 2;
    int rowH = big ? 56 : 44;
    int topH = pageH - 2 * rowH - 4 * m;       // tempo and Play
    int btnH = big ? 58 : 48;
    int half = (cw - 2 * m) / 3;
    m_pages.beginPage();
    // left: tempo
    m_tempo = new TempoCard(this, m, m, cw, topH - btnH - m);
    m_tempo->onDrag = [this](int d) { changeTempo(d); };
    int by = m + topH - btnH;
    m_minus = new Button(this, m, by, half, btnH, Icon::Minus);
    m_minus->onHold = [this] { changeTempo(-1); };
    m_tap   = new Button(this, 2 * m + half, by, cw - 2 * (half + m), btnH, Icon::None);
    m_tap->onHold = [this] { tapTempo(); };
    m_tap->repeat = false;
    m_plus  = new Button(this, m + cw - half, by, half, btnH, Icon::Plus);
    m_plus->onHold = [this] { changeTempo(1); };
    // right: Play
    m_play = new Button(this, 2 * m + cw, m, cw, topH, Icon::Play);
    m_play->face  = Accent;
    m_play->ink   = Background;
    m_play->font  = UI28;
    m_play->onTap = [this] { startRecording(); };
    // time signature, metronome, count-in
    int y = 2 * m + topH;
    auto meter = new Segments(this, m, y, W - 2 * m, rowH, T::Meter, { "2/4", "3/4", "4/4", "5/4", "6/8", "7/8", "12/8" }, &options.meter, 0);
    meter->onChange = [this] { optionsChanged(); };
    y += rowH + m;
    m_localized.push_back(meter);
    addVolume(m, y, cw, rowH, cw / 2);
    addCountIn(2 * m + cw, y, cw, rowH, cw * 6 / 10);
    m_pages.endPage();
  }

  void createRecording()
  {
    int m    = big ? 12 : 8;
    int barH = big ? 48 : 38, cardH = big ? 150 : 96;
    int stopW = W / 4;
    m_pages.beginPage();
    m_beats = new BeatBar(this, m, m / 2, W - 2 * m, barH);
    m_recCard = new ChordCard(this, m, barH + m, W - 3 * m - stopW, cardH);
    m_recCard->showNotes = false;
    m_stop = new Button(this, W - m - stopW, barH + m, stopW, cardH, Icon::Stop);
    m_stop->face  = RedDark;
    m_stop->font  = UI22;
    m_stop->onTap = [this] { stopRecording(); };
    int y = barH + cardH + 2 * m;
    m_recScore = new ScoreView(this, 0, y, W, H - y - 4);
    m_pages.endPage();
  }

  void createScore()
  {
    int m    = big ? 12 : 8;
    int top  = big ? 52 : 42, btnH = big ? 58 : 48;
    int bw   = (W - 5 * m) / 4;
    m_pages.beginPage();
    m_back = new Button(this, m, 4, big ? 64 : 52, top - 6, Icon::Back);
    m_back->onTap = [this] { closeScore(); };
    m_title = new TitleBar(this, 2 * m + (big ? 64 : 52), 4, W - 3 * m - (big ? 64 : 52), top - 6);
    m_scoreView = new ScoreView(this, 0, top + 2, W, pageH - top - btnH - m - 6);
    int y = pageH - btnH - m / 2;
    m_save = new Button(this, m, y, bw, btnH, Icon::None);
    m_save->onTap = [this] { saveSong(); };
    m_export = new Button(this, 2 * m + bw, y, bw, btnH, Icon::None);
    m_export->onTap = [this] { exportSong(); };
    m_delete = new Button(this, 3 * m + 2 * bw, y, bw, btnH, Icon::None);
    m_delete->onTap = [this] { deleteSong(); };
    m_new = new Button(this, 4 * m + 3 * bw, y, bw, btnH, Icon::None);
    m_new->onTap = [this] { newSong(); };
    m_pages.endPage();
  }

  void createSongs()
  {
    int m = big ? 12 : 8;
    m_pages.beginPage();
    m_list = new SongList(this, m, 4, W - 2 * m + 4, pageH - 8);
    m_list->onOpen = [this](int number) { openSong(number); };
    m_pages.endPage();
  }

  void createOptions()
  {
    static constexpr int ROWS = 7;
    int m = big ? 12 : 8, gap = big ? 8 : 4;
    int creditsH = big ? 22 : 18;
    int h = (pageH - creditsH - (ROWS + 1) * gap) / ROWS;
    int w = W - 2 * m, label = big ? 200 : 150;
    int y = gap;
    m_pages.beginPage();
    auto language = new Segments(this, m, y, w, h, T::Language, { LanguageNames[0], LanguageNames[1], LanguageNames[2], LanguageNames[3] }, &options.language, label);
    language->onChange = [this] { optionsChanged(); updateTexts(); };
    y += h + gap;
    auto source = new Segments(this, m, y, w, h, T::Source, { "", "" }, &options.source, label);
    source->itemText = [](int i) { return tr(i ? T::WholeSong : T::Instrument); };
    source->onChange = [this] { optionsChanged(); listener.setSource((fabgl::ChordSource) options.source); };
    y += h + gap;
    auto notes = new Segments(this, m, y, w, h, T::Notes, { "C D E F G", "DO RE MI FA" }, &options.italian, label);
    notes->onChange = [this] { optionsChanged(); updateTexts(); };
    y += h + gap;
    auto chords = new Segments(this, m, y, w, h, T::Chords, { "", "" }, &options.simplified, label);
    chords->itemText = [](int i) { return tr(i ? T::Simplified : T::Complete); };
    chords->onChange = [this] { optionsChanged(); updateTexts(); };
    y += h + gap;
    auto key = new Segments(this, m, y, w, h, T::FollowKey, { "", "" }, &options.followKey, label);
    key->itemText = [](int i) { return tr(i ? T::On : T::Off); };
    key->onChange = [this] { optionsChanged(); listener.setUseKey(options.followKey); };
    y += h + gap;
    auto symbols = new Segments(this, m, y, w, h, T::Symbols, { "maj7  m7  m7(b5)", "" }, &options.symbols, label);
    symbols->itemText = [](int i) { return i ? "\u25b37  \u20137  \u00f8" : "maj7  m7  m7(b5)"; };
    symbols->onChange = [this] { optionsChanged(); updateTexts(); };
    y += h + gap;
    auto sens = new Segments(this, m, y, w, h, T::Sensitivity, { "", "", "", "", "" }, &options.sensitivity, label);
    sens->level = true;
    sens->onChange = [this] { optionsChanged(); listener.setSensitivity(options.sensitivity); };
    new Label(this, m, pageH - creditsH, w, creditsH, Credits);
    m_localized.insert(m_localized.end(), { language, source, notes, chords, key, symbols, sens });
    m_pages.endPage();
  }

  void addVolume(int x, int y, int w, int h, int label)
  {
    auto v = new Segments(this, x, y, w, h, T::Metronome, { "", "", "", "", "" }, &options.volume, label);
    v->level = true;
    v->onChange = [this] {
      optionsChanged();
      listener.setMetronomeVolume(options.volume);
      listener.metronome.click();
    };
    m_localized.push_back(v);
  }

  void addCountIn(int x, int y, int w, int h, int label)
  {
    auto c = new Segments(this, x, y, w, h, T::CountIn, { "", "" }, &options.countIn, label);
    c->itemText = [](int i) { return tr(i ? T::On : T::Off); };
    c->onChange = [this] { optionsChanged(); };
    m_localized.push_back(c);
  }

  // ---- navigation

  void selectTab(int tab)
  {
    switch (tab) {
      case 0:
        showPage(PageLive);
        break;
      case 1:
        // a song not saved is still there
        if (m_recorded.bars > 0)
          showScore(&m_recorded);
        else
          showPage(PageSetup);
        break;
      case 2:
        m_list->reload();
        showPage(PageSongs);
        break;
      case 3:
        showPage(PageOptions);
        break;
    }
  }

  // ---- options

  // written to the flash memory a while after the last change
  void optionsChanged() { m_saveOptionsAt = esp_timer_get_time() + 1500000; }

public:

  void updateTexts()
  {
    m_tap->set(tr(T::Tap), Raised);
    m_play->set(tr(T::Play), Accent);
    m_stop->set(tr(T::Stop), RedDark);
    for (auto w : m_localized)
      w->refresh();
    m_tabs->refresh();
    m_scoreView->update();
    updateScoreTexts();
  }

private:

  void changeTempo(int d)
  {
    int bpm = iclamp(options.bpm + d, 30, 240);
    if (bpm != options.bpm) {
      options.bpm = bpm;
      m_tempo->refresh();
      optionsChanged();
    }
  }

  // average of the last taps
  void tapTempo()
  {
    int64_t now = esp_timer_get_time();
    if (!m_taps.empty() && now - m_taps.back() > 2200000)
      m_taps.clear();
    m_taps.push_back(now);
    if (m_taps.size() > 5)
      m_taps.erase(m_taps.begin());
    if (m_taps.size() >= 2)
      changeTempo((int) lround(60e6 * (m_taps.size() - 1) / (now - m_taps.front())) - options.bpm);
  }

  // ---- recording

  void startRecording()
  {
    if (!listener.ready()) {
      // the metronome works anyway, but there is nothing to write
      m_play->set(tr(T::NoMicrophone), RedDark);
      return;
    }
    m_recorded.clear();
    m_recorded.bpm   = options.bpm;
    m_recorded.meter = options.meter;
    m_countIn        = options.countIn ? m_recorded.beatsPerBar() : 0;
    m_lastBeat       = -1000;
    m_recCard->clear();
    m_recCard->hint = T::Listening;
    m_beats->set(-1, 0);
    m_recScore->setSong(&m_recorded);
    m_recording      = true;
    showPage(PageRecording);
    auto & meter = Meters[options.meter];
    listener.forgetKey();
    listener.metronome.start(options.bpm, meter.beats, meter.group);
  }

  void stopRecording()
  {
    listener.metronome.stop();
    m_recording = false;
    m_recorded.close(m_lastBeat);
    ESP_LOGI(TAG, "recorded %d chords, %d bars", (int) m_recorded.chords.size(), m_recorded.bars);
    if (m_recorded.chords.empty()) {
      m_recorded.clear();
      m_play->set(tr(T::NoChords), Accent);
      m_playTextUntil = esp_timer_get_time() + 3000000;
      showPage(PageSetup);
    } else
      showScore(&m_recorded);
  }

  void recordingTick(Heard const & h, bool newChord)
  {
    if (listener.metronome.beats() == 0)
      return;
    double  beatLen = 60e6 / m_recorded.bpm;
    int64_t start   = listener.metronome.startTime();
    int beats = m_recorded.beatsPerBar();
    int beat  = (int) floor((esp_timer_get_time() - start) / beatLen) - m_countIn;
    if (beat < -m_countIn)
      return;

    bool changed = beat != m_lastBeat;
    m_lastBeat = beat;
    if (changed)
      m_beats->set((beat + m_countIn) % beats, beat < 0 ? 0 : beat / beats + 1);

    if (newChord) {
      // written on the nearest beat. A chord recognized better a moment later has the same attack: it replaces itself
      double pos = (h.chordTime - start) / beatLen - m_countIn;
      if (pos > -0.5) {
        m_recorded.add(imax(0, (int) lround(pos)), h.chord);
        changed = true;
        ESP_LOGD(TAG, "beat %.2f", pos);
      }
    }
    if (changed && beat >= 0)
      m_recScore->setBeat(beat);
    m_recCard->set(shown(m_current), h.chord.valid());
  }

  // ---- score

  void showScore(Song * song)
  {
    m_score = song;
    m_scoreView->setSong(song);
    m_confirmDelete = false;
    updateScoreTexts();
    showPage(PageScore);
  }

  void titleOf(Song const & song, char * buffer, size_t size)
  {
    if (song.number)
      snprintf(buffer, size, "%s %d", tr(T::SongName), song.number);
    else
      snprintf(buffer, size, "%s", tr(T::SongName));
  }

  void updateScoreTexts()
  {
    m_new->set(tr(T::New), Raised);
    m_export->set(tr(T::Export), Raised);
    m_delete->set(tr(m_confirmDelete ? T::Sure : T::Delete), m_confirmDelete ? Red : Raised);
    if (!m_score)
      return;
    bool saved = m_score->number != 0;
    m_save->enabled = !saved;
    m_save->ink     = saved ? Text : Background;
    m_save->set(tr(saved ? T::Saved : T::Save), saved ? Card : Accent);
    char title[40], details[64];
    titleOf(*m_score, title, sizeof(title));
    snprintf(details, sizeof(details), "%d/%d · %d bpm · %d %s", Meters[m_score->meter].beats, Meters[m_score->meter].unit,
             m_score->bpm, m_score->bars, tr(T::Bars));
    m_title->set(title, details);
  }

  bool saveSong()
  {
    if (m_score->number)
      return true;
    bool ok = storage.save(*m_score);
    updateScoreTexts();
    m_title->message(tr(ok ? T::Saved : T::SaveError), !ok);
    return ok;
  }

  void exportSong()
  {
    // the files have the number of the song
    if (!saveSong())
      return;
    char title[40];
    titleOf(*m_score, title, sizeof(title));
    auto result = storage.exportSong(shown(*m_score), title, options.italian, !listener.usesCardPins());
    ESP_LOGI(TAG, "export of song %d: %s", m_score->number, result == ExportResult::Done ? "done" : "failed");
    switch (result) {
      case ExportResult::Done:   m_title->message(tr(T::Exported), false);    break;
      case ExportResult::NoCard: m_title->message(tr(T::NoSDCard), true);     break;
      case ExportResult::Error:  m_title->message(tr(T::ExportError), true);  break;
    }
  }

  void deleteSong()
  {
    if (!m_confirmDelete) {
      m_confirmDelete = true;
      m_confirmUntil  = esp_timer_get_time() + 3000000;
      updateScoreTexts();
      return;
    }
    m_confirmDelete = false;
    int number = m_score->number;
    if (number)
      storage.remove(number);
    // the song may be open in both the pages
    bool list = m_score == &m_opened;
    if (m_recorded.number == number)
      m_recorded.clear();
    m_opened.clear();
    selectTab(list ? 2 : 1);
  }

  void newSong()
  {
    // a song not saved is lost only after a confirmation
    if (m_recorded.bars > 0 && !m_recorded.number && !m_confirmNew) {
      m_confirmNew   = true;
      m_confirmUntil = esp_timer_get_time() + 3000000;
      m_new->set(tr(T::Sure), Red);
      return;
    }
    m_confirmNew = false;
    updateScoreTexts();
    m_recorded.clear();
    showPage(PageSetup);
  }

  void openSong(int number)
  {
    if (storage.load(number, m_opened))
      showScore(&m_opened);
  }

  void closeScore()
  {
    if (m_score == &m_opened)
      selectTab(2);
    else
      showPage(PageSetup);
  }

  // ---- 40 ms timer

  void tick()
  {
    int64_t now = esp_timer_get_time();
    auto h = listener.heard();

    // the time of the same attack moves by some microseconds
    bool sameAttack = llabs(h.chordTime - m_currentTime) < 60000;
    bool different  = h.chord != m_current;
    bool newChord   = h.chord.valid() && (different || !sameAttack);
    if (newChord) {
      m_current     = h.chord;
      m_currentTime = h.chordTime;
      if (different) {
        m_history->add(h.chord, sameAttack);
        char name[32];
        ChordRecognizer::format(shown(h.chord), name, sizeof(name));
        ESP_LOGI(TAG, "%s  (%d%%)", name, h.confidence);
      }
    }

    int page = m_pages.currentPage();
    if (page == PageLive) {
      m_card->set(shown(m_current), h.chord.valid());
      m_keys->set(h.notes, h.chord.valid() ? h.chord.bass : -1);
      if (++m_statusCount >= 3) {
        m_statusCount = 0;
        m_status->update(h);
      }
    }
    if (m_recording)
      recordingTick(h, newChord);

    m_minus->tick();
    m_plus->tick();
    m_title->tick();

    if ((m_confirmDelete || m_confirmNew) && now > m_confirmUntil) {
      m_confirmDelete = m_confirmNew = false;
      updateScoreTexts();
    }
    if (m_playTextUntil && now > m_playTextUntil) {
      m_playTextUntil = 0;
      m_play->set(tr(T::Play), Accent);
    }
    if (m_saveOptionsAt && now > m_saveOptionsAt && !m_recording) {
      m_saveOptionsAt = 0;
      options.save();
    }
  }

  int  W, H, tabH, pageH;
  bool big;

  uiPageSet   m_pages;
  TabBar *    m_tabs;

  StatusBar * m_status;
  ChordCard * m_card;
  History *   m_history;
  Keyboard *  m_keys;

  TempoCard * m_tempo;
  Button *    m_minus;
  Button *    m_plus;
  Button *    m_tap;
  Button *    m_play;

  BeatBar *   m_beats;
  ChordCard * m_recCard;
  Button *    m_stop;
  ScoreView * m_recScore;

  Button *    m_back;
  TitleBar *  m_title;
  ScoreView * m_scoreView;
  Button *    m_save;
  Button *    m_export;
  Button *    m_delete;
  Button *    m_new;

  SongList *  m_list;

  std::vector<Widget *> m_localized;
  std::vector<int64_t>  m_taps;

  Chord   m_current;
  int64_t m_currentTime   = 0;
  int     m_statusCount   = 0;

  Song    m_recorded;               // last recording
  Song    m_opened;                 // song of the list
  Song *  m_score         = nullptr;
  bool    m_recording     = false;
  int     m_countIn       = 0;      // beats
  int     m_lastBeat      = 0;

  bool    m_confirmDelete = false;
  bool    m_confirmNew    = false;
  int64_t m_confirmUntil  = 0;
  int64_t m_playTextUntil = 0;
  int64_t m_saveOptionsAt = 0;
};


class ChordFinderApp : public uiApp {

  void init() override
  {
    rootWindow()->frameStyle().backgroundColor = Surface::canvasColor(Background);
    appProps().holdDrawingWhilePainting = true;

    auto frame = new MainFrame(rootWindow(), rootWindow()->size());
    frame->updateTexts();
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

  // the first start formats the flash memory for the songs: some seconds
  {
    fabgl::Canvas canvas(&DisplayController);
    canvas.setBrushColor(Surface::canvasColor(Background));
    canvas.clear();
    Surface splash(DisplayController.getViewPortWidth(), DisplayController.getViewPortHeight());
    splash.fill(Background);
    int w = splash.width(), h = splash.height();
    splash.textInRect(0, h / 2 - 50, w, 40, "ChordFinder", UI28, Accent, Background);
    splash.textInRect(0, h / 2, w, 30, Library, UI22, Text, Background);
    splash.textInRect(0, h / 2 + 30, w, 24, Copyright, UI18, Soft, Background);
    splash.show(&canvas);
  }

  storage.begin();
  listener.begin();
  listener.setSource((fabgl::ChordSource) options.source);
  listener.setUseKey(options.followKey);
  listener.setSensitivity(options.sensitivity);
  listener.setMetronomeVolume(options.volume);

  fabgl::beginTouchScreen(&DisplayController);

  ESP_LOGI(TAG, "%dx%d, free internal memory %d KB", DisplayController.getViewPortWidth(), DisplayController.getViewPortHeight(),
           (int) heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024);

  static ChordFinderApp app;
  app.run(&DisplayController);
}
