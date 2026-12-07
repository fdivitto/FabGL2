#!/usr/bin/env python3
#
# FabGL DrumMachine: generates the factory drum kits (main/kit.h)
#
# Kits (16 instruments each, 22050 Hz, 16 bit linear like fabgl::DrumSample DrumSampleFormat::PCM16, or mu-law
# with --mulaw):
#   FD-16      synthesized, classic early eighties sampling drum machine (LinnDrum / LM Drum style)
#   ACOUSTIC   recorded acoustic kit (Virtuosity Drums, CC0)
#   TR-808     synthesized, in the style of the Roland TR-808 (analog)
#   TR-909     synthesized, in the style of the Roland TR-909 (analog drums, 6 bit sampled cymbals)
#   CR-78      synthesized, in the style of the Roland CompuRhythm CR-78
#   LM-1       recorded drums processed in the style of the Linn LM-1 Drum Computer
#   LM-2       recorded drums processed in the style of the LinnDrum LM-2
#   DMX        recorded drums processed in the style of the Oberheim DMX
# The sounds only recall those machines: no sample of the original machines is used.
#
# The recorded kits need the Virtuosity Drums samples (CC0, https://github.com/sfzinstruments/virtuosity_drums):
# tools/fetch_samples.sh <directory> downloads the files used here (12 MB). Reading them needs sox (with FLAC).
#
# Usage:
#   python3 make_kit.py --samples <directory>               writes ../main/kit.h
#   python3 make_kit.py --samples <directory> --wav <dir>   also writes every sound as a WAV file (to listen)
#   python3 make_kit.py --mulaw ...                         8 bit mu-law kits: half the size, audible noise
#   python3 make_kit.py --kits fd16,tr808 ...               only some kits (the synthesized ones need no samples)

import argparse
import math
import os
import random
import struct
import subprocess
import wave


SR = 22050


#### building blocks ####

def times(duration):
  return [i / SR for i in range(int(duration * SR))]


def noise(n, seed):
  rnd = random.Random(seed)
  return [rnd.uniform(-1.0, 1.0) for _ in range(n)]


class Biquad:
  # RBJ cookbook filters
  def __init__(self, kind, freq, q):
    w0 = 2 * math.pi * freq / SR
    alpha = math.sin(w0) / (2 * q)
    c = math.cos(w0)
    if kind == 'lp':
      b0, b1, b2 = (1 - c) / 2, 1 - c, (1 - c) / 2
    elif kind == 'hp':
      b0, b1, b2 = (1 + c) / 2, -(1 + c), (1 + c) / 2
    else:  # band pass, 0 dB peak gain
      b0, b1, b2 = alpha, 0.0, -alpha
    a0, a1, a2 = 1 + alpha, -2 * c, 1 - alpha
    self.b = (b0 / a0, b1 / a0, b2 / a0)
    self.a = (a1 / a0, a2 / a0)
    self.x1 = self.x2 = self.y1 = self.y2 = 0.0

  def run(self, signal):
    b0, b1, b2 = self.b
    a1, a2 = self.a
    out = []
    x1, x2, y1, y2 = self.x1, self.x2, self.y1, self.y2
    for x in signal:
      y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
      x2, x1 = x1, x
      y2, y1 = y1, y
      out.append(y)
    self.x1, self.x2, self.y1, self.y2 = x1, x2, y1, y2
    return out


def filt(signal, kind, freq, q=0.707, passes=1):
  for _ in range(passes):
    signal = Biquad(kind, freq, q).run(signal)
  return signal


def mix(*signals):
  n = max(len(s) for s in signals)
  return [sum(s[i] for s in signals if i < len(s)) for i in range(n)]


def scale(signal, gain):
  return [x * gain for x in signal]


def envelope(signal, func):
  return [x * func(i / SR) for i, x in enumerate(signal)]


def expdecay(tau, attack=0.0005):
  return lambda t: (min(1.0, t / attack) if attack > 0 else 1.0) * math.exp(-t / tau)


def sweep_sine(duration, freq_func, phase=0.0):
  out = []
  ph = phase
  for t in times(duration):
    out.append(math.sin(ph))
    ph += 2 * math.pi * freq_func(t) / SR
  return out


def partials(duration, freqs, seed, decays=None):
  # inharmonic sine partials with random phases (metal)
  rnd = random.Random(seed)
  out = [0.0] * int(duration * SR)
  for k, f in enumerate(freqs):
    ph = rnd.uniform(0, 2 * math.pi)
    tau = decays[k] if decays else None
    w = 2 * math.pi * f / SR
    for i in range(len(out)):
      a = math.sin(ph + w * i)
      if tau:
        a *= math.exp(-i / SR / tau)
      out[i] += a
  return out


def normalize(signal, peak=0.98):
  m = max(abs(x) for x in signal) or 1.0
  return [x * peak / m for x in signal]


def fade_out(signal, ms=8):
  n = min(len(signal), int(SR * ms / 1000))
  out = list(signal)
  for i in range(n):
    out[len(out) - n + i] *= (n - i) / n
  return out


def trim(signal, threshold=0.0015):
  # removes the silent tail
  end = len(signal)
  while end > 1 and abs(signal[end - 1]) < threshold:
    end -= 1
  return signal[:end]


#### instruments ####

