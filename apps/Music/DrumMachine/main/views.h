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


// Controls made for this application: faders of the instruments, name of the pattern, line with the state

#pragma once


#include <functional>
#include <string>

#include "touch/fabtouch.h"

#include "studio.h"

namespace ft = fabgl::touch;


// Levels of all the instruments: each finger moves its fader
class Mixer : public ft::Widget {

public:

  std::function<void(int instrument, int level)> onLevel;
  std::function<void(int instrument)>            onName;       // touched: below the fader

  void setLevel(int instrument, int value);
  int  level(int instrument) const        { return m_strips[instrument].level; }
  void setMuted(int instrument, bool value);
  void setLit(int instrument, bool value);
  void setSelection(int instrument);

protected:

  ft::Size measure(int width) override    { return { width, dp(70) }; }
  void draw(ft::Painter & painter) override;
  int  touchDistance(int x, int y) const override  { return rectDistance(x, y) ? -1 : 0; }
  ft::Drag dragKind() const override      { return ft::Drag::Any; }
  bool dragging() const override          { return true; }
  bool manyFingers() const override       { return true; }
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;
  bool wheelTurned(int steps) override;

private:

  struct Strip {
    int  level = 0;
    bool muted = false;
    bool lit   = false;
  };

  struct Finger {
    int strip = -1;
    int y     = 0;            // where it started
    int level = 0;
  };

  ft::Area stripArea(int i) const;
  int  stripAt(int x) const;
  int  top() const                        { return dp(16); }       // room of the value
  int  bottom() const                     { return m_area.h - dp(30); }
  int  capHeight() const                  { return dp(16); }
  int  travel() const                     { return bottom() - top() - capHeight(); }
  bool held(int i) const                  { return m_fingers[0].strip == i || m_fingers[1].strip == i; }
  void change(int i, int level);

  int      m_selection = -1;
  Strip    m_strips[Instruments];
  Finger   m_fingers[2];
  int      m_lastTap  = -1;   // for two taps: initial level
  uint32_t m_lastTime = 0;    // when the finger was lifted
};


// number and name of the pattern: a touch opens the list
class PatternName : public ft::Widget {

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


// name of the application, what the drum machine is doing, a light for each step
class StatusStrip : public ft::Widget {

public:

  // called often: only what changes is drawn
  void setText(std::string const & value);
  void setStep(int value);                // -1 = stopped

protected:

  ft::Size measure(int width) override    { return { width, dp(14) }; }
  void draw(ft::Painter & painter) override;

private:

  static constexpr int Lights = 16;

  ft::Area lightArea(int index) const;
  ft::Area textArea() const;

  std::string m_text;
  int         m_step = -1;
};
