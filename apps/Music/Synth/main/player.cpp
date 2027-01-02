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


#include "player.h"


using fabgl::iclamp;


void Player::applyEnvelope(fabgl::ADSREnvelope & envelope, int attack, int decay, int sustain, int release)
{
  if (envelope.attack() != attack)
    envelope.setAttack(attack);
  if (envelope.decay() != decay)
    envelope.setDecay(decay);
  if (envelope.sustain() != sustain)
    envelope.setSustain(sustain);
  if (envelope.release() != release)
    envelope.setRelease(release);
}


void Player::setSound(Preset const & value)
{
  auto const & p   = value;
  auto const   old = m_sound;
  bool         all = !m_ready;
  m_sound = value;
  m_ready = true;

  if (all || p.wave != old.wave)
    m_synth.setWaveform((fabgl::SynthWaveform) iclamp(p.wave, 0, SAW));

  applyEnvelope(m_synth.envelope(), p.attack, p.decay, p.sustain, p.release);
  applyEnvelope(m_synth.filterEnvelope(), p.fAttack, p.fDecay, p.fSustain, p.fRelease);

  auto & filter = m_synth.filter();
  if (all || p.filterOn != old.filterOn)
    filter.setEnabled(p.filterOn);
  if (all || p.cutoff != old.cutoff)
    filter.setCutoff(fabgl::ResonantLowPassFilter::cutoffFromPosition(p.cutoff));
  if (all || p.resonance != old.resonance)
    filter.setResonance(fabgl::ResonantLowPassFilter::resonanceFromPosition(p.resonance));
  if (all || p.envAmount != old.envAmount)
    filter.setEnvelopeAmount(p.envAmount);

  auto & lfo = m_synth.lfo();
  if (all || p.lfoWave != old.lfoWave)
    lfo.setWaveform((fabgl::LFOWaveform) iclamp(p.lfoWave, 0, L_RND));
  if (all || p.lfoRate != old.lfoRate)
    lfo.setRate(fabgl::SynthLFO::rateFromPosition(p.lfoRate));
  if (all || p.lfoCutoff != old.lfoCutoff)
    lfo.setCutoffDepth(p.lfoCutoff);
  if (all || p.lfoAmp != old.lfoAmp)
    lfo.setAmpDepth(p.lfoAmp);

  using Arp = fabgl::SynthArpeggiator;
  auto & arp = m_synth.arpeggiator();
  if (all || p.arp.mode != old.arp.mode)
    arp.setMode((fabgl::ArpMode) iclamp(p.arp.mode, 0, A_PLAYED));
  if (all || p.arp.octaves != old.arp.octaves)
    arp.setOctaves(iclamp(p.arp.octaves, 1, Arp::MAX_OCTAVES));
  if (all || p.arp.tempo != old.arp.tempo)
    arp.setTempo(iclamp(p.arp.tempo, Arp::MIN_TEMPO, Arp::MAX_TEMPO));
  if (all || p.arp.division != old.arp.division)
    arp.setDivision((fabgl::ArpDivision) iclamp(p.arp.division, 0, D_32));
  if (all || p.arp.gate != old.arp.gate)
    arp.setGate(iclamp(p.arp.gate, Arp::MIN_GATE, 100));
  if (all || p.arp.latch != old.arp.latch)
    arp.setLatch(p.arp.latch);
  if (all || p.arp.on != old.arp.on)
    arp.setEnabled(p.arp.on);
}


void Player::play(int note, bool on)
{
  if (note < 0 || note > 127 || m_keys[note] == on)
    return;
  m_keys[note] = on;
  if (on)
    m_synth.noteOn(note);
  else if (!m_midi[note])
    m_synth.noteOff(note);
}


void Player::playMIDI(int note, bool on)
{
  if (note < 0 || note > 127 || m_midi[note] == on)
    return;
  m_midi[note] = on;
  if (on)
    m_synth.noteOn(note);
  else if (!m_keys[note])
    m_synth.noteOff(note);
}


void Player::allMIDIOff()
{
  for (int i = 0; i < 128; ++i)
    playMIDI(i, false);
}


int Player::voiceState(int index)
{
  auto state = m_synth.voice(index).state();
  return state == fabgl::SynthVoiceState::Idle ? 0 : state == fabgl::SynthVoiceState::Release ? 2 : 1;
}
