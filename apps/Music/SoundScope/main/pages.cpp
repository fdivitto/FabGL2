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

#include "pages.h"


using ft::Align;
using ft::Place;
using ft::TextStyle;


// dark blue and orange
static ft::Theme const Theme = { "SoundScope",
  { { 0x0a0d14, 0x181d29, 0x2a3143, 0xf6f8fc, 0xacb6c8, 0xff981e, 0xffc04d, 0x0a0d14, 0x2a3143, 0xf6f8fc, 0x3edc88, 0xffb84d, 0xff5054 } },
  { { 0x000000, 0x000055, 0x555555, 0xffffff, 0xaaaaaa, 0xffaa00, 0xffaa55, 0x000000, 0x555555, 0xffffff, 0x55ff55, 0xffaa00, 0xff5555 } },
  12, 0, 0, { 0, 0, 0, false, 0 } };


void Pages::setTheme(ft::App & app)
{
  app.setTheme(Theme);
  app.setExtraColors(vgaInks());
}


void Pages::showSplash(ft::App & app)
{
  auto & page = app.page();
  page.setJustify(ft::Justify::Center);
  page.add<ft::Label>("FabGL SoundScope", TextStyle::Title, Align::Center);
  page.add<ft::Label>("FabGL2", TextStyle::Body, Align::Center);
  page.add<ft::Label>("\u00a9 2026 Fabrizio Di Vittorio", TextStyle::Small, Align::Center);
}


void Pages::build(ft::App & app, Tab tab)
{
  m_app = &app;
  auto & page = app.page();
  page.clear();
  page.setPadding(0);
  page.setGap(0);

  auto & top = page.add<ft::Row>();
  top.setPadding(4);
  m_status = &top.add<StatusBar>();
  m_status->setGrow(1);
  m_status->setPlace(Place::Fill, Place::Center);
  m_hold = &top.add<ft::Button>(tr(T::Hold), ft::ButtonStyle::Tonal, ft::Icon::Pause);
  m_hold->setSize(0, 32);
  m_hold->setCheckable(true);
  m_hold->onChange([this] (bool on) { m_sound.hold(on); updateHold(); });
  updateHold();

  m_view = &page.add<ft::NavView>();
  m_view->setGrow(1);
  buildSpectrum(m_view->addPage(tr(T::TabSpectrum), ft::Icon::Spectrum));
  buildTuner(m_view->addPage(tr(T::TabTuner), ft::Icon::TuningFork));
  buildWave(m_view->addPage(tr(T::TabWave), ft::Icon::Wave));
  buildSettings(m_view->addPage(tr(T::TabOptions), ft::Icon::Sliders));
  // the first time the page doesn't slide
  m_view->pager().setIndex(tab, false);
  m_view->bar().setIndex(tab, false);
  m_view->setIndex(tab);
  m_view->onChange([this] (int) { start(); });
  start();
}


// ways of showing the sound, below the view
ft::Segmented & Pages::addModes(ft::Row & row, T first, int count, int * value, SoundView & view)
{
  auto & modes = row.add<ft::Segmented>();
  for (int i = 0; i < count; ++i)
    modes.addItem(tr(first, i));
  modes.setGrow(1);
  modes.setIndex(*value, false);
  modes.onChange([this, value, &view] (int i) {
    *value = i;
    changed();
    updateSteppers();
    view.start();
  });
  return modes;
}


void Pages::buildSpectrum(ft::Page & page)
{
  page.setPadding(6);
  page.setGap(6);
  m_spectrum = &page.add<SpectrumView>(m_sound);
  m_spectrum->setGrow(1);
  addModes(page.add<ft::Row>(), T::Bars, SpectrumModes, &options.spectrum, *m_spectrum);
}


void Pages::buildTuner(ft::Page & page)
{
  page.setPadding(6);
  page.setGap(6);
  m_tuner = &page.add<TunerView>(m_sound);
  m_tuner->setGrow(1);
  auto & row = page.add<ft::Row>();
  addModes(row, T::Synth, TunerModes, &options.tuner, *m_tuner);
  m_reference = &row.add<ft::Stepper>(415, 466, options.reference);
  m_reference->setFormat(options.italian ? "LA4 = %d" : "A4 = %d");
  m_reference->onChange([this] (int value) {
    options.reference = value;
    changed();
    m_tuner->refresh();
  });
}


