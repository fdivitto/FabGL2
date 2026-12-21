#!/usr/bin/env python3
#
# Builds the FabBASIC manual, docs/fabbasic/FabBASIC_Manual.pdf: a tutorial (HTML chapters in
# docs/fabbasic/tutorial) followed by the reference of the language and of every command and function
# (docs/fabbasic/reference/*.ref, format described above writeReference()) and an index.
#
# It also builds the Italian translation, docs/fabbasic/FabBASIC_Manuale.pdf, from docs/fabbasic/it (same file
# names and format: tutorial/, reference/, cover.html, plus fabbasic_it.css). The translation must follow the English
# manual: docs/fabbasic/it/sources_en.sha256 holds the hashes of the English sources it was translated from, and the
# build fails when an English file changed after that (or when the two versions differ in files, entries, examples,
# programs or sections). Update the Italian files, then record the new state with --translated.
#
# Run it after every change of FabBASIC (language, commands, help, examples): tools/build_docs.sh refuses to run
# when the sources changed after the last build (hash in docs/fabbasic/sources.sha256).
#
# Before printing, every program of the tutorial (<pre class="bas prog">), every example of the reference and every
# example of the app is compiled by the interpreter on the host (tools/fabbasic_check.cpp, built with c++), with the
# library commands as stubs; tutorial programs marked <pre class="bas prog run"> and reference examples followed by
# "output:" are also run (they must not depend on the library commands) and their output must match the text.
# The build fails when a keyword, command or function of the interpreter has no entry in the reference or is missing
# from the help of the IDE (apps/Developing/FabBASIC/main/help.h, the quick reference inside the app).
#
# The PDF is printed by tools/build_tutorial.py (Google Chrome headless, poppler): same requirements, plus a C++
# compiler (clang++ or g++).
#
# Usage:
#   tools/build_basic_docs.py             # check the programs, build the PDF, update the sources hash
#   tools/build_basic_docs.py --check     # only check the programs, the reference and the help
#   tools/build_basic_docs.py --hash      # print the sources hash (used by tools/build_docs.sh)
#   tools/build_basic_docs.py --html      # also keep the assembled HTML files (build_docs/fabbasic)
#   tools/build_basic_docs.py --translated  # the Italian translation is up to date: record the English hashes

import hashlib
import html
import os
import re
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_tutorial as bt

ROOT      = bt.ROOT
SCRIPTING = os.path.join(ROOT, "components", "fabgl", "src", "scripting")
APPDIR    = os.path.join(ROOT, "apps", "Developing", "FabBASIC")
HELP      = os.path.join(APPDIR, "main", "help.h")
EXAMPLES  = os.path.join(APPDIR, "examples")
DOCDIR    = os.path.join(ROOT, "docs", "fabbasic")
TUTSRC    = os.path.join(DOCDIR, "tutorial")
HASHFILE  = os.path.join(DOCDIR, "sources.sha256")
WORKDIR   = os.path.join(ROOT, "build_docs", "fabbasic")
CHECKER   = os.path.join(ROOT, "tools", "fabbasic_check.cpp")

REFSRC    = os.path.join(DOCDIR, "reference")
MANUAL_PDF = os.path.join(DOCDIR, "FabBASIC_Manual.pdf")
ITDIR     = os.path.join(DOCDIR, "it")
TRANSHASH = os.path.join(ITDIR, "sources_en.sha256")

