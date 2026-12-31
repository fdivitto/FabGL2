#!/usr/bin/env python3
"""
Makes the small General MIDI banks of SongPlayer from a big SoundFont 2 (needs numpy).

  tools/make_bank.py <MuseScore_General.sf2>

writes main/banks/gm_small.sf2 (ESP32, 4 MB of flash) and main/banks/gm_large.sf2 (ESP32-S3, 16 MB of flash).

What it does: keeps the 128 programs and some drum kits; one velocity layer (the filters and the volumes still follow the
velocity: the modulators are kept); fewer samples across the keyboard; lower sample rates, where there is nothing to hear
above; short samples, with a new loop. The loop of a piano or of a guitar doesn't fade: the speed of its decay is measured
in the original sample and written in the bank (fabgl::SFSample::loopDecay). The samples become 8 bit with a scale every
32 samples: about 43 dB of signal to noise ratio, always relative to the current level.

The files are SoundFont 2 with a non standard sample format (chunks "sb08" and "sbsc"): only fabgl::SoundFont reads them.

The original bank is MuseScore_General 0.2 (MIT license, see main/banks/LICENSE.md):
https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/
"""

import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))

KEYRANGE, VELRANGE, INSTRUMENT, SAMPLEID = 43, 44, 41, 53
SAMPLEMODES, ROOTKEY = 54, 58
ADDRESS_GENS = (0, 1, 2, 3, 4, 12, 45, 50)
STEREO_RIGHT, STEREO_LEFT = 2, 4

VELOCITY = 96         # the velocity layer kept

# relative length and density of the samples: (programs, seconds, semitones between the samples)
CLASSES = [
  (range(0, 4),     (1.10, 6)),      # pianos
  (range(4, 8),     (0.55, 9)),
  (range(8, 16),    (0.45, 12)),     # chromatic percussions
  (range(16, 24),   (0.35, 10)),     # organs
  (range(24, 32),   (0.60, 8)),      # guitars
  (range(32, 40),   (0.55, 8)),      # basses
  (range(40, 48),   (0.75, 10)),     # strings
  (range(48, 56),   (1.00, 11)),     # ensembles
  (range(56, 64),   (0.45, 9)),      # brass
  (range(64, 72),   (0.45, 9)),      # reeds
  (range(72, 80),   (0.40, 11)),     # pipes
  (range(80, 104),  (0.40, 12)),     # synthesizers
  (range(104, 112), (0.45, 14)),     # ethnic
  (range(112, 120), (0.50, 14)),     # percussive
  (range(120, 128), (0.80, 24)),     # effects
]

CYMBALS = (46, 49, 51, 52, 53, 55, 57, 59)
CYMBAL  = 2.2

# name, target size in bytes, maximum sample rate, factor on the distance between the samples, drum kits
BANKS = [
  ('gm_small', 2650000, 24000, 1.35, (0, 25, 40)),
  ('gm_large', 6000000, 32000, 0.75, (0, 8, 16, 24, 25, 32, 40, 48)),
]


