#!/usr/bin/env python3
#
# Builds the FabGL2 Tutorial PDF (docs/tutorial/FabGL2_Tutorial.pdf) from the HTML chapters in docs/tutorial/src.
#
# The chapters are HTML fragments, assembled in file name order:
#   - <section class="part" data-part="I" data-title="..."> ... </section>   a part divider page
#   - <section class="chapter"> <h1>Title</h1> ... <h2>Section</h2> ... </section>
#   - <section class="appendix"> ... </section>                              appendices (A, B, ...)
# Chapters and sections are numbered automatically, the table of contents is generated, the content of
# <pre class="cpp|sh|ps|cmake|conf|text"> blocks is escaped and highlighted (write the code as plain text).
# Screenshots (WebP, JPEG) are converted to JPEG for the PDF (ImageMagick or sips).
#
# The PDF is printed by Google Chrome (or Chromium / Edge) in headless mode, twice: the page of each heading is
# read from the first PDF (pdftotext, poppler) and written into the table of contents of the second one.
#
# The PDF gets an outline (the bookmarks shown on the left by the PDF viewers: parts, chapters, sections and the
# entries of a reference), added to the file written by Chrome as an incremental update.
#
# Requirements: python3, Google Chrome (or Chromium / Microsoft Edge), poppler (pdftotext, pdfinfo),
#               ImageMagick or macOS sips (on macOS: brew install poppler imagemagick)
#
# Usage:
#   tools/build_tutorial.py              # writes docs/tutorial/FabGL2_Tutorial.pdf
#   tools/build_tutorial.py --html       # also keeps the assembled HTML (build_docs/tutorial/FabGL2_Tutorial.html)
#   CHROME=/path/to/chrome tools/build_tutorial.py
#
# The same machinery builds the FabBASIC manual (tools/build_basic_docs.py imports this file and calls build()).

import html
import os
import re
import shutil
import subprocess
import sys
import datetime

ROOT    = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
TUTDIR  = os.path.join(ROOT, "docs", "tutorial")
SRCDIR  = os.path.join(TUTDIR, "src")
CSS     = os.path.join(TUTDIR, "tutorial.css")
OUTPDF  = os.path.join(TUTDIR, "FabGL2_Tutorial.pdf")
WORKDIR = os.path.join(ROOT, "build_docs", "tutorial")

CHROME_CANDIDATES = [
  os.environ.get("CHROME", ""),
  "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
  "/Applications/Chromium.app/Contents/MacOS/Chromium",
  "/Applications/Microsoft Edge.app/Contents/MacOS/Microsoft Edge",
  shutil.which("google-chrome") or "", shutil.which("google-chrome-stable") or "",
  shutil.which("chromium") or "", shutil.which("chromium-browser") or "",
  shutil.which("msedge") or "",
]


def fail(msg):
  sys.stderr.write("ERROR: %s\n" % msg)
  sys.exit(1)


def projectVersion():
  m = re.search(r'^version:\s*"([^"]+)"', open(os.path.join(ROOT, "components", "fabgl", "idf_component.yml")).read(), re.M)
  return m.group(1) if m else "2"


# ------------------------------------------------------------------------------------------------------------
# syntax highlighting

CPP_KEYWORDS = set("""
alignas auto bool break case catch char class const constexpr continue default delete do double else enum explicit
extern false float for friend goto if inline int long namespace new nullptr operator override private protected public
return short signed sizeof static static_cast reinterpret_cast struct switch template this throw true try typedef
typename union unsigned using virtual void volatile while uint8_t uint16_t uint32_t uint64_t int8_t int16_t int32_t
int64_t size_t
""".split())

TOKEN_CPP = re.compile(r"""
  (?P<comment>//[^\n]*|/\*.*?\*/)
 |(?P<string>"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])+')
 |(?P<pre>^[ \t]*\#[ \t]*\w+)
 |(?P<number>\b(?:0[xX][0-9a-fA-F]+|\d+(?:\.\d+)?f?)\b)
 |(?P<ident>[A-Za-z_]\w*)
""", re.S | re.M | re.X)


def span(cls, text):
  return '<span class="%s">%s</span>' % (cls, html.escape(text, quote=False))


