#!/usr/bin/env python3
#
# Builds the tutorials of SongPlayer (apps/Music/SongPlayer): docs/songplayer/SongPlayer_Tutorial.pdf (English) and
# docs/songplayer/SongPlayer_Tutorial_it.pdf (Italian). Sources in docs/songplayer:
#   tutorial/NN_*.html        chapters, same rules as the FabGL2 tutorial (tools/build_tutorial.py)
#   player.cpp                complete program of the chapter for programmers, inserted in the place of @@PROGRAM@@
#   it/                       the Italian translation: tutorial/ (same files, sections, tables, images), player.cpp (same code,
#                             translated comments), cover.html, songplayer_it.css
#   cover.html, songplayer.css, images/ (used by both)
#
# The Italian tutorial must follow the English one: it/sources_en.sha256 holds the hashes of the English sources translated.
# After updating the Italian files record the new state with --translated.
#
# Usage:
#   tools/build_songplayer_docs.py                # checks, builds the two PDFs, updates sources.sha256
#   tools/build_songplayer_docs.py --check        # checks only
#   tools/build_songplayer_docs.py --hash         # print the hash of the sources (used by tools/build_docs.sh)
#   tools/build_songplayer_docs.py --html         # also keep the assembled HTML files (build_docs/songplayer)
#   tools/build_songplayer_docs.py --translated   # the Italian translation is up to date
#
# Requirements: those of tools/build_tutorial.py.

import concurrent.futures
import hashlib
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_tutorial as bt

ROOT      = bt.ROOT
DOCDIR    = os.path.join(ROOT, "docs", "songplayer")
ITDIR     = os.path.join(DOCDIR, "it")
HASHFILE  = os.path.join(DOCDIR, "sources.sha256")
TRANSHASH = os.path.join(ITDIR, "sources_en.sha256")
WORKDIR   = os.path.join(ROOT, "build_docs", "songplayer")

LANGS = {
  "en": {"dir": DOCDIR, "css": [], "out": os.path.join(DOCDIR, "SongPlayer_Tutorial.pdf"), "title": "SongPlayer Tutorial"},
  "it": {"dir": ITDIR, "css": [os.path.join(ITDIR, "songplayer_it.css")], "out": os.path.join(DOCDIR, "SongPlayer_Tutorial_it.pdf"),
         "title": "Tutorial di SongPlayer"},
}


def read(*path):
  return open(os.path.join(*path), encoding="utf-8").read()


def chapters(folder):
  return sorted(f for f in os.listdir(os.path.join(folder, "tutorial")) if f.endswith(".html"))


def fileHash(path):
  return hashlib.sha256(open(path, "rb").read().replace(b"\r\n", b"\n")).hexdigest()


def englishSources():
  return [os.path.join(DOCDIR, "cover.html"), os.path.join(DOCDIR, "player.cpp")] + [os.path.join(DOCDIR, "tutorial", f) for f in chapters(DOCDIR)]


def sourcesHash():
  files = [os.path.abspath(__file__), os.path.join(ROOT, "tools", "build_tutorial.py"), bt.CSS]
  for base, dirs, names in sorted(os.walk(DOCDIR)):
    dirs.sort()
    files += [os.path.join(base, n) for n in sorted(names) if not n.startswith(".") and not n.endswith(".pdf") and os.path.join(base, n) != HASHFILE]
  # screenshots of the app
  files += [os.path.join(ROOT, i) for i in sorted({i for f in chapters(DOCDIR) for i in re.findall(r'src="(apps/[^"]+)"', read(DOCDIR, "tutorial", f))})]
  h = hashlib.sha256()
  for f in files:
    h.update(os.path.relpath(f, ROOT).encode())
    h.update(open(f, "rb").read().replace(b"\r\n", b"\n"))
  return h.hexdigest()


def code(text):
  """a program without comments, spaces and texts"""
  return [l for l in (re.sub(r"\s+", " ", re.sub(r'"[^"]*"', '""', re.sub(r"//.*", "", l))).strip() for l in text.split("\n")) if l]


def check():
  problems = []
  a, b = chapters(DOCDIR), chapters(ITDIR)
  if a != b:
    problems.append("different chapters: %s" % sorted(set(a) ^ set(b)))
  for f in sorted(set(a) & set(b)):
    x, y = read(DOCDIR, "tutorial", f), read(ITDIR, "tutorial", f)
    for what in ("<h1>", "<h2>", "<h3>", "<pre", "<table", "<tr>", "<li>", "<p>", "<p class", 'class="steps"', 'class="note"', 'class="tip"', 'class="warn"'):
      if x.count(what) != y.count(what):
        problems.append("it/tutorial/%s: %d %s, the English file has %d" % (f, y.count(what), what, x.count(what)))
    for what in (r'src="([^"]+)"', r'<span class="btn">(.*?)</span>', r"<kbd>(.*?)</kbd>"):
      if re.findall(what, x) != re.findall(what, y):
        problems.append("it/tutorial/%s: different %s" % (f, sorted(set(re.findall(what, x)) ^ set(re.findall(what, y))) or "order of " + what))
    for src in re.findall(r'src="([^"]+)"', x):
      if not os.path.exists(os.path.join(ROOT, src)):
        problems.append("%s: image not found: %s" % (f, src))
  if code(read(DOCDIR, "player.cpp")) != code(read(ITDIR, "player.cpp")):
    problems.append("it/player.cpp: code different from the English one")
  recorded = dict(reversed(l.strip().split("  ", 1)) for l in open(TRANSHASH)) if os.path.exists(TRANSHASH) else {}
  changed = [os.path.relpath(p, ROOT) for p in englishSources() if recorded.get(os.path.relpath(p, ROOT)) != fileHash(p)]
  if changed:
    problems.append("English sources changed after the Italian translation (update docs/songplayer/it, then run "
                    "tools/build_songplayer_docs.py --translated): %s" % ", ".join(changed))
  if problems:
    bt.fail("%d problems\n  %s" % (len(problems), "\n  ".join(problems)))


def build(lang):
  L = LANGS[lang]
  src = os.path.join(WORKDIR, "src_" + lang)
  shutil.rmtree(src, ignore_errors=True)
  os.makedirs(src)
  for f in chapters(L["dir"]):
    text = read(L["dir"], "tutorial", f).replace("@@PROGRAM@@", read(L["dir"], "player.cpp").strip())
    open(os.path.join(src, f), "w", encoding="utf-8").write(text)
  bt.build({"srcdir": src, "css": [bt.CSS, os.path.join(DOCDIR, "songplayer.css")] + L["css"], "cover": os.path.join(L["dir"], "cover.html"), "out": L["out"],
            "title": L["title"], "lang": lang, "version": bt.projectVersion(), "workdir": os.path.join(WORKDIR, lang)}, "--html" in sys.argv)


def main():
  if "--hash" in sys.argv:
    print(sourcesHash())
    return
  if "--translated" in sys.argv:
    with open(TRANSHASH, "w") as f:
      for p in englishSources():
        f.write("%s  %s\n" % (fileHash(p), os.path.relpath(p, ROOT)))
    print("Updated %s" % os.path.relpath(TRANSHASH, ROOT))
    return
  check()
  if "--check" in sys.argv:
    return
  with concurrent.futures.ThreadPoolExecutor(2) as pool:
    list(pool.map(build, LANGS))
  open(HASHFILE, "w").write(sourcesHash() + "\n")
  print("Updated %s" % os.path.relpath(HASHFILE, ROOT))


if __name__ == "__main__":
  main()
