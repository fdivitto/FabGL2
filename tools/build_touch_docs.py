#!/usr/bin/env python3
#
# Builds the reference of FabTouch (components/fabgl/src/touch): docs/fabtouch/FabTouch_Reference.pdf
#
# The declarations of the classes come from the headers, with their @brief; the rest from docs/fabtouch/reference/NN_*.ref.
# The pictures are made by the examples: each one is compiled for the computer and executed, and its page is what is printed.
#
# Checks: every class, structure and enumeration of the headers has an entry; every public member has a description, in the header
# or in the entry; every example compiles without warnings.
#
# Format of the .ref files:
#   = Chapter            new chapter (a file = a chapter); "= Appendix: Title" for an appendix
#   == Section           new section
#   ### Name             entry of a class, structure or enumeration (more names separated by commas: one entry)
#   text                 paragraphs separated by empty lines; "- " lists; "| a | b |" tables (first row = titles)
#                        `code` (a link when it is the name of an entry), **bold**
#   picture: key=value   picture of the next example: w, h = size in units (h: default as tall as the content), theme, screen = a whole
#                        800x480 screen, vga = a whole 640x480 screen with the colors of the VGA
#   example:             code, indented by two spaces, printed and compiled. "app" and "page" exist already
#   program:             the same, for a whole program (only compiled)
#   run:                 code added to the previous example to make the picture (not printed). wait(ms), tap(widget), hold(widget)
#   member NAME: text    description of a public member, instead of the one in the header
#   note: text           highlighted paragraph
#   see: Name, Name      other entries
#   @@GALLERY@@          pictures of all the controls with their page
#
# Usage:
#   tools/build_touch_docs.py                # checks, pictures, PDF, sources.sha256
#   tools/build_touch_docs.py --check        # checks only (the pictures are made too)
#   tools/build_touch_docs.py --hash         # print the hash of the sources (used by tools/build_docs.sh)
#   tools/build_touch_docs.py --html         # also keep the assembled HTML file (build_docs/fabtouch)
#
# Requirements: those of tools/build_tutorial.py and a C++20 compiler (c++).

import concurrent.futures
import hashlib
import html
import os
import re
import shutil
import struct
import subprocess
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_tutorial as bt

ROOT     = bt.ROOT
SRCDIR   = os.path.join(ROOT, "components", "fabgl", "src", "touch")
DOCDIR   = os.path.join(ROOT, "docs", "fabtouch")
REFDIR   = os.path.join(DOCDIR, "reference")
OUT      = os.path.join(DOCDIR, "FabTouch_Reference.pdf")
HASHFILE = os.path.join(DOCDIR, "sources.sha256")
WORKDIR  = os.path.join(ROOT, "build_docs", "fabtouch")
RUNNER   = os.path.join(ROOT, "tools", "fabtouch", "reference_runner.h")
HEADERS  = ["ftwidget.h", "ftapp.h", "ftvalue.h", "ftcontrols.h", "ftbasic.h", "ftgauges.h", "ftpanels.h", "fttext.h", "ftdata.h", "ftmusic.h", "ftrender.h", "ftscreen.h"]


# descriptions of the members that are the same everywhere
COMMON = {
  "setText": "Changes the text.", "text": "The text.", "setIcon": "Changes the icon.", "setRole": "Changes the color.", "setRange": "Changes the limits.",
  "setGap": "Space between the children, in units (default 8).", "index": "The current choice, from 0.", "setIndex": "Changes the choice.",
  "value": "The value.", "setValue": "Changes the value.", "count": "Number of items.", "onChange": "Called when the user changes it.",
  "bind": "Follows a value.", "width": "Width in pixels.", "height": "Height in pixels.", "setDetail": "Changes the small text.",
}


def read(path):
  return open(path, encoding="utf-8").read()


def sourcesHash():
  files = [os.path.abspath(__file__), RUNNER, os.path.join(ROOT, "tools", "build_tutorial.py"), bt.CSS]
  files += [os.path.join(SRCDIR, f) for f in sorted(os.listdir(SRCDIR)) if f.endswith((".h", ".cpp"))]
  files += [os.path.join(REFDIR, f) for f in sorted(os.listdir(REFDIR)) if f.endswith(".ref")]
  files += [os.path.join(DOCDIR, f) for f in ("cover.html", "fabtouch.css")]
  h = hashlib.sha256()
  for f in files:
    h.update(os.path.relpath(f, ROOT).encode())
    h.update(open(f, "rb").read().replace(b"\r\n", b"\n"))
  return h.hexdigest()