def highlightCpp(code):
  out, pos = [], 0
  for m in TOKEN_CPP.finditer(code):
    out.append(html.escape(code[pos:m.start()], quote=False))
    kind, text = m.lastgroup, m.group(0)
    if kind == "ident":
      if text in CPP_KEYWORDS:
        out.append(span("kw", text))
      elif text[0].isupper() and code[m.end():m.end() + 1] in " *&:<(>,)" and not text.isupper():
        out.append(span("ty", text))
      else:
        out.append(html.escape(text, quote=False))
    else:
      out.append(span({"comment": "cm", "string": "st", "pre": "pp", "number": "nu"}[kind], text))
    pos = m.end()
  out.append(html.escape(code[pos:], quote=False))
  return "".join(out)


def highlightHash(code):
  # shell / PowerShell / cmake / sdkconfig: '#' comments
  lines = []
  for line in code.split("\n"):
    m = re.match(r"^(\s*)(#.*)$", line)
    if m:
      lines.append(html.escape(m.group(1)) + span("cm", m.group(2)))
      continue
    m = re.match(r"^(.*?\S)(\s+#\s.*)$", line)
    if m and line.count('"') % 2 == 0:
      lines.append(html.escape(m.group(1), quote=False) + span("cm", m.group(2)))
    else:
      lines.append(html.escape(line, quote=False))
  return "\n".join(lines)


# FabBASIC: keywords and natives are set by the caller (tools/build_basic_docs.py reads them from the sources)
BASIC_KEYWORDS = set()
BASIC_NATIVES  = set()

TOKEN_BAS = re.compile(r"""
  (?P<comment>'[^\n]*|\bREM\b[^\n]*)
 |(?P<hash>\#)
 |(?P<string>"(?:""|[^"\n])*")
 |(?P<number>&[hH][0-9a-fA-F]+|&[bB][01]+|\b\d+(?:\.\d+)?(?:[eE][-+]?\d+)?\b)
 |(?P<ident>[A-Za-z_]\w*)
""", re.X | re.I)


# a '#' starts a comment, unless it is the number of a file (PRINT #1, AS #n)
BAS_FILENUM = re.compile(r"(?:\b(?:PRINT|INPUT|CLOSE|AS)|[?(,])\s*$", re.I)


def highlightBasic(code):
  out, pos = [], 0
  while True:
    m = TOKEN_BAS.search(code, pos)
    if not m:
      break
    out.append(html.escape(code[pos:m.start()], quote=False))
    kind, text = m.lastgroup, m.group(0)
    if kind == "hash":
      before = code[code.rfind("\n", 0, m.start()) + 1:m.start()]
      if BAS_FILENUM.search(before) and re.match(r"[\w(]", code[m.end():]):
        out.append("#")
        pos = m.end()
      else:
        end = code.find("\n", m.start())
        pos = len(code) if end < 0 else end
        out.append(span("cm", code[m.start():pos]))
      continue
    if kind == "ident":
      up = text.upper()
      if re.search(r"[\w\])]\.$", code[:m.start()]):                # field of a structure
        out.append(html.escape(text, quote=False))
      elif up in BASIC_KEYWORDS:
        out.append(span("kw", text))
      elif up in BASIC_NATIVES:
        out.append(span("ty", text))
      else:
        out.append(html.escape(text, quote=False))
    else:
      out.append(span({"comment": "cm", "string": "st", "number": "nu"}[kind], text))
    pos = m.end()
  out.append(html.escape(code[pos:], quote=False))
  return "".join(out)


def highlight(lang, code):
  code = code.strip("\n")
  if lang == "cpp":
    return highlightCpp(code)
  if lang == "bas":
    return highlightBasic(code)
  if lang in ("sh", "cmake", "conf", "ps"):
    return highlightHash(code)
  return html.escape(code, quote=False)


def processPre(text):
  def repl(m):
    classes, code = m.group(1), m.group(2)
    lang = classes.split()[0]
    return '<pre class="code %s">%s</pre>' % (classes, highlight(lang, code))
  return re.sub(r'<pre class="([\w ]+)">(.*?)</pre>', repl, text, flags=re.S)


