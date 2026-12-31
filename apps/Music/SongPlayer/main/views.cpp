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


#include "esp_heap_caps.h"

#include "songs.h"
#include "views.h"

using fabgl::SongState;


Ink trackInk(int track)
{
  static Ink const Inks[] = { Accent, Blue, Green, Violet, Yellow, Red, Soft };
  return Inks[track % 7];
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// texts


void Label::paint(Surface & s)
{
  s.fill(Background);
  auto & f = fontAt(H >= 44 ? UI18 : UI15);
  s.text(4, middle(0, H, f), m_text, f, Soft, Background);
}


void TextLine::set(std::string const & text)
{
  if (text != m_text) {
    m_text = text;
    refresh();
  }
}


void TextLine::paint(Surface & s)
{
  s.fill(Background);
  s.textInRect(4, 0, W - 8, H, m_text.c_str(), H >= 34 ? UI18 : UI15, Soft, Background);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// Header


void Header::setMessage(std::string const & text)
{
  if (text != m_message) {
    m_message = text;
    refresh();
  }
}


void Header::setPlace(int index, int count)
{
  m_index = index;
  m_count = count;
}


void Header::tick()
{
  char t[48] = "";
  if (engine.isMIDI()) {
    int bar, beat;
    engine.file().barAt(engine.tick(), &bar, &beat);
    snprintf(t, sizeof(t), "%.0f BPM  ·  %d.%d", engine.tempo(), bar + 1, beat + 1);
  } else if (engine.isMOD())
    snprintf(t, sizeof(t), "%.0f BPM  ·  %d:%02d", engine.tempo(), engine.mod().order() + 1, engine.mod().row());
  if (m_info != t) {
    m_info = t;
    refresh(W - infoWidth(), 0, infoWidth(), H);
  }
}


void Header::paint(Surface & s)
{
  s.fill(Background);
  bool big   = H >= 44;
  int  w     = W - infoWidth() - 18;
  int  x     = 12;
  auto title = engine.loaded() ? engine.title() : "No song";
  auto & f   = fontAt(big ? UI22 : UI18);
  std::string sub = engine.details();
  if (m_index >= 0 && m_count > 1)
    sub = std::to_string(m_index + 1) + "/" + std::to_string(m_count) + (sub.empty() ? "" : " · " + sub);
  if (!m_message.empty())
    sub = m_message;
  Ink subInk = m_message.empty() ? Dim : Red;
  if (big) {
    s.text(x, 24, fitText(title, w, f).c_str(), f, Text, Background);
    s.text(x, 43, fitText(sub, w, fontAt(UI15)).c_str(), fontAt(UI15), subInk, Background);
  } else {
    s.text(x, 16, fitText(title, w, f).c_str(), f, Text, Background);
    s.text(x, 31, fitText(sub, w, fontAt(UI15)).c_str(), fontAt(UI15), subInk, Background);
  }
  auto & fi = fontAt(big ? UI18 : UI15);
  s.text(W - 12, middle(0, H, fi), m_info.c_str(), fi, Accent, Background, Align::Right);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// Rail


void Rail::select(int index)
{
  if (m_index != index) {
    m_index = index;
    refresh();
  }
}


void Rail::paint(Surface & s)
{
  static Icon const         Icons[5] = { Icon::List, Icon::Roll, Icon::Sliders, Icon::Stage, Icon::Gear };
  static char const * const Names[5] = { "Songs", "Player", "Mixer", "Live", "Setup" };
  s.fill(Card);
  bool big = W >= 60;
  int  h   = H / 5;
  for (int i = 0; i < 5; ++i) {
    bool sel = i == m_index;
    int  y   = i * h;
    if (sel) {
      s.rect(0, y, W, h, AccentDark);
      s.rect(0, y, 4, h, Accent);
    }
    Ink back = sel ? AccentDark : Card;
    drawIcon(s, Icons[i], W / 2, y + h / 2 - (big ? 11 : 9), big ? 26 : 20, sel ? Accent : Soft, back);
    auto & f = fontAt(big ? UI18 : UI15);
    s.text(W / 2, y + h / 2 + (big ? 24 : 20), Names[i], f, sel ? Accent : Soft, back, Align::Center);
  }
}


void Rail::touchDown(int x, int y)
{
  if (onSelect)
    onSelect(iclamp(y * 5 / H, 0, 4));
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// Timeline


int Timeline::knobX(float position) const
{
  float d = engine.duration();
  return 8 + (d > 0 ? (int) (fminf(position / d, 1) * (W - 16)) : 0);
}


void Timeline::tick()
{
  int x = knobX(shown()), sec = (int) shown();
  if (sec != m_lastSec)
    refresh();
  else if (x != m_lastX)
    refresh(imin(x, m_lastX) - 9, H / 2 - 4, abs(x - m_lastX) + 19, H / 2 + 4);
  m_lastX   = x;
  m_lastSec = sec;
}


void Timeline::paint(Surface & s)
{
  s.fill(Background);
  int  y = H * 7 / 10, x = knobX(shown());
  char t[16];
  auto time = [&](float v) {
    snprintf(t, sizeof(t), "%d:%02d", (int) v / 60, (int) v % 60);
    return t;
  };
  auto & f = fontAt(H >= 50 ? UI22 : UI18);
  s.text(6, H * 4 / 10, time(shown()), f, m_drag >= 0 ? Accent : Text, Background);
  s.text(W - 6, H * 4 / 10, time(engine.duration()), f, Dim, Background, Align::Right);
  s.roundRect(6, y - 3, W - 12, 6, 3, Raised, Background);
  if (engine.isMIDI()) {
    if (engine.loopEnd()) {
      int a = knobX(engine.file().seconds(engine.loopStart())), b = knobX(engine.file().seconds(engine.loopEnd()));
      s.rect(a, y - 7, b - a, 14, AccentDark);
    }
    s.rect(6, y - 3, x - 6, 6, Accent);
    for (auto & p : engine.sections())
      s.rect(knobX(engine.file().seconds(p.tick)), y - 6, 1, 12, Soft);
  } else
    s.rect(6, y - 3, x - 6, 6, Accent);
  s.circle(x, y, 8, Text, Background);
}


void Timeline::touchDown(int x, int y)
{
  touchMove(x, y);
}


void Timeline::touchMove(int x, int y)
{
  m_drag = fmaxf(0, fminf(1, (x - 8.0f) / (W - 16))) * engine.duration();
  refresh();
}


void Timeline::touchUp(int x, int y)
{
  engine.seek(m_drag);
  m_drag = -1;
  refresh();
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// SongView


void SongView::songChanged()
{
  m_order = m_row = m_playX = -1;
  if (engine.isMIDI()) {
    auto & file = engine.file();
    m_minKey = 127;
    m_maxKey = 0;
    m_drums  = false;
    for (int i = 0; i < 16; ++i) {
      auto & c = file.channel(i);
      if (!c.notes)
        continue;
      if (c.drums)
        m_drums = true;
      else {
        m_minKey = imin(m_minKey, c.minKey);
        m_maxKey = imax(m_maxKey, c.maxKey);
      }
    }
    if (m_minKey > m_maxKey) {
      m_minKey = 48;
      m_maxKey = 72;
    }
    // at least two octaves
    while (m_maxKey - m_minKey < 24) {
      ++m_maxKey;
      --m_minKey;
    }
    m_bars     = W >= 500 ? 4 : 2;
    m_firstBar = -1;
    setWindow();
  }
  refresh();
}


// the window doesn't scroll: it moves of m_bars bars when the song reaches its end
void SongView::setWindow()
{
  int bar, beat;
  auto & file = engine.file();
  file.barAt(engine.tick(), &bar, &beat);
  int first = bar / m_bars * m_bars;
  if (first != m_firstBar) {
    m_firstBar = first;
    m_start    = file.barTick(first);
    m_end      = file.barTick(first + m_bars);
    refresh();
  }
}


int SongView::tickX(uint32_t tick) const
{
  return tick <= m_start ? 0 : (int) ((int64_t) (tick - m_start) * W / imax(1, m_end - m_start));
}


void SongView::tick()
{
  if (engine.isMIDI()) {
    setWindow();
    int x = tickX(engine.tick());
    if (x != m_playX) {
      int a = m_playX < 0 ? x : imin(x, m_playX), b = imax(x, m_playX);
      m_playX = x;
      if (b - a < W / 4)
        refresh(a - 1, 0, b - a + 3, H);
      else
        refresh();
    }
  } else if (engine.isMOD()) {
    int order = engine.mod().order(), row = engine.mod().row();
    int n     = rowsShown();
    if (order != m_order || row / n != m_row / n)
      refresh();
    else if (row != m_row) {
      int h = rowHeight(), a = m_row % n, b = row % n;
      if (abs(a - b) == 1)
        refresh(0, TITLE + imin(a, b) * h, W, 2 * h);
      else {
        refresh(0, TITLE + a * h, W, h);
        refresh(0, TITLE + b * h, W, h);
      }
    }
    m_order = order;
    m_row   = row;
  }
}


void SongView::paint(Surface & s)
{
  if (engine.isMIDI())
    paintRoll(s);
  else if (engine.isMOD())
    paintPattern(s);
  else
    s.fill(Card);
}


void SongView::paintRoll(Surface & s)
{
  auto & file = engine.file();
  int drumsH  = m_drums ? H / 6 : 0;
  int rollH   = H - drumsH - 18;
  s.fill(Background);
  s.rect(0, 0, W, H, Card);

  // octaves
  auto keyY = [&](int key) { return 18 + (int) ((int64_t) (m_maxKey - key) * rollH / (m_maxKey - m_minKey + 1)); };
  for (int k = (m_minKey + 11) / 12 * 12; k <= m_maxKey; k += 12)
    s.rect(0, keyY(k - 1), W, 1, Raised);
  if (drumsH)
    s.rect(0, H - drumsH - 1, W, 1, Line);

  // repeated part
  if (engine.loopEnd() && engine.loopStart() < m_end && engine.loopEnd() > m_start) {
    int a = tickX(engine.loopStart()), b = imin(W, tickX(engine.loopEnd()));
    s.rect(a, 0, b - a, 18, AccentDark);
  }

  // bars and beats
  for (int b = 0; b < m_bars; ++b) {
    uint32_t t1 = file.barTick(m_firstBar + b), t2 = file.barTick(m_firstBar + b + 1);
    uint32_t step = imax(1, file.beatTicks(t1));
    for (uint32_t t = t1; t < t2; t += step)
      s.rect(tickX(t), t == t1 ? 0 : 18, 1, H, t == t1 ? Dim : Raised);
    char n[16];
    snprintf(n, sizeof(n), "%d", m_firstBar + b + 1);
    if (m_firstBar + b < file.barsCount()) {
      int  x  = tickX(t1) + 5;
      bool in = engine.loopEnd() && t1 >= engine.loopStart() && t1 < engine.loopEnd();
      s.text(x, 14, n, fontAt(UI15), Soft, in ? AccentDark : Card);
    }
  }

  // notes: the ones that start before the window too
  static uint32_t * started = nullptr;       // tick + 1 for each channel and key
  if (!started)
    started = (uint32_t *) heap_caps_malloc_prefer(16 * 128 * sizeof(uint32_t), 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_8BIT);
  if (!started)
    return;
  memset(started, 0, 16 * 128 * sizeof(uint32_t));
  auto & tracks = engine.tracks();
  uint8_t track[16] = { };
  for (int i = 0; i < (int) tracks.size(); ++i)
    track[tracks[i].index] = i;
  int noteH = imax(3, rollH / (m_maxKey - m_minKey + 1));

  auto note = [&](int ch, int key, uint32_t t1, uint32_t t2) {
    if (t2 <= m_start || t1 >= m_end)
      return;
    int  x1  = tickX(t1), x2 = imin(W, tickX(t2));
    auto & strip = engine.strip(track[ch]);
    bool off = strip.mute || strip.gain == 0;
    s.rect(x1, keyY(key), imax(3, x2 - x1 - 1), noteH, off ? Line : trackInk(track[ch]));
  };

  uint32_t from = file.barTick(imax(0, m_firstBar - 4));
  int      n    = file.eventsCount();
  for (int i = file.find(from); i < n; ++i) {
    auto & e  = file.event(i);
    int    ch = e.status & 15, type = e.status >> 4;
    if (e.tick >= m_end)
      break;
    if (type != 8 && type != 9)
      continue;
    bool on = type == 9 && e.data2;
    if (file.channel(ch).drums) {
      if (on && e.tick >= m_start) {
        // drums from the low ones to the cymbals
        int k = iclamp(e.data1, 35, 82);
        int y = H - 5 - (k - 35) * (drumsH - 8) / 47;
        s.rect(tickX(e.tick), y, 4, 4, engine.strip(track[ch]).mute ? Line : trackInk(track[ch]));
      }
      continue;
    }
    auto & t = started[ch * 128 + e.data1];
    if (t)
      note(ch, e.data1, t - 1, e.tick);
    t = on ? e.tick + 1 : 0;
  }
  for (int ch = 0; ch < 16; ++ch)
    for (int k = 0; k < 128; ++k)
      if (auto t = started[ch * 128 + k])
        note(ch, k, t - 1, m_end);

  s.rect(tickX(engine.tick()), 0, 2, H, Text);
}


int SongView::rowsShown() const
{
  int n = (H - TITLE) / 17;
  return n >= 16 ? 16 : 8;
}


int SongView::channelsShown() const
{
  return imin(engine.mod().tracks(), W / 74);
}


static void noteName(int note, char * dest)
{
  static char const Names[] = "C-C#D-D#E-F-F#G-G#A-A#B-";
  dest[0] = Names[(note % 12) * 2];
  dest[1] = Names[(note % 12) * 2 + 1];
  dest[2] = '0' + note / 12;
  dest[3] = 0;
}


void SongView::paintPattern(Surface & s)
{
  auto & mod = engine.mod();
  int  n = rowsShown(), h = rowHeight(), channels = channelsShown();
  int  first = mod.row() / n * n, now = mod.row();
  int  x0 = 34, cw = (W - x0) / channels;
  auto & f = fontAt(UI15);
  s.fill(Background);
  s.rect(0, 0, W, H, Card);
  for (int c = 0; c < channels; ++c) {
    bool off = engine.strip(c).mute;
    char t[24];
    snprintf(t, sizeof(t), off ? "%d off" : "%d", c + 1);
    s.rect(x0 + c * cw + 2, 0, cw - 4, TITLE - 4, off ? Raised : trackInk(c));
    s.textInRect(x0 + c * cw + 2, 0, cw - 4, TITLE - 4, t, UI15, off ? Soft : Background, off ? Raised : trackInk(c));
  }
  int  pattern = mod.pattern(mod.order());
  // columns of a cell
  bool all = cw >= 96;
  int  nx  = all ? (cw - 84) / 2 : (cw - 48) / 2;
  for (int i = 0; i < n; ++i) {
    int row = first + i, y = TITLE + i * h;
    if (!s.touches(0, y, W, h))
      continue;
    bool cur  = row == now;
    Ink  back = cur ? AccentDark : (row % 4 == 0 ? Raised : Card);
    s.rect(0, y, W, h - 1, back);
    char t[16];
    snprintf(t, sizeof(t), "%02d", row);
    int  base = middle(y, h, f);
    s.text(17, base, t, f, cur ? Accent : Dim, back, Align::Center);
    for (int c = 0; c < channels; ++c) {
      auto cell = mod.cell(pattern, row, c);
      int  x    = x0 + c * cw + nx;
      bool off  = engine.strip(c).mute;
      if (cell.note != 0xFF) {
        noteName(cell.note, t);
        s.text(x, base, t, f, off ? Dim : Text, back);
      } else
        s.text(x + 6, base, "·", f, Line, back);
      if (cell.sample) {
        snprintf(t, sizeof(t), "%02d", cell.sample);
        s.text(x + 30, base, t, f, off ? Dim : trackInk(c), back);
      }
      if (all && (cell.effect || cell.parameter)) {
        snprintf(t, sizeof(t), "%X%02X", cell.effect, cell.parameter);
        s.text(x + 55, base, t, f, off ? Dim : Soft, back);
      }
    }
  }
}


// a touch moves the song: to that bar, or to that row. The titles of the channels: mute
void SongView::touchUp(int x, int y)
{
  if (!inside(x, y))
    return;
  if (engine.isMIDI()) {
    int  bar, beat;
    auto & file = engine.file();
    file.barAt(m_start + (uint32_t) ((int64_t) (m_end - m_start) * x / W), &bar, &beat);
    engine.seekTick(file.barTick(bar));
  } else if (engine.isMOD() && y < TITLE && x >= 34) {
    int c = (x - 34) * channelsShown() / (W - 34);
    engine.toggleMute(c);
    refresh();
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// StripView


StripView::StripView(fabgl::uiWindow * parent, int x, int y, int w, int h, bool big)
  : Widget(parent, x, y, w, h),
    m_big(big)
{
  m_nameH   = big ? 56 : 44;
  m_buttonY = m_nameH + 2;
  m_buttonH = big ? 40 : 30;
  m_faderY  = m_buttonY + m_buttonH + 6;
  // the button of the effects. Small screens: the volume in dB is in its place while the fader moves
  m_effectsH = big ? 34 : 28;
  m_effectsY = h - m_effectsH - 3;
  m_faderH   = m_effectsY - m_faderY - (big ? 22 : 5);
}


void StripView::setTrack(int track)
{
  m_track = track;
  m_level = 0;
  m_shown = 0;
  m_text  = track >= 0 ? engine.instrumentName(track) : "";
  refresh();
}


void StripView::tick()
{
  if (m_track == Empty)
    return;
  // peak level with a slow fall, 60 dB in the height of the fader
  float level = m_track == Master ? engine.takeMasterLevel() : engine.strip(m_track).takeLevel();
  m_level = fmaxf(level, m_level * 0.86f);
  int px  = m_level > 0.001f ? (int) ((60 + 20 * log10f(m_level)) * m_faderH / 60) : 0;
  px      = iclamp(px, 0, m_faderH);
  if (px != m_shown) {
    int a = imin(px, m_shown), b = imax(px, m_shown);
    m_shown = px;
    refresh(W - 16, m_faderY + m_faderH - b, 9, b - a);
  }
  // the instrument can change during the song
  if (m_track >= 0) {
    auto text = engine.instrumentName(m_track);
    if (text != m_text) {
      m_text = text;
      refresh(0, 0, W, m_nameH);
    }
  }
}


void StripView::paint(Surface & s)
{
  s.fill(Background);
  if (m_track == Empty) {
    s.roundRect(0, 0, W, H, 8, Card, Background);
    s.rect(1, 6, W - 2, H - 12, Card);
    return;
  }
  bool master = m_track == Master;
  auto strip  = master ? nullptr : &engine.strip(m_track);
  Ink  color  = master ? Text : trackInk(m_track);
  bool off    = strip && strip->mute;
  s.roundRect(0, 0, W, H, 8, Card, Background);
  s.rect(8, 0, W - 16, 3, off ? Line : color);

  // name: number and instrument, on two lines
  if (s.touches(0, 0, W, m_nameH)) {
    if (master)
      s.textInRect(2, 6, W - 4, m_nameH - 8, "MASTER", UI18, Text, Card);
    else {
      auto & t   = engine.tracks()[m_track];
      auto & f   = fontAt(UI15);
      char   n[16];
      snprintf(n, sizeof(n), "%d", t.index + 1);
      std::string a = m_text, b;
      if (Surface::textWidth(a.c_str(), f) > W - 6) {
        // at the last space that fits
        size_t cut = std::string::npos;
        for (size_t i = 0; i < a.size(); ++i)
          if (a[i] == ' ' && Surface::textWidth(a.substr(0, i).c_str(), f) <= W - 6)
            cut = i;
        if (cut != std::string::npos) {
          b = a.substr(cut + 1);
          a.resize(cut);
        }
      }
      int y = m_big ? 20 : 15;
      s.text(W / 2, y, n, f, color, Card, Align::Center);
      s.text(W / 2, y + (m_big ? 16 : 13), fitText(a, W - 4, f).c_str(), f, off ? Dim : Text, Card, Align::Center);
      s.text(W / 2, y + (m_big ? 32 : 26), fitText(b, W - 4, f).c_str(), f, off ? Dim : Text, Card, Align::Center);
    }
  }

  // mute and solo
  if (strip) {
    int bw = (W - 9) / 2;
    s.roundRect(3, m_buttonY, bw, m_buttonH, 6, strip->mute ? Red : Raised, Card);
    s.textInRect(3, m_buttonY, bw, m_buttonH, "M", UI18, strip->mute ? Background : Text, strip->mute ? Red : Raised);
    s.roundRect(W - 3 - bw, m_buttonY, bw, m_buttonH, 6, strip->solo ? Yellow : Raised, Card);
    s.textInRect(W - 3 - bw, m_buttonY, bw, m_buttonH, "S", UI18, strip->solo ? Background : Text, strip->solo ? Yellow : Raised);
  }

  // fader
  int cx = (W - 16) / 2, v = value(), y = faderY(v);
  s.rect(cx - 2, m_faderY, 4, m_faderH, Background);
  s.rect(cx - 2, y, 4, m_faderY + m_faderH - y, off ? Line : color);
  int zero = faderY(75);
  s.rect(4, zero, 6, 1, Soft);
  int kw = imin(W - 26, 44);
  s.roundRect(cx - kw / 2, y - KNOB / 2, kw, KNOB, 5, m_fader ? Text : Soft, Card);
  s.rect(cx - kw / 2 + 4, y - 1, kw - 8, 2, Background);

  // level
  int bottom = m_faderY + m_faderH;
  s.rect(W - 16, m_faderY, 9, m_faderH, Background);
  int yellow = m_faderH * 50 / 60, red = m_faderH * 57 / 60;
  s.rect(W - 16, bottom - imin(m_shown, yellow), 9, imin(m_shown, yellow), Green);
  if (m_shown > yellow)
    s.rect(W - 16, bottom - imin(m_shown, red), 9, imin(m_shown, red) - yellow, Yellow);
  if (m_shown > red)
    s.rect(W - 16, bottom - m_shown, 9, m_shown - red, Red);

  // value
  char t[16];
  if (v <= 0)
    strcpy(t, "off");
  else
    snprintf(t, sizeof(t), "%+.1f", Engine::faderDecibel(v));
  if (m_big || master || m_fader)
    s.text(W / 2, m_big ? m_effectsY - 6 : H - 9, v == 75 ? "0 dB" : t, fontAt(UI15), m_fader ? Accent : Soft, Card, Align::Center);
  if (strip && (m_big || !m_fader)) {
    bool own  = engine.ownEffects(m_track);
    Ink  face = m_fx ? Line : (own ? Accent : Raised);
    s.roundRect(3, m_effectsY, W - 6, m_effectsH, 6, face, Card);
    s.textInRect(3, m_effectsY, W - 6, m_effectsH, "FX", UI18, own && !m_fx ? Background : Text, face);
  }
}


void StripView::setValue(int value)
{
  value = iclamp(value, 0, 100);
  if (value == this->value())
    return;
  if (m_track == Master) {
    engine.setMasterFader(value);
    if (onMaster)
      onMaster();
  } else
    engine.setFader(m_track, value);
  refresh(0, m_faderY - 2, W - 17, H - m_faderY + 2);
}


void StripView::touchDown(int x, int y)
{
  m_name = m_fader = m_fx = false;
  if (m_track == Empty)
    return;
  if (y >= m_effectsY - 1 && m_track != Master) {
    m_fx = true;
    refresh(0, m_effectsY, W, m_effectsH);
    return;
  }
  if (y >= m_faderY - 3 || m_track == Master) {
    // the fader moves with the finger, without jumping where it has been touched
    m_fader      = true;
    m_startY     = y;
    m_startValue = value();
    refresh();
  } else if (y >= m_buttonY - 2) {
    if (x < W / 2)
      engine.toggleMute(m_track);
    else
      engine.toggleSolo(m_track);
    refresh();
    if (onChange)
      onChange();
  } else
    m_name = true;
}


void StripView::touchMove(int x, int y)
{
  if (m_fader)
    setValue(m_startValue + (m_startY - y) * 100 / (m_faderH - KNOB));
}


void StripView::touchUp(int x, int y)
{
  if (m_fader) {
    m_fader = false;
    refresh();
  } else if (m_fx) {
    m_fx = false;
    refresh(0, m_effectsY, W, m_effectsH);
    if (inside(x, y) && y >= m_effectsY - 12 && onEffects)
      onEffects(m_track);
  } else if (m_name && inside(x, y) && onInstrument)
    onInstrument(m_track);
  m_name = false;
}


void StripView::doubleTap(int x, int y)
{
  if (m_track != Empty && y >= m_faderY && m_fader) {
    setValue(75);
    m_startY     = y;
    m_startValue = 75;
  }
}


void StripView::wheel(int delta)
{
  if (m_track != Empty)
    setValue(value() + delta * 2);
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// BeatView


void BeatView::read(int * bar, int * beat, int * beats) const
{
  *bar   = 0;
  *beat  = 0;
  *beats = 4;
  if (engine.isMIDI()) {
    engine.file().barAt(engine.tick(), bar, beat, beats);
    if (engine.state() == SongState::CountIn) {
      *beat = imax(0, engine.countInBeat() - 1) % *beats;
      *bar  = -1;
    }
  } else if (engine.isMOD()) {
    *bar  = engine.mod().order();
    *beat = engine.mod().row() / 4 % 4;
  }
}


void BeatView::tick()
{
  int bar, beat, beats;
  read(&bar, &beat, &beats);
  if (bar != m_bar || beat != m_beat) {
    m_bar  = bar;
    m_beat = beat;
    refresh();
  }
}


void BeatView::paint(Surface & s)
{
  int bar, beat, beats;
  read(&bar, &beat, &beats);
  s.fill(Background);
  s.roundRect(0, 0, W, H, 10, Card, Background);
  int  lampH = H / 7;
  char t[16];
  snprintf(t, sizeof(t), "%d", bar + 1);
  if (bar < 0) {
    snprintf(t, sizeof(t), "%d", beat - beats);
    s.textInRect(0, 0, W, H - lampH - 6, t, H >= 100 ? Digits96 : Digits64, Yellow, Card);
  } else
    s.textInRect(0, 0, W, H - lampH - 6, t, H >= 100 ? Digits96 : Digits64, engine.isPlaying() ? Text : Soft, Card);
  int n = imin(beats, 12), g = 4, w = (W - 20 + g) / n - g;
  for (int i = 0; i < n; ++i) {
    bool on = i == beat && engine.isPlaying();
    s.roundRect(10 + i * (w + g), H - lampH - 6, w, lampH, 4, on ? (i == 0 ? Accent : Green) : Raised, Card);
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// WordsView


void WordsView::find(int * line, int * syllable) const
{
  *line = *syllable = -1;
  auto & l = engine.lyrics();
  uint32_t t = engine.tick();
  for (int i = 0; i < (int) l.size() && l[i].tick <= t; ++i)
    *line = i;
  if (*line >= 0)
    for (auto & x : l[*line].syllables)
      if (x.tick <= t)
        ++*syllable;
  // the line has been sung: after two bars shows the next one (line = count after the last one)
  if (*line >= 0 && t > l[*line].syllables.back().tick + engine.file().division() * 8) {
    ++*line;
    *syllable = -1;
  }
}


void WordsView::tick()
{
  int line, syllable;
  find(&line, &syllable);
  if (line != m_line || syllable != m_syllable) {
    m_line     = line;
    m_syllable = syllable;
    refresh();
  }
}


void WordsView::paint(Surface & s)
{
  s.fill(Background);
  s.roundRect(0, 0, W, H, 10, Card, Background);
  auto & l = engine.lyrics();
  bool big = H >= 100;
  int line, syllable;
  find(&line, &syllable);
  if (line >= (int) l.size() || l.empty()) {
    int h = H / 3;
    s.textInRect(8, h / 3, W - 16, h, m_next.empty() ? "Last song" : "Next", UI18, Soft, Card);
    s.textInRect(8, h + h / 6, W - 16, h, fitText(m_next, W - 16, fontAt(big ? UI28 : UI22)).c_str(), big ? UI28 : UI22, Text, Card);
    return;
  }
  int lineH = (H - 8) / 3;
  auto whole = [&](int k) {
    std::string all;
    for (auto & x : l[k].syllables)
      all += x.text;
    return all;
  };
  // the same font for the lines shown together
  int font = big ? UI28 : UI22;
  for (int i = 0; i < 3; ++i)
    if (imax(0, line) + i < (int) l.size())
      while (font > 0 && Surface::textWidth(whole(imax(0, line) + i).c_str(), fontAt(font)) > W - 16)
        --font;
  for (int i = 0; i < 3; ++i) {
    int k = imax(0, line) + i;
    if (k >= (int) l.size())
      break;
    auto all = whole(k);
    auto & f = fontAt(font);
    int x = (W - Surface::textWidth(all.c_str(), f)) / 2, y = middle(4 + i * lineH, lineH, f), n = 0;
    // the part already sung has another color
    for (auto & part : l[k].syllables) {
      Ink ink = k == line ? (n <= syllable ? Accent : Text) : Dim;
      x += s.text(x, y, part.text.c_str(), f, ink, Card);
      ++n;
    }
  }
}


////////////////////////////////////////////////////////////////////////////////////////////////////
// PadsView


void PadsView::songChanged()
{
  m_page    = 0;
  m_current = m_pending = -1;
  refresh();
}


void PadsView::tick()
{
  int current = engine.currentSection(), pending = engine.pendingSection();
  if (current != m_current || pending != m_pending) {
    // the page follows the song
    if (current != m_current && current >= 0 && paged())
      m_page = current / (pads() - 1);
    m_current = current;
    m_pending = pending;
    refresh();
  }
}


void PadsView::paint(Surface & s)
{
  s.fill(Background);
  auto & l = engine.sections();
  int g = W >= 500 ? 8 : 4, w = (W + g) / COLUMNS - g, h = (H + g) / m_rows - g;
  int n = paged() ? pads() - 1 : pads();
  for (int i = 0; i < pads(); ++i) {
    int x = i % COLUMNS * (w + g), y = i / COLUMNS * (h + g), k = m_page * n + i;
    if (paged() && i == n) {
      s.roundRect(x, y, w, h, 8, Raised, Background);
      s.textInRect(x, y, w, h, "More...", UI18, Soft, Raised);
      break;
    }
    if (k >= (int) l.size()) {
      s.roundRect(x, y, w, h, 8, Card, Background);
      continue;
    }
    bool now = k == m_current, next = k == m_pending;
    Ink back = next ? Yellow : (now ? Accent : Raised);
    s.roundRect(x, y, w, h, 8, back, Background);
    s.textInRect(x + 4, y, w - 8, h, fitText(l[k].name, w - 10, fontAt(UI15)).size() == l[k].name.size() ? l[k].name.c_str() :
                 fitText(l[k].name, w - 10, fontAt(UI15)).c_str(), H >= 150 ? UI22 : UI18, now || next ? Background : Text, back);
  }
}


void PadsView::touchDown(int x, int y)
{
  int i = iclamp(y * m_rows / H, 0, m_rows - 1) * COLUMNS + iclamp(x * COLUMNS / W, 0, COLUMNS - 1);
  int n = paged() ? pads() - 1 : pads();
  if (paged() && i == n) {
    int pages = ((int) engine.sections().size() + n - 1) / n;
    m_page = (m_page + 1) % pages;
    refresh();
  } else
    engine.jumpToSection(m_page * n + i);
}
