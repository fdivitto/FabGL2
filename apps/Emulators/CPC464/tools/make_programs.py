#!/usr/bin/env python3
#
# make_programs.py: programs included in the Amstrad CPC 464 emulator (menu "Included Programs")
#
# Writes main/programs.h and main/programs/*.h (tape images in CDT format, kept in flash) from:
#   programs/*.bas   original Locomotive BASIC programs (text). The lines at the top that start with # are properties:
#                    #title: #desc: #keys: (shown before running, optional) #joystick: 1 (cursor keys = joystick)
#   the free programs of other authors listed in TAPES (licenses and sources in programs/README.md): downloaded from the
#   sites of the authors (or read from a folder), checked with SHA-256, never changed
#
# usage: tools/make_programs.py [folder with the downloaded tapes] [--tapes DIR]
#   --tapes DIR   also writes every program as a .cdt file in DIR
#
# The BASIC programs are saved as text files (SAVE "name",A): the CPC converts the lines while it loads them.

import hashlib, io, os, re, sys, urllib.request, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
APP  = os.path.dirname(HERE)

RAW = 'https://raw.githubusercontent.com/'

# file, title, author, description, keys, joystick, URL ("!name" = file of a zip archive), SHA-256
TAPES = [
  ('redplanet', 'Red Planet', 'Salva Cantero', 'arcade adventure in a space base',
   'O, P: move   Q: jump   A: action   SPACE: shoot', False,
   RAW + 'salvakantero/RedPlanet_CPC/f662b5573aaa3c90a2f3eeee9213f8fc36e394a4/rplanet_EN.cdt', '4a95f8f6402ef328cb23b5b78d99afe99edc13e4d810e3edf93dc4dd1f78ebbd'),
  ('sorcerers', 'Sorcerers', 'Salva Cantero', 'duel of potions, for one or two players',
   'Player 1: W, A, S, D   Player 2: 5, 1, 2, 3   H: pause', False,
   RAW + 'salvakantero/Sorcerers_CPC/94831524bb6a97a9931e03b6eaf7b8835a74c822/sorcerers.cdt', '7de92d9ebdfa78e42651bdda7afc2e1a8bc00f38731384ff51c9e36f3af909b7'),
  ('redsea', 'Red Sea', 'Gameroid', 'pirates, sea and cannonballs: a shooter',
   'O, P: move   Q, A: gun   SPACE: shoot', False,
   RAW + 'shiryuko/redsea/1c17b8b5312f3a9f03b0667bed7a6c29ae7149f0/game/redsea/redsea.cdt', '478c091e6790e468e0b5383a5d40ad1ea4891f38525c4e28dc999108307d3518'),
  ('wrathmcpc', 'The Wrath of the MCPC', 'LambdaMikel', 'light cycles against the computer',
   'Cursor keys: steer   SPACE: teleport', True,
   RAW + 'lambdamikel/the-wrath-of-the-mcpc/24e8f1eee70c6399baaf7afe84bb946f0d1b7671/original/THE_WRATH_OF_THE_MCPC/cdt/WRATHJOY.CDT', '29bd4e13773b2820c3e3de9eeaf01036b64dc2e602da38d0f353e557a4c2c5c9'),
  ('diagnostics', 'Amstrad Diagnostics', 'Noel Llopis', 'tests of the RAM, ROM, keyboard and joystick',
   '', False,
   'https://github.com/llopis/amstrad-diagnostics/releases/download/v1.3/AmstradDiag.zip!AmstradDiag.cdt', '203775c28a3e35eb8cebcaf083eaea15637188e1044df33945676cebf8432ee7'),
]

OWN_AUTHOR = 'Fabrizio Di Vittorio'


def crc16(data):
  crc = 0xffff
  for b in data:
    crc ^= b << 8
    for _ in range(8):
      crc = ((crc << 1) ^ 0x1021 if crc & 0x8000 else crc << 1) & 0xffff
  return crc ^ 0xffff


# one record of the firmware (header or data): turbo speed data block of the CDT format, the pulses of SPEED WRITE 1
def tape_block(sync, data, pause):
  out = bytes([sync])
  for i in range(0, len(data), 256):
    segment = data[i:i + 256].ljust(256, b'\0')
    crc = crc16(segment)
    out += segment + bytes([crc >> 8, crc & 0xff])
  out += b'\xff\xff\xff\xff'
  w = lambda v: v.to_bytes(2, 'little')
  return b'\x11' + w(2334) + w(1167) + w(1167) + w(1167) + w(2334) + w(4096) + b'\x08' + w(pause) + len(out).to_bytes(3, 'little') + out


# a text file: blocks of 2 KB, each one with its header
def make_tape(name, text):
  data = text.replace('\n', '\r\n').encode('ascii') + b'\x1a'
  tape = b'ZXTape!\x1a\x01\x14'
  blocks = [data[i:i + 2048] for i in range(0, len(data), 2048)]
  for i, block in enumerate(blocks):
    last = i == len(blocks) - 1
    header = bytearray(64)
    header[0:16]  = name.upper()[:16].encode('ascii').ljust(16, b'\0')
    header[16]    = i + 1                               # block number
    header[17]    = 0xff if last else 0                 # last block
    header[18]    = 0x16                                # ASCII file
    header[19:21] = len(block).to_bytes(2, 'little')
    header[21:23] = (0x4000).to_bytes(2, 'little')      # ignored
    header[23]    = 0xff if i == 0 else 0               # first block
    header[24:26] = (0).to_bytes(2, 'little')
    tape += tape_block(0x2c, bytes(header), 16) + tape_block(0x16, block, 2500)
  return tape


