#!/usr/bin/env python3
#
# Doxygen input filter for the app README.md files (see FILTER_PATTERNS in Doxyfile).
#
# The apps are in apps/<Category>/<Name> (or deeper, e.g. apps/Emulators/VIC20/PS2VGA: an app with more versions).
# The READMEs are written for GitHub. This filter turns them into Doxygen pages without changing the files:
#   - the first heading gets the page label "app_<Id>" (Id = path below the category with "_" for "/": "PCEmulator",
#     "VIC20_PS2VGA"), used by @ref / @subpage
#   - links to other apps (their folder or their README.md) become @ref app_<Id>
#   - the link to "Building the apps" of the main README becomes @ref apps_build
#   - other relative links (Extras/, tools/, ...) become links to the files on GitHub
#   - the source code of the main file (main/<Name>.cpp) is appended in a "Source code" section
#
# Doxygen runs it as: readme_filter.py <path of the README.md>  (output on stdout)

import os
import re
import sys

# GitHub location of the repository files (used for links to files that are not part of the documentation)
GITHUB_TREE = "https://github.com/fdivitto/FabGL2/tree/main"

path    = os.path.abspath(sys.argv[1])
appDir  = os.path.dirname(path)                                      # .../apps/<Category>/<Name>[/<Version>]

# repository root: the folder that contains "apps"
repoRoot = appDir
while os.path.basename(repoRoot) != "apps":
  repoRoot = os.path.dirname(repoRoot)
apps     = repoRoot
repoRoot = os.path.dirname(repoRoot)


def appId(folder):
  """page label suffix of the app in folder (path below apps/<Category>, "/" -> "_")"""
  rel = os.path.relpath(folder, apps).split(os.sep)
  return "_".join(rel[1:])


def isApp(folder):
  rel = os.path.relpath(folder, apps)
  return not rel.startswith("..") and len(rel.split(os.sep)) >= 2 and \
         os.path.exists(os.path.join(folder, "README.md")) and os.path.exists(os.path.join(folder, "sdkconfig.defaults"))


relApp = os.path.relpath(appDir, repoRoot).replace(os.sep, "/")       # apps/<Category>/<Name>
name   = os.path.basename(appDir)

text = open(path, encoding="utf-8").read()

# page label on the first heading
text = re.sub(r"\A# (.*)", lambda m: "# %s {#app_%s}" % (m.group(1).strip(), appId(appDir)), text, count=1)


def fixLink(m):
  label, target = m.group(1), m.group(2)
  if re.match(r"[a-z]+:", target) or target.startswith("#") or target.startswith("@"):
    return m.group(0)                                                # absolute URL, anchor or Doxygen ref
  dest, _, anchor = target.partition("#")
  full = os.path.normpath(os.path.join(appDir, dest.replace("%20", " ")))
  if full == os.path.join(repoRoot, "README.md") and anchor == "building-the-apps":
    return "[%s](@ref apps_build)" % label
  if full == os.path.join(repoRoot, "README.md") and anchor == "esp32-or-esp32-s3":
    return "[%s](@ref apps_build_s3)" % label
  # PDF manuals copied to the root of the site (HTML_EXTRA_FILES)
  if full.endswith(".pdf") and os.path.dirname(full) in [os.path.join(repoRoot, "docs", d) for d in ("fabbasic", "cpusimulator", "songplayer", "fabtouch", "tutorial")]:
    return '<a href=%s>%s</a>' % (os.path.basename(full), label)     # no quotes: escaped below
  # another app (its folder or its README)
  folder = os.path.dirname(full) if os.path.basename(full) == "README.md" else full
  if isApp(folder):
    return "[%s](@ref app_%s)" % (label, appId(folder))
  # any other file of the repository: link to GitHub
  url = GITHUB_TREE + "/" + os.path.relpath(full, repoRoot).replace(os.sep, "/").replace(" ", "%20")
  return "[%s](%s%s)" % (label, url, "#" + anchor if anchor else "")


# links (not images: "![...](...)" is preceded by "!")
text = re.sub(r"(?<!!)\[([^\[\]]*)\]\(([^)\s]+)\)", fixLink, text)   # no '[' in the label: "ESC[" in code
text = text.replace("(@ref apps_build) in the main README", "(@ref apps_build)")

# Double quotes in normal text: for Doxygen a '"' starts a quoted string that ends at the next '"', and an
# unpaired one (as in: 8" floppy) disables the Markdown processing of the rest of the page (raw HTML shown).
# Escape them outside code spans and code blocks.
def escapeQuotes(line):
  parts = line.split("`")
  for i in range(0, len(parts), 2):          # even parts are outside code spans
    parts[i] = parts[i].replace('"', '\\"')
  return "`".join(parts)

lines   = text.split("\n")
inBlock = False
for i, line in enumerate(lines):
  if line.lstrip().startswith("```"):
    inBlock = not inBlock
  elif not inBlock:
    lines[i] = escapeQuotes(line)
text = "\n".join(lines)


# Screenshots: on GitHub a table of "![caption](screenshots/<file>)<br>caption" cells. Doxygen would show the
# images at full size inside the table: replace the table with @image commands (the images are found through
# IMAGE_PATH and copied to the html folder) in a grid (class fabgl-screenshots, see fabgl.css).
SHOT = re.compile(r"!\[[^\]]*\]\(screenshots/([^)\s]+)\)<br>([^|]*)")

def screenshotGrid(m):
  shots = SHOT.findall(m.group(0))
  out = ['<div class="fabgl-screenshots">']
  for file, caption in shots:
    out.append('@image html %s "%s"' % (file, caption.strip().replace('\\"', "'").replace('"', "'")))
  out.append("</div>")
  return "\n".join(out) + "\n"

text = re.sub(r"^\|[^\n]*\|\n\|[:\-| ]+\|\n(?:\|[^\n]*screenshots/[^\n]*\|\n)+", screenshotGrid, text, flags=re.M)


# source code of the main file at the end of the page (EXAMPLE_PATH = ../apps/), so the page about an
# app shows both its explanation and its code
mainSrc = os.path.join(appDir, "main", name + ".cpp")
if os.path.exists(mainSrc):
  folderURL = GITHUB_TREE + "/" + relApp
  text = text.rstrip("\n") + "\n\n\n" + \
         "## Source code\n\n" + \
         "Main file of the app, `main/%s.cpp`. The complete project is in the " % name + \
         "[%s](%s) folder.\n\n" % (relApp, folderURL) + \
         "@include{lineno} %s/main/%s.cpp\n" % (os.path.relpath(appDir, apps).replace(os.sep, "/"), name)

sys.stdout.write(text)