# the manuals: sources and the words written by this script
LANGS = {
  "en": {"tut": TUTSRC, "ref": REFSRC, "cover": os.path.join(DOCDIR, "cover.html"), "css": [], "out": MANUAL_PDF,
         "title": "FabBASIC Manual", "label": "",
         "example": "Example", "see": "See also", "page": "p.", "index": "Index", "symbols": "Symbols",
         "indexText": "Keywords, statements, commands and functions, with the page of their entry in the reference."},
  "it": {"tut": os.path.join(ITDIR, "tutorial"), "ref": os.path.join(ITDIR, "reference"),
         "cover": os.path.join(ITDIR, "cover.html"), "css": [os.path.join(ITDIR, "fabbasic_it.css")],
         "out": os.path.join(DOCDIR, "FabBASIC_Manuale.pdf"), "title": "Manuale FabBASIC", "label": "it/",
         "example": "Esempio", "see": "Vedi anche", "page": "pag.", "index": "Indice analitico", "symbols": "Simboli",
         "indexText": "Parole chiave, istruzioni, comandi e funzioni, con la pagina della loro voce nel riferimento."},
}


def fail(msg):
  sys.stderr.write("ERROR: %s\n" % msg)
  sys.exit(1)


# ------------------------------------------------------------------------------------------------------------
# names of the language, read from the sources

def readNames():
  core = open(os.path.join(SCRIPTING, "fabbasic.cpp"), encoding="utf-8").read()
  rt   = open(os.path.join(SCRIPTING, "basicruntime.cpp"), encoding="utf-8").read()
  m = re.search(r"Keywords\[K_COUNT\]\s*=\s*\{(.*?)\};", core, re.S)
  keywords = re.findall(r'"(\w+)"', m.group(1))
  m = re.search(r"ContextWords\[\]\s*=\s*\{(.*?)\};", core, re.S)
  context  = re.findall(r'"(\w+)"', m.group(1))
  coreNatives = re.findall(r'addNative\("(\w+)"', core)
  rtNatives   = []                        # (name, min, max, flags text)
  for m in re.finditer(r'\{\s*"(\w+)",\s*N::\w+,\s*(-?\d+),\s*(-?\d+),\s*([\w |]+)\}', rt):
    rtNatives.append((m.group(1), int(m.group(2)), int(m.group(3)), m.group(4)))
  m = re.search(r"VarTypeNames\[\]\s*=\s*\{(.*?)\};", core, re.S)
  types    = re.findall(r'"(\w+)"', m.group(1))
  if not keywords or not types or not coreNatives or not rtNatives:
    fail("cannot read the keywords / natives from the sources")
  return keywords, context, types, coreNatives, rtNatives


# ------------------------------------------------------------------------------------------------------------
# help of the IDE: every name of the interpreter must be in it (it is the quick reference inside the app)

def checkHelp(names, natives):
  # commands and functions must be in the code lines (their syntax) or, like the colors, in a list "name (number)";
  # the other words may be in the text
  text = open(HELP, encoding="utf-8").read().split('R"FABBASIC(', 1)[1]
  upper = lambda s: set(w.upper() for w in re.findall(r"[A-Za-z]\w*", s))
  code  = re.sub(r"'.*", "", re.sub(r'"[^"\n]*"', '""', text))
  words = upper(code) | set(w.upper() for w in re.findall(r"(\w+) \(\d+\)", text))
  words |= upper(text) - set(n.upper() for n in natives)
  missing = sorted(n for n in names if n not in words)
  if missing:
    fail("names not described in the help of the IDE (apps/Developing/FabBASIC/main/help.h): %s" %
         ", ".join(missing))


# ------------------------------------------------------------------------------------------------------------
# reference: docs/fabbasic/reference/*.ref -> HTML chapters
#
# Format of a .ref file (one or more chapters):
#   = Chapter title                     chapter (h1)
#   == Section title                    section (h2, in the table of contents)
#   ### NAME, NAME2 ...                 entry: the names (keywords, commands, functions) it describes, indexed
#   syntax: ABS(number) -> number       syntax lines of the entry: the words of the language are written in capitals
#                                       here and printed in lower case, bold; the other words are printed in italic
#                                       (values to replace)
#   example:                            a program, the following lines indented by 2 spaces; it is compiled when
#                                       the manual is built
#   output:                             the output of the example above (indented by 2 spaces): the example is
#                                       run and its output must be the same
#   see: NAME, NAME                     cross references (with page numbers)
# In the text and in the programs the words of the language are always in lower case, `if`; only the titles use
# capitals.
#   other lines                         text: paragraphs separated by blank lines, "- " list items, "| a | b |"
#                                       table rows (the first is the header), "> " a tip box; inline `code`,
#                                       **bold**, -> arrow