# ------------------------------------------------------------------------------------------------------------
# assembling, numbering, table of contents

# words written by the build, per language (book["lang"])
LABELS = {
  "en": {"part": "Part", "chapter": "Chapter", "appendix": "Appendix", "contents": "Contents",
         "months": ["January", "February", "March", "April", "May", "June", "July", "August", "September",
                    "October", "November", "December"]},
  "it": {"part": "Parte", "chapter": "Capitolo", "appendix": "Appendice", "contents": "Sommario",
         "months": ["gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio", "agosto", "settembre",
                    "ottobre", "novembre", "dicembre"]},
}


def assemble(srcdir, L=LABELS["en"]):
  files = sorted(f for f in os.listdir(srcdir) if f.endswith(".html"))
  if not files:
    fail("no chapters in %s" % srcdir)
  body = "\n".join(open(os.path.join(srcdir, f), encoding="utf-8").read() for f in files)
  body = processPre(body)

  toc      = []       # (level, number, title, id): level 0 = part, 1 = chapter / appendix, 2 = section
  outline  = []       # (level, title, id) of the PDF outline: like toc + the entries of a reference (level 3)
  chapter  = 0
  section  = 0
  appendix = None     # appendix letter, once inside the appendices

  regex = (r'<section class="part" data-part="([^"]+)" data-title="([^"]+)">'
           r'|<section class="(chapter|appendix)"'
           r'|<h1>(.*?)</h1>'
           r'|<h2>(.*?)</h2>'
           r'|<h3>((?:<span class="pm">@@[\w-]+@@</span>)+)(.*?)</h3>')
  out, pos = [], 0
  for m in re.finditer(regex, body, re.S):
    out.append(body[pos:m.start()])
    pos = m.end()
    if m.group(1):                                                   # part divider
      pid = "part-%s" % m.group(1)
      toc.append((0, L["part"] + " " + m.group(1), m.group(2), pid))
      outline.append((0, "%s %s \u2014 %s" % (L["part"], m.group(1), m.group(2)), pid))
      out.append(m.group(0).replace("<section", '<section id="%s"' % pid, 1) +
                 '<span class="pm">@@%s@@</span>' % pid)
    elif m.group(3):                                                 # chapter or appendix section
      if m.group(3) == "appendix":
        appendix = "A" if appendix is None else chr(ord(appendix) + 1)
      out.append(m.group(0))
    elif m.group(4) is not None:                                     # chapter title
      title = m.group(4)
      if appendix:
        num, label = appendix, L["appendix"] + " " + appendix
      else:
        chapter += 1
        num, label = str(chapter), "%s %d" % (L["chapter"], chapter)
      section = 0
      hid = "ch-%s" % num
      toc.append((1, num, title, hid))
      outline.append((0 if appendix else 1, "%s  %s" % (num, title), hid))
      out.append('<div class="chapter-label">%s</div><h1 id="%s"><span class="pm">@@%s@@</span>%s</h1>' %
                 (label, hid, hid, title))
    elif m.group(6):                                                 # entry of a reference
      outline.append((3, m.group(7), re.search(r"@@([\w-]+)@@", m.group(6)).group(1)))
      out.append(m.group(0))
    else:                                                            # section title
      title = m.group(5)
      section += 1
      num = "%s.%d" % (appendix or chapter, section)
      hid = "s-%s" % num.replace(".", "-")
      toc.append((2, num, title, hid))
      outline.append((2, "%s  %s" % (num, title), hid))
      out.append('<h2 id="%s"><span class="pm">@@%s@@</span><span class="num">%s</span>%s</h2>' %
                 (hid, hid, num, title))
  out.append(body[pos:])
  return "".join(out), toc, outline


def tocHTML(toc, pages, L=LABELS["en"]):
  rows = []
  for level, num, title, hid in toc:
    page = pages.get(hid, "000")
    plain = re.sub(r"<[^>]+>", "", title)
    if level == 0:
      rows.append('<div class="toc-part"><a href="#%s">%s &mdash; %s</a></div>' % (hid, num, plain))
    else:
      rows.append('<div class="%s"><a href="#%s"><span class="tn">%s</span><span class="tt">%s</span>'
                  '<span class="tp">%s</span></a></div>' % ("toc-ch" if level == 1 else "toc-s", hid, num, plain, page))
  return '<section class="toc"><h1 class="toc-title"><span class="pm">@@toc@@</span>%s</h1>%s</section>' % (L["contents"], "\n".join(rows))