# ------------------------------------------------------------------------------------------------------------
# headers

class Type:
  def __init__(self, kind, name, base, brief):
    self.kind, self.name, self.base, self.brief = kind, name, base, brief
    self.members = []          # (access, name, signature, description)


def plain(comment):
  """text of a Doxygen comment: (description, [(parameter, text)], text of @return)"""
  lines = [re.sub(r"^\s*\* ?", "", l) for l in re.sub(r"^/\*\*<?|\*/$", "", comment.strip()).split("\n")]
  text, params, ret, state = [], [], "", "text"
  for l in lines:
    l = l.replace("@brief ", "")
    m = re.match(r"\s*@param (\w+) (.*)", l)
    if m:
      params.append([m.group(1), m.group(2)])
      state = "param"
    elif re.match(r"\s*@return ", l):
      ret, state = l.split("@return ", 1)[1], "return"
    elif re.match(r"\s*Example.*:\s*$", l) or l.startswith("    "):
      state = "code"                     # examples: the entry has its own
    elif not l.strip():
      if state == "text":
        text.append("")
      else:
        state = "text" if state != "code" else state
    elif state == "param":
      params[-1][1] += " " + l.strip()
    elif state == "return":
      ret += " " + l.strip()
    elif state == "text":
      text.append(re.sub(r"Example\\b.*: .*", "", l.strip()))
  return re.sub(r"\n\n+", "\n\n", "\n".join(text)).strip(), params, ret


def splitStatements(body):
  """statements and comments of the body of a class, with the code of the functions removed"""
  i, n, out, start = 0, len(body), [], 0
  while i < n:
    if body.startswith("/**", i) or body.startswith("/*", i):
      j = body.index("*/", i) + 2
      out.append(("doc" if body.startswith("/**", i) else "skip", body[i:j]))
      i = j
    elif body.startswith("//", i):
      i = body.find("\n", i) if "\n" in body[i:] else n
    elif body[i].isspace():
      i += 1
    else:
      m = re.match(r"(public|protected|private):(?!:)", body[i:])
      if m:
        out.append(("access", m.group(1)))
        i += m.end()
        continue
      j, depth, code = i, 0, ""
      isType = re.match(r"(class|struct|enum)\b", body[i:])
      while True:
        c = body[j]
        if c in "([" or (c == "{" and depth):
          depth += 1
        elif c in ")]" or (c == "}" and depth):
          depth -= 1
        elif c == "{" and not depth:
          # initial value "= { }" or code of a function
          k, d = j, 0
          while True:
            d += {"{": 1, "}": -1}.get(body[k], 0)
            k += 1
            if d == 0:
              break
          if re.search(r"=\s*$", code) or isType:
            code += body[j:k]
            j = k
            continue
          j = k
          if body[j:].lstrip(" ").startswith(";"):
            j = body.index(";", j) + 1
          break
        elif c == ";" and not depth:
          j += 1
          break
        code += c
        j += 1
      tail = re.match(r"[ \t]*(/\*\*<.*?\*/)", body[j:], re.S)
      if tail:
        out.append(("doc", tail.group(1)))
        j += tail.end()
      out.append(("code", code.strip()))
      i = j
  return out


