#!/usr/bin/env python3
#
# Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - www.fabgl.com
# Copyright (c) 2019-2026 Fabrizio Di Vittorio.
# All rights reserved.
#
# This file is part of FabGL Library.
# GPL v3, see the LICENSE file of the repository.
#
# Converts the programs of the Chip8 Community Archive (https://github.com/JohnEarnest/chip8Archive, every program
# released under Creative Commons 0) into the programs included in the CHIP-8 app:
#   ../main/programs/<name>.h : the ROM of each program as a C array
#   ../main/programs.h        : the table of the ROMs and the built in configurations of the launcher (one line per
#                               program, same format of /SD/chip8confs.txt: see main/CHIP8.cpp)
#
# The group (menu section) and the gamepad / cursor keys of each program are chosen here (GROUPS, PADS). Quirks,
# speed and colors come from the "options" of programs.json (Octo settings).
#
# Usage: python3 make_programs.py <chip8Archive directory>
#        (git clone https://github.com/JohnEarnest/chip8Archive)

import json
import os
import re
import sys


# group of each program (key of programs.json). Groups: see the "group" field in main/CHIP8.cpp
GROUPS = {
  'arcade': [
    'BadKaiJuJu', 'OctoPartyMix', 'blackrainbow', 'br8kout', 'chickenScratch', 'danm8ku', 'dinorun', 'dodge', 'down8',
    'flightrunner', 'flutterby', 'ghostEscape', 'horseyJump', 'mato8', 'mrworm', 'octogon', 'octopeg', 'octovore',
    'outlaw', 'piper', 'sens8tion', 'sk8', 'slipperyslope', 'snake', 'snek', 'spacejam', 'spaceracer', 'sub8',
    'superpong', 'supersquare', 'sweetcopter', 'turnover77', 'wonkypong',
  ],
  'action': [
    'DVN8', 'binding', 'carbon8', 'caveexplorer', 'eaty', 'garlicscape', 'glitchGhost', 'keshaWasNiiinja', 'knight',
    'octoma', 'rockto', 'skyward', 'superneatboy',
  ],
  'puzzle': [
    'RPS', 'chipcross', 'chipwar', 'civiliz8n', 'fuse', 'horseWorldOnline', 'knumberknower', 'masquer8', 'mastermind',
    'mini-lights-out', 'octorancher', 'ordinaryidlegarden', 'spockpaperscissors', 't8nks', 'tank', 'tombstontipp',
    'ultimatetictactoe', 'wdl',
  ],
  'story': [
    '8ceattourny_d1', '8ceattourny_d2', '8ceattourny_d3', 'anEveningToDieFor', 'businessiscontagious', 'expedition',
    'gradsim', 'keshaWasBiird', 'keshaWasBird', 'octoachip8story', 'petdog', 'redOctober',
  ],
  'music': [
    'jub8-1', 'jub8-2', 'jub8-3', 'jub8-4', 'jub8-5', 'jub8-6', 'superOctoTrackXO', 'tick',
  ],
  'demo': [
    '1dcell', 'chipquarium', 'mondrian', 'nokiatemplate', 'octojam1title', 'octojam2title', 'octojam3title',
    'octojam4title', 'octojam5title', 'octojam6title', 'octojam7title', 'octojam8title', 'octojam9title',
    'octojam10title', 'pumpkindressup', 'trucksimul8or',
  ],
  'tool': [
    'applejak', 'bulb', 'octopaint', 'squad',
  ],
}

GROUP_ORDER = ['arcade', 'action', 'puzzle', 'story', 'music', 'demo', 'tool']