def kick():
  d = 0.42
  body = sweep_sine(d, lambda t: 48 + 95 * math.exp(-t / 0.028))
  body = envelope(body, lambda t: math.exp(-t / 0.16) * (1 - 0.35 * math.exp(-t / 0.01)))
  beater = filt(noise(int(0.012 * SR), 1), 'bp', 2600, 0.8)
  beater = envelope(beater, expdecay(0.0025, 0.0002))
  thump = envelope(sweep_sine(d, lambda t: 96 + 120 * math.exp(-t / 0.01)), expdecay(0.02))
  return filt(mix(body, scale(beater, 0.9), scale(thump, 0.35)), 'lp', 5000)


def snare():
  d = 0.38
  tone = mix(scale(envelope(sweep_sine(d, lambda t: 182 * (1 + 0.12 * math.exp(-t / 0.01))), expdecay(0.055)), 0.55),
             scale(envelope(sweep_sine(d, lambda t: 334), expdecay(0.035)), 0.35))
  wires = noise(int(d * SR), 2)
  wires = filt(filt(wires, 'hp', 1200), 'lp', 8500)
  wires = envelope(wires, lambda t: math.exp(-t / 0.11) * 0.75 + 0.25 * math.exp(-t / 0.03))
  crack = envelope(filt(noise(int(0.01 * SR), 3), 'bp', 3500, 0.9), expdecay(0.002, 0.0001))
  return mix(tone, scale(wires, 0.85), scale(crack, 0.8))


def rimshot():
  d = 0.09
  click = mix(scale(envelope(sweep_sine(d, lambda t: 1720), expdecay(0.007)), 0.8),
              scale(envelope(sweep_sine(d, lambda t: 465), expdecay(0.014)), 0.6),
              scale(envelope(sweep_sine(d, lambda t: 2950), expdecay(0.004)), 0.3))
  tick = envelope(filt(noise(int(d * SR), 4), 'bp', 4000, 1.2), expdecay(0.003, 0.0001))
  return mix(click, scale(tick, 0.7))


def clap():
  d = 0.42
  n = filt(filt(noise(int(d * SR), 5), 'bp', 1150, 1.4), 'hp', 600)
  bursts = [0.0, 0.0085, 0.0175, 0.027]
  def env(t):
    v = 0.0
    for k, b in enumerate(bursts):
      if t >= b:
        v += math.exp(-(t - b) / (0.0045 if k < 3 else 0.11)) * (0.85 if k < 3 else 1.0)
    return v
  return envelope(n, env)


def hihat(duration, tau, seed):
  metal = partials(duration, [3190, 4280, 5230, 6280, 7310, 8170, 9060, 9950], seed)
  hiss = noise(int(duration * SR), seed + 100)
  sig = mix(scale(metal, 0.12), scale(hiss, 0.9))
  sig = filt(filt(sig, 'hp', 6200, 0.8, passes=2), 'bp', 8800, 0.9)
  return envelope(sig, expdecay(tau, 0.0003))


def closed_hat():
  return envelope(hihat(0.13, 0.026, 10), lambda t: 1.0 if t < 0.09 else math.exp(-(t - 0.09) / 0.01))


def open_hat():
  sig = hihat(0.75, 0.22, 20)
  return envelope(sig, lambda t: 0.8 + 0.2 * math.exp(-t / 0.02))


def crash():
  d = 1.9
  freqs = [2310, 2980, 3420, 3990, 4520, 5170, 5730, 6460, 7020, 7690, 8400, 9180]
  metal = partials(d, freqs, 30, [0.5 + 0.05 * k for k in range(len(freqs))])
  wash = filt(noise(int(d * SR), 31), 'hp', 3800, 0.7, passes=2)
  sig = mix(scale(metal, 0.06), scale(wash, 0.9))
  sig = filt(sig, 'lp', 10000)
  return envelope(sig, lambda t: min(1.0, t / 0.004) * (0.6 * math.exp(-t / 0.55) + 0.4 * math.exp(-t / 0.09)))


def ride():
  d = 1.8
  freqs = [2140, 2870, 3610, 4430, 5120, 5940, 6630, 7480]
  metal = partials(d, freqs, 40, [0.9, 0.7, 0.8, 0.6, 0.7, 0.5, 0.6, 0.5])
  bell = envelope(sweep_sine(d, lambda t: 2930), expdecay(0.35))
  ping = filt(noise(int(d * SR), 41), 'hp', 6500, 0.7, passes=2)
  sig = mix(scale(metal, 0.18), scale(bell, 0.25), scale(envelope(ping, expdecay(0.25, 0.001)), 0.6))
  sig = filt(sig, 'hp', 1500)
  return envelope(sig, lambda t: min(1.0, t / 0.002) * math.exp(-t / 0.75))


def tom(f0, seed):
  d = 0.6
  body = sweep_sine(d, lambda t: f0 * (1 + 0.32 * math.exp(-t / 0.045)))
  body = envelope(body, expdecay(0.19))
  over = envelope(sweep_sine(d, lambda t: f0 * 1.58 * (1 + 0.2 * math.exp(-t / 0.03))), expdecay(0.07))
  hit = envelope(filt(noise(int(0.03 * SR), seed), 'lp', 3000), expdecay(0.006, 0.0002))
  return mix(body, scale(over, 0.3), scale(hit, 0.45))


def conga(f0, seed):
  d = 0.36
  body = envelope(sweep_sine(d, lambda t: f0 * (1 + 0.14 * math.exp(-t / 0.012))), expdecay(0.11))
  slap = envelope(filt(noise(int(0.02 * SR), seed), 'bp', 2200, 1.0), expdecay(0.004, 0.0001))
  over = envelope(sweep_sine(d, lambda t: f0 * 2.3), expdecay(0.03))
  return mix(body, scale(slap, 0.55), scale(over, 0.2))