def slug(name):
  s = re.sub(r"[^a-z0-9#]+", "-", name.lower().replace("#", "-file")).strip("-")
  return s if re.search(r"[a-z0-9]", s) else "op-" + "-".join("%x" % ord(c) for c in name if not c.isspace())


def inline(text):
  t = html.escape(text, quote=False)
  t = re.sub(r"`([^`]+)`", lambda m: "<code>%s</code>" % m.group(1), t)
  t = re.sub(r"\*\*([^*]+)\*\*", r"<b>\1</b>", t)
  return t.replace("-&gt;", "&rarr;")


TOKEN_SYN = re.compile(r'"[^"\n]*"|(?<![\w"])\'[^\n]*|[A-Za-z_]\w*|&[hb]\w+|\d+(?:\.\d+)?(?:[eE][-+]?\d+)?')


def syntaxHTML(line, names):
  out, pos = [], 0
  esc = lambda s: html.escape(s, quote=False)
  for m in TOKEN_SYN.finditer(line):
    out.append(esc(line[pos:m.start()]))
    t = m.group(0)
    if t[0] in "\"'":
      out.append(bt.span("st" if t[0] == '"' else "cm", t))
    elif t.isupper() and t in names:
      out.append(bt.span("kw", t.lower()))
    elif t[0].isalpha() or t[0] == "_":
      out.append("<i>%s</i>" % t)
    else:
      out.append(esc(t))
    pos = m.end()
  out.append(esc(line[pos:]))
  return "".join(out).replace("-&gt;", "&rarr;")


def lowerName(item, names):
  """name of an entry as it is written in a program: END IF -> end if"""
  if item in ("&H", "&B"):
    return item.lower()
  return re.sub(r"[A-Z]\w*", lambda m: m.group(0).lower() if m.group(0) in names else m.group(0), item)