class SF2:
  def __init__(self, filename):
    self.d = d = open(filename, 'rb').read()
    pos = 12
    self.c = {}
    while pos + 8 <= len(d):
      tag, size = d[pos:pos + 4], struct.unpack_from('<I', d, pos + 4)[0]
      if tag == b'LIST':
        p, end = pos + 12, pos + 8 + size
        while p + 8 <= end:
          n = struct.unpack_from('<I', d, p + 4)[0]
          self.c[d[p:p + 4].decode()] = (p + 8, n)
          p += 8 + n + (n & 1)
      pos += 8 + size + (size & 1)
    self.phdr = self.records('phdr', '<20sHHHIII')
    self.pbag = self.records('pbag', '<HH')
    self.pmod = self.records('pmod', '<HHhHH')
    self.pgen = self.records('pgen', '<HH')
    self.inst = self.records('inst', '<20sH')
    self.ibag = self.records('ibag', '<HH')
    self.imod = self.records('imod', '<HHhHH')
    self.igen = self.records('igen', '<HH')
    self.shdr = self.records('shdr', '<20sIIIIIBbHH')
    self.pool = np.frombuffer(d, '<i2', self.c['smpl'][1] // 2, self.c['smpl'][0])

  def records(self, tag, fmt):
    p, n = self.c[tag]
    return list(struct.iter_unpack(fmt, self.d[p:p + n]))

  # zones: list of (dictionary of the generators, modulators). The first one can be the global zone
  def zones(self, bags, gens, mods, first, last):
    r = []
    for z in range(first, last):
      g = dict(gens[bags[z][0]:bags[z + 1][0]])
      r.append((g, mods[bags[z][1]:bags[z + 1][1]]))
    return r

  def preset(self, bank, program):
    for i, p in enumerate(self.phdr[:-1]):
      if p[1] == program and p[2] == bank:
        return p[0], self.zones(self.pbag, self.pgen, self.pmod, p[3], self.phdr[i + 1][3])
    return None

  def instrument(self, i):
    return self.inst[i][0], self.zones(self.ibag, self.igen, self.imod, self.inst[i][1], self.inst[i + 1][1])


def span(gens, default, gen):
  v = gens.get(gen, default.get(gen, 0x7f00))
  return v & 255, v >> 8


def resample(x, ratio):
  """Band limited: x at the positions n / ratio"""
  n = len(x)
  if abs(ratio - 1) < 1e-9:
    return x
  pad = 256
  y = np.concatenate([np.zeros(pad), x, np.zeros(pad)])
  size = 1 << int(np.ceil(np.log2(len(y))))
  f = np.fft.rfft(y, size)
  if ratio < 1:
    k = int(len(f) * ratio)
    w = np.ones(len(f))
    t = max(4, k // 20)
    w[k:] = 0
    w[k - t:k] = 0.5 + 0.5 * np.cos(np.linspace(0, np.pi, t))
    f = f * w
  # four times more samples, then cubic interpolation
  up = np.fft.irfft(np.concatenate([f, np.zeros(len(f) * 3 - 3)]), size * 4) * 4
  pos = (np.arange(int(n * ratio)) / ratio + pad) * 4
  i = pos.astype(int)
  t = pos - i
  a, b, c, d = up[i - 1], up[i], up[i + 1], up[i + 2]
  return b + 0.5 * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)))