def cowbell():
  d = 0.42
  def tone(f):
    # square-ish (odd harmonics)
    return mix(sweep_sine(d, lambda t: f), scale(sweep_sine(d, lambda t: 3 * f), 0.33), scale(sweep_sine(d, lambda t: 5 * f), 0.2))
  sig = mix(tone(560), scale(tone(845), 0.8))
  sig = filt(sig, 'bp', 980, 1.3)
  return envelope(sig, lambda t: min(1.0, t / 0.001) * (0.55 * math.exp(-t / 0.018) + 0.45 * math.exp(-t / 0.13)))


def tambourine():
  d = 0.34
  jingles = partials(d, [6420, 7130, 7890, 8640, 9410], 60)
  hiss = noise(int(d * SR), 61)
  sig = mix(scale(jingles, 0.15), hiss)
  sig = filt(filt(sig, 'bp', 7600, 1.6), 'hp', 4500)
  def env(t):
    a = math.exp(-t / 0.07) * min(1.0, t / 0.002)
    b = math.exp(-(t - 0.016) / 0.05) * 0.7 if t > 0.016 else 0.0
    return a + b
  return envelope(sig, env)


def cabasa():
  d = 0.12
  sig = filt(filt(noise(int(d * SR), 70), 'hp', 5500, 0.7, passes=2), 'lp', 10500)
  return envelope(sig, lambda t: min(1.0, t / 0.006) * math.exp(-t / 0.028))


# instrument order of the drum machine (see INSTRUMENTS in DrumMachine.cpp)
SOUNDS = [
  ('kick',      kick),
  ('snare',     snare),
  ('rimshot',   rimshot),
  ('clap',      clap),
  ('closedhat', closed_hat),
  ('openhat',   open_hat),
  ('crash',     crash),
  ('ride',      ride),
  ('tomhi',     lambda: tom(205, 80)),
  ('tommid',    lambda: tom(152, 81)),
  ('tomlo',     lambda: tom(108, 82)),
  ('congahi',   lambda: conga(390, 90)),
  ('congalo',   lambda: conga(262, 91)),
  ('cowbell',   cowbell),
  ('tambourine', tambourine),
  ('cabasa',    cabasa),
]



#### more building blocks ####

def square(duration, freq, phase=0.0):
  w = 2 * math.pi * freq / SR
  return [1.0 if math.sin(phase + w * i) >= 0 else -1.0 for i in range(int(duration * SR))]


def resample(signal, ratio):
  # ratio > 1: higher pitch (shorter)
  n = int((len(signal) - 1) / ratio)
  out = []
  for i in range(n):
    p = i * ratio
    k = int(p)
    f = p - k
    out.append(signal[k] * (1 - f) + signal[k + 1] * f)
  return out


def pitch(signal, semitones):
  return resample(signal, 2 ** (semitones / 12)) if semitones else list(signal)


def gate(signal, hold, tau):
  # 80s gated sound: full level for "hold" seconds, then a fast decay
  return envelope(signal, lambda t: 1.0 if t < hold else math.exp(-(t - hold) / tau))


def cap(signal, duration, fade=0.15):
  # truncates to "duration" seconds, the last "fade" seconds fade out (cosine)
  n = min(len(signal), int(duration * SR))
  nf = min(n, int(fade * SR))
  out = list(signal[:n])
  for i in range(nf):
    out[n - nf + i] *= 0.5 + 0.5 * math.cos(math.pi * i / nf)
  return out


def drive(signal, amount):
  # saturation (tanh), keeps the peak
  signal = normalize(signal, 1.0)
  k = math.tanh(amount)
  return [math.tanh(amount * x) / k for x in signal]


def bitcrush(signal, bits):
  signal = normalize(signal, 1.0)
  q = 2 ** (bits - 1)
  return [round(x * q) / q for x in signal]


def onset(signal, threshold=0.03):
  # removes the silence before the hit (1 ms kept)
  peak = max(abs(x) for x in signal) or 1.0
  for i, x in enumerate(signal):
    if abs(x) >= threshold * peak:
      return signal[max(0, i - int(0.001 * SR)):]
  return signal


def mics(*parts):
  # mix of microphones of the same hit: (signal, gain), every signal normalized first
  return onset(mix(*[scale(normalize(s, 1.0), g) for s, g in parts]))


#### recorded samples (Virtuosity Drums, CC0) ####

SAMPLES_DIR = None
_cache = {}

