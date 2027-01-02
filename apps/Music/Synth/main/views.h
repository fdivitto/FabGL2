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


// Controls made for this application: waveforms, envelope, filter, state of the voices, name of the preset.
// What takes time is calculated when a value changes: draw() is called for each strip of the screen

#pragma once


#include <functional>
#include <string>
#include <vector>

#include "touch/fabtouch.h"

#include "player.h"

namespace ft = fabgl::touch;


// colors besides the ones of the theme
enum class Ink { Shade, Grid, Count };

ft::RGB565 ink(Ink value);

// the same ones for the palette of the VGA
std::vector<uint32_t> vgaInks();


// sample of a waveform: phase 0..255, value -127..127
using Shape = int (*)(int index, int phase);


// choice of a waveform: each item is its picture
class WaveChoice : public ft::Choice {

public:

  WaveChoice(Shape shape, int count);

protected:

  ft::Size measure(int width) override    { return { width, dp(34) }; }
  void draw(ft::Painter & painter) override;
  int  focusRadius() const override       { return dp(8); }

private:

  Shape m_shape;
};


// dark area with a curve: base of the graphs
class Graph : public ft::Widget {

protected:

  ft::Size measure(int width) override    { return { width, dp(24) }; }
  void layout() override                  { m_dirty = true; }
  int  overflow() const override          { return 0; }

  // the curve is made again once for each frame, also when many values change
  void changed()                          { m_dirty = true; invalidate(); }

  // m_curve: a value for each column of plot(), y from the top of the widget
  virtual void calculate() = 0;

  ft::Area plot() const                   { return ft::Area(0, 0, m_area.w, m_area.h).inset(dp(4)); }
  void drawBack(ft::Painter & painter);
  void drawCurve(ft::Painter & painter, bool active = true);

  std::vector<float> m_curve;
  bool               m_dirty = true;
};


// one and a half periods of the oscillator
class WaveGraph : public Graph {

public:

  WaveGraph(Shape shape) : m_shape(shape) { }

  void setWave(int value)                 { if (value != m_wave) { m_wave = value; changed(); } }

protected:

  void calculate() override;
  void draw(ft::Painter & painter) override;

private:

  Shape m_shape;
  int   m_wave = 0;
};


// shape of an envelope. Its points can be moved with the finger
class EnvelopeGraph : public Graph {

public:

  struct Times { int attack, decay, sustain, release; };

  static constexpr int MaxAttack  = 1000;
  static constexpr int MaxDecay   = 1000;
  static constexpr int MaxRelease = 2000;

  void setTimes(Times const & value);

  // the user has moved a point
  std::function<void(Times const &)> onChange;

protected:

  void calculate() override;
  void draw(ft::Painter & painter) override;
  int  touchDistance(int x, int y) const override  { return rectDistance(x, y); }
  ft::Drag dragKind() const override               { return ft::Drag::Any; }
  bool dragging() const override                   { return m_point > 0; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int, int) override                 { m_point = 0; invalidate(); }
  void canceled() override                         { m_point = 0; invalidate(); }

private:

  struct Point { float x, y; };

  // from the start of the note to its end
  void points(Point * p) const;
  float msToPixels() const;

  Times m_times   = { 0, 0, 0, 0 };
  int   m_point   = 0;            // moved by the finger: 1 = attack, 2 = decay and sustain, 3 = release
  float m_offsetX = 0, m_offsetY = 0;
};


// response of the filter. The finger moves the cutoff (x) and the resonance (y)
class FilterGraph : public Graph {

public:

  FilterGraph(Player & player) : m_player(player) { }

  // the sound has changed
  void update(bool on, int cutoff, int resonance);

  // the user has moved the finger: positions 0..100
  std::function<void(int cutoff, int resonance)> onChange;

protected:

  void layout() override;
  void calculate() override;
  void draw(ft::Painter & painter) override;
  int  touchDistance(int x, int y) const override  { return rectDistance(x, y); }
  ft::Drag dragKind() const override               { return ft::Drag::Any; }
  bool dragging() const override                   { return m_down; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int, int) override                 { m_down = false; invalidate(); }
  void canceled() override                         { m_down = false; invalidate(); }

private:

  static constexpr float MinFrequency = 20;
  static constexpr float MaxFrequency = 8000;
  static constexpr float MaxDB        = 24;
  static constexpr float MinDB        = -36;
  static constexpr int   Step         = 2;       // pixels between two calculated points

  float xOf(float frequency) const;              // 0..1
  float yOf(float dB) const;

  Player &           m_player;
  std::vector<float> m_frequencies;              // of the calculated points
  bool               m_on        = true;
  int                m_cutoff    = -1;
  int                m_resonance = -1;
  bool               m_down      = false;
  int                m_startX = 0, m_startY = 0, m_startCutoff = 0, m_startResonance = 0;
};


// a knob that follows the mouse wheel too
class WheelKnob : public ft::Knob {

public:

  using ft::Knob::Knob;

protected:

  bool wheelTurned(int steps) override;
};


// number and name of the preset: a touch opens the list
class PresetName : public ft::Widget {

public:

  void set(int index, char const * name, bool modified);

protected:

  ft::Size measure(int width) override    { return { width, dp(32) }; }
  void draw(ft::Painter & painter) override;
  int  focusRadius() const override       { return dp(8); }

private:

  int         m_index    = -1;
  std::string m_name;
  bool        m_modified = false;
};


// name of the application, MIDI connection, voices
class StatusStrip : public ft::Widget {

public:

  StatusStrip(int voices) : m_voices(voices) { }

  // called often: only what changes is drawn
  void setVoice(int index, int state);
  void setConnected(bool value);

protected:

  ft::Size measure(int width) override    { return { width, dp(14) }; }
  void draw(ft::Painter & painter) override;

private:

  ft::Area ledArea(int index) const;      // -1 = MIDI

  std::vector<int> m_voices;
  bool             m_connected = false;
};