def bandwidth(x, rate):
  """Frequency above which there is little to hear"""
  n = min(len(x), 1 << 16)
  size = 4096
  if n < size:
    x = np.concatenate([x[:n], np.zeros(size - n)])
    n = size
  s = sum(np.abs(np.fft.rfft(x[i:i + size] * np.hanning(size))) ** 2 for i in range(0, n - size + 1, size // 2))
  f = np.arange(len(s)) * rate / size
  s = s * np.minimum(1, (f / 1000) ** 1.0 + 0.1)       # the ear is more sensitive to the high frequencies
  tail = np.cumsum(s[::-1])[::-1] / (s.sum() + 1e-9)
  return f[np.argmax(tail < 10 ** -3.6)]               # -36 dB


def rms(x):
  return np.sqrt((x ** 2).mean() + 1e-3)


def newLoop(x, rate, end, original):
  """Loop that ends about at "end". Returns samples, start, end, decay (dB for each sample), maximum decay, quality"""
  window = min(int(0.03 * rate), end // 4)
  lmin, lmax = max(32, int(0.004 * rate)), int(end * 0.62)
  best = (-9, 0)
  ref = x[end - window:end]
  # correlation with all the previous positions
  seg = x[end - window - lmax:end]
  size = 1 << int(np.ceil(np.log2(len(seg) + window)))
  corr = np.fft.irfft(np.fft.rfft(seg, size) * np.conj(np.fft.rfft(ref, size)), size)[:lmax + 1]
  energy = np.concatenate([[0], np.cumsum(seg ** 2)])
  e = energy[window:window + lmax + 1] - energy[:lmax + 1]
  score = corr / np.sqrt(e * (ref ** 2).sum() + 1e-3)
  lags = lmax - np.arange(lmax + 1)
  # long loops sound more natural
  weighted = np.where(lags >= lmin, score + 0.06 * np.minimum(1, lags / (0.3 * rate)), -9)
  i = int(np.argmax(weighted))
  loop, quality = int(lags[i]), float(score[i])

  # decay of the original after this point
  step = int(0.05 * rate)
  limit = original[1] if original else len(x)
  steady = original[0] if original else len(x)
  tail = x[max(0, end - loop):limit]
  decay = maximum = 0.0
  k = len(tail) // step
  if k >= 6:
    level = np.array([20 * np.log10(rms(tail[j * step:(j + 1) * step])) for j in range(k)])
    if original is None:
      k = max(6, min(k, int(np.argmax(level < level.max() - 50)) or k))
    else:
      k = max(6, min(k, (steady - (end - loop)) // step))
    # the first part counts more: the decay of the strings slows down
    slope = np.polyfit(np.arange(k), level[:k], 1, w=np.exp(-np.arange(k) / 14))[0]
    if slope < -0.02:
      decay = -slope / step
      maximum = 90.0 if original is None else max(0.0, level[0] - level[k - 1])
      if maximum < 1:
        decay = maximum = 0.0
  y = x[:end].copy()
  start = end - loop
  if decay > 0:
    # steady level in the loop
    y[start:] *= 10 ** (np.arange(loop) * decay / 20)
  fade = min(loop, start, int(0.6 * loop) if quality < 0.98 else int(0.25 * loop) + 1)
  t = np.linspace(0, 1, fade)
  q = max(0.0, min(1.0, quality))
  norm = np.sqrt(t * t + (1 - t) ** 2 + 2 * t * (1 - t) * q)      # constant power, whatever the correlation is
  before = x[start - fade:start]
  if decay > 0:
    before = before * 10 ** (np.arange(-fade, 0) * decay / 20)
  y[end - fade:end] = (y[end - fade:end] * (1 - t) + before * t) / norm
  return y, start, end, decay, maximum, quality


class Bank:
  def __init__(self, src, scale, maxRate, spacing, kits):
    self.src, self.scale, self.maxRate, self.spacing = src, scale, maxRate, spacing
    self.samples = {}         # (index, seconds) -> index in the output
    self.sampleData = []
    self.instruments = {}
    self.instrumentData = []
    self.presets = []
    self.cache = src.__dict__.setdefault('processed', {})
    for p in range(128):
      seconds, distance = next(v for r, v in CLASSES if p in r)
      self.addPreset(0, p, seconds, distance)
    for k in kits:
      self.addPreset(128, k, 0.55, 0)
    self.presets.sort(key=lambda p: (p[1], p[2]))

  def addPreset(self, bank, program, seconds, distance):
    found = self.src.preset(bank, program)
    if not found:
      print('missing preset', bank, program)
      return
    name, zones = found
    out = []
    default = {}
    for i, (g, m) in enumerate(zones):
      if INSTRUMENT not in g:
        if i == 0:
          default = g
          out.append((dict(g), m, None))
        continue
      lo, hi = span(g, default, VELRANGE)
      if not lo <= VELOCITY <= hi:
        continue
      ins = self.addInstrument(g[INSTRUMENT], seconds, distance)
      if ins is None:
        continue
      g = {k: v for k, v in g.items() if k not in (VELRANGE, INSTRUMENT)}
      if VELRANGE in default:
        g[VELRANGE] = 0x7f00
      out.append((g, m, ins))
    self.presets.append((name, bank, program, out))

  def addInstrument(self, index, seconds, distance):
    key = (index, seconds, distance)
    if key in self.instruments:
      return self.instruments[key]
    name, zones = self.src.instrument(index)
    default, out, candidates = {}, [], []
    for i, (g, m) in enumerate(zones):
      if SAMPLEID not in g:
        if i == 0:
          default = g
          out.append((dict(g), m, None))
        continue
      s = self.src.shdr[g[SAMPLEID]]
      lo, hi = span(g, default, VELRANGE)
      if not lo <= VELOCITY <= hi or (s[9] & 15) == STEREO_RIGHT or s[2] - s[1] < 16:
        continue
      candidates.append((g, m))
    # layers of zones that play together, then fewer zones in each layer
    layers = []
    keys = lambda z: span(z[0], default, KEYRANGE)
    root = lambda z: z[0].get(ROOTKEY, default.get(ROOTKEY, self.src.shdr[z[0][SAMPLEID]][6]))
    for z in sorted(candidates, key=keys):
      for l in layers:
        if keys(l[-1])[1] < keys(z)[0]:
          l.append(z)
          break
      else:
        layers.append([z])
    for l in layers:
      if distance:
        step = distance * self.spacing
        lo, hi = keys(l[0])[0], keys(l[-1])[1]
        chosen = []
        # the samples nearest to regular positions, in the useful part of the keyboard
        center = lambda z: min(max(root(z), keys(z)[0]), keys(z)[1])
        a, b = max(30, center(l[0])), min(96, center(l[-1]))
        n = max(1, int(round((b - a) / step)) + 1) if b > a else 1
        for j in range(n):
          k = a + (b - a) * j / (n - 1) if n > 1 else (60 if lo <= 60 <= hi else (a + b) / 2)
          z = min(l, key=lambda z: abs(center(z) - k))
          if z not in chosen:
            chosen.append(z)
        chosen.sort(key=center)
        ranges = []
        for j, z in enumerate(chosen):
          top = hi if j == len(chosen) - 1 else (center(z) + center(chosen[j + 1])) // 2
          ranges.append((lo, top))
          lo = top + 1
      else:
        chosen, ranges = l, [keys(z) for z in l]
      for z, (lo, hi) in zip(chosen, ranges):
        g, m = dict(z[0]), z[1]
        mode = g.get(SAMPLEMODES, default.get(SAMPLEMODES, 0)) & 3
        offsets = [g.get(k, default.get(k, 0)) for k in ADDRESS_GENS]
        offsets = [v - 65536 if v > 32767 else v for v in offsets]
        length = seconds
        if distance == 0:
          length *= CYMBAL if lo in CYMBALS else 1
        sample, looped = self.addSample(g[SAMPLEID], length, mode, offsets, distance == 0)
        for k in ADDRESS_GENS + (VELRANGE, SAMPLEID):
          g.pop(k, None)
        g[KEYRANGE] = lo | (hi << 8)
        if VELRANGE in default:
          g[VELRANGE] = 0x7f00
        for k in ADDRESS_GENS:
          if k in default:
            g[k] = 0
        g[SAMPLEMODES] = (mode if mode in (1, 3) else 1) if looped else 0
        out.append((g, m, sample))
    r = self.instruments[key] = len(self.instrumentData) if any(z[2] is not None for z in out) else None
    if r is not None:
      self.instrumentData.append((name, out))
    return r

  def addSample(self, index, seconds, mode, offsets, drum):
    key = (index, round(seconds * self.scale, 4), mode, tuple(offsets), drum, self.maxRate)
    if key not in self.cache:
      self.cache[key] = self.process(index, seconds * self.scale, mode, offsets, drum)
    if key not in self.samples:
      self.samples[key] = len(self.sampleData)
      self.sampleData.append(self.cache[key])
    return self.samples[key], self.cache[key]['looped']

  def process(self, index, seconds, mode, offsets, drum):
    s = self.src.shdr[index]
    so, eo, lso, leo, soc, eoc, lsoc, leoc = offsets
    a = s[1] + so + soc * 32768
    b = s[2] + eo + eoc * 32768
    ls = s[3] + lso + lsoc * 32768 - a
    le = s[4] + leo + leoc * 32768 - a
    rate, root = s[5], s[6]
    x = self.src.pool[a:b].astype(float)
    # silence before the sound
    looped = mode in (1, 3) and 0 <= ls < le <= len(x) and le - ls >= 8
    # the samples of the high notes are played for less time
    seconds *= min(1.6, max(0.5, 2 ** ((60 - root) / 30))) if not drum else 1
    cap = max(int(seconds * rate), 1024)
    decay = maximum = 0.0
    if looped and le <= cap * 1.15:
      x = x[:le]
    elif len(x) > cap * 1.15 or looped:
      y, nls, nle, nd, nm, quality = newLoop(x, rate, cap, (ls, le) if looped else None)
      if looped or (len(x) > cap * 1.3 and nd > 0):
        x, ls, le, decay, maximum, looped = y, nls, nle, nd, nm, True
      else:
        # noises: a longer part, faded
        cap = min(len(x), int(cap * 2))
        level = np.convolve(np.abs(x), np.ones(512) / 512, 'same')
        quiet = np.nonzero(level > level.max() * 0.006)[0]
        cap = min(cap, quiet[-1] + 1) if len(quiet) else cap
        x = x[:cap] * np.minimum(1, (cap - np.arange(cap)) / (cap * 0.4)) ** 1.5
        looped = False
    elif drum or not looped:
      level = np.convolve(np.abs(x), np.ones(512) / 512, 'same')
      quiet = np.nonzero(level > level.max() * 0.004)[0]
      if len(quiet):
        x = x[:quiet[-1] + 1]
        n = min(len(x), 400)
        x[-n:] *= np.linspace(1, 0, n)

    # sample rate
    want = min(self.maxRate, max(8000, bandwidth(x, rate) * 2.2))
    ratio = min(1.0, want / rate)
    if looped:
      loop = le - ls
      if loop * ratio < 16:
        ratio = min(1.0, 16 / loop)
      n = max(1, int(round(loop * ratio)))
      ratio = n / loop
      turns = int(np.ceil(1200 / loop)) + 1
      x = np.concatenate([x[:le]] + [x[ls:le]] * turns)
      y = resample(x, ratio)
      start = int(np.ceil(ls * ratio))
      y, ls, le = y[:start + n], start, start + n
    else:
      y = resample(x, ratio)
      ls = le = 0
    y = np.clip(np.round(y), -32767, 32767)
    return dict(name=s[0], x=y, rate=int(round(rate * ratio)), root=root, correction=s[7], ls=ls, le=le, type=s[9] & 15,
                decay=decay / ratio, maximum=maximum, looped=looped)

  def size(self):
    return sum(len(s['x']) * 33 // 32 + 32 for s in self.sampleData)

  def write(self, filename):
    table8 = np.array([round(32767.0 * 2.0 ** (-i / 4.0) / 127.0 * 256.0) for i in range(64)])
    pool, scales, shdr = bytearray(), bytearray(), b''
    for s in self.sampleData:
      x = s['x']
      n = len(x)
      blocks = -(-n // 32)
      p = np.concatenate([x, np.zeros(blocks * 32 - n)]).reshape(blocks, 32)
      peak = np.abs(p).max(1)
      limits = (table8 * 127) >> 8
      e = np.array([max(np.nonzero(limits >= q)[0].max(initial=0), 0) for q in peak])
      q = np.clip(np.round(p * 256.0 / table8[e][:, None]), -127, 127).astype(np.int8)
      start = len(pool)
      decay = min(65535, int(round(s['decay'] * 1048576)))
      if s['decay'] > 0:
        decay = max(1, decay)
      name = s['name'].split(b'\0')[0][:12].ljust(12, b'\0') + struct.pack('<HHI', decay, int(min(600, s['maximum']) * 100), len(scales))
      pool += q.tobytes()
      scales += bytes(e.astype(np.uint8))
      shdr += struct.pack('<20sIIIIIBbHH', name, start, start + n, start + s['ls'], start + s['le'], s['rate'], s['root'], s['correction'], 0, 0x4000 | s['type'])
    shdr += struct.pack('<20sIIIIIBbHH', b'EOS', 0, 0, 0, 0, 0, 0, 0, 0, 0)
    scales += b'\0' * (-len(scales) % 4)

    def lists(items, link):
      bag, mod, gen, first = b'', b'', b'', []
      for zones in items:
        first.append(len(bag) // 4)
        for g, m, target in zones:
          bag += struct.pack('<HH', len(gen) // 4, len(mod) // 10)
          order = sorted(g.items(), key=lambda i: {KEYRANGE: -2, VELRANGE: -1}.get(i[0], i[0]))
          for k, v in order:
            gen += struct.pack('<HH', k, v)
          if target is not None:
            gen += struct.pack('<HH', link, target)
          for x in m:
            mod += struct.pack('<HHhHH', *x)
      first.append(len(bag) // 4)
      bag += struct.pack('<HH', len(gen) // 4, len(mod) // 10)
      return first, bag, mod + bytes(10), gen + bytes(4)

    pf, pbag, pmod, pgen = lists([p[3] for p in self.presets], INSTRUMENT)
    nf, ibag, imod, igen = lists([i[1] for i in self.instrumentData], SAMPLEID)
    phdr = b''.join(struct.pack('<20sHHHIII', p[0], p[2], p[1], f, 0, 0, 0) for p, f in zip(self.presets, pf)) + struct.pack('<20sHHHIII', b'EOP', 0, 0, pf[-1], 0, 0, 0)
    inst = b''.join(struct.pack('<20sH', i[0], f) for i, f in zip(self.instrumentData, nf)) + struct.pack('<20sH', b'EOI', nf[-1])

    def chunk(tag, data):
      return tag + struct.pack('<I', len(data)) + data + b'\0' * (len(data) & 1)

    text = lambda s: s.encode() + b'\0' * (2 - len(s) % 2)
    info = b'INFO' + chunk(b'ifil', struct.pack('<HH', 2, 1)) + chunk(b'isng', text('EMU8000')) + chunk(b'INAM', text('General MIDI')) + \
           chunk(b'ICOP', text('Derived from MuseScore_General 0.2, MIT license: see LICENSE.md'))
    # the samples start at a multiple of 4
    head = 12 + 8 + len(info)
    sdta = b'sdta' + chunk(b'sb08', bytes(pool)) + chunk(b'sbsc', bytes(scales))
    pdta = b'pdta' + b''.join(chunk(t, d) for t, d in ((b'phdr', phdr), (b'pbag', pbag), (b'pmod', pmod), (b'pgen', pgen), (b'inst', inst),
                                                      (b'ibag', ibag), (b'imod', imod), (b'igen', igen), (b'shdr', shdr)))
    body = b'sfbk' + chunk(b'LIST', info) + chunk(b'LIST', sdta) + chunk(b'LIST', pdta)
    os.makedirs(os.path.dirname(filename), exist_ok=True)
    with open(filename, 'wb') as f:
      f.write(b'RIFF' + struct.pack('<I', len(body)) + body)
    print('%s: %d bytes, %d samples (%.2f MB), %d instruments, instrument data %d KB' %
          (os.path.basename(filename), len(body) + 8, len(self.sampleData), len(pool) / 1e6, len(self.instrumentData), len(pdta) // 1024))


def main():
  src = SF2(sys.argv[1])
  only = sys.argv[2:]
  for name, target, maxRate, spacing, kits in BANKS:
    if only and name not in only:
      continue
    # length of the samples for the wanted size
    lo, hi = 0.1, 4.0
    for i in range(7):
      scale = (lo * hi) ** 0.5
      b = Bank(src, scale, maxRate, spacing, kits)
      print('  length x %.3f: %.2f MB' % (scale, b.size() / 1e6), flush=True)
      if b.size() > target * 0.97:
        hi = scale
      else:
        lo = scale
    Bank(src, lo, maxRate, spacing, kits).write(os.path.join(HERE, '..', 'main', 'banks', name + '.sf2'))


if __name__ == '__main__':
  main()