# file of each sound (see tools/fetch_samples.sh)
SAMPLE_FILES = {
  'kick_k':    'Samples/kickmic/kick/kickmic_kick_snon_vl3_rr1.flac',
  'kick_oh':   'Samples/oh/kick/oh_kick_snon_vl3_rr1.flac',
  'kick_room': 'Samples/room/kick/room_kick_snon_vl3_rr1.flac',
  'sn_s':      'Samples/snaremic/snare/snaremic_snare_center_vl29.flac',
  'sn_oh':     'Samples/oh/snare/oh_snare_center_vl29.flac',
  'sn_room':   'Samples/room/snare/room_snare_center_vl29.flac',
  'xs_s':      'Samples/snaremic/snare/snaremic_snare_crossstick_vl13.flac',
  'xs_oh':     'Samples/oh/snare/oh_snare_crossstick_vl13.flac',
  'xs_room':   'Samples/room/snare/room_snare_crossstick_vl13.flac',
  'rs_s':      'Samples/snaremic/snare/snaremic_snare_rimshot_vl10.flac',
  'rs_oh':     'Samples/oh/snare/oh_snare_rimshot_vl10.flac',
  'rs_room':   'Samples/room/snare/room_snare_rimshot_vl10.flac',
  'ht_oh':     'Samples/oh/htom/oh_htom_center_vl13.flac',
  'ht_mid':    'Samples/mid/htom/mid_htom_center_vl13.flac',
  'lt_oh':     'Samples/oh/ltom/oh_ltom_center_vl13.flac',
  'lt_mid':    'Samples/mid/ltom/mid_ltom_center_vl13.flac',
  'ch_oh':     'Samples/oh/hh/oh_hh_closed_vl3_rr1.flac',
  'ch_mid':    'Samples/mid/hh/mid_hh_closed_vl3_rr1.flac',
  'oh_oh':     'Samples/oh/hh/oh_hh_open_vl3_rr1.flac',
  'oh_mid':    'Samples/mid/hh/mid_hh_open_vl3_rr1.flac',
  'cr_oh':     'Samples/oh/crash/oh_crash_crash_vl3_rr1.flac',
  'cr_mid':    'Samples/mid/crash/mid_crash_crash_vl3_rr1.flac',
  'rd_oh':     'Samples/oh/ride/oh_ride_ride_vl3_rr1.flac',
  'rd_mid':    'Samples/mid/ride/mid_ride_ride_vl3_rr1.flac',
  'conga':     'Samples/perc/close/conga/Conga_22_HitN_101_127_rr1_Close.wav',
  'tumba':     'Samples/perc/close/tumba/Tumba_24_HitN_101_127_rr1_Close.wav',
  'cowbell':   'Samples/perc/close/cowbell/Cowbell1_Normal_v3_rr1_Close.wav',
  'tamb':      'Samples/perc/close/tambourine/Tamb1_Shake_rr10_Close.wav',
  'cabasa':    'Samples/perc/close/cabasa/Cabasa1_Rub_v2_rr1_Close.wav',
  'claves':    'Samples/perc/close/claves/Claves1_Hit_v3_rr1_Close.wav',
  'shaker':    'Samples/perc/close/shaker/LShaker_Shake1D_rr1_Close.wav',
}