def optimizeImages(text, workdir):
  # Chrome stores WebP images in the PDF uncompressed: convert screenshots and photos to JPEG, which are embedded
  # as they are (a few MB instead of tens). Line drawings (PNG) stay as they are.
  tool = shutil.which("magick") or shutil.which("convert")
  imgdir = os.path.join(workdir, "img")
  os.makedirs(imgdir, exist_ok=True)

  def repl(m):
    src = m.group(1)
    if not re.search(r"\.(webp|jpe?g)$", src, re.I):
      return m.group(0)
    source = os.path.join(ROOT, src)
    if not os.path.exists(source):
      fail("image not found: %s" % src)
    dest = os.path.join(imgdir, re.sub(r"[/\\]", "_", os.path.splitext(src)[0]) + ".jpg")
    if not os.path.exists(dest) or os.path.getmtime(dest) < os.path.getmtime(source):
      if tool:
        cmd = [tool, source, "-resize", "1024x1024>", "-quality", "84", "-sampling-factor", "4:4:4", dest]
      elif shutil.which("sips"):
        cmd = ["sips", "-s", "format", "jpeg", "-s", "formatOptions", "84", "-Z", "1024", source, "--out", dest]
      else:
        return m.group(0)                         # no converter: keep the original (larger PDF)
      subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    return 'src="file://%s"' % dest

  return re.sub(r'src="([^"]+)"', repl, text)


def document(body, toc, pages, book):
  css = "\n".join(open(f, encoding="utf-8").read() for f in book["css"])
  css = css.replace('content: "FabGL2 Tutorial";', 'content: "%s";' % book["title"])
  L = LABELS[book.get("lang", "en")]
  today = datetime.date.today()
  date = "%s %d" % (L["months"][today.month - 1], today.year)
  cover = open(book["cover"], encoding="utf-8").read()
  cover = cover.replace("{{VERSION}}", book["version"]).replace("{{DATE}}", date)
  # {{PAGE:id}}: page of the marker @@id@@ (index entries)
  body = re.sub(r"\{\{PAGE:([\w-]+)\}\}", lambda m: pages.get(m.group(1), "000"), body)
  return optimizeImages('<!DOCTYPE html>\n<html lang="%s"><head><meta charset="utf-8">'
                        '<base href="file://%s/">'
                        '<title>%s</title><style>%s</style></head><body>\n%s\n%s\n%s\n</body></html>' %
                        (book.get("lang", "en"), ROOT, book["title"], css, cover, tocHTML(toc, pages, L), body),
                        book["workdir"])


# ------------------------------------------------------------------------------------------------------------
# PDF

def findChrome():
  for c in CHROME_CANDIDATES:
    if c and os.path.exists(c):
      return c
  fail("Google Chrome, Chromium or Microsoft Edge not found (set the CHROME environment variable)")


def printPDF(chrome, htmlPath, pdfPath, workdir):
  if os.path.exists(pdfPath):
    os.remove(pdfPath)
  profile = os.path.join(workdir, "chrome-profile")
  cmd = [chrome, "--headless", "--disable-gpu", "--no-pdf-header-footer", "--no-first-run",
         "--user-data-dir=" + profile, "--allow-file-access-from-files", "--virtual-time-budget=10000",
         "--print-to-pdf=" + pdfPath, "file://" + htmlPath]
  r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=600)
  if not os.path.exists(pdfPath):
    fail("Chrome did not create the PDF:\n" + r.stderr.decode(errors="replace")[-2000:])


def headingPages(pdfPath):
  if not shutil.which("pdftotext"):
    fail("pdftotext not found (install poppler: brew install poppler, apt install poppler-utils)")
  text = subprocess.run(["pdftotext", "-enc", "UTF-8", pdfPath, "-"],
                        stdout=subprocess.PIPE).stdout.decode("utf-8", "replace")
  pages = {}
  for i, page in enumerate(text.split("\f")):
    for hid in re.findall(r"@@([\w-]+)@@", page):
      pages.setdefault(hid, str(i + 1))
  return pages