class RefChapter:
  def __init__(self, path, names, W=LANGS["en"]):
    self.path  = path
    self.names = names
    self.W     = W
    self.lines = open(path, encoding="utf-8").read().split("\n")

  def block(self, i):
    """indented block from line i: (text, next line)"""
    out = []
    while i < len(self.lines) and (self.lines[i].startswith("  ") or self.lines[i].strip() == ""):
      out.append(self.lines[i][2:])
      i += 1
    while out and out[-1].strip() == "":
      out.pop()
      i -= 1
    while i < len(self.lines) and self.lines[i].strip() == "":
      i += 1
    return "\n".join(out), i

  def parse(self):
    """HTML, entries {item: id}, examples [(label, code, output)]"""
    out, entries, examples, prose = [], {}, [], []
    label = os.path.relpath(self.path, ROOT)

    def flush():
      blocks = []                      # [kind, [texts]]: kind p, tip, li, tr
      for l in prose:
        cur = blocks[-1] if blocks else None
        if not l.strip():
          blocks.append(None)
        elif l.startswith("- "):
          if cur and cur[0] == "li":
            cur[1].append(l[2:].strip())
          else:
            blocks.append(["li", [l[2:].strip()]])
        elif l.startswith("|"):
          if cur and cur[0] == "tr":
            cur[1].append(l.strip())
          else:
            blocks.append(["tr", [l.strip()]])
        elif l.startswith("> "):
          if cur and cur[0] == "tip":
            cur[1][-1] += " " + l[2:].strip()
          else:
            blocks.append(["tip", [l[2:].strip()]])
        elif cur and cur[0] in ("p", "tip", "li"):
          cur[1][-1] += " " + l.strip()
        else:
          blocks.append(["p", [l.strip()]])
      for blk in blocks:
        if blk is None:
          continue
        k, t = blk
        if k == "p":
          out.append("<p>%s</p>" % inline(t[0]))
        elif k == "tip":
          out.append('<div class="tip"><p>%s</p></div>' % inline(t[0]))
        elif k == "li":
          out.append("<ul>%s</ul>" % "".join("<li>%s</li>" % inline(x) for x in t))
        else:
          rows = [[c.strip() for c in x.strip("|").split("|")] for x in t]
          head = "".join("<th>%s</th>" % inline(c) for c in rows[0])
          body = "".join("<tr>%s</tr>" % "".join("<td>%s</td>" % inline(c) for c in r) for r in rows[1:])
          out.append('<table class="compact"><thead><tr>%s</tr></thead><tbody>%s</tbody></table>' % (head, body))
      prose.clear()

    inChapter = inEntry = False
    i = 0
    while i < len(self.lines):
      line = self.lines[i]
      lineno = i + 1
      if line.startswith("= "):
        flush()
        if inEntry:
          out.append("</div>")
          inEntry = False
        if inChapter:
          out.append("</section>")
        out.append('<section class="chapter"><h1>%s</h1>' % inline(line[2:].strip()))
        inChapter = True
        i += 1
      elif line.startswith("== "):
        flush()
        if inEntry:
          out.append("</div>")
          inEntry = False
        out.append("<h2>%s</h2>" % inline(line[3:].strip()))
        i += 1
      elif line.startswith("### "):
        flush()
        if inEntry:
          out.append("</div>")
        items = [x.strip() for x in line[4:].split(",") if x.strip()]
        marks = ""
        for it in items:
          if it in entries:
            fail("%s:%d: %s already has an entry" % (label, lineno, it))
          entries[it] = "ix-" + slug(it)
          marks += '<span class="pm">@@%s@@</span>' % entries[it]
        out.append('<div class="entry"><h3>%s%s</h3>' % (marks, ", ".join(html.escape(x) for x in items)))
        inEntry = True
        i += 1
      elif line.startswith("syntax:"):
        flush()
        syn = []
        while i < len(self.lines) and self.lines[i].startswith("syntax:"):
          syn.append(syntaxHTML(self.lines[i][7:].removeprefix(" ").rstrip(), self.names))
          i += 1
        out.append('<div class="syntax">%s</div>' % "<br>".join(syn))
      elif line.rstrip() == "example:":
        flush()
        code, i = self.block(i + 1)
        if not code.strip():
          fail("%s:%d: empty example" % (label, lineno))
        output = None
        if i < len(self.lines) and self.lines[i].rstrip() == "output:":
          output, i = self.block(i + 1)
        examples.append(("%s:%d" % (label, lineno), code + "\n", output))
        out.append('<div class="codecap">%s</div><pre class="bas">%s</pre>' % (self.W["example"], code))
        if output is not None:
          out.append('<pre class="output">%s</pre>' % output)
      elif line.startswith("see:"):
        flush()
        refs = [x.strip() for x in line[4:].split(",") if x.strip()]
        out.append('<p class="see">%s: %s</p>' % (self.W["see"], ", ".join(
          '<b>%s</b> <span class="sp">%s&nbsp;{{PAGE:ix-%s}}</span>' % (html.escape(lowerName(r, self.names)),
                                                                     self.W["page"], slug(r)) for r in refs)))
        self.seeRefs = getattr(self, "seeRefs", []) + [(lineno, r) for r in refs]
        i += 1
      else:
        prose.append(line)
        i += 1
    flush()
    if inEntry:
      out.append("</div>")
    if inChapter:
      out.append("</section>")
    return "\n".join(out), entries, examples