def parseHeaders():
  types = {}
  for f in HEADERS:
    text = read(os.path.join(SRCDIR, f))
    text = text[text.index("namespace touch {"):]
    pos = 0
    rx = re.compile(r"^(?:template <typename T>\n)?(class|struct|enum class) (\w+)(?: : (?:public (\w+)|uint8_t))? \{", re.M)
    while True:
      m = rx.search(text, pos)
      if not m:
        break
      k, d = m.end() - 1, 0
      while True:
        d += {"{": 1, "}": -1}.get(text[k], 0)
        k += 1
        if d == 0:
          break
      pos = k
      before = text[:m.start()].rstrip()
      brief = before[before.rindex("/**"):] if before.endswith("*/") and "@addtogroup" not in before[before.rindex("/**"):] else ""
      t = Type(m.group(1), m.group(2), m.group(3), plain(brief) if brief else ("", [], ""))
      body = text[m.end():k - 1]
      if t.kind == "enum class":
        t.values = []
        for v in re.finditer(r"(\w+)(?: = \d+)?\s*(?:,|(?=/\*\*<)|$)\s*(?:/\*\*<(.*?)\*/)?", re.sub(r"//.*", "", body), re.S):
          t.values.append((v.group(1), (v.group(2) or "").strip()))
      else:
        access, doc = "public" if t.kind == "struct" else "private", ""
        for what, s in splitStatements(body):
          if what == "access":
            access, doc = s, ""
          elif what == "doc":
            doc = s
          elif what == "code":
            s = re.sub(r"\s+", " ", re.sub(r"//.*", "", s))
            group = re.match(r"struct \{(.*)\} (\w+);?$", s)
            if group:
              t.members.append([access, group.group(2), s, plain(doc) if doc else ("", [], "")])
              doc = ""
              continue
            s = re.sub(r"(\)(?: const)?) : .*$", r"\1", s)              # initialization of the members
            s = re.sub(r"^template <[^>]+> ?", "", s)
            name = re.search(r"(operator[^\w\s(]+|operator T|~?\w+)\s*\(", s) or re.search(r"(\w+)(?: = [^,]+)?(?:, \w+(?: = [^,]+)?)*$", s)
            if name and not re.match(r"(friend|using|class|enum|void operator=)", s) and "= delete" not in s and not name.group(1).startswith("~") and not re.match(r"struct \w+( \{.*)?$", s):
              # documentation on the same line after the declaration belongs to it
              t.members.append([access, name.group(1), s.replace(" override", "").strip(), plain(doc) if doc else ("", [], "")])
            doc = ""
        keep = []
        for m in t.members:
          if not m[3][0]:
            if m[1] == t.name and re.match(r"(constexpr )?\w+\(\)$", m[2]):
              continue                             # constructor without parameters
            m[3] = ("Constructor." if m[1] == t.name else COMMON.get(m[1], ""), [], "")
          keep.append(m)
        t.members = keep
      types[t.name] = t
  return types


# ------------------------------------------------------------------------------------------------------------
# reference

class Example:
  def __init__(self, where, code, program, opts):
    self.where, self.code, self.program, self.opts, self.run = where, code, program, opts, ""
    self.id = None


class Entry:
  def __init__(self, names, where):
    self.names, self.where, self.blocks, self.members = names, where, [], {}
    self.id = "e-" + names[0]


def parseReference():
  chapters = []
  for f in sorted(x for x in os.listdir(REFDIR) if x.endswith(".ref")):
    lines = read(os.path.join(REFDIR, f)).split("\n")
    ch = {"file": f, "title": "", "items": []}      # items: ("h2", title) | Entry | ("block", ...)
    chapters.append(ch)
    entry, opts, last, i = None, None, None, 0

    def add(block):
      (entry.blocks if entry else ch["items"]).append(block)

    while i < len(lines):
      l = lines[i]
      where = "%s:%d" % (f, i + 1)
      i += 1
      if not l.strip():
        continue
      if l.startswith("= "):
        ch["title"] = l[2:]
      elif l.startswith("== "):
        entry = None
        ch["items"].append(("h2", l[3:]))
      elif l.startswith("### "):
        entry = Entry([n.strip() for n in l[4:].split(",")], where)
        ch["items"].append(entry)
      elif l.startswith("picture:"):
        opts = dict((o.split("=") + ["1"])[:2] for o in l[8:].split())
      elif l in ("example:", "program:", "run:"):
        code = []
        while i < len(lines) and (lines[i].startswith("  ") or (not lines[i].strip() and i + 1 < len(lines) and lines[i + 1].startswith("  "))):
          code.append(lines[i][2:])
          i += 1
        if l == "run:":
          last.run = "\n".join(code)
        else:
          last = Example(where, "\n".join(code), l == "program:", opts)
          opts = None
          add(("example", last))
      elif re.match(r"member ([^:]|::)+: ", l):
        name, text = re.match(r"member (.+?): (.*)", l).groups()
        while i < len(lines) and lines[i].startswith("  "):
          text += " " + lines[i].strip()
          i += 1
        entry.members[name] = text
      elif l.startswith("note: "):
        text = l[6:]
        while i < len(lines) and lines[i].strip() and not re.match(r"(example|picture|program|run|see|member|###|=)", lines[i]):
          text += " " + lines[i]
          i += 1
        add(("note", text))
      elif l.startswith("see: "):
        add(("see", [n.strip() for n in l[5:].split(",")], where))
      elif l.startswith("@@"):
        add(("gallery",))
      elif l.startswith("| "):
        rows = [l]
        while i < len(lines) and lines[i].startswith("| "):
          rows.append(lines[i])
          i += 1
        add(("table", [[c.strip() for c in r.strip().strip("|").split(" | ")] for r in rows]))
      elif l.startswith("- "):
        items = [l[2:]]
        while i < len(lines) and (lines[i].startswith("- ") or lines[i].startswith("  ")):
          if lines[i].startswith("- "):
            items.append(lines[i][2:])
          else:
            items[-1] += " " + lines[i].strip()
          i += 1
        add(("list", items))
      else:
        text = l
        while i < len(lines) and lines[i].strip() and not re.match(r"(- |\| |=|###|\w+:$|picture:|see: |note: |member |@@)", lines[i]):
          text += " " + lines[i]
          i += 1
        add(("p", text))
  return chapters