def headingPositions(pdfPath):
  """{id: (page index, distance of the heading from the bottom of the page, in points)}"""
  text = subprocess.run(["pdftotext", "-enc", "UTF-8", "-bbox", pdfPath, "-"],
                        stdout=subprocess.PIPE).stdout.decode("utf-8", "replace")
  pos = {}
  for i, page in enumerate(re.split(r"<page ", text)[1:]):
    height = float(re.match(r'[^>]*height="([\d.]+)"', page).group(1))
    for y, word in re.findall(r'<word [^>]*yMin="([\d.-]+)"[^>]*>([^<]*)</word>', page):
      for hid in re.findall(r"@@([\w-]+)@@", word):
        pos.setdefault(hid, (i, height - float(y)))
  return pos


def addOutline(pdfPath, outline, positions):
  """appends the outline (bookmarks) to a PDF written by Chrome (classic cross-reference table, plain objects)"""
  data = open(pdfPath, "rb").read()

  def need(m, what):
    if not m:
      fail("cannot add the outline to the PDF: %s not found (has Chrome changed its PDF format?)" % what)
    return m

  startxref = int(need(re.search(rb"startxref\s+(\d+)\s+%%EOF\s*$", data), "startxref").group(1))
  need(re.match(rb"xref\s", data[startxref:startxref + 8]), "cross-reference table")
  trailer = need(re.search(rb"trailer\s*<<(.*?)>>\s*startxref", data[startxref:], re.S), "trailer").group(1)
  size    = int(need(re.search(rb"/Size\s+(\d+)", trailer), "/Size").group(1))
  root    = int(need(re.search(rb"/Root\s+(\d+)\s+0\s+R", trailer), "/Root").group(1))

  # offsets of the objects
  offsets = {}
  lines = data[startxref:].split(b"trailer")[0].split(b"\n")[1:]
  i = 0
  while i < len(lines) and lines[i].strip():
    first, count = map(int, lines[i].split())
    for k in range(count):
      f = lines[i + 1 + k].split()
      if f[2] == b"n":
        offsets[first + k] = int(f[0])
    i += 1 + count

  def obj(n):
    return need(re.match(rb"\s*%d 0 obj\s*(.*?)\s*endobj" % n, data[offsets[n]:], re.S), "object %d" % n).group(1)

  def pagesOf(n):
    body = obj(n)
    kids = re.search(rb"/Kids\s*\[(.*?)\]", body, re.S)
    if not kids:
      return [n]
    return [p for k in re.findall(rb"(\d+)\s+0\s+R", kids.group(1)) for p in pagesOf(int(k))]

  catalog = obj(root)
  pages = pagesOf(int(need(re.search(rb"/Pages\s+(\d+)\s+0\s+R", catalog), "/Pages").group(1)))

  # tree: nodes = [title, id, children]
  top, stack = [], []
  for level, title, hid in outline:
    node = [html.unescape(re.sub(r"<[^>]+>", "", title)), hid, []]
    while stack and stack[-1][0] >= level:
      stack.pop()
    (stack[-1][1][2] if stack else top).append(node)
    stack.append((level, node))

  objs, nextId = {}, [size]

  def newId():
    nextId[0] += 1
    return nextId[0] - 1

  def write(nodes, parent, depth):
    ids = [newId() for _ in nodes]
    for k, (title, hid, children) in enumerate(nodes):
      page, y = positions[hid]
      if not re.match(r"(?:s|ix)-", hid):
        y = 830                                     # parts and chapters: top of the page (A4)
      d = "<</Title <FEFF%s>/Parent %d 0 R" % (title.encode("utf-16-be").hex().upper(), parent)
      d += "/Dest [%d 0 R /XYZ null %.1f null]" % (pages[page], y + 12)
      if k > 0:
        d += "/Prev %d 0 R" % ids[k - 1]
      if k + 1 < len(nodes):
        d += "/Next %d 0 R" % ids[k + 1]
      if children:
        sub = write(children, ids[k], depth + 1)
        # the parts are shown open, the chapters closed
        d += "/First %d 0 R/Last %d 0 R/Count %d" % (sub[0], sub[-1], len(children) if depth == 0 else -len(children))
      objs[ids[k]] = d + ">>"
    return ids

  outlines = newId()
  ids = write(top, outlines, 0)
  visible = len(top) + sum(len(n[2]) for n in top)
  objs[outlines] = "<</Type /Outlines/First %d 0 R/Last %d 0 R/Count %d>>" % (ids[0], ids[-1], visible)
  catalog = re.sub(rb"/(?:Outlines\s+\d+\s+0\s+R|PageMode\s*/\w+)", b"", catalog)
  end = catalog.rindex(b">>")
  catalog = catalog[:end] + b"/Outlines %d 0 R/PageMode /UseOutlines" % outlines + catalog[end:]

  out, xref = bytearray(data if data.endswith(b"\n") else data + b"\n"), []
  for n, body in [(root, catalog)] + sorted((n, b.encode()) for n, b in objs.items()):
    xref.append((n, len(out)))
    out += b"%d 0 obj\n" % n + body + b"\nendobj\n"
  pos = len(out)
  out += b"xref\n%d 1\n%010d 00000 n \n" % xref[0]
  out += b"%d %d\n" % (size, len(objs)) + b"".join(b"%010d 00000 n \n" % o for _, o in xref[1:])
  trailer = re.sub(rb"/Size\s+\d+", b"/Size %d" % nextId[0], re.sub(rb"/Prev\s+\d+", b"", trailer))
  out += b"trailer\n<<" + trailer + b"/Prev %d>>\nstartxref\n%d\n%%%%EOF\n" % (startxref, pos)
  open(pdfPath, "wb").write(out)