void Pages::buildWave(ft::Page & page)
{
  page.setPadding(6);
  page.setGap(6);
  m_wave = &page.add<WaveView>(m_sound);
  m_wave->setGrow(1);
  auto & row = page.add<ft::Row>();
  addModes(row, T::Scope, WaveModes, &options.wave, *m_wave);

  // the meaning of the two values depends on the mode
  m_time = &row.add<ft::Stepper>();
  m_time->setSize(116, 0);
  m_time->onText([] (int i) {
    static char const * const Fractions[4] = { "1/8", "1/4", "3/8", "1/2" };
    char txt[16];
    if (options.wave == ViewScope)
      snprintf(txt, sizeof(txt), "%g ms", TimeDivs[i]);
    else if (options.wave == ViewEnvelope)
      snprintf(txt, sizeof(txt), "%d s", EnvelopeSeconds[i]);
    else
      return std::string(Fractions[i]);
    return std::string(txt);
  });
  m_time->onChange([this] (int i) {
    (options.wave == ViewScope ? options.timeDiv : options.wave == ViewEnvelope ? options.seconds : options.delay) = i;
    changed();
    m_wave->arrange();
  });
  m_gain = &row.add<ft::Stepper>();
  m_gain->setSize(116, 0);
  m_gain->onText([] (int i) {
    if (options.wave == ViewEnvelope)
      return std::string(i ? "Lin" : "dB");
    return i ? "x" + std::to_string(Gains[i]) : std::string(tr(T::Auto));
  });
  m_gain->onChange([this] (int i) {
    (options.wave == ViewEnvelope ? options.linear : options.waveGain) = i;
    changed();
    m_wave->arrange();
  });
  updateSteppers();
}


void Pages::updateSteppers()
{
  if (!m_gain)
    return;
  bool envelope = options.wave == ViewEnvelope, scope = options.wave == ViewScope;
  m_time->setRange(0, scope ? 7 : 3);
  m_time->setValue(scope ? options.timeDiv : envelope ? options.seconds : options.delay, false);
  m_gain->setRange(0, envelope ? 1 : 8);
  m_gain->setValue(envelope ? options.linear : options.waveGain, false);
  // the same number has another text
  m_time->invalidate();
  m_gain->invalidate();
}


void Pages::buildSettings(ft::Page & page)
{
  page.setPadding(8);
  page.setGap(6);

  auto row = [&] (T text) -> ft::Row & {
    auto & r = page.add<ft::Row>();
    r.add<ft::Label>(tr(text)).setSize(130, 0);
    return r;
  };
  auto choice = [&] (T text, std::initializer_list<char const *> items, int * value, std::function<void()> then = nullptr) {
    auto & c = row(text).add<ft::Segmented>(items);
    c.setGrow(1);
    c.setIndex(*value, false);
    c.onChange([this, value, then] (int i) {
      *value = i;
      changed();
      if (then)
        then();
    });
  };

  // every text changes: the pages are made again, after this callback
  choice(T::Language, { LanguageNames[0], LanguageNames[1], LanguageNames[2], LanguageNames[3] }, &options.language,
         [this] { m_app->after(1, [this] { build(*m_app, Settings); }); });
  choice(T::Notes, { "C D E F G", "DO RE MI FA" }, &options.italian,
         [this] { m_reference->setFormat(options.italian ? "LA4 = %d" : "A4 = %d"); });

  auto & gain = row(T::Microphone).add<ft::Slider>(0, 4, options.gain);
  gain.setGrow(1);
  gain.onChange([this] (int value) { options.gain = value; changed(); });

  choice(T::Response, { "0.05 s", "0.3 s", "1 s" }, &options.response);
  choice(T::Resolution, { "12 Hz", "6 Hz", "3 Hz" }, &options.resolution);
  choice(T::Octave, { "1", "3", "6", "12" }, &options.octave);
  choice(T::Weighting, { "Z", "A", "C" }, &options.weighting);

  auto & hold = row(T::PeakHold).add<ft::Switch>(options.peakHold);
  hold.setPlace(Place::Start, Place::Center);
  hold.onChange([this] (bool on) { options.peakHold = on; changed(); });

  choice(T::Range, { "60 dB", "80 dB", "100 dB" }, &options.range);
  choice(T::Scale, { tr(T::Auto), "0 dB" }, &options.fixedTop);

  page.add<ft::Label>("SoundScope \u00b7 \u00a9 2026 Fabrizio Di Vittorio \u00b7 FabGL2 \u00b7 www.fabglib.org", TextStyle::Small, Align::Center);
}


void Pages::changed()
{
  if (onOptions)
    onOptions();
}


void Pages::start()
{
  switch (m_view->index()) {
    case Spectrum: m_spectrum->start();                break;
    case Tuner:    m_tuner->start();                   break;
    case Wave:     m_wave->start();                    break;
    default:       m_sound.setAnalysis(Analysis::Idle); break;
  }
}


void Pages::updateHold()
{
  bool held = m_sound.held();
  m_hold->setChecked(held);
  m_hold->setIcon(held ? ft::Icon::Play : ft::Icon::Pause);
}


void Pages::update()
{
  if (++m_ticks & 1)
    m_status->update(m_sound.ready(), m_sound.level());
  switch (m_view->index()) {
    case Spectrum: m_spectrum->update(); break;
    case Tuner:    m_tuner->update();    break;
    case Wave:     m_wave->update();     break;
  }
}