def entriesOf(chapters):
  return [x for c in chapters for x in c["items"] if isinstance(x, Entry)]


def examplesOf(chapters):
  r = []
  for c in chapters:
    for x in c["items"]:
      r += [b[1] for b in (x.blocks if isinstance(x, Entry) else [x]) if b[0] == "example"]
  for k, e in enumerate(r):
    e.id = "x%03d" % (k + 1)
  return r


def check(types, chapters):
  problems, seen = [], {}
  for e in entriesOf(chapters):
    for n in e.names:
      if n in seen:
        problems.append("%s: %s already has an entry" % (e.where, n))
      seen[n] = e
      if n not in types:
        problems.append("%s: %s is not in the headers" % (e.where, n))
        continue
      t = types[n]
      if t.kind == "enum class":
        for v, text in t.values:
          if not text and v not in e.members and "values" not in e.members:
            problems.append("%s: %s::%s has no description" % (e.where, n, v))
      else:
        names = {m[1] for m in t.members if m[0] == "public"}
        for access, name, sig, doc in t.members:
          if access == "public" and not doc[0] and name not in e.members:
            problems.append("%s: %s::%s has no description (%s)" % (e.where, n, name, sig))
    known = {v for n in e.names if n in types for v in ([m[1] for m in types[n].members] + [x[0] for x in getattr(types[n], "values", [])])} | {"values"}
    for k in e.members:
      if k not in known:
        problems.append("%s: member %s doesn't exist" % (e.where, k))
  for n in types:
    if n not in seen:
      problems.append("%s: no entry in the reference" % n)
  for c in chapters:
    for x in c["items"]:
      for b in (x.blocks if isinstance(x, Entry) else [x]):
        if b[0] == "see":
          problems += ["%s: see: %s has no entry" % (b[2], n) for n in b[1] if n not in seen]
  if problems:
    bt.fail("%d problems in the FabTouch reference\n  %s" % (len(problems), "\n  ".join(problems)))


# ------------------------------------------------------------------------------------------------------------
# examples

