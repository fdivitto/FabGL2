#!/usr/bin/env python3
"""
Writes the original songs included in SongPlayer (no other file needed):

  main/songs/night_drive.mid, corner_cafe.mid   General MIDI, with markers and lyrics
  main/songs/copper_sky.mod, pocket_robot.mod   Amiga modules, with synthesized samples

The other songs (*.mid) come from the Mutopia Project: see main/songs/README.md.
"""

import math
import os
import random
import struct

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'main', 'songs')
AUTHOR = 'Fabrizio Di Vittorio'


######################################################################################################################
# MIDI

DIV = 480


def vlq(n):
  b = [n & 127]
  n >>= 7
  while n:
    b.append(128 | (n & 127))
    n >>= 7
  return bytes(b[::-1])


class Track:
  def __init__(self, name, channel=None, program=0, volume=100, pan=64, reverb=40, chorus=0):
    self.ev = [(0, 0, b'\xff\x03' + vlq(len(name)) + name.encode())]
    self.ch = channel
    if channel is not None:
      self.ev.append((0, 1, bytes([0xC0 | channel, program])))
      for c, v in ((7, volume), (10, pan), (91, reverb), (93, chorus)):
        self.cc(0, c, v)

  def cc(self, beat, control, value):
    self.ev.append((int(beat * DIV), 2, bytes([0xB0 | self.ch, control, value])))

  def meta(self, beat, kind, text):
    t = text.encode()
    self.ev.append((int(beat * DIV), 0, bytes([255, kind]) + vlq(len(t)) + t))

  def note(self, beat, length, key, velocity, human=0):
    t = max(0, int(beat * DIV) + random.randint(-human, human))
    v = max(1, min(127, int(velocity + random.randint(-human // 2, human // 2))))
    self.ev.append((t, 4, bytes([0x90 | self.ch, key, v])))
    self.ev.append((t + max(1, int(length * DIV) - 4), 3, bytes([0x80 | self.ch, key, 0])))

  def bytes(self):
    out, t = b'', 0
    for e in sorted(self.ev, key=lambda e: (e[0], e[1])):
      out += vlq(e[0] - t) + e[2]
      t = e[0]
    out += b'\0\xff\x2f\0'
    return b'MTrk' + struct.pack('>I', len(out)) + out


def writeMIDI(name, tracks):
  with open(os.path.join(OUT, name), 'wb') as f:
    f.write(b'MThd' + struct.pack('>IHHH', 6, 1, len(tracks), DIV) + b''.join(t.bytes() for t in tracks))


def conductor(title, bpm, beats):
  t = Track(title)
  t.meta(0, 2, '(c) 2026 ' + AUTHOR)
  t.ev.append((0, 0, b'\xff\x51\x03' + int(60e6 / bpm).to_bytes(3, 'big')))
  t.ev.append((0, 0, b'\xff\x58\x04' + bytes([beats, 2, 24, 8])))
  return t


CHORDS = {'': (0, 4, 7), 'm': (0, 3, 7), 'm7': (0, 3, 7, 10), 'maj7': (0, 4, 7, 11), '7': (0, 4, 7, 10), 'm9': (0, 3, 7, 10, 14),
          'm7b5': (0, 3, 6, 10), '9': (0, 4, 7, 10, 14), '6': (0, 4, 7, 9)}
NAMES = {'C': 0, 'C#': 1, 'Db': 1, 'D': 2, 'Eb': 3, 'E': 4, 'F': 5, 'F#': 6, 'G': 7, 'Ab': 8, 'A': 9, 'Bb': 10, 'B': 11}


def chord(name):
  n = 2 if name[1:2] in ('b', '#') else 1
  return NAMES[name[:n]], CHORDS[name[n:]]


def voicing(name, low):
  """Notes of the chord from "low" up"""
  root, notes = chord(name)
  return sorted(low + (root + n - low) % 12 for n in notes)


def nightDrive():
  random.seed(4)
  c    = conductor('Night Drive', 112, 4)
  drum = Track('Drums', 9, 0, 112, reverb=30)
  bass = Track('Synth Bass', 0, 38, 104, reverb=0)
  pad  = Track('Warm Pad', 1, 89, 82, 54, 70, 40)
  arp  = Track('Arpeggio', 2, 81, 62, 84, 60, 30)
  lead = Track('Lead', 3, 80, 78, 64, 70, 30)
  gtr  = Track('Clean Guitar', 4, 27, 74, 40, 50, 50)
  bell = Track('Music Box', 5, 10, 66, 90, 80, 20)
  strs = Track('Strings', 6, 48, 80, 70, 80)

  A = ['Am', 'F', 'C', 'G'] * 2
  B = ['F', 'G', 'Am', 'Am', 'F', 'G', 'C', 'E']
  C = ['Dm', 'Am', 'Bb', 'F', 'Dm', 'Am', 'E', 'E']
  parts = [('Intro', A, 'i'), ('Verse', A, 'v'), ('Chorus', B, 'c'), ('Verse 2', A, 'w'), ('Chorus 2', B, 'c'), ('Bridge', C, 'b'),
           ('Final Chorus', B, 'f'), ('Outro', A[:4], 'o')]
  # melodies: (beat, length, note)
  verse = [(0, 1.5, 76), (1.5, .5, 74), (2, 1, 72), (3, 1, 69), (4, 2.5, 72), (7, .5, 69), (7.5, .5, 72), (8, 1.5, 76), (9.5, .5, 79), (10, 2, 76),
           (12, 1.5, 74), (13.5, .5, 72), (14, 2, 71)]
  chorus = [(0, 1, 81), (1, 1, 79), (2, 1.5, 77), (3.5, .5, 76), (4, 1, 79), (5, 1, 77), (6, 1.5, 74), (7.5, .5, 71), (8, 3, 72), (11.5, .5, 74), (12, 3.5, 76),
            (16, 1, 81), (17, 1, 79), (18, 1.5, 77), (19.5, .5, 81), (20, 1, 83), (21, 1, 79), (22, 2, 74), (24, 3, 84), (27, 1, 83), (28, 2, 80), (30, 2, 76)]
  words = ['City ', 'lights ', 'are ', 'fall', 'ing, ', 'miles ', 'and ', 'miles ', 'to ', 'go, ', 'hold ', 'the ', 'wheel, ',
           'I ', 'hear ', 'you ', 'call', 'ing, ', 'soft ', 'and ', 'slow, ', 'ra', 'di', 'o.']
  bar = 0
  for title, chords, kind in parts:
    c.meta(bar * 4, 6, title)
    for i, name in enumerate(chords):
      b = (bar + i) * 4
      root, notes = chord(name)
      low = 33 + (root - 9) % 12
      # pad, always
      for n in voicing(name, 55):
        pad.note(b, 4, n, 70 if kind != 'c' else 84)
      if kind in 'vwcf':
        for s in range(8):
          bass.note(b + s * .5, .42, low + (12 if s in (3, 6) else 0), 104 if s % 2 == 0 else 88)
      elif kind in 'bo':
        bass.note(b, 3.5, low, 96)
      if kind != 'b':
        v = voicing(name, 60)
        pattern = [v[0], v[1], v[2], v[1] + 12, v[2], v[1], v[0] + 12, v[2]]
        for s in range(16):
          arp.note(b + s * .25, .2, pattern[s % 8] + (12 if kind in 'cf' and s >= 8 else 0), 70 + (18 if s % 4 == 0 else 0), 3)
      if kind in 'wb':
        for s, d in ((0, .9), (1.5, .4), (2.5, .4), (3, .8)):
          for j, n in enumerate(voicing(name, 52)):
            gtr.note(b + s + j * .015, d, n, 76, 6)
      if kind in 'cfb':
        for n in voicing(name, 67):
          strs.note(b, 4, n, 80)
      if kind in 'iof':
        v = voicing(name, 72)
        for s, n in enumerate((v[2], v[1], v[0], v[1])):
          bell.note(b + s, 1, n + (12 if s == 0 else 0), 78, 4)
      # drums
      if kind in 'vwcf':
        for s in (0, 2) if kind in 'vw' else (0, 1, 2, 3):
          drum.note(b + s, .2, 36, 112)
        drum.note(b + 2.5, .2, 36, 92)
        for s in (1, 3):
          drum.note(b + s, .2, 38, 110)
          if kind in 'cf':
            drum.note(b + s, .2, 39, 78)
        for s in range(8):
          drum.note(b + s * .5, .2, 46 if kind in 'cf' and s % 2 else 42, 84 if s % 2 == 0 else 62, 4)
      elif kind == 'b':
        for s in range(8):
          drum.note(b + s * .5, .2, 44 if s % 2 else 51, 70, 4)
        drum.note(b, .2, 36, 96)
      elif kind == 'i' and i >= 4:
        for s in range(16):
          drum.note(b + s * .25, .1, 42, 36 + i * 6 + (14 if s % 4 == 0 else 0), 3)
      if i == len(chords) - 1 and kind != 'o':
        # fill
        for s, k in enumerate((38, 38, 48, 48, 47, 45, 43, 41)):
          drum.note(b + 2 + s * .25, .2, k, 88 + s * 4, 3)
        drum.note(b + 4, 1, 49, 112)
    b = bar * 4
    if kind in 'vw':
      for k in (0, 16):
        for t, d, n in verse:
          if k == 0 or t < 12:
            lead.note(b + k + t, d * .95, n, 92, 4)
        if k == 16:
          lead.note(b + 28, 3, 74, 92)
      if kind == 'v':
        for (t, d, n), w in zip(verse + [(16 + t, d, n) for t, d, n in verse], words):
          c.meta(b + t, 5, w)
    if kind in 'cf':
      for t, d, n in chorus:
        lead.note(b + t, d * .95, n, 104, 4)
        if kind == 'f':
          strs.note(b + t, d * .95, n - 12, 92)
    bar += len(chords)
  b = bar * 4
  c.meta(b, 6, 'End')
  for n in (57, 60, 64, 69):
    pad.note(b, 4, n, 76)
  bass.note(b, 4, 33, 96)
  drum.note(b, 2, 49, 96)
  writeMIDI('night_drive.mid', [c, drum, bass, pad, arp, lead, gtr, bell, strs])


def cornerCafe():
  random.seed(11)
  c     = conductor('Corner Cafe', 132, 4)
  drum  = Track('Drums', 9, 0, 100, reverb=45)
  bass  = Track('Upright Bass', 0, 32, 112, reverb=25)
  piano = Track('Piano', 1, 0, 92, 50, 45)
  gtr   = Track('Nylon Guitar', 2, 24, 84, 84, 45)
  sax   = Track('Tenor Sax', 3, 66, 96, 60, 60)
  vibes = Track('Vibraphone', 4, 11, 84, 78, 60)
  flute = Track('Flute', 5, 73, 84, 70, 70)

  A = ['Dm9', 'G9', 'Cmaj7', 'Am7', 'Dm9', 'G9', 'Cmaj7', 'Cmaj7']
  B = ['Fmaj7', 'F6', 'Em7', 'A7', 'Dm7', 'G7', 'Cmaj7', 'A7']
  headA = [(0, 1.5, 77), (1.5, .5, 76), (2.5, 1.5, 72), (4, 1.5, 74), (5.5, .5, 71), (6.5, 1.5, 69), (8, 2.5, 71), (11, .5, 67), (11.5, .5, 71), (12, 3, 72),
           (16, 1.5, 77), (17.5, .5, 79), (18.5, 1.5, 81), (20, 1, 79), (21, .5, 77), (21.5, 1.5, 74), (24, 4, 76)]
  headB = [(0, 2, 81), (2.5, .5, 79), (3, 1, 77), (4, 1.5, 76), (5.5, 1.5, 74), (8, 1.5, 79), (9.5, .5, 78), (10, 2, 79), (12, 1, 81), (13, 1, 79), (14, 1.5, 73),
           (16, 1.5, 77), (17.5, .5, 76), (18, 2, 74), (20, 1.5, 71), (21.5, 2, 74), (24, 3.5, 76), (29, .5, 73), (29.5, .5, 76), (30, 2, 79)]
  scale = [0, 2, 4, 5, 7, 9, 11]
  parts = [('Intro', A[:4], None), ('Theme', A, 's'), ('Theme B', B, 's'), ('Vibes Solo', A, 'V'), ('Flute Solo', B, 'F'), ('Theme Again', A, 'x'), ('Coda', ['Dm9', 'G9', 'Cmaj7', 'Cmaj7'], None)]
  bar = 0
  for title, chords, kind in parts:
    c.meta(bar * 4, 6, title)
    for i, name in enumerate(chords):
      b = (bar + i) * 4
      root, notes = chord(name)
      low = 28 + (root - 4) % 12
      fifth = low + (6 if 'b5' in name else 7)
      for t, d, n in ((0, 1.4, low), (1.5, .45, fifth), (2, 1.4, fifth), (3.5, .45, low + 12)):
        bass.note(b + t, d, n, 96, 6)
      v = voicing(name, 53)
      for t, d in ((0, .4), (1.5, .4), (2.5, .4), (3.5, .6)) if i % 2 == 0 else ((.5, .4), (1.5, .4), (3, .9)):
        for n in v:
          gtr.note(b + t, d, n, 70, 7)
      if kind != 'V':
        for n in voicing(name, 58)[1:]:
          piano.note(b + (1 if i % 2 else 0), 1.6, n, 58, 8)
      # bossa nova
      for s in range(8):
        drum.note(b + s * .5, .2, 42, 62 if s % 2 == 0 else 46, 6)
      for t in (0, 1.5, 2, 3.5):
        drum.note(b + t, .2, 36, 74, 6)
      for t in (0, 1.5, 3) if i % 2 == 0 else (1, 2.5):
        drum.note(b + t, .2, 37, 82, 5)
      if kind in 'Vx' if kind else False:
        drum.note(b + 1, .2, 70, 50, 6)
      if kind in ('V', 'F'):
        # improvised on the scale and on the notes of the chord
        t, n = 0.0, 76 + random.randint(-3, 3)
        while t < 4:
          d = random.choice((.5, .5, .5, 1, 1, 1.5))
          if random.random() < .82:
            if t in (0, 2):
              n = min((k for k in range(65, 90) if (k - root) % 12 in [x % 12 for x in notes]), key=lambda k: abs(k - n) + random.random())
            else:
              n = min((k for k in range(65, 90) if k % 12 in scale and k != n), key=lambda k: abs(k - n - random.choice((-2, 2, 3))) + random.random())
            (vibes if kind == 'V' else flute).note(b + t, min(d, 4 - t) * .92, n, 88, 10)
          t += d
    if kind in ('s', 'x'):
      for t, d, n in headB if chords is B else headA:
        sax.note(bar * 4 + t, d * .93, n - 12, 96, 8)
        if kind == 'x':
          flute.note(bar * 4 + t, d * .93, n, 76, 8)
    bar += len(chords)
  for k, n in enumerate((36, 52, 59, 62, 67, 74)):
    piano.note(bar * 4 + k * .08, 4, n, 72)
  bass.note(bar * 4, 4, 36, 92)
  drum.note(bar * 4, 2, 51, 70)
  c.meta(bar * 4, 6, 'End')
  writeMIDI('corner_cafe.mid', [c, drum, bass, piano, gtr, sax, vibes, flute])


######################################################################################################################
# MOD

PERIODS = [856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453, 428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
           214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113]
RATE = 8287.0        # of C-2


def sample(length, f, peak=0.95, loop=0):
  x = [f(i / RATE, i) for i in range(length)]
  m = max(max(abs(v) for v in x), 1e-6)
  b = bytes(int(round(v / m * 127 * peak)) & 255 for v in x)
  return b + b'\0' * (len(b) & 1), loop


def saw(p):
  return 2 * (p % 1) - 1


def kit():
  r = random.Random(7)
  noise = [r.uniform(-1, 1) for _ in range(20000)]
  tau = 2 * math.pi
  low = lambda k: lambda i: sum(noise[i + j] for j in range(k)) / k
  smooth = low(3)
  c2 = RATE / 32         # a cycle of 32 samples: C-2 of the module is 259 Hz
  s = {}
  s['kick']  = sample(2400, lambda t, i: math.sin(tau * (50 * t + 9 * (1 - math.exp(-t * 32)))) * math.exp(-t * 11) + (.3 * noise[i] if i < 30 else 0))
  s['snare'] = sample(2200, lambda t, i: .5 * math.sin(tau * 185 * t) * math.exp(-t * 26) + .8 * smooth(i) * math.exp(-t * 17))
  s['hat']   = sample(700, lambda t, i: (noise[i] - noise[i + 1]) * math.exp(-t * 65))
  s['open']  = sample(2600, lambda t, i: (noise[i] - noise[i + 1]) * math.exp(-t * 11))
  s['bass']  = sample(4096, lambda t, i: sum(math.sin(tau * c2 / 4 * k * t) / k * math.exp(-t * (2 + k * 1.6)) for k in range(1, 12)), .95, 0)
  def cycle(f):
    # 32 samples cycles, 64 cycles with a slow modulation: the loop closes exactly
    return sample(2048, lambda t, i: f(i / 32, i / 2048), .95, 2048)
  s['lead']  = cycle(lambda p, u: 1 if p % 1 < .5 + .3 * math.sin(tau * u) else -1)
  s['pad']   = cycle(lambda p, u: sum(math.sin(tau * k * p + math.sin(tau * u) * k * .3) / k for k in range(1, 7)) + .6 * math.sin(tau * (p + u)))
  s['pluck'] = sample(4096, lambda t, i: sum(math.sin(tau * c2 * k * t) / k * math.exp(-t * (4 + k * 3)) for k in range(1, 14)))
  s['bell']  = sample(5000, lambda t, i: math.sin(tau * c2 * t + 2.2 * math.exp(-t * 6) * math.sin(tau * c2 * 3.5 * t)) * math.exp(-t * 5))
  def triad(third):
    return sample(4608, lambda t, i: sum(saw(c2 * q * t) for q in (1, third, 1.5)) * math.exp(-t * 3.2) * min(1, i / 20))
  s['minor'] = triad(1.2)
  s['major'] = triad(1.25)
  return s


NOTE = {n: i for i, n in enumerate(('C-', 'C#', 'D-', 'D#', 'E-', 'F-', 'F#', 'G-', 'G#', 'A-', 'A#', 'B-'))}


class Module:
  def __init__(self, title, samples, volumes):
    self.title, self.samples = title, samples
    self.names = list(samples)
    self.volumes = volumes
    self.patterns, self.orders = [], []

  def pattern(self):
    p = [[(0, 0, 0, 0)] * 4 for _ in range(64)]
    self.patterns.append(p)
    return p

  def put(self, p, row, ch, note=None, name=None, fx=0, par=0):
    """note: semitones from C-1"""
    s = self.names.index(name) + 1 if name else 0
    p[row][ch] = (s, PERIODS[note] if note is not None else 0, fx, par)

  def write(self, filename):
    out = self.title.encode().ljust(20, b'\0')
    credits = ['', 'Original module of', 'FabGL SongPlayer', '', 'by', AUTHOR, '', 'www.fabglib.org']
    data = b''
    for i in range(31):
      if i < len(self.names):
        n = self.names[i]
        d, loop = self.samples[n]
        out += n.encode().ljust(22, b'\0') + struct.pack('>HBBHH', len(d) // 2, 0, self.volumes.get(n, 64), 0, loop // 2 if loop else 1)
        data += d
      else:
        j = i - len(self.names)
        out += (credits[j] if j < len(credits) else '').encode().ljust(22, b'\0') + struct.pack('>HBBHH', 0, 0, 0, 0, 1)
    out += bytes([len(self.orders), 127]) + bytes(self.orders).ljust(128, b'\0') + b'M.K.'
    for p in self.patterns:
      for row in p:
        for s, period, fx, par in row:
          out += bytes([(s & 0xF0) | (period >> 8), period & 255, ((s & 15) << 4) | fx, par])
    with open(os.path.join(OUT, filename), 'wb') as f:
      f.write(out + data)


def copperSky():
  m = Module('copper sky', {k: v for k, v in kit().items()}, dict(kick=64, snare=54, hat=26, open=26, bass=60, lead=30, pad=34, pluck=44, bell=40, minor=32, major=32))
  # Am F C G, Dm Am F G: (root, minor)
  prog1 = [(9, 1), (5, 0), (0, 0), (7, 0)]
  prog2 = [(2, 1), (9, 1), (5, 0), (7, 0)]
  tune1 = [(0, 28), (6, 26), (8, 24), (12, 21), (16, 24), (22, 21), (24, 17), (28, 19), (32, 28), (38, 26), (40, 24), (44, 31), (48, 26), (54, 24), (56, 23), (60, 19)]
  tune2 = [(0, 29), (4, 28), (8, 26), (12, 24), (16, 28), (24, 24), (28, 21), (32, 24), (36, 26), (40, 29), (44, 33), (48, 31), (56, 26), (60, 23)]

  def rhythm(p, prog, level):
    for bar, (root, minor) in enumerate(prog):
      r = bar * 16
      for s in range(16):
        if level and s % 4 == 0 and (s % 8 == 0 or level > 1):
          m.put(p, r + s, 0, 12, 'kick')
        if level and s % 8 == 4:
          m.put(p, r + s, 0, 12, 'snare')
        elif level and s % 4 == 2:
          m.put(p, r + s, 0, 12, 'open' if level > 1 else 'hat', 0xC, 26)
        elif level > 1 and s % 2 == 1 and s % 4 == 3:
          m.put(p, r + s, 0, 12, 'hat', 0xC, 14)
      for s, o in ((0, 0), (3, 0), (6, 12), (8, 0), (11, 0), (14, 7)):
        n = root + o
        m.put(p, r + s, 1, n if n < 24 else n - 12, 'bass')
      m.put(p, r, 2, root + 12 if root < 9 else root, 'minor' if minor else 'major')
      m.put(p, r + 6, 2, root + 12 if root < 9 else root, 'minor' if minor else 'major', 0xC, 20)
      m.put(p, r + 10, 2, root + 12 if root < 9 else root, 'minor' if minor else 'major', 0xC, 26)

  def melody(p, tune, name, vibrato):
    for i, (row, n) in enumerate(tune):
      m.put(p, row, 3, n, name)
      end = tune[i + 1][0] if i + 1 < len(tune) else 64
      for r in range(row + 1, end):
        if r - row >= 3 and vibrato:
          m.put(p, r, 3, fx=4, par=0x53 if r - row == 3 else 0)
        elif r == end - 1:
          m.put(p, r, 3, fx=0xA, par=0x03)

  # intro: arpeggios
  p = m.pattern()
  m.put(p, 0, 0, 12, 'open', 0xF, 0x7D)
  for bar, (root, minor) in enumerate(prog1):
    for s in range(0, 16, 2):
      k = (0, 7, 12, 3 if minor else 4, 7, 12, 7, 3 if minor else 4)[s // 2]
      n = root + 12 + k
      m.put(p, bar * 16 + s, 3, n if n < 36 else n - 12, 'pluck')
      if s % 4 == 0:
        m.put(p, bar * 16 + s + 1, 2, n if n < 36 else n - 12, 'pluck', 0xC, 16)
    m.put(p, bar * 16, 1, root, 'bass')
  a, b, c, d = m.pattern(), m.pattern(), m.pattern(), m.pattern()
  rhythm(a, prog1, 1)
  for row, n in tune1[::2]:
    m.put(a, row, 3, n, 'bell')
  rhythm(b, prog1, 2)
  melody(b, tune1, 'lead', True)
  rhythm(c, prog2, 2)
  melody(c, tune2, 'lead', True)
  rhythm(d, prog2, 1)
  for bar, (root, minor) in enumerate(prog2):
    for s in range(0, 16, 1):
      if s % 2 == 0:
        m.put(d, bar * 16 + s, 3, root + 12, 'pad' if s % 4 == 0 else None, 0, 0x37 if minor else 0x47)
      else:
        m.put(d, bar * 16 + s, 3, fx=0, par=0x37 if minor else 0x47)
  e = m.pattern()
  m.put(e, 0, 0, 12, 'kick')
  m.put(e, 0, 1, 9, 'bass')
  m.put(e, 0, 2, 9, 'minor')
  m.put(e, 0, 3, 33, 'bell')
  for r in range(16, 40):
    m.put(e, r, 3, fx=0xA, par=2)
  m.put(e, 47, 0, fx=0xD, par=0)
  m.orders = [0, 0, 1, 1, 2, 2, 3, 3, 4, 2, 2, 3, 3, 5]
  m.write('copper_sky.mod')


def pocketRobot():
  m = Module('pocket robot', {k: v for k, v in kit().items() if k not in ('minor', 'major', 'pad')}, dict(kick=60, snare=48, hat=22, open=24, bass=56, lead=26, pluck=40, bell=42))
  # C major pentatonic, funny: slides, retriggers, cuts
  bassline = [0, None, 0, None, 7, None, 9, 10] * 2
  roots = [0, 0, 5, 7]

  def base(p, breaks):
    m.put(p, 0, 0, 12, 'kick', 0xF, 5)
    for bar, root in enumerate(roots):
      r = bar * 16
      for s in range(16):
        if s in (0, 6, 10):
          if r + s:
            m.put(p, r + s, 0, 12, 'kick')
        elif s in (4, 12):
          m.put(p, r + s, 0, 12, 'snare')
        elif s % 2 == 0:
          m.put(p, r + s, 0, 12, 'hat')
        elif s == 15 and breaks:
          m.put(p, r + s, 0, 12, 'snare', 0xE, 0x92)
      for s, n in enumerate(bassline):
        if n is not None:
          m.put(p, r + s, 1, root + n, 'bass')
        elif s % 4 == 3:
          m.put(p, r + s, 1, fx=0xE, par=0xC2)

  tune = [(0, 24), (2, 28), (4, 31), (7, 33), (8, 31), (12, 28), (16, 24), (18, 28), (20, 31), (23, 28), (24, 26), (32, 29), (34, 33), (36, 29), (39, 33), (40, 31), (44, 28),
          (48, 26), (50, 28), (52, 29), (54, 26), (56, 31), (60, 23)]
  p0, p1, p2, p3 = m.pattern(), m.pattern(), m.pattern(), m.pattern()
  base(p0, False)
  for bar, root in enumerate(roots):
    for s in (2, 5, 10, 13):
      n = root + 12 + (4 if s in (2, 10) else 7)
      m.put(p0, bar * 16 + s, 2, n, 'pluck')
  for p in (p1, p2):
    base(p, True)
    for i, (row, n) in enumerate(tune):
      if p is p2 and i % 4 == 3:
        m.put(p, row, 3, n, 'lead', 3, 0x18)      # slides to the note
        m.put(p, row + 1, 3, fx=3, par=0x18)
      else:
        m.put(p, row, 3, n, 'lead' if p is p2 else 'bell')
      if p is p2 and row + 2 < 64 and not any(r in (row + 1, row + 2) for r, _ in tune):
        m.put(p, row + 2, 3, fx=0xA, par=4)
    for bar, root in enumerate(roots):
      for s in (2, 5, 10, 13):
        m.put(p, bar * 16 + s, 2, root + 12 + (4 if s in (2, 10) else 7), 'pluck')
  # robot voice: portamento and tremolo
  m.put(p3, 0, 0, 12, 'kick')
  for bar in range(4):
    r = bar * 16
    m.put(p3, r, 1, roots[bar], 'bass')
    m.put(p3, r + 8, 0, 12, 'snare')
    m.put(p3, r, 3, 12 + roots[bar], 'lead')
    for s in range(1, 6):
      m.put(p3, r + s, 3, fx=1, par=0x0C)
    for s in range(6, 11):
      m.put(p3, r + s, 3, fx=2, par=0x0C)
    for s in range(11, 15):
      m.put(p3, r + s, 3, fx=7, par=0x8C)
    m.put(p3, r + 15, 3, fx=0xE, par=0xC3)
    for s in range(0, 16, 4):
      m.put(p3, r + s, 2, 24 + roots[bar] - (12 if roots[bar] > 11 else 0), 'pluck', 0xE, 0xD3)
  m.orders = [0, 0, 1, 1, 2, 2, 3, 1, 2, 2, 0]
  m.write('pocket_robot.mod')


os.makedirs(OUT, exist_ok=True)
nightDrive()
cornerCafe()
copperSky()
pocketRobot()