# keypad keys (hex) of the cursor keys / gamepad: up, down, left, right, A, B, X, Y (default: DEFAULT_PAD, the Octo
# convention: 5 7 8 9 move, 6 and 4 action). Taken from the "howto" notes of the archive
DEFAULT_PAD = '5,8,7,9,6,4,1,C'
PADS = {
  'BadKaiJuJu':       '5,8,7,9,5,6,1,C',
  'binding':          '5,8,7,9,E,6,1,C',
  'chipquarium':      '5,8,7,9,E,6,1,C',
  'dinorun':          '5,8,7,9,5,6,1,C',
  'down8':            '5,8,7,9,5,6,1,C',
  'flutterby':        '5,8,7,9,5,8,1,C',
  'ghostEscape':      '0,8,7,9,0,6,1,C',
  'horseyJump':       '0,8,7,9,0,6,1,C',
  'jub8-1':           '2,3,1,C,1,C,2,3',
  'jub8-2':           '2,3,1,C,1,C,2,3',
  'jub8-3':           '2,3,1,C,1,C,2,3',
  'jub8-4':           '2,3,1,C,1,C,2,3',
  'jub8-5':           '2,3,1,C,1,C,2,3',
  'jub8-6':           '2,3,1,C,1,C,2,3',
  'keshaWasBiird':    '5,8,7,9,1,6,2,C',
  'keshaWasBird':     '5,8,7,9,1,6,2,C',
  'knight':           '5,8,7,9,6,4,D,C',
  'knumberknower':    '5,8,7,9,5,6,1,C',
  'octoma':           '5,8,7,9,6,4,1,C',
  'octopaint':        '5,8,7,9,F,4,2,3',
  'octovore':         '5,8,7,9,C,6,1,4',
  'sens8tion':        '2,8,4,6,5,1,3,7',
  'skyward':          '5,8,7,9,1,6,4,C',
  'sub8':             '5,8,7,9,D,6,1,C',
  'tank':             '5,8,7,9,E,6,1,C',
  'tick':             '5,8,7,9,A,6,1,C',
  'wonkypong':        '7,A,7,A,E,F,1,C',
}

# Octo defaults (options missing in programs.json)
OCTO_TICKRATE = 20
OCTO_COLORS   = {
  'backgroundColor': '#996600', 'fillColor': '#FFCC00', 'fillColor2': '#FF6600', 'blendColor': '#662200',
  'quietColor': '#000000', 'buzzColor': '#FFAA00',
}
COLOR_ORDER = ['backgroundColor', 'fillColor', 'fillColor2', 'blendColor', 'quietColor', 'buzzColor']

# Octo quirk option -> letter of the "quirks" tag (fabgl::CHIP8Quirks::fromLetters())
QUIRKS = [('logicQuirks', 'v'), ('shiftQuirks', 's'), ('loadStoreQuirks', 'l'), ('jumpQuirks', 'j'),
          ('clipQuirks', 'c'), ('vBlankQuirks', 'w')]


def isTrue(value):
  return value is True or str(value).lower() in ('true', '1')


def text(value, maxLen=250):
  # a value of the configurations file: no double quotes, one line, at most 256 characters
  value = re.sub(r'\s+', ' ', str(value)).replace('"', "'").strip()
  value = ''.join(c if 32 <= ord(c) < 127 else '?' for c in value)
  if len(value) > maxLen:
    value = value[:maxLen - 3].rstrip() + '...'
  return value


# CSS color names used by the archive
CSS_COLORS = {
  'black': '000000', 'white': 'FFFFFF', 'red': 'FF0000', 'gray': '808080', 'lightgray': 'D3D3D3', 'navy': '000080',
  'coral': 'FF7F50', 'aquamarine': '7FFFD4', 'hotpink': 'FF69B4', 'deeppink': 'FF1493', 'lavender': 'E6E6FA',
  'lightcyan': 'E0FFFF', 'powderblue': 'B0E0E6',
}


def color(value):
  value = str(value).strip()
  if value.lower() in CSS_COLORS:
    return CSS_COLORS[value.lower()]
  value = value.lstrip('#')
  if not re.match(r'^[0-9A-Fa-f]{3}([0-9A-Fa-f]{3})?$', value):
    sys.exit('unknown color %s' % value)
  if len(value) == 3:
    value = ''.join(c * 2 for c in value)
  return value.upper()


def ident(key):
  return 'prog_' + re.sub(r'[^A-Za-z0-9_]', '_', key)


