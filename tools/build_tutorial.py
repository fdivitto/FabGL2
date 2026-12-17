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
 |(?P<string>"(?:""|[^"\n])*")
 |(?P<number>&[hH][0-9a-fA-F]+|&[bB][01]+|\b\d+(?:\.\d+)?(?:[eE][-+]?\d+)?\b)
 |(?P<ident>[A-Za-z_]\w*)
""", re.X | re.I)


def highlightBasic(code):
  out, pos = [], 0
  for m in TOKEN_BAS.finditer(code):
    out.append(html.escape(code[pos:m.start()], quote=False))
    kind, text = m.lastgroup, m.group(0)
    if kind == "ident":
      up = text.upper()
      if up in BASIC_KEYWORDS:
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

def assemble(srcdir):
  files = sorted(f for f in os.listdir(srcdir) if f.endswith(".html"))
  if not files:
    fail("no chapters in %s" % srcdir)
  body = "\n".join(open(os.path.join(srcdir, f), encoding="utf-8").read() for f in files)
  body = processPre(body)

  toc      = []       # (level, number, title, id): level 0 = part, 1 = chapter / appendix, 2 = section
  chapter  = 0
  section  = 0
  appendix = None     # appendix letter, once inside the appendices

  regex = (r'<section class="part" data-part="([^"]+)" data-title="([^"]+)">'
           r'|<section class="(chapter|appendix)"'
           r'|<h1>(.*?)</h1>'
           r'|<h2>(.*?)</h2>')
  out, pos = [], 0
  for m in re.finditer(regex, body, re.S):
    out.append(body[pos:m.start()])
    pos = m.end()
    if m.group(1):                                                   # part divider
      pid = "part-%s" % m.group(1)
      toc.append((0, "Part " + m.group(1), m.group(2), pid))
      out.append(m.group(0).replace("<section", '<section id="%s"' % pid, 1) +
                 '<span class="pm">@@%s@@</span>' % pid)
    elif m.group(3):                                                 # chapter or appendix section
      if m.group(3) == "appendix":
        appendix = "A" if appendix is None else chr(ord(appendix) + 1)
      out.append(m.group(0))
    elif m.group(4) is not None:                                     # chapter title
      title = m.group(4)
      if appendix:
        num, label = appendix, "Appendix " + appendix
      else:
        chapter += 1
        num, label = str(chapter), "Chapter %d" % chapter
      section = 0
      hid = "ch-%s" % num
      toc.append((1, num, title, hid))
      out.append('<div class="chapter-label">%s</div><h1 id="%s"><span class="pm">@@%s@@</span>%s</h1>' %
                 (label, hid, hid, title))
    else:                                                            # section title
      title = m.group(5)
      section += 1
      num = "%s.%d" % (appendix or chapter, section)
      hid = "s-%s" % num.replace(".", "-")
      toc.append((2, num, title, hid))
      out.append('<h2 id="%s"><span class="pm">@@%s@@</span><span class="num">%s</span>%s</h2>' %
                 (hid, hid, num, title))
  out.append(body[pos:])
  return "".join(out), toc


def tocHTML(toc, pages):
  rows = []
  for level, num, title, hid in toc:
    page = pages.get(hid, "000")
    plain = re.sub(r"<[^>]+>", "", title)
    if level == 0:
      rows.append('<div class="toc-part"><a href="#%s">%s &mdash; %s</a></div>' % (hid, num, plain))
    else:
      rows.append('<div class="%s"><a href="#%s"><span class="tn">%s</span><span class="tt">%s</span>'
                  '<span class="tp">%s</span></a></div>' % ("toc-ch" if level == 1 else "toc-s", hid, num, plain, page))
  return '<section class="toc"><h1 class="toc-title">Contents</h1>%s</section>' % "\n".join(rows)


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
  date = datetime.date.today().strftime("%B %Y")
  cover = open(book["cover"], encoding="utf-8").read()
  cover = cover.replace("{{VERSION}}", book["version"]).replace("{{DATE}}", date)
  # {{PAGE:id}}: page of the marker @@id@@ (index entries)
  body = re.sub(r"\{\{PAGE:([\w-]+)\}\}", lambda m: pages.get(m.group(1), "000"), body)
  return optimizeImages('<!DOCTYPE html>\n<html lang="en"><head><meta charset="utf-8">'
                        '<base href="file://%s/">'
                        '<title>%s</title><style>%s</style></head><body>\n%s\n%s\n%s\n</body></html>' %
                        (ROOT, book["title"], css, cover, tocHTML(toc, pages), body), book["workdir"])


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


def build(book, keepHTML=False):
  """book: dict with srcdir, css (list of files), cover, out (PDF path), title, version, workdir"""
  workdir = book["workdir"]
  os.makedirs(workdir, exist_ok=True)
  chrome  = findChrome()
  body, toc = assemble(book["srcdir"])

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
