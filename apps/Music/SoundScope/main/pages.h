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


// Pages of the user interface. No dependency on the hardware: the sound is seen through the class Sound

#pragma once


#include <functional>

#include "views.h"


class Pages {

public:

  enum Tab { Spectrum, Tuner, Wave, Settings };

  Pages(Sound & sound) : m_sound(sound) { }

  // the user has changed an option
  std::function<void()> onOptions;

  // to be called before the first frame
  static void setTheme(ft::App & app);

  // shown while the application starts
  static void showSplash(ft::App & app);

  void build(ft::App & app, Tab tab = Spectrum);

  // shows what is heard now, every 40 ms
  void update();

  ft::NavView & view()                    { return *m_view; }

private:

  void buildSpectrum(ft::Page & page);
  void buildTuner(ft::Page & page);
  void buildWave(ft::Page & page);
  void buildSettings(ft::Page & page);

  ft::Segmented & addModes(ft::Row & row, T first, int count, int * value, SoundView & view);

  void changed();
  void start();                           // the visible page tells what it needs
  void updateSteppers();
  void updateHold();

  Sound &         m_sound;

  ft::App *       m_app      = nullptr;
  ft::NavView *   m_view     = nullptr;
  StatusBar *     m_status   = nullptr;
  ft::Button *    m_hold     = nullptr;
  SpectrumView *  m_spectrum = nullptr;
  TunerView *     m_tuner    = nullptr;
  ft::Stepper *   m_reference = nullptr;
  WaveView *      m_wave     = nullptr;
  ft::Stepper *   m_time     = nullptr;
  ft::Stepper *   m_gain     = nullptr;
  int             m_ticks    = 0;
};
