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


// Controls made for this application: level, spectrum, tuner, waveform. No dependency on the hardware.
// Everything is calculated when new results arrive: draw() is called for each strip of the screen

#pragma once


#include <string>
#include <vector>

#include "touch/fabtouch.h"

#include "heard.h"
#include "options.h"

namespace ft = fabgl::touch;


// colors besides the ones of the theme
enum class Ink { Violet, VioletDark, AccentDark, AccentMid, GreenDark, Line, Count };

ft::RGB565 ink(Ink value);

// the same ones for the palette of the VGA
std::vector<uint32_t> vgaInks();


// names of the notes. A4 = MIDI note 69
float        midiNote(float frequency);
char const * pitchName(int midi);
int          octaveOf(int midi);


// microphone and level
class StatusBar : public ft::Widget {

public:

  void update(bool ready, int level);      // level: 0..32768

protected:

  ft::Size measure(int width) override    { return { width, dp(28) }; }
  void draw(ft::Painter & painter) override;

private:

  static constexpr int   BARS   = 24;
  static constexpr float STEP   = 3;          // dB
  static constexpr float LOWEST = -72;

  ft::Area barsArea() const;

  bool  m_ready = true;
  float m_level = -120;
  int   m_bars  = 0;
};


// base of the three views
class SoundView : public ft::Widget {

public:

  SoundView(Sound & sound) : m_sound(sound) { }

  // the view is on the screen, or an option has changed: asks the listener what it needs
  virtual void start() = 0;

  // every 40 ms, when the view is on the screen
  virtual void update() = 0;

protected:

  ft::Size measure(int width) override    { return { width, dp(120) }; }

  // card, and the message when there isn't a microphone. False = nothing else to draw
  bool drawCard(ft::Painter & painter);

  Sound & m_sound;
  bool    m_ready = true;
};


class SpectrumView : public SoundView {

public:

  using SoundView::SoundView;

  void start() override;
  void update() override;

protected:

  void layout() override;
  void draw(ft::Painter & painter) override;

  // the finger shows the level of a frequency
  int      touchDistance(int x, int y) const override  { return rectDistance(x, y) ? -1 : 0; }
  ft::Drag dragKind() const override                   { return ft::Drag::Any; }
  bool     dragging() const override                   { return m_touching; }
  void     pressed(int x, int y) override              { m_touching = true; moved(x, y); }
  void     moved(int x, int y) override;
  void     released(int, int) override                 { m_touching = false; }
  void     canceled() override                         { m_touching = false; }

private:

  static constexpr int DEPTH     = 26;       // lines of the cascade
  static constexpr int COLUMN_MS = 40;       // sonogram

  struct Bar { int16_t x, w; int16_t y, hold; };

  int   cascadeColumns() const            { return m_plot.w - DEPTH * 2; }
  int   columns() const;
  float range() const                     { return Ranges[options.range]; }
  float yOf(float dB) const;
  int   bandAt(float frequency) const;
  void  clearHistory();
  void  updateTop();
  bool  remember();
  void  arrange();                        // from the results to what is drawn
  void  arrangeReadout();
  void  arrangeBars();
  void  arrangeCascade();
  void  drawReadout(ft::Painter & painter);
  void  drawFrequencies(ft::Painter & painter, int columns, bool lines);
  void  drawSpectrum(ft::Painter & painter);
  void  drawSonogram(ft::Painter & painter);
  void  drawHarmonics(ft::Painter & painter);

  Heard const *           m_heard       = nullptr;
  ft::Area                m_plot;
  int                     m_view        = -1;
  bool                    m_valid       = false;
  float                   m_top         = 0;
  uint32_t                m_lowSince    = 0;
  float                   m_pitch       = 0;
  int                     m_cursor      = -1;
  bool                    m_touching    = false;
  uint32_t                m_cursorUntil = 0;
  uint32_t                m_time        = 0;      // of the last line added to the history
  int                     m_next        = 0;
  int                     m_row         = 0;
  std::string             m_left, m_right;        // above the graph
  std::vector<Bar>        m_bars;
  std::vector<float>      m_curve, m_curveHold;   // rows
  std::vector<uint8_t>    m_history;              // sonogram: rows of a circular buffer, the highest frequency first
  std::vector<uint8_t>    m_rows;                 // cascade
  std::vector<ft::RGB565> m_heat;                 // color of each level
  std::vector<ft::RGB565> m_picture;              // cascade
};


class TunerView : public SoundView {

public:

  using SoundView::SoundView;

  void start() override;
  void update() override;

  // the reference or the names of the notes have changed
  void refresh();

protected:

  void layout() override;
  void draw(ft::Painter & painter) override;

  // the strings: elsewhere the finger can change the page
  int  touchDistance(int x, int y) const override;
  void pressed(int x, int y) override;

private:

  static constexpr int MEDIAN = 5;

  static int stringsCount()               { return options.tuner == TunerBass ? 4 : 6; }
  static int stringNote(int i);

  float      deviation() const            { return m_cents - m_target * 100; }
  ft::RGB565 colorOf(float cents) const;
  void       add(float cents);
  void       choose();
  void       show();                      // draws again what has changed
  int        needle() const;
  void       drawNote(ft::Painter & painter);
  void       drawScale(ft::Painter & painter);
  void       drawDrift(ft::Painter & painter);
  void       drawStrings(ft::Painter & painter);

  // what is on the screen
  struct State {
    int         target = -1, needle = 0;
    bool        active = false;
    ft::RGB565  color  = 0;
    std::string frequency, cents;
  };

  ft::Area           m_note, m_scale, m_strip;
  State              m_state;
  std::vector<float> m_drift;
  float              m_last[MEDIAN];
  int                m_count     = 0;
  int                m_different = 0;
  float              m_cents     = 0;
  int                m_target    = -1;       // MIDI note
  int                m_locked    = -1;       // string
  bool               m_active    = false;
  uint32_t           m_lastTime  = 0;
};


class WaveView : public SoundView {

public:

  using SoundView::SoundView;

  void start() override;
  void update() override;

  // a scale has changed
  void arrange();

protected:

  void layout() override;
  void draw(ft::Painter & painter) override;

private:

  static constexpr int SEARCH     = 4096;        // samples where the trigger is looked for: two periods of 24 Hz
  static constexpr int MAXSAMPLES = SEARCH + 20 * 10 * Sound::SAMPLERATE / 1000 + 8;
  static constexpr int SHAPE      = 128;
  static constexpr float RANGE    = 72;          // dB of the envelope

  void  setReadout(float peak, float rms);
  float scale(float peak);
  void  measure(int count, float mean, float * peak, float * rms) const;
  int   trigger(int span, float mean, float peak);
  void  arrangeScope();
  void  arrangeEnvelope();
  void  arrangePhase();
  void  segment(float x1, float y1, float x2, float y2, int level);

  ft::Size measure(int width) override    { return SoundView::measure(width); }

  ft::Area             m_plot;
  std::vector<int16_t> m_samples;
  std::vector<float>   m_a, m_b;                 // rows: curve, or the two ends of each column
  bool                 m_dense     = false;      // scope: many samples in a column
  std::vector<uint8_t> m_figure;                 // phase: brightness, 0..32
  int                  m_half      = 0;
  std::string          m_left, m_right;
  float                m_pitch     = 0;
  uint32_t             m_pitchTime = 0;
  float                m_scale     = 0.001f;
  bool                 m_hasShape  = false;
  int                  m_shapeStep = 0;
  float                m_shape[SHAPE];
};