def writePNG(path, w, h, rgb):
  raw = b"".join(b"\0" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
  chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
  open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def runExamples(examples):
  d = os.path.join(WORKDIR, "examples")
  shutil.rmtree(d, ignore_errors=True)
  os.makedirs(os.path.join(d, "obj"))
  flags = ["-std=c++20", "-O1", "-Wall", "-Wextra", "-Wno-unknown-pragmas", "-Wno-unused-variable", "-Wno-unused-function", "-Wno-unused-but-set-variable",
           "-I" + os.path.join(ROOT, "components", "fabgl", "src"), "-I" + os.path.join(ROOT, "tools", "fabtouch"), "-I" + os.path.join(ROOT, "apps", "LibraryFeatures", "TouchUI", "main")]
  PARTS = 4
  jobs = [os.path.join(SRCDIR, f) for f in sorted(os.listdir(SRCDIR)) if f.endswith(".cpp") and f != "ftdevice.cpp"]
  shown = [e for e in examples if not e.program]       # the others are executed too
  pictures = [e for e in shown if e.opts]
  for p in range(PARTS):
    s = '#include "reference_runner.h"\n'
    mine = shown[p::PARTS]
    for e in mine:
      s += 'static void %s(Page & page)\n{\n  (void) page;\n#line 1 "%s"\n%s\n%s\n}\n' % (e.id, e.where, e.code, e.run)
    s += "static void runAll()\n{\n"
    for e in mine:
      o = e.opts or {}
      if "screen" in o:
        size = "800, 480, 1.42f, false, false"
      elif "vga" in o:
        size = "640, 480, 1.3f, true, false"
      else:
        size = "%d, %d, 1.42f, false, %s" % (round(int(o.get("w", 440)) * 1.42) & ~1, round(int(o["h"]) * 1.42) if "h" in o else 1400, "false" if "h" in o else "true")
      s += '  make("%s", %s, Themes::%s, %s);\n' % (e.id, size, o.get("theme", "Porcelain"), e.id)
    s += "}\n"
    f = os.path.join(d, "part%d.cpp" % p)
    open(f, "w").write(s)
    jobs.append(f)
  for e in examples:
    if e.program:
      f = os.path.join(d, e.id + ".cpp")
      open(f, "w").write('#line 1 "%s"\n%s\n' % (e.where, e.code))
      jobs.append(f)

  def compile(f):
    o = os.path.join(d, "obj", os.path.basename(f)[:-4] + ".o")
    r = subprocess.run(["c++"] + flags + (["-DRUNNER"] if "part" in os.path.basename(f) else []) + ["-c", f, "-o", o], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return r.returncode or (b"warning:" in r.stdout), r.stdout.decode()

  with concurrent.futures.ThreadPoolExecutor(8) as pool:
    bad = [out for code, out in pool.map(compile, jobs) if code]
  if bad:
    bt.fail("the examples of the FabTouch reference don't compile\n" + "\n".join(b[:3000] for b in bad))
  lib = [os.path.join(d, "obj", os.path.basename(f)[:-4] + ".o") for f in jobs if f.startswith(SRCDIR)]

  def execute(p):
    exe = os.path.join(d, "part%d" % p)
    subprocess.run(["c++", os.path.join(d, "obj", "part%d.o" % p)] + lib + ["-o", exe], check=True)
    r = subprocess.run([exe], cwd=d, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return r.returncode, r.stdout.decode()

  with concurrent.futures.ThreadPoolExecutor(PARTS) as pool:
    for code, out in pool.map(execute, range(PARTS)):
      if code:
        bt.fail("an example of the FabTouch reference failed\n" + out)
  for e in pictures:
    data = open(os.path.join(d, e.id + ".ppm"), "rb").read()
    head, rest = data.split(b"255\n", 1)
    w, h = [int(x) for x in head.split()[1:3]]
    writePNG(os.path.join(d, e.id + ".png"), w, h, rest)
    e.size = (w, h)
  print("%d examples compiled, %d executed, %d pictures" % (len(examples), len(shown), len(pictures)))


# ------------------------------------------------------------------------------------------------------------
# HTML

class Writer:
  def __init__(self, types, chapters):
    self.types, self.chapters = types, chapters
    self.ids = {n: e.id for e in entriesOf(chapters) for n in e.names}

  def inline(self, text, own=()):
    def code(m):
      s = m.group(1)
      name = re.match(r"(\w+)", s)
      k = name.group(1) if name else ""
      c = "<code>%s</code>" % html.escape(s)
      return '<a class="ref" href="#%s">%s</a>' % (self.ids[k], c) if k in self.ids and k not in own and (s == k or "::" in s) else c
    parts = re.split(r"(`[^`]+`)", text)
    out = ""
    for p in parts:
      if p.startswith("`") and len(p) > 2:
        out += code(re.match(r"`(.+)`", p))
      else:
        out += re.sub(r"\*\*(.+?)\*\*", r"<b>\1</b>", html.escape(p, quote=False))
    return out

  def signature(self, s):
    h = bt.highlightCpp(s)
    return '<code class="sig">%s</code>' % h

  def describe(self, doc, own):
    text, params, ret = doc
    # names of the methods and classes written without marks in the headers
    text = re.sub(r"(?<![\w`])((?:\w+::)?\w+\(\))(?![`])", r"`\1`", text)
    text = "\n\n".join(t + ("." if re.search(r"[\w)`\"]$", t) else "") for t in text.split("\n\n"))
    out = self.inline(text.replace("\n\n", "\0").replace("\n", " ").replace("\0", "<br>"), own).replace("&lt;br&gt;", "<br>")
    for p, t in params:
      out += '<div class="par"><i>%s</i>: %s</div>' % (p, self.inline(t[0].lower() + t[1:] if not t[:2].isupper() else t, own))
    if ret:
      out += '<div class="par">Returns: %s</div>' % self.inline(ret[0].lower() + ret[1:], own)
    return out

  def inherited(self, t):
    rows, b = [], t.base
    while b and b in self.types and b != "Widget":
      names = []
      for a, n, s, d in self.types[b].members:
        if a == "public" and n != b and n not in names:
          names.append(n)
      if names:
        rows.append("%s: %s" % (self.inline("`%s`" % b), ", ".join("<code>%s()</code>" % n for n in names)))
      b = self.types[b].base
    if b == "Widget" and t.name != "Widget":
      rows.append("%s: size, visibility, gestures" % self.inline("`Widget`"))
    return '<p class="inh"><b>Inherited.</b> %s</p>' % "; ".join(rows) if rows else ""

  def typeHTML(self, e, name):
    t = self.types[name]
    own = e.names
    out = ""
    if t.kind == "enum class":
      if "values" in e.members:
        return '<p class="vals">%s</p>' % ", ".join("<code>%s</code>" % v for v, _ in t.values)
      rows = "".join('<tr><td><code>%s</code></td><td>%s</td></tr>' % (v, self.inline(e.members.get(v, d), own)) for v, d in t.values)
      cap = '<div class="tcap">%s</div>' % name if len(e.names) > 1 else ""
      return cap + '<table class="mem en"><tbody>%s</tbody></table>' % rows
    rows, previous = "", None
    for a, n, s, d in t.members:
      if a != "public":
        continue
      text = self.inline(e.members[n], own) if n in e.members else self.describe(d, own)
      if n == previous and n in e.members:
        text = ""
      previous = n
      rows += '<tr><td>%s</td><td>%s</td></tr>' % (self.signature(s), text)
    cap = '<div class="tcap">%s</div>' % name if len(e.names) > 1 else ""
    inh = self.inherited(t) if t.base not in own else ""
    return (cap + '<table class="mem"><tbody>%s</tbody></table>' % rows if rows else "") + inh

  def block(self, b, own=()):
    k = b[0]
    if k == "p":
      return "<p>%s</p>" % self.inline(b[1], own)
    if k == "note":
      return '<div class="note"><p>%s</p></div>' % self.inline(b[1], own)
    if k == "list":
      return "<ul>%s</ul>" % "".join("<li>%s</li>" % self.inline(i, own) for i in b[1])
    if k == "table":
      cell = lambda c: self.inline(c, own)
      return '<table class="compact"><thead><tr>%s</tr></thead><tbody>%s</tbody></table>' % (
        "".join("<th>%s</th>" % cell(c) for c in b[1][0]), "".join("<tr>%s</tr>" % "".join("<td>%s</td>" % cell(c) for c in r) for r in b[1][1:]))
    if k == "see":
      return '<p class="see">See also: %s</p>' % ", ".join(self.inline("`%s`" % n) for n in b[1])
    if k == "gallery":
      return self.gallery()
    x = b[1]
    code = '<pre class="cpp">\n%s\n</pre>' % x.code.strip("\n")
    if x.program or not x.opts:
      return code
    w, h = x.size
    mm = w * .172
    img = '<img src="build_docs/fabtouch/examples/%s.png" style="width:%.1fmm">' % (x.id, min(mm, 150))
    longest = max(len(l) for l in x.code.split("\n"))
    if mm < 62 and longest < 66:
      return '<div class="side"><div>%s</div><div class="shot">%s</div></div>' % (code, img)
    return '%s<div class="shot wide">%s</div>' % (code, img)

  def gallery(self):
    cards = ""
    for e in entriesOf(self.chapters):
      if "GALLERY" not in e.members:
        x = next((b[1] for b in e.blocks if b[0] == "example" and not b[1].program and "gallery" in (b[1].opts or {})), None)
        if x:
          cards += ('<a class="gc" href="#%s"><div class="gi"><img src="build_docs/fabtouch/examples/%s.png"></div><div class="gn">%s<span>{{PAGE:%s}}</span></div></a>'
                    % (e.id, x.id, e.names[0], e.id))
    return '<div class="gallery">%s</div>' % cards

  def entry(self, e):
    t = self.types[e.names[0]]
    kinds = {"class": "class", "struct": "struct", "enum class": "enum"}
    base = ' <span class="base">: %s</span>' % t.base if t.base else ""
    header = next(h for h in HEADERS if re.search(r"^(class|struct|enum class) %s\b[^;]*\{" % e.names[0], read(os.path.join(SRCDIR, h)), re.M))
    out = ('<div class="entry"><div class="keep"><h3><span class="pm">@@%s@@</span>%s</h3><div class="kind" id="%s">%s%s<span class="hdr">touch/%s</span></div>' %
           (e.id, ", ".join(e.names), e.id, kinds[t.kind], base, header))
    first = t.brief[0]
    if first and not any(b[0] == "p" for b in e.blocks[:1]):
      out += "<p>%s</p>" % self.describe((first, [], ""), e.names)
    tail = [b for b in e.blocks if b[0] == "see"]
    # the title is never left alone: it stays with what follows, up to the first example
    blocks = [b for b in e.blocks if b[0] != "see"]
    k = next((i for i, b in enumerate(blocks) if b[0] == "example"), 0) + 1
    out += "".join(self.block(b, e.names) for b in blocks[:k]) + "</div>" + "".join(self.block(b, e.names) for b in blocks[k:])
    for n in e.names:
      out += self.typeHTML(e, n)
    return out + "".join(self.block(b) for b in tail) + "</div>"

  def write(self, srcdir):
    for k, c in enumerate(self.chapters):
      appendix = c["title"].startswith("Appendix: ")
      body = '<section class="%s"><h1>%s</h1>' % ("appendix" if appendix else "chapter", self.inline(c["title"].replace("Appendix: ", "")))
      for x in c["items"]:
        body += self.entry(x) if isinstance(x, Entry) else "<h2>%s</h2>" % self.inline(x[1]) if x[0] == "h2" else self.block(x)
        body += "\n"
      open(os.path.join(srcdir, "%02d.html" % k), "w", encoding="utf-8").write(body + "</section>")
    # index: classes, and members with the classes that declare them
    names = {}
    for e in entriesOf(self.chapters):
      for n in e.names:
        names.setdefault(n, []).append(("", e.id))
        t = self.types[n]
        if t.kind == "enum class":
          continue
        for a, m, s, d in t.members:
          if a == "public" and m != n and not m.startswith("operator") and "(" in s:
            if (n, e.id) not in names.setdefault(m + "()", []):
              names[m + "()"].append((n, e.id))
    rows, letter = "", ""
    for n in sorted(names, key=lambda s: (s.lower(), s)):
      if n[0].upper() != letter:
        letter = n[0].upper()
        rows += '<div class="ix-letter">%s</div>' % letter
      for owner, i in names[n]:
        rows += '<div class="ix">%s<span class="ow">%s</span><span class="tp">{{PAGE:%s}}</span></div>' % (
          "<b>%s</b>" % n if not owner else n, " " + owner if owner else "", i)
    open(os.path.join(srcdir, "99_index.html"), "w", encoding="utf-8").write(
      '<section class="appendix"><h1>Index</h1><p>Classes (bold) and their public methods, with the page of the class that declares them.</p><div class="index">%s</div></section>' % rows)


def main():
  if "--hash" in sys.argv:
    print(sourcesHash())
    return
  types, chapters = parseHeaders(), parseReference()
  if "--list" in sys.argv:             # what the headers declare
    for t in types.values():
      print("\n%s %s : %s -- %s" % (t.kind, t.name, t.base, t.brief[0][:80]))
      for m in t.members:
        if m[0] == "public":
          print("   %s %-20s %s" % (" " if m[3][0] else "!", m[1], m[2]))
      if t.kind == "enum class":
        print("   ", t.values)
    return
  check(types, chapters)
  examples = examplesOf(chapters)
  runExamples(examples)
  if "--check" in sys.argv:
    return
  src = os.path.join(WORKDIR, "src")
  shutil.rmtree(src, ignore_errors=True)
  os.makedirs(src)
  Writer(types, chapters).write(src)
  bt.build({"srcdir": src, "css": [bt.CSS, os.path.join(DOCDIR, "fabtouch.css")], "cover": os.path.join(DOCDIR, "cover.html"), "out": OUT,
            "title": "FabTouch Reference", "version": bt.projectVersion(), "workdir": WORKDIR}, "--html" in sys.argv)
  open(HASHFILE, "w").write(sourcesHash() + "\n")
  print("Updated %s" % os.path.relpath(HASHFILE, ROOT))


if __name__ == "__main__":
  main()