def smp(name):
  # a recorded sound, mono, at SR (sox: resampling and downmix)
  if name not in _cache:
    if not SAMPLES_DIR:
      raise SystemExit('the recorded kits need --samples <directory> (see tools/fetch_samples.sh)')
    path = os.path.join(SAMPLES_DIR, SAMPLE_FILES[name])
    raw = subprocess.run(['sox', path, '-t', 'f32', '-c', '1', '-r', str(SR), '-'], check=True,
                         stdout=subprocess.PIPE).stdout
    _cache[name] = list(struct.unpack('<%df' % (len(raw) // 4), raw))
  return list(_cache[name])


#### kit: ACOUSTIC (recorded) ####

def ac_kick():   return cap(mics((smp('kick_k'), 1.0), (smp('kick_oh'), 0.5), (smp('kick_room'), 0.2)), 0.7)
def ac_snare():  return cap(mics((smp('sn_s'), 1.0), (smp('sn_oh'), 0.6), (smp('sn_room'), 0.3)), 0.7)
def ac_rim():    return cap(mics((smp('xs_s'), 1.0), (smp('xs_oh'), 0.6)), 0.35)
def ac_chh():    return cap(mics((smp('ch_oh'), 1.0), (smp('ch_mid'), 0.5)), 0.3, 0.05)
def ac_ohh():    return cap(mics((smp('oh_oh'), 1.0), (smp('oh_mid'), 0.5)), 1.1, 0.4)
def ac_crash():  return cap(mics((smp('cr_oh'), 1.0), (smp('cr_mid'), 0.5)), 1.8, 0.8)
def ac_ride():   return cap(mics((smp('rd_oh'), 1.0), (smp('rd_mid'), 0.5)), 1.5, 0.6)
def ac_htom():   return cap(mics((smp('ht_oh'), 1.0), (smp('ht_mid'), 0.6)), 0.9, 0.3)
def ac_mtom():   return pitch(ac_ltom(), 4)
def ac_ltom():   return cap(mics((smp('lt_oh'), 1.0), (smp('lt_mid'), 0.6)), 1.0, 0.3)

def clap_layers(seed, spread=0.012, hands=4, tail=0.11, bp=1150):
  # several hands clapping together: short noise bursts, then the room
  rnd = random.Random(seed)
  d = 0.45
  base = filt(filt(noise(int(d * SR), seed), 'bp', bp, 1.2), 'hp', 500)
  bursts = sorted(rnd.uniform(0, spread) for _ in range(hands))
  def env(t):
    v = 0.0
    for b in bursts:
      if t >= b:
        v += math.exp(-(t - b) / 0.004)
    if t >= bursts[-1]:
      v += 0.9 * math.exp(-(t - bursts[-1]) / tail)
    return v
  return envelope(base, env)

def ac_clap():   return clap_layers(200, 0.015, 5, 0.14)

KIT_ACOUSTIC = [
  ac_kick, ac_snare, ac_rim, ac_clap, ac_chh, ac_ohh, ac_crash, ac_ride, ac_htom, ac_mtom, ac_ltom,
  lambda: cap(onset(smp('conga')), 0.6), lambda: cap(onset(smp('tumba')), 0.7), lambda: cap(onset(smp('cowbell')), 0.5),
  lambda: cap(onset(smp('tamb')), 0.5), lambda: cap(onset(smp('cabasa')), 0.35),
]


#### kit: TR-808 style (synthesized, analog) ####

METAL_808 = [205.3, 304.4, 369.6, 522.7, 540.0, 800.0]   # six square oscillators of the cymbal / hi-hats

def metal808(duration, seed=0):
  rnd = random.Random(seed)
  return mix(*[square(duration, f, rnd.uniform(0, 6.28)) for f in METAL_808])

def t8_kick():
  d = 1.0
  body = sweep_sine(d, lambda t: 50 + 9 * math.exp(-t / 0.006))
  body = envelope(body, expdecay(0.33, 0.0008))
  click = envelope(sweep_sine(0.01, lambda t: 1100), expdecay(0.0015, 0.0001))
  return mix(body, scale(click, 0.25))

def t8_snare():
  d = 0.35
  tones = mix(scale(envelope(sweep_sine(d, lambda t: 185), expdecay(0.05)), 0.6),
              scale(envelope(sweep_sine(d, lambda t: 330), expdecay(0.035)), 0.4))
  snappy = envelope(filt(noise(int(d * SR), 301), 'hp', 1800), expdecay(0.08))
  return mix(tones, scale(snappy, 0.6))

def t8_rim():
  d = 0.06
  sig = mix(sweep_sine(d, lambda t: 1667), scale(sweep_sine(d, lambda t: 455), 0.8))
  return filt(envelope(sig, expdecay(0.007, 0.0001)), 'hp', 300)

def t8_clap():
  d = 0.5
  n = filt(noise(int(d * SR), 302), 'bp', 1000, 1.6)
  def env(t):
    saw = 0.0
    for b in (0.0, 0.011, 0.022):   # three fast "claps" (sawtooth envelope)
      if b <= t < b + 0.011:
        saw = 1.0 - (t - b) / 0.011
    tail = 0.8 * math.exp(-(t - 0.033) / 0.12) if t >= 0.033 else 0.0
    return saw + tail
  return envelope(n, env)

def t8_hat(duration, tau, seed):
  sig = filt(filt(metal808(duration, seed), 'bp', 7100, 1.2), 'hp', 6500)
  return envelope(sig, expdecay(tau, 0.0002))

def t8_cymbal(duration, tau, seed, lowband=0.6):
  m = metal808(duration, seed)
  hi = envelope(filt(filt(m, 'bp', 7400, 1.0), 'hp', 6000), expdecay(tau * 0.6))
  lo = envelope(filt(m, 'bp', 3440, 1.5), expdecay(tau))
  return mix(hi, scale(lo, lowband))

def t8_tom(f, tau):
  d = tau * 5
  body = envelope(sweep_sine(d, lambda t: f * (1 + 0.12 * math.exp(-t / 0.02))), expdecay(tau, 0.0005))
  skin = envelope(filt(noise(int(0.04 * SR), int(f)), 'lp', 2500), expdecay(0.01))
  return mix(body, scale(skin, 0.15))

def t8_conga(f):
  return envelope(sweep_sine(0.3, lambda t: f * (1 + 0.06 * math.exp(-t / 0.01))), expdecay(0.07, 0.0003))

def t8_cowbell():
  d = 0.5
  sig = filt(mix(square(d, 540), square(d, 800)), 'bp', 2640, 3.0)
  sig = mix(sig, scale(filt(mix(square(d, 540), square(d, 800)), 'bp', 800, 2.0), 0.6))
  return envelope(sig, lambda t: min(1.0, t / 0.0005) * (0.6 * math.exp(-t / 0.012) + 0.4 * math.exp(-t / 0.09)))

def t8_maracas():
  return envelope(filt(noise(int(0.06 * SR), 303), 'hp', 5000, 0.7, 2), expdecay(0.012, 0.002))

def t8_claves():
  return envelope(sweep_sine(0.08, lambda t: 2500), expdecay(0.016, 0.0001))

KIT_808 = [
  t8_kick, t8_snare, t8_rim, t8_clap,
  lambda: t8_hat(0.1, 0.035, 310), lambda: t8_hat(0.6, 0.2, 311),
  lambda: t8_cymbal(1.6, 0.55, 312), lambda: t8_cymbal(1.0, 0.3, 313, 0.3),
  lambda: t8_tom(190, 0.2), lambda: t8_tom(130, 0.24), lambda: t8_tom(92, 0.28),
  lambda: t8_conga(370), lambda: t8_conga(250), t8_cowbell, t8_maracas, t8_claves,
]


#### kit: TR-909 style (synthesized drums, 6 bit sampled cymbals) ####

def t9_kick():
  d = 0.7
  body = sweep_sine(d, lambda t: 52 + 140 * math.exp(-t / 0.011) + 30 * math.exp(-t / 0.06))
  body = envelope(body, expdecay(0.22, 0.0005))
  click = envelope(filt(noise(int(0.008 * SR), 320), 'lp', 6000), expdecay(0.0015, 0.0001))
  return drive(mix(body, scale(click, 0.5)), 1.8)

def t9_snare():
  d = 0.4
  tones = mix(scale(envelope(sweep_sine(d, lambda t: 190 * (1 + 0.25 * math.exp(-t / 0.008))), expdecay(0.045)), 0.6),
              scale(envelope(sweep_sine(d, lambda t: 345 * (1 + 0.2 * math.exp(-t / 0.008))), expdecay(0.03)), 0.35))
  snappy = envelope(filt(filt(noise(int(d * SR), 321), 'hp', 600), 'lp', 9000), expdecay(0.13, 0.0003))
  return drive(mix(tones, scale(snappy, 0.9)), 1.3)

def t9_rim():
  d = 0.08
  sig = mix(sweep_sine(d, lambda t: 500), scale(sweep_sine(d, lambda t: 1700), 0.7),
            scale(filt(noise(int(d * SR), 322), 'bp', 3000, 1.0), 0.4))
  return envelope(sig, expdecay(0.01, 0.0001))

def t9_clap():
  return clap_layers(323, 0.02, 4, 0.16, 1200)

def t9_tom(f, tau):
  d = tau * 4
  body = envelope(sweep_sine(d, lambda t: f * (1 + 0.5 * math.exp(-t / 0.03))), expdecay(tau, 0.0005))
  noise_ = envelope(filt(noise(int(0.05 * SR), int(f) + 1), 'lp', 3000), expdecay(0.015))
  return drive(mix(body, scale(noise_, 0.25)), 1.4)

def t9_sampled(sig, bits=6):
  # the 909 cymbals were 6 bit samples
  return bitcrush(filt(sig, 'hp', 400), bits)

KIT_909 = [
  t9_kick, t9_snare, t9_rim, t9_clap,
  lambda: t9_sampled(cap(gate(onset(smp('ch_oh')), 0.03, 0.02), 0.12, 0.04)),
  lambda: t9_sampled(cap(onset(smp('oh_oh')), 0.6, 0.3)),
  lambda: t9_sampled(cap(onset(smp('cr_oh')), 1.6, 0.8)),
  lambda: t9_sampled(cap(onset(smp('rd_oh')), 1.4, 0.7)),
  lambda: t9_tom(200, 0.18), lambda: t9_tom(150, 0.22), lambda: t9_tom(105, 0.26),
  lambda: t8_conga(420), lambda: t8_conga(290), t8_cowbell, tambourine,
  lambda: envelope(filt(noise(int(0.1 * SR), 324), 'hp', 6000, 0.7, 2), lambda t: min(1.0, t / 0.01) * math.exp(-t / 0.025)),
]


#### kit: CR-78 style (synthesized) ####

def c7_kick():
  body = envelope(sweep_sine(0.35, lambda t: 64 * (1 + 0.08 * math.exp(-t / 0.01))), lambda t: min(1.0, t / 0.002) * math.exp(-t / 0.07))
  return mix(body, scale(envelope(sweep_sine(0.35, lambda t: 128), expdecay(0.02)), 0.15))

def c7_snare():
  d = 0.25
  tone = envelope(sweep_sine(d, lambda t: 250), expdecay(0.025))
  sn = envelope(filt(noise(int(d * SR), 330), 'bp', 3500, 0.8), expdecay(0.05, 0.001))
  return mix(scale(tone, 0.5), sn)

def c7_rim():
  d = 0.05
  return envelope(mix(sweep_sine(d, lambda t: 1800), scale(sweep_sine(d, lambda t: 620), 0.7)), expdecay(0.005, 0.0001))

def c7_hat(d, tau, seed):
  sig = filt(filt(noise(int(d * SR), seed), 'hp', 8000, 0.7, 2), 'bp', 9500, 1.5)
  return envelope(sig, lambda t: min(1.0, t / 0.003) * math.exp(-t / tau))

def c7_cymbal():
  d = 1.2
  sig = mix(filt(noise(int(d * SR), 333), 'bp', 6000, 0.8), scale(partials(d, [3120, 4870, 6230], 334), 0.05))
  return envelope(sig, lambda t: min(1.0, t / 0.004) * math.exp(-t / 0.35))

def c7_bongo(f):
  return envelope(sweep_sine(0.25, lambda t: f * (1 + 0.05 * math.exp(-t / 0.005))), expdecay(0.045, 0.0004))

def c7_conga(f):
  return envelope(sweep_sine(0.35, lambda t: f * (1 + 0.04 * math.exp(-t / 0.006))), expdecay(0.08, 0.0005))

def c7_cowbell():
  d = 0.3
  sig = filt(mix(square(d, 820), scale(square(d, 1230), 0.5)), 'bp', 1500, 1.5)
  return envelope(sig, lambda t: min(1.0, t / 0.0005) * math.exp(-t / 0.05))

def c7_tamb():
  sig = filt(filt(noise(int(0.25 * SR), 335), 'bp', 8000, 2.0), 'hp', 5000)
  return envelope(sig, lambda t: min(1.0, t / 0.004) * math.exp(-t / 0.06))

def c7_maracas():
  return envelope(filt(noise(int(0.06 * SR), 336), 'hp', 7000, 0.7, 2), lambda t: min(1.0, t / 0.004) * math.exp(-t / 0.012))

KIT_CR78 = [
  c7_kick, c7_snare, c7_rim, lambda: clap_layers(337, 0.008, 3, 0.07, 1500),
  lambda: c7_hat(0.08, 0.018, 338), lambda: c7_hat(0.5, 0.15, 339), c7_cymbal, lambda: cap(c7_cymbal(), 0.8, 0.4),
  lambda: c7_bongo(520), lambda: c7_bongo(370), lambda: c7_conga(190),
  lambda: c7_conga(300), lambda: c7_conga(210), c7_cowbell, c7_tamb, c7_maracas,
]


#### kit: LM-1 style (recorded drums, processed: tuned, tight, band limited) ####

def lm1(sig, lp=9000):
  return filt(sig, 'lp', lp, 0.707, 2)

KIT_LM1 = [
  lambda: lm1(cap(gate(pitch(mics((smp('kick_k'), 1.0)), -2), 0.12, 0.08), 0.45), 7000),
  lambda: lm1(cap(gate(pitch(mics((smp('sn_s'), 1.0), (smp('sn_oh'), 0.3)), 1), 0.08, 0.06), 0.35)),
  lambda: lm1(cap(mics((smp('xs_s'), 1.0)), 0.15, 0.05)),
  lambda: lm1(clap_layers(340, 0.025, 6, 0.12, 1050), 7000),
  lambda: lm1(cap(onset(smp('ch_oh')), 0.12, 0.04)),
  lambda: lm1(cap(onset(smp('oh_oh')), 0.5, 0.25)),
  lambda: lm1(cap(onset(smp('cr_oh')), 1.2, 0.6)),
  lambda: lm1(cap(onset(smp('rd_oh')), 1.0, 0.5)),
  lambda: lm1(cap(gate(pitch(mics((smp('lt_oh'), 1.0), (smp('lt_mid'), 0.5)), 7), 0.2, 0.15), 0.6), 7000),
  lambda: lm1(cap(gate(pitch(mics((smp('lt_oh'), 1.0), (smp('lt_mid'), 0.5)), 3), 0.2, 0.15), 0.6), 7000),
  lambda: lm1(cap(gate(pitch(mics((smp('lt_oh'), 1.0), (smp('lt_mid'), 0.5)), -2), 0.25, 0.18), 0.7), 7000),
  lambda: lm1(cap(onset(smp('conga')), 0.4)), lambda: lm1(cap(onset(smp('tumba')), 0.45)),
  lambda: lm1(cap(onset(smp('cowbell')), 0.3)), lambda: lm1(cap(onset(smp('tamb')), 0.35)),
  lambda: lm1(cap(onset(smp('cabasa')), 0.25)),
]


#### kit: LM-2 style (LinnDrum: recorded drums, gated room on the snare, full cymbals) ####

KIT_LM2 = [
  lambda: cap(gate(mics((smp('kick_k'), 1.0), (smp('kick_oh'), 0.3)), 0.15, 0.08), 0.5),
  lambda: cap(gate(mics((smp('sn_s'), 1.0), (smp('sn_room'), 0.7), (smp('sn_oh'), 0.3)), 0.14, 0.05), 0.45),
  lambda: cap(mics((smp('xs_s'), 1.0), (smp('xs_oh'), 0.4)), 0.2, 0.06),
  lambda: filt(clap_layers(350, 0.02, 5, 0.13, 1250), 'lp', 11000),
  lambda: cap(mics((smp('ch_oh'), 1.0), (smp('ch_mid'), 0.4)), 0.15, 0.05),
  lambda: cap(mics((smp('oh_oh'), 1.0), (smp('oh_mid'), 0.4)), 0.7, 0.35),
  lambda: cap(mics((smp('cr_oh'), 1.0), (smp('cr_mid'), 0.4)), 1.7, 0.8),
  lambda: cap(mics((smp('rd_oh'), 1.0), (smp('rd_mid'), 0.4)), 1.4, 0.6),
  lambda: cap(gate(pitch(mics((smp('ht_oh'), 1.0), (smp('ht_mid'), 0.6)), 2), 0.25, 0.12), 0.6),
  lambda: cap(gate(pitch(mics((smp('ht_oh'), 1.0), (smp('ht_mid'), 0.6)), -2), 0.25, 0.12), 0.6),
  lambda: cap(gate(mics((smp('lt_oh'), 1.0), (smp('lt_mid'), 0.6)), 0.3, 0.14), 0.7),
  lambda: cap(onset(smp('conga')), 0.45), lambda: cap(onset(smp('tumba')), 0.5),
  lambda: cap(onset(smp('cowbell')), 0.35), lambda: cap(onset(smp('tamb')), 0.4),
  lambda: cap(onset(smp('cabasa')), 0.3),
]


#### kit: DMX style (recorded drums, compressed and saturated, gated) ####

def dmx(sig, amount=2.0, lp=8000):
  return filt(drive(sig, amount), 'lp', lp, 0.707, 2)

KIT_DMX = [
  lambda: dmx(cap(gate(pitch(mics((smp('kick_k'), 1.0), (smp('kick_room'), 0.2)), -1), 0.1, 0.07), 0.4), 2.5, 6500),
  lambda: dmx(cap(gate(mics((smp('sn_s'), 1.0), (smp('sn_room'), 0.9)), 0.12, 0.05), 0.4), 2.5),
  lambda: dmx(cap(mics((smp('rs_s'), 1.0), (smp('rs_room'), 0.3)), 0.15, 0.05), 1.5),
  lambda: dmx(clap_layers(360, 0.018, 5, 0.1, 950), 1.5, 6000),
  lambda: dmx(cap(onset(smp('ch_oh')), 0.1, 0.04), 1.5),
  lambda: dmx(cap(onset(smp('oh_oh')), 0.5, 0.25), 1.5),
  lambda: dmx(cap(onset(smp('cr_oh')), 1.4, 0.7), 1.2, 9000),
  lambda: dmx(cap(onset(smp('rd_oh')), 1.2, 0.6), 1.2, 9000),
  lambda: dmx(cap(gate(pitch(mics((smp('ht_oh'), 1.0), (smp('ht_mid'), 0.5)), 3), 0.18, 0.1), 0.5), 2.0, 7000),
  lambda: dmx(cap(gate(pitch(mics((smp('lt_oh'), 1.0), (smp('lt_mid'), 0.5)), 3), 0.2, 0.1), 0.5), 2.0, 7000),
  lambda: dmx(cap(gate(mics((smp('lt_oh'), 1.0), (smp('lt_mid'), 0.5)), 0.22, 0.12), 0.6), 2.0, 7000),
  lambda: dmx(cap(onset(smp('conga')), 0.4), 1.5), lambda: dmx(cap(onset(smp('tumba')), 0.45), 1.5),
  lambda: dmx(cap(onset(smp('cowbell')), 0.3), 1.2), lambda: dmx(cap(onset(smp('tamb')), 0.35), 1.2),
  lambda: dmx(cap(onset(smp('shaker')), 0.25), 1.2),
]


# kits: (identifier, name shown by the drum machine, sounds in the instrument order of the drum machine)
KITS = [
  ('fd16',     'FD-16',    [f for _, f in SOUNDS]),
  ('acoustic', 'ACOUSTIC', KIT_ACOUSTIC),
  ('tr808',    'TR-808',   KIT_808),
  ('tr909',    'TR-909',   KIT_909),
  ('cr78',     'CR-78',    KIT_CR78),
  ('lm1',      'LM-1',     KIT_LM1),
  ('lm2',      'LM-2',     KIT_LM2),
  ('dmx',      'DMX',      KIT_DMX),
]


#### encoding ####

def mulaw_encode(value):
  # G.711 mu-law, same as fabgl::DrumSample::encode()
  BIAS, CLIP = 0x84, 32635
  sign = 0
  if value < 0:
    sign = 0x80
    value = -value
  value = min(value, CLIP) + BIAS
  exponent = 7
  mask = 0x4000
  while exponent > 0 and (value & mask) == 0:
    exponent -= 1
    mask >>= 1
  mantissa = (value >> (exponent + 3)) & 0x0F
  return ~(sign | (exponent << 4) | mantissa) & 0xFF


def to_int16(signal):
  return [max(-32767, min(32767, int(round(x * 32767)))) for x in signal]


def main():
  global SAMPLES_DIR
  parser = argparse.ArgumentParser(description='Generates the factory drum kits')
  here = os.path.dirname(os.path.abspath(__file__))
  parser.add_argument('-o', '--output', default=os.path.join(here, '..', 'main', 'kit.h'))
  parser.add_argument('--samples', help='directory of the Virtuosity Drums samples (tools/fetch_samples.sh)')
  parser.add_argument('--wav', help='directory where to write the sounds as WAV files')
  parser.add_argument('--mulaw', action='store_true', help='8 bit mu-law samples instead of 16 bit linear')
  parser.add_argument('--kits', help='comma separated identifiers of the kits to generate (default: all): ' +
                      ', '.join(k for k, _, _ in KITS))
  args = parser.parse_args()
  SAMPLES_DIR = args.samples
  kits = [k for k in KITS if not args.kits or k[0] in args.kits.split(',')]
  ctype = 'uint8_t' if args.mulaw else 'int16_t'

  lines = []
  lines.append('// Factory drum kits: generated by tools/make_kit.py, do not edit')
  lines.append('// %d Hz, %s (fabgl::DrumSample). The ACOUSTIC, LM-1, LM-2 and DMX kits are made from the' % (SR, 'mu-law' if args.mulaw else '16 bit linear'))
  lines.append('// Virtuosity Drums samples (Versilian Studios, Karoryfer Samples, CC0 1.0), the others are synthesized.')
  lines.append('')
  lines.append('#pragma once')
  lines.append('')
  lines.append('#include <stdint.h>')
  lines.append('')
  lines.append('static constexpr int KIT_SAMPLE_RATE = %d;' % SR)
  lines.append('')

  total = 0
  for kid, kname, sounds in kits:
    ktotal = 0
    for (name, _), func in zip(SOUNDS, sounds):
      sig = fade_out(trim(normalize(func())))
      pcm = to_int16(sig)
      data = [mulaw_encode(v) for v in pcm] if args.mulaw else pcm
      ktotal += len(data) * (1 if args.mulaw else 2)
      lines.append('static const %s kit_%s_%s[%d] = {' % (ctype, kid, name, len(data)))
      if args.mulaw:
        for i in range(0, len(data), 24):
          lines.append('  ' + ', '.join('0x%02x' % b for b in data[i:i + 24]) + ',')
      else:
        for i in range(0, len(data), 16):
          lines.append('  ' + ', '.join('%d' % v for v in data[i:i + 16]) + ',')
      lines.append('};')
      lines.append('')
      if args.wav:
        d = os.path.join(args.wav, kid)
        os.makedirs(d, exist_ok=True)
        with wave.open(os.path.join(d, name + '.wav'), 'wb') as w:
          w.setnchannels(1)
          w.setsampwidth(2)
          w.setframerate(SR)
          w.writeframes(b''.join(struct.pack('<h', v) for v in pcm))
    print('%-9s %7d bytes' % (kname, ktotal))
    total += ktotal

  lines.append('struct KitSound {')
  lines.append('  %s const * data;' % ctype)
  lines.append('  int             length;')
  lines.append('};')
  lines.append('')
  lines.append('struct FactoryKitDef {')
  lines.append('  char const * name;')
  lines.append('  KitSound     sounds[%d];' % len(SOUNDS))
  lines.append('};')
  lines.append('')
  lines.append('static const FactoryKitDef FactoryKits[%d] = {' % len(kits))
  for kid, kname, _ in kits:
    lines.append('  { "%s", {' % kname)
    for name, _ in SOUNDS:
      v = 'kit_%s_%s' % (kid, name)
      lines.append('    { %s, sizeof(%s) / sizeof(%s[0]) },' % (v, v, v))
    lines.append('  } },')
  lines.append('};')
  lines.append('')
  lines.append('static constexpr int FACTORY_KITS = %d;' % len(kits))
  lines.append('')

  with open(args.output, 'w') as f:
    f.write('\n'.join(lines))
  print('total %d bytes -> %s' % (total, os.path.normpath(args.output)))


if __name__ == '__main__':
  main()