def build(book, keepHTML=False):
  """book: dict with srcdir, css (list of files), cover, out (PDF path), title, version, workdir, lang (en, it)"""
  workdir = book["workdir"]
  os.makedirs(workdir, exist_ok=True)
  chrome  = findChrome()
  L = LABELS[book.get("lang", "en")]
  body, toc, outline = assemble(book["srcdir"], L)

  name     = os.path.splitext(os.path.basename(book["out"]))[0]
  htmlPath = os.path.join(workdir, name + ".html")
  pdfPath  = os.path.join(workdir, name + ".pdf")
  pages = {}
  for attempt in range(4):
    open(htmlPath, "w", encoding="utf-8").write(document(body, toc, pages, book))
    printPDF(chrome, htmlPath, pdfPath, workdir)
    newPages = headingPages(pdfPath)
    missing = [hid for _, _, _, hid in toc if hid not in newPages]
    if missing:
      fail("headings not found in the PDF text: %s" % ", ".join(missing[:10]))
    if newPages == pages:
      break
    pages = newPages
  else:
    fail("the page numbers of the table of contents do not converge")

  positions = headingPositions(pdfPath)
  outline = [(0, L["contents"], "toc")] + outline
  missing = [hid for _, _, hid in outline if hid not in positions]
  if missing:
    fail("headings not found in the PDF (outline): %s" % ", ".join(missing[:10]))
  addOutline(pdfPath, outline, positions)

  out = book["out"]
  shutil.copyfile(pdfPath, out)
  info = subprocess.run(["pdfinfo", out], stdout=subprocess.PIPE).stdout.decode()
  npages = re.search(r"Pages:\s+(\d+)", info)
  print("Written %s (%s pages, %d KB)" % (os.path.relpath(out, ROOT), npages.group(1) if npages else "?",
                                          os.path.getsize(out) // 1024))
  if keepHTML:
    print("HTML: %s" % os.path.relpath(htmlPath, ROOT))


def main():
  build({
    "srcdir":  SRCDIR,
    "css":     [CSS],
    "cover":   os.path.join(TUTDIR, "cover.html"),
    "out":     OUTPDF,
    "title":   "FabGL2 Tutorial",
    "version": projectVersion(),
    "workdir": WORKDIR,
  }, "--html" in sys.argv)


if __name__ == "__main__":
  main()