def writeReference(names, srcdir, W=LANGS["en"]):
  """generates the reference chapters into srcdir; returns (entries {item: id}, examples)"""
  files = sorted(f for f in os.listdir(W["ref"]) if f.endswith(".ref"))
  if not files:
    fail("no reference chapters in %s" % W["ref"])
  entries, examples, chapters, seeRefs = {}, [], [], []
  for f in files:
    ch = RefChapter(os.path.join(W["ref"], f), names, W)
    text, e, ex = ch.parse()
    for k in e:
      if k in entries:
        fail("%s: %s already has an entry" % (f, k))
    entries.update(e)
    examples += ex
    chapters.append(text)
    seeRefs += [(f, l, r) for l, r in getattr(ch, "seeRefs", [])]

  # every name of the interpreter must have an entry (alone or in a multi-word item such as END IF)
  covered = set()
  for it in entries:
    covered |= set(re.findall(r"[A-Z][A-Z0-9_]*", it))
  missing = sorted(set(names) - covered)
  if missing:
    fail("names without an entry in the reference (%s): %s" % (os.path.relpath(W["ref"], ROOT), ", ".join(missing)))
  for f, l, r in seeRefs:
    if r not in entries:
      fail("%sreference/%s:%d: \"see: %s\" has no entry" % (W["label"], f, l, r))

  # index
  rows, letter = [], None
  # symbols (operators, punctuation) first in one group, then the names by initial
  group = lambda n: n[0].upper() if n[0].isalpha() else W["symbols"]
  for name in sorted(entries, key=lambda n: (n[0].isalpha(), n.upper())):
    if group(name) != letter:
      letter = group(name)
      rows.append('<div class="ix-letter">%s</div>' % letter)
    rows.append('<div class="ix"><span>%s</span><span class="tp">{{PAGE:%s}}</span></div>' %
                (html.escape(lowerName(name, names)), entries[name]))
  index = ('<section class="appendix"><h1>%s</h1><p>%s</p><div class="index">%s</div></section>' %
           (W["index"], W["indexText"], "\n".join(rows)))

  for i, c in enumerate(chapters):
    open(os.path.join(srcdir, "41_%02d.html" % (i + 1)), "w", encoding="utf-8").write(c)
  open(os.path.join(srcdir, "90_index.html"), "w", encoding="utf-8").write(index)
  return entries, examples


def assembleManual(names, lang):
  """the sources of a manual: tutorial chapters + reference + index; returns (srcdir, entries, examples)"""
  W = LANGS[lang]
  srcdir = os.path.join(WORKDIR, "manual_src" + ("" if lang == "en" else "_" + lang))
  if os.path.exists(srcdir):
    shutil.rmtree(srcdir)
  os.makedirs(srcdir)
  for f in os.listdir(W["tut"]):
    if f.endswith(".html"):
      shutil.copy(os.path.join(W["tut"], f), srcdir)
  entries, examples = writeReference(names, srcdir, W)
  return srcdir, entries, examples


# ------------------------------------------------------------------------------------------------------------
# Italian translation: same structure as the English manual, translated from the current English sources

def englishSources():
  files = [os.path.join(TUTSRC, f) for f in sorted(os.listdir(TUTSRC)) if f.endswith(".html")]
  files += [os.path.join(REFSRC, f) for f in sorted(os.listdir(REFSRC)) if f.endswith(".ref")]
  files.append(os.path.join(DOCDIR, "cover.html"))
  return files


def fileHash(path):
  return hashlib.sha256(open(path, "rb").read().replace(b"\r\n", b"\n")).hexdigest()


def italianOf(path):
  return os.path.join(ITDIR, os.path.relpath(path, DOCDIR))


def recordTranslation():
  with open(TRANSHASH, "w") as f:
    for p in englishSources():
      f.write("%s  %s\n" % (fileHash(p), os.path.relpath(p, DOCDIR)))
  print("Updated %s" % os.path.relpath(TRANSHASH, ROOT))