def read_basic(path):
  props = {'title': '', 'desc': '', 'keys': '', 'joystick': '0'}
  lines = []
  last = 0
  for n, line in enumerate(open(path, encoding='ascii').read().splitlines()):
    m = re.match(r'#(\w+):\s*(.*)', line)
    if m:
      if m.group(1) not in props:
        sys.exit(f'{path}: unknown property {m.group(1)}')
      props[m.group(1)] = m.group(2).strip()
      continue
    if not line.strip():
      continue
    m = re.match(r'(\d+) ', line)
    if not m or int(m.group(1)) <= last:
      sys.exit(f'{path}:{n + 1}: wrong line number')
    last = int(m.group(1))
    if len(line) > 255:
      sys.exit(f'{path}:{n + 1}: longer than 255 characters')
    lines.append(line)
  # the destination of each jump must exist
  numbers = {int(l.split(' ')[0]) for l in lines}
  for l in lines:
    code = re.sub(r'"[^"]*"', '""', l)
    code = re.sub(r"'.*", '', code)
    for m in re.finditer(r'\b(?:GOTO|GOSUB|THEN|ELSE)\s*((?:\d+)(?:\s*,\s*\d+)*)', code):
      for d in m.group(1).split(','):
        if int(d) not in numbers:
          sys.exit(f'{path}: line {d} not found ({l})')
  if not props['title'] or not props['desc']:
    sys.exit(f'{path}: #title: and #desc: needed')
  return props, '\n'.join(lines) + '\n'


def get_tape(name, url, sha, folder):
  if folder:
    data = open(os.path.join(folder, name + '.cdt'), 'rb').read()
  else:
    url, _, member = url.partition('!')
    print('download', url)
    data = urllib.request.urlopen(url).read()
    if member:
      z = zipfile.ZipFile(io.BytesIO(data))
      data = z.read([n for n in z.namelist() if n.endswith(member)][0])
  if hashlib.sha256(data).hexdigest() != sha:
    sys.exit(f'{name}: wrong SHA-256')
  return data


def c_string(s):
  return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def write_header(name, comment, data):
  os.makedirs(os.path.join(APP, 'main', 'programs'), exist_ok=True)
  with open(os.path.join(APP, 'main', 'programs', name + '.h'), 'w') as f:
    f.write(f'// {comment}\n// file made by tools/make_programs.py: do not edit\n#pragma once\n\n')
    f.write(f'static const uint8_t program_{name}[{len(data)}] = {{\n')
    for i in range(0, len(data), 32):
      f.write(','.join(str(b) for b in data[i:i + 32]) + ',\n')
    f.write('};\n')


def main():
  args = sys.argv[1:]
  tapes_dir = None
  if '--tapes' in args:
    i = args.index('--tapes')
    tapes_dir = args[i + 1]
    del args[i:i + 2]
    os.makedirs(tapes_dir, exist_ok=True)
  folder = args[0] if args else None

  programs = []
  for name, title, author, desc, keys, joystick, url, sha in TAPES:
    data = get_tape(name, url, sha, folder)
    write_header(name, f'{title}, by {author}. Free program: license and source in programs/README.md', data)
    programs.append((name, title, author, desc, keys, joystick, data))

  for file in sorted(os.listdir(os.path.join(APP, 'programs'))):
    if not file.endswith('.bas'):
      continue
    props, text = read_basic(os.path.join(APP, 'programs', file))
    name = file[3:-4]
    data = make_tape(name, text)
    write_header(name, f'{props["title"]}, by {OWN_AUTHOR} (source: programs/{file})', data)
    programs.append((name, props['title'], OWN_AUTHOR, props['desc'], props['keys'], props['joystick'] == '1', data))

  with open(os.path.join(APP, 'main', 'programs.h'), 'w') as f:
    f.write('// Programs included in the emulator (tape images). File made by tools/make_programs.py: do not edit\n#pragma once\n\n')
    f.write('#include <stdint.h>\n\n')
    for p in programs:
      f.write(f'#include "programs/{p[0]}.h"\n')
    f.write('\n\nnamespace cpc {\n\n\nstruct IncludedProgram {\n  char const *    title;\n  char const *    author;\n')
    f.write('  char const *    description;\n  char const *    keys;        // shown before running\n')
    f.write('  bool            joystick;    // to be played with the cursor keys used as joystick\n')
    f.write('  uint8_t const * tape;        // CDT\n  int             size;\n};\n\n\n')
    f.write('static const IncludedProgram IncludedPrograms[] = {\n')
    for name, title, author, desc, keys, joystick, data in programs:
      for s in (title, author, desc, keys):
        if ';' in s:
          sys.exit(f'{name}: ";" not allowed (separator of the menu items)')
      f.write(f'  {{ {c_string(title)}, {c_string(author)}, {c_string(desc)},\n    {c_string(keys)}, {"true" if joystick else "false"}, program_{name}, {len(data)} }},\n')
    f.write('};\n\nstatic constexpr int IncludedProgramsCount = sizeof(IncludedPrograms) / sizeof(IncludedProgram);\n\n\n}   // namespace cpc\n')

  for p in programs:
    print(f'{p[1]:24} {len(p[6]):6} bytes')
    if tapes_dir:
      open(os.path.join(tapes_dir, p[0] + '.cdt'), 'wb').write(p[6])
  print(len(programs), 'programs,', sum(len(p[6]) for p in programs), 'bytes')


main()