def main():
  if len(sys.argv) != 2:
    print(__doc__ if __doc__ else 'usage: make_programs.py <chip8Archive directory>')
    sys.exit(1)
  archive = sys.argv[1]
  programs = json.load(open(os.path.join(archive, 'programs.json')))

  groupOf = {}
  for group, keys in GROUPS.items():
    for key in keys:
      if key in groupOf:
        sys.exit('%s is in two groups' % key)
      groupOf[key] = group
  missing = [k for k in programs if k not in groupOf]
  if missing:
    sys.exit('programs without group: %s' % ', '.join(missing))
  unknown = [k for k in groupOf if k not in programs]
  if unknown:
    sys.exit('unknown programs: %s' % ', '.join(unknown))

  here    = os.path.dirname(os.path.abspath(__file__))
  mainDir = os.path.join(here, '..', 'main')
  progDir = os.path.join(mainDir, 'programs')
  os.makedirs(progDir, exist_ok=True)
  for f in os.listdir(progDir):
    if f.endswith('.h'):
      os.remove(os.path.join(progDir, f))

  order = sorted(programs, key=lambda k: (GROUP_ORDER.index(groupOf[k]), programs[k]['title'].lower()))

  confLines = []
  total = 0
  for key in order:
    p    = programs[key]
    opts = p.get('options', {})
    rom  = open(os.path.join(archive, 'roms', key + '.ch8'), 'rb').read()
    total += len(rom)

    # ROM header
    lines = []
    for i in range(0, len(rom), 32):
      lines.append('  ' + ','.join('%d' % b for b in rom[i:i + 32]) + ',')
    with open(os.path.join(progDir, key + '.h'), 'w') as f:
      f.write('// %s - %s (%s)\n' % (text(p['title']), ', '.join(p['authors']), p.get('release', '')[:4]))
      f.write('// Chip8 Community Archive, Creative Commons 0. Generated by tools/make_programs.py\n')
      f.write('static const uint8_t %s[%d] = {\n%s\n};\n' % (ident(key), len(rom), '\n'.join(lines)))

    # configuration line
    tags = []
    tags.append(('desc', text(p['title'], 60)))
    tags.append(('group', groupOf[key]))
    tags.append(('prog', key))
    tags.append(('plat', p.get('platform', 'chip8')))
    tags.append(('ipf', str(int(opts.get('tickrate', OCTO_TICKRATE)))))
    quirks = ''.join(letter for name, letter in QUIRKS if isTrue(opts.get(name, False)))
    tags.append(('quirks', quirks if quirks else '-'))
    tags.append(('colors', ','.join(color(opts.get(c, OCTO_COLORS[c])) for c in COLOR_ORDER)))
    tags.append(('pad', PADS.get(key, DEFAULT_PAD)))
    tags.append(('author', text(', '.join(p['authors']), 80)))
    if p.get('release'):
      tags.append(('year', p['release'][:4]))
    if p.get('event'):
      tags.append(('event', text(p['event'], 40)))
    if p.get('desc'):
      tags.append(('info', text(p['desc'])))
    if p.get('howto'):
      tags.append(('howto', text(p['howto'])))
    confLines.append(tags)

  with open(os.path.join(mainDir, 'programs.h'), 'w') as f:
    f.write('// Programs included in the CHIP-8 app: the Chip8 Community Archive\n')
    f.write('// (https://github.com/JohnEarnest/chip8Archive), every program released under Creative Commons 0.\n')
    f.write('// Generated by tools/make_programs.py: do not edit.\n\n')
    f.write('#pragma once\n\n#include <stdint.h>\n\n')
    for key in order:
      f.write('#include "programs/%s.h"\n' % key)
    f.write('\n\nstruct IncludedProgram {\n  char const *    name;\n  uint8_t const * data;\n  int             size;\n};\n\n')
    f.write('static const IncludedProgram IncludedPrograms[] = {\n')
    for key in order:
      f.write('  { "%s", %s, sizeof(%s) },\n' % (key, ident(key), ident(key)))
    f.write('};\n\nstatic constexpr int IncludedProgramsCount = %d;\n\n\n' % len(order))
    # packed: every tag and value zero terminated, an empty tag ends a configuration; the strings are split after
    # each \0 so that a digit can't extend the escape, the literal's terminating zero ends the list
    f.write('// launcher configurations of the included programs (fabgl::MachineConf::setBuiltIn(), packed format)\n')
    f.write('static char const IncludedConfs[] =\n')
    for tags in confLines:
      esc = lambda v: v.replace('\\', '\\\\').replace('"', '\\"')
      f.write('  %s "\\0"\n' % ' '.join('"%s\\0" "%s\\0"' % (esc(t), esc(v)) for t, v in tags))
    f.write(';\n')

  print('%d programs, %d bytes' % (len(order), total))


if __name__ == '__main__':
  main()