def checkTranslation(enEntries, itEntries):
  problems = []
  # files: one Italian file for each English one, and no others
  for p in englishSources():
    if not os.path.exists(italianOf(p)):
      problems.append("%s: no Italian translation (%s)" % (os.path.relpath(p, ROOT), os.path.relpath(italianOf(p), ROOT)))
  for sub, ext in (("tutorial", ".html"), ("reference", ".ref")):
    for f in sorted(os.listdir(os.path.join(ITDIR, sub))):
      if f.endswith(ext) and not os.path.exists(os.path.join(DOCDIR, sub, f)):
        problems.append("docs/fabbasic/it/%s/%s: no English original" % (sub, f))
  # structure: sections, programs, outputs, entries and examples of each file
  count = lambda text, rx: len(re.findall(rx, text, re.M))
  for p in englishSources():
    q = italianOf(p)
    if not os.path.exists(q):
      continue
    a, b = open(p, encoding="utf-8").read(), open(q, encoding="utf-8").read()
    for what, rx in (("chapters", r"<h1>|^= "), ("sections", r"<h2>|^== "), ("entries", r"^### "),
                     ("programs", r'<pre class="bas prog'), ("run programs", r'<pre class="bas prog run'),
                     ("outputs", r'<pre class="output"|^output:'), ("examples", r"^example:"),
                     ("parts", r'<section class="part"'), ("images", r"<img ")):
      if count(a, rx) != count(b, rx):
        problems.append("%s: %d %s, the English file has %d" % (os.path.relpath(q, ROOT), count(b, rx), what, count(a, rx)))
  # same entries in the same order: the names of the language must be the same, the words of the text (Numbers,
  # DIM (arrays)...) are translated
  key = lambda item: re.sub(r"\s+", " ", re.sub(r"\b\w*[a-z]\w*\b", "", item)).strip()
  en, it = [key(e) for e in enEntries], [key(e) for e in itEntries]
  if en != it:
    k = next((i for i in range(min(len(en), len(it))) if en[i] != it[i]), min(len(en), len(it)))
    problems.append("entries of the Italian reference differ from the English ones at entry %d: %s / %s" %
                    (k + 1, list(enEntries)[k] if k < len(en) else "-", list(itEntries)[k] if k < len(it) else "-"))
  # English files changed after the translation
  recorded = {}
  if os.path.exists(TRANSHASH):
    for line in open(TRANSHASH):
      h, _, name = line.strip().partition("  ")
      recorded[name] = h
  changed = [os.path.relpath(p, DOCDIR) for p in englishSources() if recorded.get(os.path.relpath(p, DOCDIR)) != fileHash(p)]
  if changed:
    problems.append("English sources changed after the Italian translation (update docs/fabbasic/it, then run "
                    "tools/build_basic_docs.py --translated): %s" % ", ".join(changed))
  if problems:
    fail("Italian manual not in sync with the English one:\n  " + "\n  ".join(problems))


# ------------------------------------------------------------------------------------------------------------
# program check

def buildChecker():
  exe = os.path.join(WORKDIR, "fabbasic_check")
  srcs = [CHECKER, os.path.join(SCRIPTING, "fabbasic.cpp"), os.path.join(SCRIPTING, "fabbasic.h")]
  if os.path.exists(exe) and all(os.path.getmtime(exe) > os.path.getmtime(s) for s in srcs):
    return exe
  cxx = os.environ.get("CXX") or shutil.which("clang++") or shutil.which("g++")
  if not cxx:
    fail("no C++ compiler found (clang++ or g++, or set CXX)")
  cmd = [cxx, "-std=gnu++17", "-O1", "-DFABBASIC_HOST", "-I" + SCRIPTING, CHECKER,
         os.path.join(SCRIPTING, "fabbasic.cpp"), "-o", exe]
  r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
  if r.returncode != 0:
    fail("cannot build the checker:\n" + r.stdout.decode(errors="replace")[-3000:])
  return exe


def shadowedNames(source, names):
  """variables with the name of a keyword or native (allowed for the natives, but confusing in a manual)"""
  code = re.sub(r'"[^"\n]*"', '""', source)
  code = re.sub(r"'.*", "", code)
  code = re.sub(r"(?im)(^|:)\s*REM\b.*", "", code)
  code = re.sub(r"(?ims)^\s*type\s+\w+\s*$.*?^\s*end\s+type\b", "", code)          # fields can have any name
  code = re.sub(r"(?i)\bref\s+(?=\w)(?!in\b)", "", code)                             # foreach ref v, sub Name(ref x)
  found = re.findall(r"(?im)(?:^|:|\bthen\b|\belse\b|\blet\b)\s*(\w+)\s*(?:[-+*/&]?=)", code)
  found += re.findall(r"(?i)\bfor\s+(\w+)\s*=", code)
  for a, b in re.findall(r"(?i)\bforeach\s+(\w+)\s*(?:,\s*(\w+)\s*)?in\b", code):
    found += [a, b]
  for lst in re.findall(r"(?im)\b(?:dim|redim|local|const|read|(?:sub|function)\s+\w+\s*\()([^:\n]*)", code):
    lst = re.sub(r"[(\[][^()\[\]]*[)\]]", "", lst)
    found += re.findall(r"(?:^|,)\s*(\w+)", lst)
  return sorted(set(w for w in found if w.upper() in names))


def checkPrograms(rtNatives, names, refExamples, tutDirs):
  os.makedirs(WORKDIR, exist_ok=True)
  exe = buildChecker()
  nat = os.path.join(WORKDIR, "natives.txt")
  with open(nat, "w") as f:
    for name, mn, mx, flags in rtNatives:
      fl = (1 if "BasicFunction" in flags else 0) | (2 if "BasicStatement" in flags else 0) | \
           (3 if "BasicBoth" in flags else 0) | (4 if "BasicUsesScreen" in flags else 0) | \
           (8 if "BasicUsesGraphics" in flags else 0)
      f.write("%s %d %d %d\n" % (name, mn, mx, fl))

  progs = []           # (label, source, run, expected output or None)
  for tutdir in tutDirs:
    for f in sorted(os.listdir(tutdir)):
      if not f.endswith(".html"):
        continue
      text = open(os.path.join(tutdir, f), encoding="utf-8").read()
      for m in re.finditer(r'<pre class="bas prog( run)?">(.*?)</pre>(\s*<pre class="output">(.*?)</pre>)?', text, re.S):
        line = text[:m.start()].count("\n") + 1
        expected = m.group(4).strip("\n") if m.group(3) and m.group(1) else None
        progs.append(("%s:%d" % (os.path.relpath(os.path.join(tutdir, f), DOCDIR), line),
                      m.group(2).strip("\n") + "\n", bool(m.group(1)), expected))
  for label, code, output in refExamples:
    progs.append((label, code, output is not None, output))
  for f in sorted(os.listdir(EXAMPLES)):
    if f.endswith(".bas"):
      progs.append(("examples/" + f, open(os.path.join(EXAMPLES, f), encoding="utf-8").read(), False, None))

  errors = 0
  tmp = os.path.join(WORKDIR, "prog.bas")
  rundir = os.path.join(WORKDIR, "run")          # current folder of the programs (files they create)
  if os.path.exists(rundir):
    shutil.rmtree(rundir)
  os.makedirs(rundir)
  for label, src, run, expected in progs:
    if not label.startswith("examples/") and shadowedNames(src, names):
      errors += 1
      sys.stderr.write("%s: names of keywords or commands used as variables: %s\n" %
                       (label, ", ".join(shadowedNames(src, names))))
      continue
    open(tmp, "w", encoding="utf-8").write(src)
    args = [exe] + ([] if run else ["-c"]) + [tmp, nat]
    r = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=60,
                       cwd=rundir)
    out = r.stdout.decode(errors="replace")
    if r.returncode != 0:
      errors += 1
      sys.stderr.write("%s: %s\n" % (label, out.strip().split("\n")[-1]))
    elif expected is not None and "\n".join(l.rstrip() for l in out.strip("\n").split("\n")) != \
                                  "\n".join(l.rstrip() for l in expected.split("\n")):
      errors += 1
      sys.stderr.write("%s: the output differs from the text:\n%s\n" % (label, out))
  if errors:
    fail("%d programs do not compile or run" % errors)
  print("Checked %d programs (%d run, %d outputs compared)" %
        (len(progs), sum(1 for p in progs if p[2]), sum(1 for p in progs if p[3] is not None)))


# ------------------------------------------------------------------------------------------------------------
# sources hash: build_docs.sh compares it with HASHFILE

def sourcesHash():
  files = [os.path.join(SCRIPTING, f) for f in ("fabbasic.h", "fabbasic.cpp", "basicruntime.h", "basicruntime.cpp")]
  files += [HELP, os.path.abspath(__file__), CHECKER]
  files += [os.path.join(ROOT, "tools", "build_tutorial.py"), os.path.join(ROOT, "docs", "tutorial", "tutorial.css")]
  files += [os.path.join(EXAMPLES, f) for f in sorted(os.listdir(EXAMPLES)) if f.endswith(".bas")]
  files += [os.path.join(TUTSRC, f) for f in sorted(os.listdir(TUTSRC)) if f.endswith(".html")]
  files += [os.path.join(REFSRC, f) for f in sorted(os.listdir(REFSRC)) if f.endswith(".ref")]
  files += [os.path.join(DOCDIR, f) for f in sorted(os.listdir(DOCDIR)) if f.endswith((".html", ".css"))]
  for sub in ("tutorial", "reference", ""):
    d = os.path.join(ITDIR, sub)
    files += [os.path.join(d, f) for f in sorted(os.listdir(d)) if f.endswith((".html", ".ref", ".css", ".sha256"))]
  images = os.path.join(DOCDIR, "images")
  files += [os.path.join(images, f) for f in sorted(os.listdir(images))]
  h = hashlib.sha256()
  for f in files:
    h.update(os.path.relpath(f, ROOT).encode())
    h.update(open(f, "rb").read().replace(b"\r\n", b"\n"))
  return h.hexdigest()


# ------------------------------------------------------------------------------------------------------------

def main():
  if "--hash" in sys.argv:
    print(sourcesHash())
    return
  if "--translated" in sys.argv:
    recordTranslation()
    return
  keepHTML = "--html" in sys.argv
  keywords, context, types, coreNatives, rtNatives = readNames()
  bt.BASIC_KEYWORDS.update(k.upper() for k in keywords + context + types)
  bt.BASIC_NATIVES.update(n.upper() for n in coreNatives + [r[0] for r in rtNatives])
  names = set(bt.BASIC_KEYWORDS) | set(bt.BASIC_NATIVES)

  os.makedirs(WORKDIR, exist_ok=True)
  checkHelp(names, coreNatives + [r[0] for r in rtNatives])
  manuals = {lang: assembleManual(names, lang) for lang in LANGS}
  for lang, (srcdir, entries, examples) in manuals.items():
    print("Reference (%s): %d entries, %d examples" % (lang, len(entries), len(examples)))
  checkTranslation(manuals["en"][1], manuals["it"][1])
  checkPrograms(rtNatives, names, [e for m in manuals.values() for e in m[2]], [LANGS[l]["tut"] for l in LANGS])
  if "--check" in sys.argv:
    return

  for lang, (srcdir, entries, examples) in manuals.items():
    W = LANGS[lang]
    bt.build({"srcdir": srcdir, "css": [bt.CSS, os.path.join(DOCDIR, "fabbasic.css")] + W["css"],
              "cover": W["cover"], "out": W["out"], "title": W["title"], "lang": lang,
              "version": bt.projectVersion(),
              "workdir": os.path.join(WORKDIR, "manual" + ("" if lang == "en" else "_" + lang))}, keepHTML)
  open(HASHFILE, "w").write(sourcesHash() + "\n")
  print("Updated %s" % os.path.relpath(HASHFILE, ROOT))


if __name__ == "__main__":
  main()
